#include "ac/tui.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>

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
#include <cerrno>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace ac::tui {
namespace {

enum class KeyKind {
    Char,
    Enter,
    Backspace,
    Delete,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    Tab,
    ShiftTab,
    Escape,
    CtrlC,
    CtrlD,
    CtrlL,
    CtrlU,
    CtrlK,
    CtrlW,
    CtrlA,
    CtrlE,
    Unknown
};

struct Key {
    KeyKind kind = KeyKind::Unknown;
    std::string text;
};

bool is_continuation(unsigned char c) { return (c & 0xC0) == 0x80; }

std::size_t next_pos(const std::string& text, std::size_t pos) {
    if (pos >= text.size()) return text.size();
    ++pos;
    while (pos < text.size() && is_continuation(static_cast<unsigned char>(text[pos]))) ++pos;
    return pos;
}

std::size_t prev_pos(const std::string& text, std::size_t pos) {
    if (pos == 0) return 0;
    --pos;
    while (pos > 0 && is_continuation(static_cast<unsigned char>(text[pos]))) --pos;
    return pos;
}

std::uint32_t decode_utf8(const std::string& text, std::size_t pos, std::size_t* length) {
    const unsigned char first = static_cast<unsigned char>(text[pos]);
    if (first < 0x80) {
        if (length) *length = 1;
        return first;
    }
    int extra = 0;
    std::uint32_t value = 0;
    if ((first & 0xE0) == 0xC0) {
        extra = 1;
        value = first & 0x1F;
    } else if ((first & 0xF0) == 0xE0) {
        extra = 2;
        value = first & 0x0F;
    } else if ((first & 0xF8) == 0xF0) {
        extra = 3;
        value = first & 0x07;
    } else {
        if (length) *length = 1;
        return first;
    }
    std::size_t used = 1;
    for (int i = 1; i <= extra && pos + i < text.size(); ++i) {
        value = (value << 6) | (static_cast<unsigned char>(text[pos + i]) & 0x3F);
        ++used;
    }
    if (length) *length = used;
    return value;
}

int codepoint_width(std::uint32_t cp) {
    if (cp == 0) return 0;
    if (cp < 32) return 0;
    if (cp < 127) return 1;
    // Approximation for CJK / full-width ranges.
    if ((cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0xA4CF) ||
        (cp >= 0xAC00 && cp <= 0xD7A3) || (cp >= 0xF900 && cp <= 0xFAFF) ||
        (cp >= 0xFE30 && cp <= 0xFE6F) || (cp >= 0xFF00 && cp <= 0xFF60) ||
        (cp >= 0xFFE0 && cp <= 0xFFE6) || (cp >= 0x1F300 && cp <= 0x1F64F)) {
        return 2;
    }
    return 1;
}

int text_width(const std::string& text, std::size_t begin, std::size_t end) {
    int width = 0;
    std::size_t pos = begin;
    while (pos < end) {
        std::size_t length = 1;
        width += codepoint_width(decode_utf8(text, pos, &length));
        pos += length;
    }
    return width;
}

int visible_width(const std::string& text) {
    int width = 0;
    for (std::size_t i = 0; i < text.size();) {
        if (static_cast<unsigned char>(text[i]) == 0x1b && i + 1 < text.size() &&
            text[i + 1] == '[') {
            i += 2;
            while (i < text.size()) {
                const char c = text[i++];
                if (c >= '@' && c <= '~') break;
            }
            continue;
        }
        std::size_t length = 1;
        width += codepoint_width(decode_utf8(text, i, &length));
        i += length;
    }
    return width;
}

void write_out(const std::string& text) {
    std::cout << text;
    std::cout.flush();
}

void redraw(const std::string& prompt, const std::string& text, std::size_t cursor) {
    std::string out = "\r" + prompt + text + "\x1b[K\r";
    const int column = visible_width(prompt) + text_width(text, 0, cursor);
    if (column > 0) out += "\x1b[" + std::to_string(column) + "C";
    write_out(out);
}

void erase_previous_word(std::string& text, std::size_t& cursor) {
    std::size_t pos = cursor;
    while (pos > 0 && std::isspace(static_cast<unsigned char>(text[prev_pos(text, pos)]))) {
        pos = prev_pos(text, pos);
    }
    while (pos > 0 && !std::isspace(static_cast<unsigned char>(text[prev_pos(text, pos)]))) {
        pos = prev_pos(text, pos);
    }
    text.erase(pos, cursor - pos);
    cursor = pos;
}

[[maybe_unused]] std::string utf8_from_wchar(wchar_t value) {
#ifdef _WIN32
    char buffer[8] = {0};
    const int length = WideCharToMultiByte(CP_UTF8, 0, &value, 1, buffer, sizeof(buffer), nullptr,
                                           nullptr);
    if (length > 0) return std::string(buffer, static_cast<std::size_t>(length));
#endif
    (void)value;
    return {};
}

#ifdef _WIN32
class RawMode {
public:
    RawMode() {
        input_ = GetStdHandle(STD_INPUT_HANDLE);
        output_ = GetStdHandle(STD_OUTPUT_HANDLE);
        if (!GetConsoleMode(input_, &input_mode_)) return;
        SetConsoleMode(input_, (input_mode_ & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT |
                                                ENABLE_PROCESSED_INPUT)) |
                                   ENABLE_EXTENDED_FLAGS);
        if (GetConsoleMode(output_, &output_mode_)) {
            SetConsoleMode(output_, output_mode_ | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
        active_ = true;
    }
    ~RawMode() {
        if (active_) {
            SetConsoleMode(input_, input_mode_);
            SetConsoleMode(output_, output_mode_);
        }
    }
    RawMode(const RawMode&) = delete;
    RawMode& operator=(const RawMode&) = delete;

private:
    HANDLE input_ = INVALID_HANDLE_VALUE;
    HANDLE output_ = INVALID_HANDLE_VALUE;
    DWORD input_mode_ = 0;
    DWORD output_mode_ = 0;
    bool active_ = false;
};

Key read_key() {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    while (true) {
        INPUT_RECORD record{};
        DWORD read = 0;
        if (!ReadConsoleInputW(input, &record, 1, &read) || read == 0) {
            return Key{KeyKind::CtrlD, {}};
        }
        if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;
        const KEY_EVENT_RECORD& key = record.Event.KeyEvent;
        const DWORD ctrl = key.dwControlKeyState;
        const bool control = (ctrl & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
        if (control) {
            if (key.uChar.UnicodeChar == 3) return Key{KeyKind::CtrlC, {}};
            if (key.uChar.UnicodeChar == 4) return Key{KeyKind::CtrlD, {}};
            if (key.uChar.UnicodeChar == 12) return Key{KeyKind::CtrlL, {}};
            if (key.uChar.UnicodeChar == 21) return Key{KeyKind::CtrlU, {}};
            if (key.uChar.UnicodeChar == 11) return Key{KeyKind::CtrlK, {}};
            if (key.uChar.UnicodeChar == 23) return Key{KeyKind::CtrlW, {}};
            if (key.uChar.UnicodeChar == 1) return Key{KeyKind::CtrlA, {}};
            if (key.uChar.UnicodeChar == 5) return Key{KeyKind::CtrlE, {}};
        }
        switch (key.wVirtualKeyCode) {
        case VK_RETURN: return Key{KeyKind::Enter, {}};
        case VK_BACK: return Key{KeyKind::Backspace, {}};
        case VK_DELETE: return Key{KeyKind::Delete, {}};
        case VK_LEFT: return Key{KeyKind::Left, {}};
        case VK_RIGHT: return Key{KeyKind::Right, {}};
        case VK_UP: return Key{KeyKind::Up, {}};
        case VK_DOWN: return Key{KeyKind::Down, {}};
        case VK_HOME: return Key{KeyKind::Home, {}};
        case VK_END: return Key{KeyKind::End, {}};
        case VK_TAB:
            return Key{(ctrl & SHIFT_PRESSED) ? KeyKind::ShiftTab : KeyKind::Tab, {}};
        case VK_ESCAPE: return Key{KeyKind::Escape, {}};
        default: break;
        }
        if (key.uChar.UnicodeChar >= 32) {
            return Key{KeyKind::Char, utf8_from_wchar(key.uChar.UnicodeChar)};
        }
    }
}
#else
class RawMode {
public:
    RawMode() {
        if (!isatty(STDIN_FILENO)) return;
        if (tcgetattr(STDIN_FILENO, &original_) != 0) return;
        termios raw = original_;
        raw.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO | ISIG | IEXTEN));
        raw.c_iflag &= static_cast<tcflag_t>(~(IXON | ICRNL));
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) active_ = true;
    }
    ~RawMode() {
        if (active_) tcsetattr(STDIN_FILENO, TCSANOW, &original_);
    }
    RawMode(const RawMode&) = delete;
    RawMode& operator=(const RawMode&) = delete;

private:
    termios original_{};
    bool active_ = false;
};

