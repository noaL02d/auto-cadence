#include "ac/cli/commands_extra.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "ac/cli/cli.hpp"
#include "ac/cli/output.hpp"
#include "ac/command_index.hpp"
#include "ac/driver_chain.hpp"
#include "ac/facade.hpp"
#include "ac/file_tools.hpp"
#include "ac/init_service.hpp"
#include "ac/planner.hpp"
#include "ac/run_service.hpp"
#include "ac/sha256.hpp"
#include "ac/util.hpp"

namespace ac::cli {
namespace {

[[noreturn]] void usage_error(const std::string& message) {
    throw AcError("usage", "U001", message);
}

std::string kebab_case(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (std::isupper(static_cast<unsigned char>(c))) {
            if (!out.empty()) out.push_back('-');
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

const CapabilityPort* find_port(const Capability& capability, const std::string& name) {
    for (const auto& port : capability.params) {
        if (port.name == name || kebab_case(port.name) == name) return &port;
    }
    return nullptr;
}

bool global_flag_name(const std::string& name) {
    static const std::set<std::string> names = {"json", "mock", "verbose", "yes", "help",
                                                "version"};
    return names.find(name) != names.end();
}

std::vector<std::string> strip_global_tokens(const std::vector<std::string>& raw) {
    std::vector<std::string> out;
    bool after_double_dash = false;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const std::string& token = raw[i];
        if (!after_double_dash && token == "--") {
            after_double_dash = true;
            out.push_back(token);
            continue;
        }
        if (after_double_dash) {
            out.push_back(token);
            continue;
        }
        if (token == "-h" || token == "-V") continue;
        if (token.rfind("--", 0) == 0) {
            const std::string body = token.substr(2);
            const std::size_t equals = body.find('=');
            const std::string name = equals == std::string::npos ? body : body.substr(0, equals);
            if (name == "home") {
                if (equals == std::string::npos && i + 1 < raw.size()) ++i;
                continue;
            }
            if (global_flag_name(name) && equals == std::string::npos) continue;
        }
        out.push_back(token);
    }
    return out;
}

std::vector<std::string> without_prefix(const std::vector<std::string>& tokens,
                                        const std::vector<std::string>& prefix) {
    if (tokens.size() < prefix.size()) {
        usage_error("internal command resolution mismatch");
    }
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (tokens[i] != prefix[i]) usage_error("internal command resolution mismatch");
    }
    return std::vector<std::string>(tokens.begin() + static_cast<std::ptrdiff_t>(prefix.size()),
                                    tokens.end());
}

bool parse_bool_text(const std::string& text, bool& value) {
    const std::string lower = util::lower(text);
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
        value = true;
        return true;
    }
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
        value = false;
        return true;
    }
    return false;
}

struct DynamicParse {
    Json params = Json::object();
    std::string error;
};

void assign_port(Json& params, const CapabilityPort& port, const std::string& text, bool has_text,
                 std::string& error) {
    if (port.type == "bool") {
        bool value = true;
        if (has_text && !parse_bool_text(text, value)) {
            error = "--" + kebab_case(port.name) + " expects true or false";
            return;
        }
        params[port.name] = value;
        return;
    }
    if (!has_text) {
        error = "--" + kebab_case(port.name) + " needs a value";
        return;
    }
    if (port.type == "number") {
        char* end = nullptr;
        const double value = std::strtod(text.c_str(), &end);
        if (end == text.c_str() || *end != '\0') {
            error = "--" + kebab_case(port.name) + " expects a number";
            return;
        }
        params[port.name] = value;
        return;
    }
    if (port.type == "list") {
        if (text.size() > 1 && text.front() == '[') {
            std::string parse_error;
            Json value = Json::parse(text, &parse_error);
            if (!parse_error.empty() || !value.is_array()) {
                error = "--" + kebab_case(port.name) + " expects a JSON array or repeated flags";
                return;
            }
            params[port.name] = std::move(value);
            return;
        }
        if (!params.contains(port.name)) params[port.name] = Json::array();
        params[port.name].elements().push_back(Json(text));
        return;
    }
    if (port.type == "map") {
        std::string parse_error;
        Json value = Json::parse(text, &parse_error);
        if (!parse_error.empty()) {
            error = "--" + kebab_case(port.name) + " expects a JSON object";
            return;
        }
        params[port.name] = std::move(value);
        return;
    }
    if (params.contains(port.name)) {
        error = "--" + kebab_case(port.name) + " was given more than once";
        return;
    }
    params[port.name] = text;
}

