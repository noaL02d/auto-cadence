#include "ac/shell.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <memory>
#include <set>

#include "ac/cli/cli.hpp"
#include "ac/cli/output.hpp"
#include "ac/command_index.hpp"
#include "ac/completion.hpp"
#include "ac/facade.hpp"
#include "ac/tui.hpp"
#include "ac/util.hpp"

#ifndef AC_VERSION
#define AC_VERSION "0.1.0"
#endif

namespace ac::cli {
namespace {

bool tokenize(const std::string& line, std::vector<std::string>& out, std::string& error) {
    std::string current;
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == quote) {
                quote = 0;
            } else if (c == '\\' && quote == '"' && i + 1 < line.size()) {
                current.push_back(line[++i]);
            } else {
                current.push_back(c);
            }
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            continue;
        }
        if (c == '\\' && i + 1 < line.size()) {
            current.push_back(line[++i]);
            continue;
        }
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!current.empty()) {
                out.push_back(current);
                current.clear();
            }
            continue;
        }
        current.push_back(c);
    }
    if (quote) {
        error = "unterminated quote";
        return false;
    }
    if (!current.empty()) out.push_back(current);
    return true;
}

bool run_subcommand(const std::string& word) {
    static const std::set<std::string> names = {"start",     "list",   "status", "events",
                                                "cancel",   "resume", "artifacts", "artifact"};
    return names.find(word) != names.end();
}

void print_shell_help() {
    print_line(bold("Interactive shell"));
    print_line("");
    print_line("  " + cyan("open <workflow>") + "  enter a workflow context");
    print_line("  " + cyan("back") + "               leave the workflow context");
    print_line("  " + cyan("run") + "                run the current workflow");
    print_line("  " + cyan("validate|plan|fmt|cat|view|test|apply") +
               "  operate on the current workflow");
    print_line("  " + cyan("step|var ...") + "       edit the current workflow");
    print_line("  " + cyan("rename <new-id>") + "    rename the current workflow");
    print_line("  " + cyan("delete") + "             delete the current workflow (asks first)");
    print_line("  " + cyan("pwd|cd|clear|history|exit") + "  shell builtins");
    print_line("");
    print_line(dim("Any other ac command works too: run, capability, app, doctor, ..."));
}

void print_workflows(ApplicationFacade& facade, const std::string& current) {
    const auto workflows = facade.workflows().list();
    if (workflows.empty()) {
        print_line(dim("no workflows in this workspace"));
        return;
    }
    for (const auto& workflow : workflows) {
        print_line("  " + (workflow.id == current ? green(workflow.id) : workflow.id) + "  " +
                   workflow.name);
    }
}

}  // namespace

std::vector<std::string> translate_shell_command(const std::string& workflow,
                                                 const std::vector<std::string>& argv) {
    if (workflow.empty() || argv.empty()) return argv;
    const std::string& first = argv[0];
    if (first == "run") {
        if (argv.size() > 1 && run_subcommand(argv[1])) return argv;
        std::vector<std::string> out = {"run", "start", workflow};
        out.insert(out.end(), argv.begin() + 1, argv.end());
        return out;
    }
    if (first == "step" || first == "var") {
        if (argv.size() < 2) return argv;
        std::vector<std::string> out = {"workflow", first, argv[1], workflow};
        out.insert(out.end(), argv.begin() + 2, argv.end());
        return out;
    }
    static const std::set<std::string> relative = {"validate", "plan",   "fmt",    "cat",
                                                   "view",     "test",   "apply",  "delete",
                                                   "rename"};
    if (relative.find(first) != relative.end()) {
        std::vector<std::string> out = {"workflow", first, workflow};
        out.insert(out.end(), argv.begin() + 1, argv.end());
        return out;
    }
    return argv;
}