bool read_byte(char& out) {
    while (true) {
        const ssize_t got = ::read(STDIN_FILENO, &out, 1);
        if (got == 1) return true;
        if (got < 0 && errno == EINTR) continue;
        return false;
    }
}

bool peek_byte(char& out) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(STDIN_FILENO, &set);
    timeval timeout{0, 10000};
    const int ready = select(STDIN_FILENO + 1, &set, nullptr, nullptr, &timeout);
    if (ready <= 0) return false;
    return read_byte(out);
}

Key read_key() {
    char byte = 0;
    if (!read_byte(byte)) return Key{KeyKind::CtrlD, {}};
    const unsigned char c = static_cast<unsigned char>(byte);
    if (c == 13 || c == 10) return Key{KeyKind::Enter, {}};
    if (c == 127 || c == 8) return Key{KeyKind::Backspace, {}};
    if (c == 9) return Key{KeyKind::Tab, {}};
    if (c == 3) return Key{KeyKind::CtrlC, {}};
    if (c == 4) return Key{KeyKind::CtrlD, {}};
    if (c == 12) return Key{KeyKind::CtrlL, {}};
    if (c == 21) return Key{KeyKind::CtrlU, {}};
    if (c == 11) return Key{KeyKind::CtrlK, {}};
    if (c == 23) return Key{KeyKind::CtrlW, {}};
    if (c == 1) return Key{KeyKind::CtrlA, {}};
    if (c == 5) return Key{KeyKind::CtrlE, {}};
    if (c == 27) {
        char next = 0;
        if (!peek_byte(next)) return Key{KeyKind::Escape, {}};
        if (next != '[' && next != 'O') return Key{KeyKind::Escape, {}};
        (void)read_byte(next);
        std::string sequence;
        while (sequence.size() < 8) {
            char part = 0;
            if (!read_byte(part)) break;
            sequence.push_back(part);
            if (part >= '@' && part <= '~') break;
        }
        if (sequence == "A") return Key{KeyKind::Up, {}};
        if (sequence == "B") return Key{KeyKind::Down, {}};
        if (sequence == "C") return Key{KeyKind::Right, {}};
        if (sequence == "D") return Key{KeyKind::Left, {}};
        if (sequence == "H" || sequence == "1~" || sequence == "7~") {
            return Key{KeyKind::Home, {}};
        }
        if (sequence == "F" || sequence == "4~" || sequence == "8~") {
            return Key{KeyKind::End, {}};
        }
        if (sequence == "3~") return Key{KeyKind::Delete, {}};
        if (sequence == "Z") return Key{KeyKind::ShiftTab, {}};
        return Key{KeyKind::Unknown, {}};
    }
    if (c < 32) return Key{KeyKind::Unknown, {}};
    std::string text(1, byte);
    std::size_t expected = 1;
    if ((c & 0xE0) == 0xC0) expected = 2;
    else if ((c & 0xF0) == 0xE0) expected = 3;
    else if ((c & 0xF8) == 0xF0) expected = 4;
    while (text.size() < expected) {
        char part = 0;
        if (!read_byte(part)) break;
        text.push_back(part);
    }
    return Key{KeyKind::Char, text};
}
#endif