DynamicParse parse_capability_tokens(const std::vector<std::string>& tokens,
                                     const Capability& capability) {
    DynamicParse out;
    std::vector<std::string> positionals;
    bool after_double_dash = false;

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const std::string& token = tokens[i];
        if (!after_double_dash && token == "--") {
            after_double_dash = true;
            continue;
        }
        if (!after_double_dash && token.rfind("--", 0) == 0) {
            std::string body = token.substr(2);
            std::string value;
            bool has_value = false;
            const std::size_t equals = body.find('=');
            if (equals != std::string::npos) {
                value = body.substr(equals + 1);
                body = body.substr(0, equals);
                has_value = true;
            }

            if (body == "param") {
                if (!has_value) {
                    if (i + 1 >= tokens.size()) {
                        out.error = "--param expects name=value";
                        return out;
                    }
                    value = tokens[++i];
                }
                const std::size_t split = value.find('=');
                if (split == std::string::npos) {
                    out.error = "--param expects name=value";
                    return out;
                }
                const std::string name = util::trim(value.substr(0, split));
                const std::string raw_value = value.substr(split + 1);
                const CapabilityPort* port = find_port(capability, name);
                if (!port) {
                    out.error = "unknown parameter: " + name;
                    return out;
                }
                if (port->type != "list" && out.params.contains(port->name)) {
                    out.error = "--" + kebab_case(port->name) + " was given more than once";
                    return out;
                }
                std::string parse_error;
                Json parsed = Json::parse(raw_value, &parse_error);
                if (parse_error.empty()) {
                    if (port->type == "list") {
                    if (parsed.is_array()) {
                        out.params[port->name] = std::move(parsed);
                    } else {
                        if (!out.params.contains(port->name)) out.params[port->name] = Json::array();
                        out.params[port->name].elements().push_back(parsed);
                    }
                } else {
                    out.params[port->name] = std::move(parsed);
                }
                } else {
                    assign_port(out.params, *port, raw_value, true, out.error);
                    if (!out.error.empty()) return out;
                }
                continue;
            }

            bool negated = false;
            if (body.rfind("no-", 0) == 0) {
                const CapabilityPort* port = find_port(capability, body.substr(3));
                if (port && port->type == "bool") {
                    body = body.substr(3);
                    negated = true;
                }
            }

            const CapabilityPort* port = find_port(capability, body);
            if (!port) {
                out.error = "unknown option --" + body;
                return out;
            }
            if (negated) {
                out.params[port->name] = false;
                continue;
            }
            if (port->type != "bool" && !has_value) {
                if (i + 1 >= tokens.size()) {
                    out.error = "--" + kebab_case(port->name) + " needs a value";
                    return out;
                }
                value = tokens[++i];
                has_value = true;
            }
            assign_port(out.params, *port, value, has_value, out.error);
            if (!out.error.empty()) return out;
            continue;
        }
        if (!after_double_dash && token.size() > 1 && token.front() == '-') {
            out.error = "unknown option " + token;
            return out;
        }
        positionals.push_back(token);
    }

    if (!capability.cli.positional.empty()) {
        if (positionals.size() > capability.cli.positional.size()) {
            out.error = "too many positional arguments";
            return out;
        }
        for (std::size_t i = 0; i < positionals.size(); ++i) {
            const CapabilityPort* port = find_port(capability, capability.cli.positional[i]);
            if (!port) {
                out.error = "positional parameter is not declared: " +
                            capability.cli.positional[i];
                return out;
            }
            if (out.params.contains(port->name)) {
                out.error = "parameter " + port->name + " was given both positionally and by flag";
                return out;
            }
            assign_port(out.params, *port, positionals[i], true, out.error);
            if (!out.error.empty()) return out;
        }
    } else if (!positionals.empty()) {
        out.error = "unexpected argument: " + positionals.front();
    }
    return out;
}

bool extract_plan_flag(std::vector<std::string>& tokens) {
    bool plan = false;
    std::vector<std::string> kept;
    for (const auto& token : tokens) {
        if (token == "--plan" || token == "--dry-run") {
            plan = true;
        } else {
            kept.push_back(token);
        }
    }
    tokens = std::move(kept);
    return plan;
}

int capability_exit_code(const Error& error) {
    if (error.code == "C101" || error.code == "C103") return 10;
    if (error.category == "usage") return 2;
    return exit_code_for(error);
}

