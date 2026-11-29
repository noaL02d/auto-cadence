#include "ac/cli/commands_extra.hpp"

#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "ac/cli/output.hpp"
#include "ac/command_index.hpp"
#include "ac/completion.hpp"
#include "ac/facade.hpp"
#include "ac/util.hpp"

namespace ac::cli {
namespace {

[[noreturn]] void usage_error(const std::string& message) {
    throw AcError("usage", "U001", message);
}

const char* kBashScript = R"BASH(# auto-cadence bash completion
_ac_completion() {
    local cur="${COMP_WORDS[COMP_CWORD]}"
    local words=("${COMP_WORDS[@]:1:COMP_CWORD-1}")
    local IFS=$'\n'
    COMPREPLY=( $(ac __complete "${words[@]}" "$cur" 2>/dev/null) )
}
complete -F _ac_completion ac
)BASH";

const char* kZshScript = R"ZSH(#compdef ac
_ac_completion() {
    local -a candidates
    candidates=("${(@f)$(ac __complete "${words[2,-1]}" 2>/dev/null)}")
    compadd -a candidates
}
_ac_completion "$@"
)ZSH";

const char* kFishScript = R"FISH(# auto-cadence fish completion
complete -c ac -f -a '(ac __complete (commandline -opc)[2..-1] (commandline -ct) 2>/dev/null)'
)FISH";

const char* kPowerShellScript = R"PS(# auto-cadence PowerShell completion
Register-ArgumentCompleter -Native -CommandName ac -ScriptBlock {
    param($wordToComplete, $commandAst, $cursorPosition)
    $line = $commandAst.ToString().Substring(0, $cursorPosition)
    $tokens = $line.Split(' ', [System.StringSplitOptions]::RemoveEmptyEntries)
    if ($tokens.Length -eq 0) { $tokens = @('ac') }
    $args = @()
    if ($tokens.Length -gt 1) { $args = $tokens[1..($tokens.Length - 1)] }
    & ac __complete @args 2>$null | ForEach-Object {
        [System.Management.Automation.CompletionResult]::new($_, $_, 'ParameterValue', $_)
    }
}
)PS";

}  // namespace

int completion_command(const ParsedArgs&, const std::vector<std::string>& rest) {
    if (rest.empty()) {
        usage_error("completion needs a shell: bash, zsh, fish or powershell");
    }
    const std::string shell = util::lower(rest[0]);
    if (shell == "bash") std::cout << kBashScript;
    else if (shell == "zsh") std::cout << kZshScript;
    else if (shell == "fish") std::cout << kFishScript;
    else if (shell == "powershell" || shell == "pwsh") std::cout << kPowerShellScript;
    else usage_error("unsupported shell: " + shell);
    return 0;
}

int complete_command(ApplicationFacade& facade, const std::vector<std::string>& raw) {
    std::vector<std::string> words;
    bool found = false;
    for (const auto& token : raw) {
        if (!found) {
            if (token == "__complete") found = true;
            continue;
        }
        words.push_back(token);
    }
    std::string prefix;
    if (!words.empty()) {
        prefix = words.back();
        words.pop_back();
    }
    CommandIndex index;
    index.build(facade.workspace().capabilities());
    CompletionEngine engine(facade, index);
    std::vector<std::string> candidates = engine.candidates(words, prefix);
    if (!prefix.empty()) {
        candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                        [&](const std::string& item) {
                                            return item.compare(0, prefix.size(), prefix) != 0;
                                        }),
                         candidates.end());
    }
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    for (const auto& candidate : candidates) print_line(candidate);
    return 0;
}

}  // namespace ac::cli
