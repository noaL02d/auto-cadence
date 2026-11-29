#include "ac/cli/output.hpp"

#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace ac::cli {
namespace {

bool g_json = false;
bool g_verbose = false;

#ifdef _WIN32
void enable_virtual_terminal() {
    static bool done = false;
    if (done) return;
    done = true;
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (handle == INVALID_HANDLE_VALUE) return;
    DWORD mode = 0;
    if (!GetConsoleMode(handle, &mode)) return;
    SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}
#endif

}  // namespace

void set_json_output(bool enabled) { g_json = enabled; }
bool json_output() { return g_json; }
void set_verbose(bool enabled) { g_verbose = enabled; }
bool verbose() { return g_verbose; }

void print_json(const Json& value) {
    std::cout << value.dump(2) << "\n";
}

void print_line(const std::string& text) {
    std::cout << text << "\n";
}

void print_stderr(const std::string& text) {
    std::cerr << text << "\n";
}

bool color_enabled() {
    if (g_json) return false;
    const char* no_color = std::getenv("NO_COLOR");
    if (no_color) return false;
    const char* term = std::getenv("TERM");
    if (term && std::string(term) == "dumb") return false;
#ifdef _WIN32
    if (_isatty(_fileno(stdout)) == 0) return false;
    enable_virtual_terminal();
    return true;
#else
    return isatty(fileno(stdout)) != 0;
#endif
}

std::string paint(const std::string& text, const char* code) {
    if (!color_enabled() || text.empty()) return text;
    return std::string("\033[") + code + "m" + text + "\033[0m";
}

std::string bold(const std::string& text) { return paint(text, "1"); }
std::string dim(const std::string& text) { return paint(text, "2"); }
std::string green(const std::string& text) { return paint(text, "32"); }
std::string red(const std::string& text) { return paint(text, "31"); }
std::string yellow(const std::string& text) { return paint(text, "33"); }
std::string cyan(const std::string& text) { return paint(text, "36"); }
std::string magenta(const std::string& text) { return paint(text, "35"); }

Json envelope_ok(Json data) {
    Json out = Json::object();
    out["ok"] = true;
    out["data"] = std::move(data);
    return out;
}

Json envelope_error(const Error& error, int code) {
    Json out = Json::object();
    out["ok"] = false;
    out["exitCode"] = code;
    out["error"] = error.to_json();
    return out;
}

int exit_code_for(const Error& error) {
    if (error.category == "usage") return 2;
    if (error.category == "validation" || error.category == "assertion") return 10;
    if (error.category == "io" || error.category == "desktop" || error.category == "environment") {
        return 30;
    }
    return 20;
}

int exit_code_for(const AcError& error) {
    return exit_code_for(error.info());
}

void print_error(const AcError& error) {
    const int code = exit_code_for(error);
    if (g_json) {
        print_json(envelope_error(error.info(), code));
    } else {
        if (error.info().category == "usage") {
            print_stderr(red("usage:") + " " + error.what());
        } else {
            const std::string label =
                std::string(error.info().category.empty() ? "error" : error.info().category) +
                (error.info().code.empty() ? "" : " " + error.info().code);
            print_stderr(red(label) + ": " + error.what());
        }
    }
}

}  // namespace ac::cli