std::string type_label(const CapabilityPort& port) {
    std::string label = port.type;
    if (!port.extensions.empty()) {
        label += " (";
        for (std::size_t i = 0; i < port.extensions.size(); ++i) {
            if (i) label += ", ";
            label += port.extensions[i];
        }
        label += ")";
    }
    return label;
}

std::string default_label(const CapabilityPort& port) {
    if (!port.hasDefault) return "";
    std::string text;
    if (port.defaultValue.is_string()) text = port.defaultValue.as_string();
    else text = port.defaultValue.dump(-1);
    return "default: " + text;
}

std::string command_tail(const CommandEntry& entry) {
    std::string out;
    for (std::size_t i = 1; i < entry.words.size(); ++i) {
        if (!out.empty()) out += " ";
        out += entry.words[i];
    }
    return out.empty() ? entry.command : out;
}

void print_group_help(ApplicationFacade& facade, const CommandIndex& index,
                      const std::string& group) {
    const auto entries = index.in_group(group);
    std::string title = group;
    if (const AppProfile* app = facade.workspace().apps().find(group)) title = app->name;
    print_line(bold(group) + " - " + title);
    print_line("");
    bool any = false;
    print_line(bold("RUNNABLE"));
    for (const auto* entry : entries) {
        if (entry->hidden || !entry->standalone) continue;
        any = true;
        print_line("  " + cyan(command_tail(*entry)) + "  " + entry->summary);
    }
    if (!any) print_line("  " + dim("(none)"));
    std::vector<const CommandEntry*> workflow_only;
    for (const auto* entry : entries) {
        if (!entry->hidden && !entry->standalone) workflow_only.push_back(entry);
    }
    if (!workflow_only.empty()) {
        print_line("");
        print_line(bold("WORKFLOW ONLY"));
        for (const auto* entry : workflow_only) {
            print_line("  " + yellow(command_tail(*entry)) + "  " + entry->summary);
        }
    }
    print_line("");
    print_line(dim("run 'ac " + group + " <command> --help' for parameters"));
}

void print_capability_help(ApplicationFacade& facade, const Capability& capability,
                           const CommandEntry& entry) {
    (void)facade;
    print_line(bold(entry.summary.empty() ? capability.name : entry.summary));
    print_line("");
    print_line(bold("USAGE"));
    std::string usage = "  ac " + entry.command;
    if (!entry.positional.empty()) {
        const CapabilityPort* port = find_port(capability, entry.positional.front());
        if (port && port->required && !port->hasDefault) {
            usage += " <" + entry.positional.front() + ">";
        } else {
            usage += " [" + entry.positional.front() + "]";
        }
    }
    for (const auto& port : capability.params) {
        if (!entry.positional.empty() && port.name == entry.positional.front()) continue;
        const bool cli_default = port.name == "out";
        if (port.required && !port.hasDefault && !cli_default) {
            usage += " --" + kebab_case(port.name) + " <" + port.name + ">";
        } else {
            usage += " [--" + kebab_case(port.name) + " <" + port.name + ">]";
        }
    }
    usage += " [--plan] [--mock] [--json]";
    print_line(usage);
    if (!capability.cli.standalone) {
        print_line("");
        print_line(yellow("workflow only:") + " this capability needs a live GUI session.");
    }

    print_line("");
    print_line(bold("PARAMS"));
    for (const auto& port : capability.params) {
        std::string line = "  " + kebab_case(port.name) + "  " + type_label(port);
        if (port.required && port.name != "out") line += "  required";
        if (port.name == "out") line += "  default: <run>/out";
        const std::string def = default_label(port);
        if (!def.empty()) line += "  " + def;
        print_line(line);
    }
    if (capability.params.empty()) print_line("  " + dim("(none)"));

    print_line("");
    print_line(bold("OUTPUTS"));
    for (const auto& port : capability.outputs) {
        print_line("  " + port.name + "  " + type_label(port));
    }
    if (capability.outputs.empty()) print_line("  " + dim("(none)"));

    print_line("");
    print_line(bold("DRIVERS"));
    for (const auto& driver : capability.drivers) {
        print_line("  " + driver.id + "  " + driver.kind +
                   (driver.kind == "mock" ? "  (opt-in: --mock)" : ""));
    }

    print_line("");
    print_line(bold("EXAMPLES"));
    std::string example = "  ac " + entry.command;
    if (!entry.positional.empty()) example += " board";
    print_line(example + " --mock");
    if (capability.param("out")) print_line(example + " --out runs/out --mock");
}

