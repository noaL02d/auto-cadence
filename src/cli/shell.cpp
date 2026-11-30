#include "ac/shell.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <memory>
#include <set>

#include "ac/cli/cli.hpp"
#include "ac/cli/output.hpp"
#include "ac/cli/state.hpp"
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
#ifdef _WIN32
// On Windows a backslash is a path separator, not an escape character.
constexpr bool kBackslashEscapes = false;
#else
constexpr bool kBackslashEscapes = true;
#endif
}  // namespace

bool tokenize_shell_line(const std::string& line, std::vector<std::string>& out,
                         std::string& error) {
    std::string current;
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == quote) {
                quote = 0;
            } else if (kBackslashEscapes && c == '\\' && quote == '"' && i + 1 < line.size()) {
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
        if (kBackslashEscapes && c == '\\' && i + 1 < line.size()) {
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

namespace {

bool run_subcommand(const std::string& word) {
    static const std::set<std::string> names = {"start",     "list",   "status", "events",
                                                "cancel",   "resume", "artifacts", "artifact"};
    return names.find(word) != names.end();
}

void print_shell_help() {
    print_line(bold("Interactive shell"));
    print_line("");
    print_line("  " + cyan("workflow open <id>") + "  enter a workflow session");
    print_line("  " + cyan("workflow select <id>") + "  select without entering");
    print_line("  " + cyan("close") + " / " + cyan("back") + "       leave the session (selection is kept)");
    print_line("  " + cyan("file add <path|dir|glob>") + "  add input files (batch supported)");
    print_line("  " + cyan("file add") + "                  paste or drag paths, one per line");
    print_line("  " + cyan("file open [dir]") + "          open Explorer to pick files");
    print_line("  " + cyan("file view") + " / " + cyan("file del") + " / " + cyan("file clear"));
    print_line("  " + cyan("exec [workflow]") + "       run with selected files (current workflow if omitted)");
    print_line("  " + cyan("run") + "                 run the current workflow with explicit --input");
    print_line("  " + cyan("validate|plan|fmt|cat|view|test|apply") +
               "  operate on the current workflow");
    print_line("  " + cyan("step|var ...") + "       edit the current workflow");
    print_line("  " + cyan("rename <new-id>") + "    rename the current workflow");
    print_line("  " + cyan("delete") + "             delete the current workflow (asks first)");
    print_line("  " + cyan("pwd|cd|clear|history|exit") + "  shell builtins");
    print_line("");
    print_line(dim("Any other ac command works too: exec, run, capability, app, doctor, ..."));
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

int run_shell(const std::filesystem::path& home, const std::string& initial_workflow) {
    if (!tui::stdin_is_tty() || !tui::stdout_is_tty()) {
        print_stderr(red("usage:") + " `ac shell` needs an interactive terminal");
        return 2;
    }

    auto facade = std::make_unique<ApplicationFacade>(home);
    CliState state = CliState::load(facade->workspace().home());
    std::string selected = state.workflow;
    bool session_active = !initial_workflow.empty();
    if (session_active) {
        selected = initial_workflow;
        state.workflow = selected;
        state.save(facade->workspace().home());
    }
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
    print_line(dim("type 'help' for commands; 'workflow open <id>' enters a workflow; "
                   "'file add ...' selects inputs; 'exit' leaves"));
    print_line("");

    auto completer = [&](const std::string& line, std::size_t cursor) {
        CommandIndex local;
        local.build(facade->workspace().capabilities());
        CompletionEngine engine(*facade, local);
        return engine.candidates(line, cursor);
    };

    while (true) {
        const std::string prompt = session_active
                                       ? green(bold("workflow(" + selected + ")")) + "> "
                                       : cyan(bold("ac")) + "> ";
        const tui::ReadResult result = editor.read_line(prompt, completer);
        if (result.status == tui::ReadStatus::Eof) break;
        if (result.status == tui::ReadStatus::Cancelled) continue;

        const std::string line = util::trim(result.line);
        if (line.empty()) continue;

        std::vector<std::string> argv;
        std::string error;
        if (!tokenize_shell_line(line, argv, error)) {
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

        auto enter_workflow = [&](const std::string& id) -> bool {
            if (!facade->workflows().exists(id)) {
                print_stderr(red("error:") + " workflow not found: " + id);
                return false;
            }
            selected = id;
            state.workflow = id;
            state.save(facade->workspace().home());
            session_active = true;
            print_line(dim("entered workflow " + id + " (type 'close' to leave)"));
            return true;
        };

        if (first == "open" || first == "use" || (first == "workflow" && argv.size() > 1 &&
                                                   argv[1] == "open")) {
            std::size_t id_index = (first == "workflow") ? 2 : 1;
            if (argv.size() <= id_index) {
                if (selected.empty()) {
                    print_line(bold("workflows"));
                    print_workflows(*facade, selected);
                } else {
                    enter_workflow(selected);
                }
                continue;
            }
            enter_workflow(argv[id_index]);
            continue;
        }
        if (first == "workflow" && argv.size() > 1 && argv[1] == "select") {
            if (argv.size() < 3) {
                print_line(dim(selected.empty() ? "no workflow selected"
                                                : "selected workflow=" + selected));
                continue;
            }
            if (!facade->workflows().exists(argv[2])) {
                print_stderr(red("error:") + " workflow not found: " + argv[2]);
                continue;
            }
            selected = argv[2];
            state.workflow = selected;
            state.save(facade->workspace().home());
            print_line(dim("selected workflow=" + selected));
            continue;
        }
        if (first == "workflow" && argv.size() > 1 &&
            (argv[1] == "close" || argv[1] == "deactivate")) {
            session_active = false;
            print_line(dim("left workflow " + selected));
            continue;
        }
        if (first == "back" || first == "close" || first == "deactivate") {
            if (!session_active) {
                print_line(dim("not inside a workflow"));
            } else {
                print_line(dim("left workflow " + selected));
                session_active = false;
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

        std::vector<std::string> translated =
            session_active ? translate_shell_command(selected, argv) : argv;
        bool deleting = session_active && translated.size() >= 2 && translated[1] == "delete";
        if (deleting) {
            if (!tui::confirm("delete workflow '" + selected + "'?", false)) {
                print_line(dim("cancelled"));
                continue;
            }
            translated.push_back("--force");
        }
        bool renaming = session_active && translated.size() >= 4 && translated[1] == "rename";

        std::vector<std::string> command = {"--home", util::path_to_utf8(home)};
        command.insert(command.end(), translated.begin(), translated.end());
        const int code = cli::run(command);

        if (deleting && code == 0) {
            selected.clear();
            state.workflow.clear();
            state.save(facade->workspace().home());
            session_active = false;
        }
        if (renaming && code == 0) {
            const std::string candidate = translated[3];
            if (facade->workflows().exists(candidate)) {
                selected = candidate;
                state.workflow = candidate;
                state.save(facade->workspace().home());
            }
        }

        facade = std::make_unique<ApplicationFacade>(home);
        state = CliState::load(facade->workspace().home());
        if (!state.workflow.empty()) selected = state.workflow;
        if (selected.empty()) session_active = false;
        index.build(facade->workspace().capabilities());
    }

    editor.save_history(history_path);
    print_line(dim("bye"));
    return 0;
}

}  // namespace ac::cli
