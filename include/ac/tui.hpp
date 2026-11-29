#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ac::tui {

bool stdin_is_tty();
bool stdout_is_tty();

enum class ReadStatus { Line, Eof, Cancelled };

struct ReadResult {
    ReadStatus status = ReadStatus::Eof;
    std::string line;
};

using Completer = std::function<std::vector<std::string>(const std::string& line,
                                                          std::size_t cursor)>;

// A small line editor: arrows, Home/End, history, Tab completion and the
// common Ctrl shortcuts. It puts the terminal in raw mode for the lifetime of
// read_line() and restores it afterwards.
class LineEditor {
public:
    LineEditor();
    ~LineEditor();

    ReadResult read_line(const std::string& prompt, const Completer& completer = {});
    void add_history(const std::string& line);
    void set_history(std::vector<std::string> history);
    const std::vector<std::string>& history() const { return history_; }

    void load_history(const std::filesystem::path& path);
    void save_history(const std::filesystem::path& path) const;

private:
    std::vector<std::string> history_;
};

// Prints "question [y/N]" (or [Y/n]) and reads a line. Returns the default
// when stdin is not a terminal.
bool confirm(const std::string& question, bool default_yes);

}  // namespace ac::tui