std::string suggest(const CommandIndex& index, const std::string& word) {
    std::vector<std::string> candidates;
    for (const auto* entry : index.all()) {
        if (!entry->words.empty()) candidates.push_back(entry->words.front());
        candidates.push_back(entry->command);
    }
    std::string best;
    std::size_t best_distance = 4;
    for (const auto& candidate : candidates) {
        if (candidate == word) return candidate;
        if (candidate.rfind(word, 0) == 0 || word.rfind(candidate, 0) == 0) return candidate;
        const std::size_t distance =
            static_cast<std::size_t>(std::llabs(static_cast<long long>(candidate.size()) -
                                                static_cast<long long>(word.size())));
        if (distance < best_distance && candidate.rfind(word.substr(0, 2), 0) == 0) {
            best = candidate;
            best_distance = distance;
        }
    }
    return best;
}

int run_capability_direct(ApplicationFacade& facade, const Capability& capability,
                          const CommandEntry& entry, const std::vector<std::string>& typed_prefix,
                          const std::vector<std::string>& raw, const ParsedArgs& args) {
    if (!capability.cli.standalone) {
        throw AcError("usage", "C110",
                      "'" + entry.command +
                          "' requires a live GUI session and is workflow-only\n"
                          "use a workflow, for example: ac workflow cat allegro-open-close");
    }
    std::vector<std::string> tokens = strip_global_tokens(raw);
    tokens = without_prefix(tokens, typed_prefix);
    const bool plan_only = extract_plan_flag(tokens);

    DynamicParse parsed = parse_capability_tokens(tokens, capability);
    if (!parsed.error.empty()) {
        usage_error(parsed.error + "\nrun 'ac " + entry.command + " --help' for usage");
    }

    CapabilityRunRequest request;
    request.capability_id = capability.id;
    request.command = entry.command;
    request.params = std::move(parsed.params);
    request.mock = args.flag("mock") || facade.workspace().config().mock;
    request.plan_only = plan_only;

    CapabilityRunResult result = facade.runs().start_capability(request);
    if (plan_only) {
        if (json_output()) {
            print_json(envelope_ok(result.plan.to_json()));
        } else {
            std::cout << format_plan_text(result.plan, args.flag("explain-drivers"));
        }
        return 0;
    }

    if (json_output()) {
        Json data = Json::object();
        data["capability"] = capability.id;
        data["command"] = entry.command;
        data["runId"] = result.summary.info.id;
        data["status"] = result.summary.info.status;
        data["outputs"] = result.outputs;
        Json artifacts = Json::array();
        for (const auto& path : result.summary.artifacts) artifacts.push(Json(path));
        data["artifacts"] = std::move(artifacts);
        if (!result.error.code.empty()) data["error"] = result.error.to_json();
        if (result.ok()) {
            print_json(envelope_ok(std::move(data)));
        } else {
            print_json(envelope_error(result.error, capability_exit_code(result.error)));
        }
        return result.ok() ? 0 : capability_exit_code(result.error);
    }

    const bool ok = result.ok();
    print_line("run " + result.summary.info.id + ": " + (ok ? green("succeeded") : red("failed")));
    print_line("  capability: " + capability.id);
    for (const auto& [name, value] : result.outputs.fields()) {
        if (value.is_string() || value.is_number() || value.is_bool()) {
            print_line("  " + name + ": " +
                       (value.is_string() ? value.as_string() : value.dump(-1)));
        }
    }
    for (const auto& path : result.summary.artifacts) print_line("  artifact: " + path);
    if (!ok) print_stderr("  error " + result.error.code + ": " + result.error.message);
    return ok ? 0 : capability_exit_code(result.error);
}

