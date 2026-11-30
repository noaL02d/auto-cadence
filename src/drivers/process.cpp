#include "ac/process.hpp"

#include <array>
#include <chrono>
#include <cstring>
#include <thread>

#include "ac/util.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ac {
namespace {

#ifdef _WIN32

std::wstring wide(const std::string& text) {
    if (text.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                         nullptr, 0);
    std::wstring out(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                         nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size,
                        nullptr, nullptr);
    return out;
}

std::string system_message(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD size = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::string text;
    if (size != 0 && buffer != nullptr) {
        text = util::trim(utf8(std::wstring(buffer, size)));
        LocalFree(buffer);
    }
    return text;
}

std::wstring quote_arg(const std::wstring& arg) {
    if (arg.empty()) return L"\"\"";
    if (arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    std::size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            backslashes = 0;
            out.push_back(c);
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring build_command_line(const std::vector<std::string>& argv) {
    std::wstring line;
    for (const auto& arg : argv) {
        if (!line.empty()) line.push_back(L' ');
        line += quote_arg(wide(arg));
    }
    return line;
}

void read_pipe(HANDLE handle, std::string& target) {
    std::array<char, 4096> buffer{};
    DWORD read = 0;
    while (ReadFile(handle, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) &&
           read > 0) {
        target.append(buffer.data(), read);
    }
}

ProcessResult run_process_win(const std::vector<std::string>& argv, const ProcessOptions& options) {
    ProcessResult result;
    if (argv.empty()) {
        result.error = "empty command";
        return result;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE outRead = nullptr, outWrite = nullptr;
    HANDLE errRead = nullptr, errWrite = nullptr;
    HANDLE inRead = nullptr, inWrite = nullptr;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0) || !CreatePipe(&errRead, &errWrite, &sa, 0) ||
        !CreatePipe(&inRead, &inWrite, &sa, 0)) {
        result.error = "CreatePipe failed";
        return result;
    }
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = outWrite;
    si.hStdError = errWrite;
    si.hStdInput = inRead;
    PROCESS_INFORMATION pi{};

    std::wstring command_line = build_command_line(argv);
    std::wstring cwd;
    if (!options.cwd.empty()) cwd = options.cwd.wstring();

    std::vector<std::wstring> env_storage;
    for (const auto& [key, value] : options.env) {
        SetEnvironmentVariableW(wide(key).c_str(), wide(value).c_str());
    }

    const BOOL created = CreateProcessW(
        nullptr, command_line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
        cwd.empty() ? nullptr : cwd.c_str(), &si, &pi);
    CloseHandle(inRead);
    CloseHandle(outWrite);
    CloseHandle(errWrite);

    if (!created) {
        const DWORD code = GetLastError();
        std::string detail = system_message(code);
        if (detail.empty()) detail = "unknown error";
        result.error = "CreateProcess failed (" + std::to_string(code) + "): " + detail + " [" +
                       utf8(command_line) + "]";
        CloseHandle(outRead);
        CloseHandle(errRead);
        CloseHandle(inWrite);
        return result;
    }
    result.started = true;
    if (options.onStarted) options.onStarted(static_cast<std::uint64_t>(pi.dwProcessId));

    if (!options.stdinText.empty()) {
        DWORD written = 0;
        WriteFile(inWrite, options.stdinText.data(),
                  static_cast<DWORD>(options.stdinText.size()), &written, nullptr);
    }
    CloseHandle(inWrite);

    std::thread out_thread(read_pipe, outRead, std::ref(result.stdoutText));
    std::thread err_thread(read_pipe, errRead, std::ref(result.stderrText));

    const DWORD wait = WaitForSingleObject(pi.hProcess, static_cast<DWORD>(options.timeoutMs));
    if (wait == WAIT_TIMEOUT) {
        result.timedOut = true;
        TerminateProcess(pi.hProcess, 124);
        WaitForSingleObject(pi.hProcess, 5000);
    }
    DWORD exit_code = 0;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    result.exitCode = static_cast<int>(exit_code);

    out_thread.join();
    err_thread.join();

    CloseHandle(outRead);
    CloseHandle(errRead);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    for (const auto& [key, value] : options.env) {
        SetEnvironmentVariableW(wide(key).c_str(), nullptr);
    }
    return result;
}

#else

ProcessResult run_process_posix(const std::vector<std::string>& argv, const ProcessOptions& options) {
    ProcessResult result;
    if (argv.empty()) {
        result.error = "empty command";
        return result;
    }

    int out_pipe[2]{};
    int err_pipe[2]{};
    int in_pipe[2]{};
    if (pipe(out_pipe) != 0 || pipe(err_pipe) != 0 || pipe(in_pipe) != 0) {
        result.error = std::string("pipe failed: ") + std::strerror(errno);
        return result;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        result.error = std::string("fork failed: ") + std::strerror(errno);
        return result;
    }
    if (pid == 0) {
        dup2(in_pipe[0], STDIN_FILENO);
        dup2(out_pipe[1], STDOUT_FILENO);
        dup2(err_pipe[1], STDERR_FILENO);
        close(in_pipe[0]);
        close(in_pipe[1]);
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        if (!options.cwd.empty()) {
            if (chdir(options.cwd.c_str()) != 0) _exit(126);
        }
        for (const auto& [key, value] : options.env) setenv(key.c_str(), value.c_str(), 1);
        std::vector<char*> args;
        args.reserve(argv.size() + 1);
        for (const auto& item : argv) args.push_back(const_cast<char*>(item.c_str()));
        args.push_back(nullptr);
        execvp(args[0], args.data());
        _exit(127);
    }

    result.started = true;
    if (options.onStarted) options.onStarted(static_cast<std::uint64_t>(pid));

    close(in_pipe[0]);
    close(out_pipe[1]);
    close(err_pipe[1]);

    if (!options.stdinText.empty()) {
        std::size_t written = 0;
        while (written < options.stdinText.size()) {
            const ssize_t n = write(in_pipe[1], options.stdinText.data() + written,
                                    options.stdinText.size() - written);
            if (n <= 0) break;
            written += static_cast<std::size_t>(n);
        }
    }
    close(in_pipe[1]);

    fcntl(out_pipe[0], F_SETFL, O_NONBLOCK);
    fcntl(err_pipe[0], F_SETFL, O_NONBLOCK);

    auto drain = [&](int fd, std::string& target) {
        std::array<char, 4096> buffer{};
        while (true) {
            const ssize_t n = read(fd, buffer.data(), buffer.size());
            if (n > 0) {
                target.append(buffer.data(), static_cast<std::size_t>(n));
            } else if (n == 0) {
                break;
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            } else {
                break;
            }
        }
    };

    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(options.timeoutMs);
    int status = 0;
    bool exited = false;
    bool out_closed = false;
    bool err_closed = false;
    while (true) {
        drain(out_pipe[0], result.stdoutText);
        drain(err_pipe[0], result.stderrText);

        const pid_t wait = waitpid(pid, &status, WNOHANG);
        if (wait == pid) {
            exited = true;
            drain(out_pipe[0], result.stdoutText);
            drain(err_pipe[0], result.stderrText);
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            kill(pid, SIGKILL);
            waitpid(pid, &status, 0);
            result.timedOut = true;
            break;
        }

        struct pollfd fds[2]{};
        fds[0].fd = out_pipe[0];
        fds[0].events = POLLIN;
        fds[1].fd = err_pipe[0];
        fds[1].events = POLLIN;
        poll(fds, 2, 30);
    }
    (void)out_closed;
    (void)err_closed;

    close(out_pipe[0]);
    close(err_pipe[0]);

    if (exited) {
        if (WIFEXITED(status)) result.exitCode = WEXITSTATUS(status);
        else if (WIFSIGNALED(status)) result.exitCode = 128 + WTERMSIG(status);
    }
    return result;
}

#endif

}  // namespace

ProcessResult run_process(const std::vector<std::string>& argv, const ProcessOptions& options) {
#ifdef _WIN32
    return run_process_win(argv, options);
#else
    return run_process_posix(argv, options);
#endif
}

std::string open_in_file_manager(const std::filesystem::path& path, bool select) {
#ifdef _WIN32
    std::wstring params = L"\"";
    params += path.wstring();
    params += L"\"";
    if (select) params = L"/select," + params;
    const HINSTANCE result =
        ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
    const auto code = reinterpret_cast<INT_PTR>(result);
    if (code <= 32) return "ShellExecuteW failed (" + std::to_string(code) + ")";
    return {};
#else
    const std::string target = util::path_to_utf8(path);
#ifdef __APPLE__
    const std::vector<std::string> argv = {"open", target};
#else
    const std::vector<std::string> argv = {"xdg-open", target};
#endif
    ProcessOptions options;
    options.timeoutMs = 15000;
    const ProcessResult result = run_process(argv, options);
    if (!result.started) return result.error.empty() ? "cannot start file manager" : result.error;
    if (result.exitCode != 0) {
        return "file manager exited with code " + std::to_string(result.exitCode);
    }
    (void)select;
    return {};
#endif
}

}  // namespace ac