std::size_t word_start(const std::string& line, std::size_t cursor) {
    std::size_t pos = cursor;
    while (pos > 0) {
        const char c = line[prev_pos(line, pos)];
        if (c == ' ' || c == '\t') break;
        pos = prev_pos(line, pos);
    }
    return pos;
}

void print_candidates(const std::vector<std::string>& candidates) {
    write_out("\r\n");
    std::string line;
    for (const auto& candidate : candidates) {
        if (line.size() + candidate.size() + 2 > 78) {
            write_out(line + "\r\n");
            line.clear();
        }
        if (!line.empty()) line += "  ";
        line += candidate;
    }
    if (!line.empty()) write_out(line + "\r\n");
}

}  // namespace

bool stdin_is_tty() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

bool stdout_is_tty() {
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

LineEditor::LineEditor() = default;
LineEditor::~LineEditor() = default;

void LineEditor::add_history(const std::string& line) {
    if (line.empty()) return;
    if (!history_.empty() && history_.back() == line) return;
    history_.push_back(line);
    if (history_.size() > 500) history_.erase(history_.begin());
}

void LineEditor::set_history(std::vector<std::string> history) {
    history_ = std::move(history);
    if (history_.size() > 500) history_.erase(history_.begin(), history_.end() - 500);
}

void LineEditor::load_history(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) return;
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty()) lines.push_back(line);
    }
    set_history(std::move(lines));
}

void LineEditor::save_history(const std::filesystem::path& path) const {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream output(path, std::ios::trunc);
    if (!output) return;
    const std::size_t start = history_.size() > 500 ? history_.size() - 500 : 0;
    for (std::size_t i = start; i < history_.size(); ++i) output << history_[i] << "\n";
}