std::string core_usage(const std::string& command) {
    if (command == "file" || command == "files") {
        return "ac file inspect|hash|which|list ...";
    }
    if (command == "workflow" || command == "wf") {
        return "ac workflow list|cat|view|create|rename|delete|fmt|apply|validate|plan|test|step|var ...";
    }
    if (command == "run") {
        return "ac run start <workflow> | list | status | events | cancel | artifacts | artifact ...";
    }
    if (command == "session") {
        return "ac session list|show|close|clean [--json]";
    }
    if (command == "capability" || command == "cap") {
        return "ac capability list|view|health|commands|which|run|lint ...";
    }
    if (command == "app") return "ac app list|view|probe|locators ...";
    if (command == "config") return "ac config list|get|set|unset ...";
    if (command == "doctor") return "ac doctor [--verbose] [--json]";
    if (command == "init") return "ac init [dir] [--force] [--template minimal|allegro|router]";
    if (command == "completion") return "ac completion bash|zsh|fish|powershell";
    if (command == "shell") return "ac shell";
    if (command == "debug") return "ac debug probe|windows|uia|screenshot|agent ...";
    if (command == "mcp") return "ac mcp serve [--stdio] [--http <addr>]";
    if (command == "help") return "ac help [command ...]";
    if (command == "version") return "ac version";
    return "";
}

}  // namespace

void print_core_help(const std::string& command) {
    const std::string usage = core_usage(command);
    if (usage.empty()) return;
    print_line(bold("ac " + command));
    print_line("");
    print_line(usage);
    print_line("");
    print_line(dim("run 'ac help' for the full command list"));
}

bool print_command_help(ApplicationFacade& facade, const std::vector<std::string>& path) {
    if (path.empty()) return false;
    const std::string core = path.front();
    if (core == "file") {
        print_core_help("file");
        return true;
    }
    if (!core_usage(core).empty()) {
        print_core_help(core);
        return true;
    }
    CommandIndex index;
    index.build(facade.workspace().capabilities());
    std::size_t consumed = 0;
    const CommandEntry* entry = index.resolve(path, &consumed);
    if (entry && consumed == path.size()) {
        const Capability* capability = facade.workspace().capabilities().find(entry->capabilityId);
        if (capability) {
            print_capability_help(facade, *capability, *entry);
            return true;
        }
    }
    if (path.size() == 1 && index.is_group(path.front())) {
        print_group_help(facade, index, path.front());
        return true;
    }
    if (entry && consumed < path.size()) {
        const Capability* capability = facade.workspace().capabilities().find(entry->capabilityId);
        if (capability) {
            print_capability_help(facade, *capability, *entry);
            return true;
        }
    }
    return false;
}