int run_shell(const std::filesystem::path& home) {
    if (!tui::stdin_is_tty() || !tui::stdout_is_tty()) {
        print_stderr(red("usage:") + " `ac shell` needs an interactive terminal");
        return 2;
    }

    auto facade = std::make_unique<ApplicationFacade>(home);
    std::string current_workflow;
    CommandIndex index;
    index.build(facade->workspace().capabilities());

    tui::LineEditor editor;
    const std::filesystem::path history_path = facade->workspace().home() / ".ac_history";
    editor.load_history(history_path);

    print_line(bold("auto-cadence " AC_VERSION));
    print_line(dim("workspace: " + util::path_to_utf8(facade->workspace().home())));
    if (!facade->workspace().load_errors().empty()) {
        print_line(yellow("warning:") + " " +
                   std::to_string(facade->workspace().load_errors().size()) + " load errors");
    }
    print_line(dim("type 'help' for commands, 'open <workflow>' to enter a workflow, "
                   "'exit' to leave"));
    print_line("");

    auto completer = [&](const std::string& line, std::size_t cursor) {
        CommandIndex local;
        local.build(facade->workspace().capabilities());
        CompletionEngine engine(*facade, local);
        return engine.candidates(line, cursor);
    };

    while (true) {
        const std::string prompt =
            current_workflow.empty() ? cyan(bold("ac")) + "> " : green(bold(current_workflow)) + "> ";
        const tui::ReadResult result = editor.read_line(prompt, completer);
        if (result.status == tui::ReadStatus::Eof) break;
        if (result.status == tui::ReadStatus::Cancelled) continue;

        const std::string line = util::trim(result.line);
        if (line.empty()) continue;

        std::vector<std::string> argv;
        std::string error;
        if (!tokenize(line, argv, error)) {
            print_stderr(red("error:") + " " + error);
            continue;
        }
        if (argv.empty()) continue;

        const std::string& first = argv[0];
        if (first == "exit" || first == "quit") break;
        if (first == "shell") {
            print_line(dim("already in the auto-cadence shell"));
            continue;
        }
        if (first == "help") {
            if (argv.size() == 1) {
                print_shell_help();
            } else {
                std::vector<std::string> rest(argv.begin() + 1, argv.end());
                std::vector<std::string> command = {"--home", util::path_to_utf8(home), "help"};
                command.insert(command.end(), rest.begin(), rest.end());
                cli::run(command);
            }
            continue;
        }
        if (first == "open" || first == "use") {
            if (argv.size() < 2) {
                print_line(bold("workflows"));
                print_workflows(*facade, current_workflow);
                continue;
            }
            const std::string id = argv[1];
            if (!facade->workflows().exists(id)) {
                print_stderr(red("error:") + " workflow not found: " + id);
                continue;
            }
            current_workflow = id;
            print_line(dim("entered workflow " + id + " (type 'back' to leave)"));
            continue;
        }
        if (first == "back" || first == "close") {
            if (current_workflow.empty()) {
                print_line(dim("not inside a workflow"));
            } else {
                print_line(dim("left workflow " + current_workflow));
                current_workflow.clear();
            }
            continue;
        }
        if (first == "pwd") {
            std::error_code ec;
            print_line(util::path_to_utf8(std::filesystem::current_path(ec)));
            continue;
        }
        if (first == "cd") {
            const std::string target = argv.size() > 1 ? argv[1] : util::path_to_utf8(home);
            std::error_code ec;
            std::filesystem::current_path(util::u8path(target), ec);
            if (ec) print_stderr(red("error:") + " cannot cd to " + target);
            continue;
        }
        if (first == "clear") {
            std::cout << "\x1b[2J\x1b[H" << std::flush;
            continue;
        }
        if (first == "history") {
            const auto& history = editor.history();
            for (std::size_t i = 0; i < history.size(); ++i) {
                print_line(std::to_string(i + 1) + "  " + history[i]);
            }
            continue;
        }

        std::vector<std::string> translated = translate_shell_command(current_workflow, argv);
        bool deleting = !current_workflow.empty() && translated.size() >= 2 &&
                        translated[1] == "delete";
        if (deleting) {
            if (!tui::confirm("delete workflow '" + current_workflow + "'?", false)) {
                print_line(dim("cancelled"));
                continue;
            }
            translated.push_back("--force");
        }
        bool renaming = !current_workflow.empty() && translated.size() >= 4 &&
                        translated[1] == "rename";

        std::vector<std::string> command = {"--home", util::path_to_utf8(home)};
        command.insert(command.end(), translated.begin(), translated.end());
        const int code = cli::run(command);

        if (deleting && code == 0) current_workflow.clear();
        if (renaming && code == 0) {
            const std::string candidate = translated[3];
            if (facade->workflows().exists(candidate)) current_workflow = candidate;
        }

        facade = std::make_unique<ApplicationFacade>(home);
        index.build(facade->workspace().capabilities());
    }

    editor.save_history(history_path);
    print_line(dim("bye"));
    return 0;
}

}  // namespace ac::cli