ReadResult LineEditor::read_line(const std::string& prompt, const Completer& completer) {
    if (!stdin_is_tty() || !stdout_is_tty()) {
        std::string line;
        if (!std::getline(std::cin, line)) return {ReadStatus::Eof, {}};
        return {ReadStatus::Line, line};
    }

    RawMode raw;
    std::string text;
    std::size_t cursor = 0;
    std::size_t history_index = history_.size();
    std::string draft;
    redraw(prompt, text, cursor);

    while (true) {
        const Key key = read_key();
        switch (key.kind) {
        case KeyKind::Char:
            text.insert(cursor, key.text);
            cursor += key.text.size();
            history_index = history_.size();
            break;
        case KeyKind::Enter:
            write_out("\r\n");
            if (!text.empty()) add_history(text);
            return {ReadStatus::Line, text};
        case KeyKind::Backspace:
            if (cursor > 0) {
                const std::size_t start = prev_pos(text, cursor);
                text.erase(start, cursor - start);
                cursor = start;
            }
            break;
        case KeyKind::Delete:
            if (cursor < text.size()) text.erase(cursor, next_pos(text, cursor) - cursor);
            break;
        case KeyKind::Left:
            cursor = prev_pos(text, cursor);
            break;
        case KeyKind::Right:
            cursor = next_pos(text, cursor);
            break;
        case KeyKind::Home:
        case KeyKind::CtrlA:
            cursor = 0;
            break;
        case KeyKind::End:
        case KeyKind::CtrlE:
            cursor = text.size();
            break;
        case KeyKind::Up:
            if (!history_.empty()) {
                if (history_index == history_.size()) draft = text;
                if (history_index > 0) --history_index;
                text = history_[history_index];
                cursor = text.size();
            }
            break;
        case KeyKind::Down:
            if (history_index < history_.size()) {
                ++history_index;
                text = history_index == history_.size() ? draft : history_[history_index];
                cursor = text.size();
            }
            break;
        case KeyKind::Tab:
        case KeyKind::ShiftTab: {
            if (!completer) break;
            const std::size_t start = word_start(text, cursor);
            const std::string prefix = text.substr(start, cursor - start);
            std::vector<std::string> candidates;
            for (const auto& item : completer(text, cursor)) {
                if (item.compare(0, prefix.size(), prefix) == 0) candidates.push_back(item);
            }
            std::sort(candidates.begin(), candidates.end());
            candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
            if (candidates.empty()) break;
            if (candidates.size() == 1) {
                std::string replacement = candidates.front();
                text.replace(start, cursor - start, replacement);
                cursor = start + replacement.size();
                if (!replacement.empty() && replacement.back() != '/' &&
                    replacement.back() != '\\') {
                    text.insert(cursor, " ");
                    ++cursor;
                }
            } else {
                std::string common = candidates.front();
                for (const auto& candidate : candidates) {
                    std::size_t i = 0;
                    while (i < common.size() && i < candidate.size() &&
                           common[i] == candidate[i]) {
                        ++i;
                    }
                    common.resize(i);
                }
                if (common.size() > prefix.size()) {
                    text.replace(start, cursor - start, common);
                    cursor = start + common.size();
                } else {
                    print_candidates(candidates);
                    redraw(prompt, text, cursor);
                    break;
                }
            }
            break;
        }
        case KeyKind::CtrlC:
            write_out("^C\r\n");
            return {ReadStatus::Cancelled, {}};
        case KeyKind::CtrlD:
            if (text.empty()) {
                write_out("\r\n");
                return {ReadStatus::Eof, {}};
            }
            if (cursor < text.size()) text.erase(cursor, next_pos(text, cursor) - cursor);
            break;
        case KeyKind::CtrlL:
            write_out("\x1b[2J\x1b[H");
            break;
        case KeyKind::CtrlU: {
            text.erase(0, cursor);
            cursor = 0;
            break;
        }
        case KeyKind::CtrlK:
            text.erase(cursor);
            break;
        case KeyKind::CtrlW:
            erase_previous_word(text, cursor);
            break;
        case KeyKind::Escape:
        case KeyKind::Unknown:
            break;
        }
        redraw(prompt, text, cursor);
    }
}

bool confirm(const std::string& question, bool default_yes) {
    if (!stdin_is_tty()) return default_yes;
    LineEditor editor;
    const std::string suffix = default_yes ? " [Y/n] " : " [y/N] ";
    while (true) {
        ReadResult result = editor.read_line(question + suffix);
        if (result.status != ReadStatus::Line) return default_yes;
        const std::string answer = [&] {
            std::string value = result.line;
            const auto begin = value.find_first_not_of(" \t");
            if (begin == std::string::npos) return std::string();
            const auto end = value.find_last_not_of(" \t");
            value = value.substr(begin, end - begin + 1);
            std::transform(value.begin(), value.end(), value.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return value;
        }();
        if (answer.empty()) return default_yes;
        if (answer == "y" || answer == "yes") return true;
        if (answer == "n" || answer == "no") return false;
        write_out("please answer y or n\r\n");
    }
}

}  // namespace ac::tui