int file_command(ApplicationFacade& facade, const ParsedArgs& args,
                 const std::vector<std::string>& rest) {
    if (rest.empty()) {
        print_core_help("file");
        return 0;
    }
    const std::string sub = rest[0];
    auto require_path = [&](std::size_t index, const std::string& label) {
        if (index >= rest.size() || rest[index].empty()) usage_error("missing " + label);
        return rest[index];
    };

    if (sub == "inspect") {
        const std::string value = require_path(1, "path");
        const fs::path path = util::u8path(value);
        std::error_code ec;
        if (!fs::exists(path, ec)) throw AcError("io", "F001", "file not found: " + value);
        if (fs::is_directory(path, ec)) {
            usage_error("file inspect expects a file; use 'ac file list " + value + "'");
        }
        const Json info = file_info_json(path, args.flag("hash"), facade.workspace().capabilities());
        if (json_output()) {
            print_json(envelope_ok(info));
            return 0;
        }
        print_line("path:      " + info.get_string("path"));
        print_line("exists:    yes");
        print_line("kind:      " + info.get_string("kind"));
        if (info.contains("size")) {
            print_line("size:      " + human_size(static_cast<std::uintmax_t>(
                                          info.get_number("size"))));
        }
        if (info.contains("modified")) print_line("modified:  " + info.get_string("modified"));
        print_line("extension: " + info.get_string("extension"));
        if (info.contains("sha256")) print_line("sha256:    " + info.get_string("sha256"));
        const Json& accepted = info["acceptedBy"];
        if (!accepted.elements().empty()) {
            print_line("accepted by:");
            for (const auto& entry : accepted.elements()) {
                print_line("  " + entry.get_string("capability") + "  " +
                           entry.get_string("param"));
            }
        } else {
            print_line("accepted by: " + dim("(none)"));
        }
        return 0;
    }

    if (sub == "hash") {
        const std::string value = require_path(1, "path");
        std::error_code ec;
        if (!fs::is_regular_file(util::u8path(value), ec)) {
            throw AcError("io", "F001", "file not found: " + value);
        }
        std::string error;
        const std::string digest = Sha256::hash_file(util::u8path(value), &error);
        if (!error.empty()) throw AcError("io", "F003", error);
        if (json_output()) {
            Json out = Json::object();
            out["path"] = util::path_to_utf8(fs::weakly_canonical(util::u8path(value), ec));
            out["sha256"] = digest;
            out["size"] = static_cast<long long>(fs::file_size(util::u8path(value), ec));
            print_json(envelope_ok(std::move(out)));
        } else {
            print_line(digest);
        }
        return 0;
    }

    if (sub == "which") {
        const std::string value = require_path(1, "path");
        const std::string extension =
            util::lower(util::path_to_utf8(util::u8path(value).extension()));
        const auto refs = capabilities_accepting(facade.workspace().capabilities(), extension);
        if (json_output()) {
            Json out = Json::array();
            for (const auto& ref : refs) {
                out.push(Json::Object{{"capability", ref.capability}, {"param", ref.param}});
            }
            print_json(envelope_ok(std::move(out)));
            return 0;
        }
        if (refs.empty()) {
            print_line("no capability accepts " + (extension.empty() ? "this file" : extension));
            return 0;
        }
        print_line(util::path_to_utf8(util::u8path(value).filename()) + " (" + extension +
                   ") is accepted by:");
        for (const auto& ref : refs) print_line("  " + ref.capability + "  " + ref.param);
        return 0;
    }

    if (sub == "list") {
        const std::string target = rest.size() > 1 ? rest[1] : ".";
        const fs::path directory = util::u8path(target);
        std::error_code ec;
        if (!fs::is_directory(directory, ec)) {
            throw AcError("io", "F002", "directory not found: " + target);
        }
        std::vector<std::string> extensions;
        for (const auto& raw : args.all("ext")) {
            for (const auto& part : util::split(raw, ',')) {
                const std::string trimmed = util::lower(util::trim(part));
                if (!trimmed.empty()) {
                    extensions.push_back(trimmed.front() == '.' ? trimmed : "." + trimmed);
                }
            }
        }
        std::vector<fs::path> files;
        for (const auto& entry : fs::directory_iterator(directory, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string ext = util::lower(util::path_to_utf8(entry.path().extension()));
            if (!extensions.empty() &&
                std::find(extensions.begin(), extensions.end(), ext) == extensions.end()) {
                continue;
            }
            if (args.flag("supported") &&
                capabilities_accepting(facade.workspace().capabilities(), ext).empty()) {
                continue;
            }
            files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());
        if (json_output()) {
            Json out = Json::array();
            for (const auto& file : files) {
                const std::string ext = util::lower(util::path_to_utf8(file.extension()));
                out.push(Json::Object{
                    {"path", util::path_to_utf8(file)},
                    {"size", static_cast<long long>(fs::file_size(file, ec))},
                    {"extension", ext},
                    {"supported",
                     !capabilities_accepting(facade.workspace().capabilities(), ext).empty()}});
            }
            print_json(envelope_ok(std::move(out)));
        } else {
            for (const auto& file : files) print_line(util::path_to_utf8(file));
        }
        return 0;
    }

    usage_error("unknown file subcommand: " + sub);
}

int init_command(const ParsedArgs& args, const std::vector<std::string>& rest) {
    const std::string target = rest.empty() ? "" : rest.front();
    const Json report = init_workspace(target.empty() ? fs::path{} : util::u8path(target),
                                       args.flag("force"), args.get("template", "minimal"),
                                       args.flag("no-packs"));
    if (json_output()) {
        print_json(envelope_ok(report));
        return 0;
    }
    print_line(green("initialized") + " " + report.get_string("home"));
    for (const auto& item : report["created"].elements()) {
        if (item.is_string()) print_line("  " + item.as_string());
    }
    for (const auto& item : report["packs"].elements()) {
        if (item.is_string()) print_line("  pack: " + item.as_string());
    }
    print_line("template: " + report.get_string("template"));
    if (!report.get_bool("packsFound")) {
        print_line(yellow("warning:") + " bundled capability packs were not found; "
                                         "set AC_PACK_ROOT or pass --no-packs");
    }
    return 0;
}

int capability_command(ApplicationFacade& facade, const ParsedArgs& args,
                       const std::vector<std::string>& rest,
                       const std::vector<std::string>& raw) {
    CommandIndex index;
    index.build(facade.workspace().capabilities());
    CapabilityRegistry& registry = facade.workspace().capabilities();
    const bool mock_mode = args.flag("mock") || facade.workspace().config().mock;
    const std::string sub = rest.empty() ? "list" : rest[0];

    if (sub == "list") {
        Json list = Json::array();
        for (const Capability* capability : registry.all()) {
            if (args.has("app") && capability->app != args.get("app")) continue;
            Json entry = Json::object();
            entry["id"] = capability->id;
            entry["name"] = capability->name;
            entry["version"] = capability->version;
            entry["app"] = capability->app;
            entry["params"] = capability->params.size();
            entry["outputs"] = capability->outputs.size();
            if (const CommandEntry* command = index.find_by_capability(capability->id)) {
                entry["command"] = command->command;
                entry["runnable"] = command->standalone;
            } else if (capability->cli.declared()) {
                entry["command"] = capability->cli.path();
                entry["runnable"] = false;
            }
            list.push(std::move(entry));
        }
        if (json_output()) {
            print_json(envelope_ok(list));
        } else {
            for (const auto& entry : list.elements()) {
                std::string line = green(entry.get_string("id")) + "  " +
                                   entry.get_string("name") + "  [" +
                                   entry.get_string("app") + "]  v" +
                                   entry.get_string("version");
                if (entry.contains("command")) {
                    line += "  " + cyan(entry.get_string("command"));
                }
                print_line(line);
            }
        }
        return 0;
    }

    if (sub == "view" || sub == "get") {
        if (rest.size() < 2) usage_error("missing capability id");
        const Capability* capability = registry.find(rest[1]);
        if (!capability) throw AcError("io", "C404", "capability not found: " + rest[1]);
        Json out = capability->raw;
        if (const CommandEntry* command = index.find_by_capability(capability->id)) {
            out["cliCommand"] = command->command;
            out["runnable"] = command->standalone;
        }
        if (json_output()) print_json(envelope_ok(out));
        else print_line(out.dump(2));
        return 0;
    }

    if (sub == "health") {
        Json list = Json::array();
        bool any_missing = false;
        for (const Capability* capability : registry.all()) {
            if (args.has("app") && capability->app != args.get("app")) continue;
            const AppProfile* app = facade.workspace().apps().find(capability->app);
            const DriverChain chain =
                resolve_driver_chain(*capability, app, facade.workspace().drivers(), mock_mode);
            Json entry = Json::object();
            entry["id"] = capability->id;
            entry["app"] = capability->app;
            entry["selected"] = chain.selected;
            entry["runnable"] = capability->cli.standalone;
            Json drivers = Json::array();
            for (const auto& driver : chain.entries) {
                drivers.push(Json::Object{{"id", driver.spec.id},
                                          {"kind", driver.spec.kind},
                                          {"status", driver.probe.text()},
                                          {"detail", driver.probe.detail}});
            }
            entry["drivers"] = std::move(drivers);
            Json warnings = Json::array();
            for (const auto& warning : chain.warnings) warnings.push(Json(warning));
            entry["warnings"] = std::move(warnings);
            if (chain.selected.empty() && capability->cli.standalone) any_missing = true;
            list.push(std::move(entry));
        }
        if (json_output()) print_json(envelope_ok(list));
        else {
            for (const auto& entry : list.elements()) {
                print_line(entry.get_string("id") + " -> " +
                           (entry.get_string("selected").empty()
                                ? red("<none>")
                                : green(entry.get_string("selected"))));
            }
        }
        if (args.flag("strict") && any_missing) return 10;
        return 0;
    }

    if (sub == "commands") {
        Json list = Json::array();
        for (const CommandEntry* entry : index.all()) {
            if (!args.flag("all") && (!entry->standalone || entry->hidden)) continue;
            const Capability* capability = registry.find(entry->capabilityId);
            Json item = Json::object();
            item["command"] = entry->command;
            item["capability"] = entry->capabilityId;
            item["summary"] = entry->summary;
            item["runnable"] = entry->standalone;
            item["hidden"] = entry->hidden;
            Json aliases = Json::array();
            for (const auto& alias : entry->aliases) aliases.push(Json(alias));
            item["aliases"] = std::move(aliases);
            if (capability) {
                Json params = Json::array();
                for (const auto& port : capability->params) params.push(Json(port.name));
                item["params"] = std::move(params);
                Json outputs = Json::array();
                for (const auto& port : capability->outputs) outputs.push(Json(port.name));
                item["outputs"] = std::move(outputs);
            }
            list.push(std::move(item));
        }
        if (json_output()) {
            print_json(envelope_ok(list));
        } else {
            for (const auto& item : list.elements()) {
                print_line((item.get_bool("runnable") ? green(item.get_string("command"))
                                                      : yellow(item.get_string("command"))) +
                           "  " + item.get_string("capability"));
            }
        }
        return 0;
    }

    if (sub == "which") {
        if (rest.size() < 2) usage_error("missing command or capability id");
        std::string text;
        for (std::size_t i = 1; i < rest.size(); ++i) {
            if (!text.empty()) text += " ";
            text += rest[i];
        }
        const CommandEntry* entry = index.find_by_capability(text);
        if (!entry) entry = index.find_by_path(text);
        if (!entry) {
            const auto words = CommandIndex::split_path(text);
            std::size_t consumed = 0;
            entry = index.resolve(words, &consumed);
        }
        if (!entry) throw AcError("usage", "C405", "no command matches: " + text);
        Json out = Json::object();
        out["command"] = entry->command;
        out["capability"] = entry->capabilityId;
        out["runnable"] = entry->standalone;
        Json aliases = Json::array();
        for (const auto& alias : entry->aliases) aliases.push(Json(alias));
        out["aliases"] = std::move(aliases);
        if (json_output()) print_json(envelope_ok(out));
        else print_line(entry->command + " -> " + entry->capabilityId +
                        (entry->standalone ? "" : "  (workflow only)"));
        return 0;
    }

    if (sub == "run") {
        if (rest.size() < 2) usage_error("missing capability id");
        const Capability* capability = registry.find(rest[1]);
        if (!capability) throw AcError("io", "C404", "capability not found: " + rest[1]);
        if (raw.size() < 3) usage_error("capability run needs an id and arguments");
        std::vector<std::string> prefix(raw.begin(), raw.begin() + 3);
        // The raw prefix may use the `cap` alias; use the parsed positional prefix.
        std::vector<std::string> typed;
        for (std::size_t i = 0; i < args.positional.size() && i < 3; ++i) {
            typed.push_back(args.positional[i]);
        }
        if (typed.size() == 3) prefix = typed;
        CommandEntry entry;
        entry.command = capability->cli.declared() ? capability->cli.path() : capability->id;
        entry.capabilityId = capability->id;
        entry.standalone = capability->cli.standalone;
        return run_capability_direct(facade, *capability, entry, prefix, raw, args);
    }

    if (sub == "lint") {
        Json errors = Json::array();
        for (const auto& error : index.errors()) errors.push(Json(error));
        for (const Capability* capability : registry.all()) {
            if (capability->cli.standalone && capability->cli.command.empty()) {
                errors.push(Json("capability " + capability->id +
                                 " is standalone but has no cli.command"));
            }
        }
        if (json_output()) {
            Json out = Json::object();
            out["ok"] = errors.elements().empty();
            out["errors"] = std::move(errors);
            print_json(envelope_ok(out));
        } else if (errors.elements().empty()) {
            print_line(green("no command problems"));
        } else {
            for (const auto& error : errors.elements()) print_line(red("error") + " " + error.as_string());
        }
        return errors.elements().empty() ? 0 : 10;
    }

    usage_error("unknown capability subcommand: " + sub);
}

int capability_dynamic_command(ApplicationFacade& facade, const ParsedArgs& args,
                               const std::vector<std::string>& raw) {
    CommandIndex index;
    index.build(facade.workspace().capabilities());
    const auto& positional = args.positional;
    if (positional.empty()) {
        print_help();
        return 0;
    }

    std::size_t consumed = 0;
    const CommandEntry* entry = index.resolve(positional, &consumed);
    if (!entry) {
        if (index.is_group(positional.front())) {
            print_group_help(facade, index, positional.front());
            return 0;
        }
        const std::string suggestion = suggest(index, positional.front());
        std::string message = "unknown command: " + positional.front();
        if (!suggestion.empty()) message += "\ndid you mean '" + suggestion + "'?";
        usage_error(message);
    }

    if (args.flag("help")) {
        const Capability* capability =
            facade.workspace().capabilities().find(entry->capabilityId);
        if (capability) print_capability_help(facade, *capability, *entry);
        return 0;
    }

    const Capability* capability =
        facade.workspace().capabilities().find(entry->capabilityId);
    if (!capability) throw AcError("capability", "C100", "capability not found: " +
                                                        entry->capabilityId);
    std::vector<std::string> typed(positional.begin(),
                                   positional.begin() + static_cast<std::ptrdiff_t>(consumed));
    return run_capability_direct(facade, *capability, *entry, typed, raw, args);
}

}  // namespace ac::cli
