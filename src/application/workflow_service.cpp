#include "ac/workflow_service.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <iterator>
#include <sstream>

#include "ac/formatter.hpp"
#include "ac/json_io.hpp"
#include "ac/lexer.hpp"
#include "ac/parser.hpp"
#include "ac/planner.hpp"
#include "ac/util.hpp"
#include "ac/validator.hpp"

namespace ac {
namespace {

bool valid_id(const std::string& id) {
    if (id.empty()) return false;
    for (unsigned char c : id) {
        if (!(std::isalnum(c) || c == '-' || c == '_')) return false;
    }
    return true;
}

void require_id(const std::string& id) {
    if (!valid_id(id)) {
        throw AcError("validation", "V001",
                      "invalid workflow id '" + id + "' (use letters, digits, '-' or '_')");
    }
}

Node* find_node(std::vector<Node>& nodes, const std::string& id) {
    for (auto& node : nodes) {
        if (node.id == id) return &node;
        if (Node* found = find_node(node.body, id)) return found;
        if (Node* found = find_node(node.elseBody, id)) return found;
        if (Node* found = find_node(node.onError, id)) return found;
    }
    return nullptr;
}

const Node* find_node(const std::vector<Node>& nodes, const std::string& id) {
    for (const auto& node : nodes) {
        if (node.id == id) return &node;
        if (const Node* found = find_node(node.body, id)) return found;
        if (const Node* found = find_node(node.elseBody, id)) return found;
        if (const Node* found = find_node(node.onError, id)) return found;
    }
    return nullptr;
}

bool erase_node(std::vector<Node>& nodes, const std::string& id) {
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
        if (it->id == id) {
            nodes.erase(it);
            return true;
        }
        if (erase_node(it->body, id)) return true;
        if (erase_node(it->elseBody, id)) return true;
        if (erase_node(it->onError, id)) return true;
    }
    return false;
}

bool insert_relative(std::vector<Node>& nodes, const std::string& anchor, Node node, bool before) {
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
        if (it->id == anchor) {
            if (before) {
                nodes.insert(it, std::move(node));
            } else {
                nodes.insert(std::next(it), std::move(node));
            }
            return true;
        }
        if (insert_relative(it->body, anchor, node, before)) return true;
        if (insert_relative(it->elseBody, anchor, node, before)) return true;
        if (insert_relative(it->onError, anchor, node, before)) return true;
    }
    return false;
}

void collect_names(const Node& node, std::set<std::string>& names) {
    if (!node.name.empty()) names.insert(node.name);
    if (!node.asSession.empty()) names.insert(node.asSession);
    for (const auto& child : node.body) collect_names(child, names);
    for (const auto& child : node.elseBody) collect_names(child, names);
    for (const auto& child : node.onError) collect_names(child, names);
}

std::set<std::string> known_names(const WorkflowDoc& document) {
    std::set<std::string> names;
    for (const auto& param : document.params) names.insert(param.name);
    for (const auto& [name, value] : document.vars) names.insert(name);
    for (const auto& node : document.body) collect_names(node, names);
    return names;
}

bool is_known_name(const std::string& text, const std::set<std::string>& names) {
    if (names.find(text) != names.end()) return true;
    const std::size_t dot = text.find('.');
    return dot != std::string::npos && names.find(text.substr(0, dot)) != names.end();
}

Expr parse_cli_value(const std::string& text, const std::set<std::string>& names) {
    const std::string trimmed = util::trim(text);
    if (is_known_name(trimmed, names)) {
        try {
            return parse_expression_or_throw(trimmed);
        } catch (const DslError&) {
        }
    }
    const bool looks_expression =
        !trimmed.empty() &&
        (trimmed.front() == '"' || trimmed.front() == '\'' || trimmed.front() == '[' ||
         trimmed.front() == '(' || std::isdigit(static_cast<unsigned char>(trimmed.front())) ||
         trimmed.front() == '-' || trimmed.front() == '!' || trimmed == "true" ||
         trimmed == "false" || trimmed == "null" || trimmed.find('(') != std::string::npos ||
         util::starts_with(trimmed, "expr:"));
    if (looks_expression) {
        std::string source = trimmed;
        if (util::starts_with(source, "expr:")) source = source.substr(5);
        try {
            return parse_expression_or_throw(source);
        } catch (const DslError&) {
            // Fall through to a string literal.
        }
    }
    return Expr::string_lit(text);
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    if (text.empty()) return lines;
    if (!text.empty() && text.back() == '\n') {
        // getline already produced the final line without a trailing empty entry.
    }
    return lines;
}

std::string join_errors(const ValidationReport& report) {
    std::ostringstream out;
    bool first = true;
    for (const auto& item : report.diagnostics) {
        if (item.severity != "error") continue;
        if (!first) out << "; ";
        first = false;
        out << item.code << " " << item.message;
    }
    return out.str();
}

}  // namespace

Json WorkflowEntry::to_json() const {
    Json out = Json::object();
    out["id"] = id;
    out["name"] = name;
    out["uid"] = uid;
    out["version"] = version;
    out["path"] = util::path_to_utf8(dir);
    return out;
}

fs::path WorkflowService::workflow_dir(const std::string& id) const {
    require_id(id);
    return workspace_.workflows_dir() / id;
}

bool WorkflowService::exists(const std::string& id) const {
    std::error_code ec;
    return fs::exists(workflow_dir(id) / "workflow.json", ec);
}

WorkflowEntry WorkflowService::info(const std::string& id) const {
    WorkflowEntry entry;
    entry.id = id;
    entry.dir = workflow_dir(id);
    const fs::path path = entry.dir / "workflow.json";
    const Json json = load_json_file(path);
    entry.id = json.get_string("id", id);
    entry.name = json.get_string("name", entry.id);
    entry.uid = json.get_string("uid");
    entry.version = json.get_string("version", "2.0.0");
    return entry;
}

WorkflowDoc WorkflowService::load_document(const std::string& id) const {
    const fs::path path = workflow_dir(id) / "workflow.json";
    if (!fs::exists(path)) {
        throw AcError("io", "W001", "workflow not found: " + id);
    }
    std::string error;
    WorkflowDoc document = workflow_from_json(load_json_file(path), &error);
    if (!error.empty()) {
        throw AcError("validation", "V002",
                      util::path_to_utf8(path) + ": " + error);
    }
    return document;
}

WorkflowDoc WorkflowService::load(const std::string& id) const {
    return load_document(id);
}

std::string WorkflowService::dsl(const std::string& id) const {
    const fs::path path = workflow_dir(id) / "workflow.cflow";
    std::error_code ec;
    if (fs::exists(path, ec)) return util::read_file(path);
    return format_workflow(load_document(id));
}

std::vector<WorkflowEntry> WorkflowService::list() const {
    std::vector<WorkflowEntry> entries;
    std::error_code ec;
    const fs::path root = workspace_.workflows_dir();
    if (!fs::is_directory(root, ec)) return entries;
    for (const auto& item : fs::directory_iterator(root, ec)) {
        if (!item.is_directory()) continue;
        const fs::path file = item.path() / "workflow.json";
        if (!fs::exists(file, ec)) continue;
        try {
            entries.push_back(info(item.path().filename().string()));
        } catch (const std::exception&) {
            // A broken workflow is still listed by directory name below.
            WorkflowEntry entry;
            entry.id = item.path().filename().string();
            entry.name = entry.id + " (invalid)";
            entry.dir = item.path();
            entries.push_back(std::move(entry));
        }
    }
    std::sort(entries.begin(), entries.end(),
              [](const WorkflowEntry& a, const WorkflowEntry& b) { return a.id < b.id; });
    return entries;
}

void WorkflowService::save_document(const WorkflowDoc& source) const {
    WorkflowDoc document = source;
    if (document.uid.empty()) document.uid = util::random_hex(16);
    if (document.id.empty()) throw AcError("validation", "V003", "workflow id is empty");
    require_id(document.id);
    const fs::path dir = workflow_dir(document.id);
    util::ensure_dir(dir);
    util::atomic_write(dir / "workflow.json", workflow_to_json(document).dump(2) + "\n");
    util::atomic_write(dir / "workflow.cflow", format_workflow(document));
}

void WorkflowService::save_checked(const WorkflowDoc& document) const {
    const ValidationReport report = validate_workflow(
        document, ValidateContext{&workspace_.capabilities(), &workspace_.apps(),
                                  &workspace_.drivers(), &workspace_.locators(), true,
                                  workspace_.config().mock});
    if (!report.ok()) {
        throw AcError("validation", "V010", join_errors(report));
    }
    save_document(document);
}

std::string WorkflowService::save_and_diff(const WorkflowDoc& before,
                                           const WorkflowDoc& after) const {
    save_checked(after);
    return unified_diff(format_workflow(before), format_workflow(after), before.id, after.id);
}

std::string WorkflowService::create(const std::string& id, const std::string& name) {
    require_id(id);
    if (exists(id)) {
        throw AcError("validation", "V004", "workflow already exists: " + id);
    }
    WorkflowDoc document;
    document.id = id;
    document.name = name.empty() ? id : name;
    document.uid = util::random_hex(16);
    document.version = "2.0.0";
    document.defaultOnError = "stop";
    save_checked(document);
    return format_workflow(document);
}

std::string WorkflowService::rename(const std::string& id, const std::string& new_id,
                                    const std::string& new_name) {
    require_id(new_id);
    if (id == new_id) {
        WorkflowDoc document = load_document(id);
        if (!new_name.empty()) {
            document.name = new_name;
            return save_and_diff(load_document(id), document);
        }
        return "";
    }
    if (exists(new_id)) {
        throw AcError("validation", "V005", "workflow already exists: " + new_id);
    }
    WorkflowDoc before = load_document(id);
    const fs::path old_dir = workflow_dir(id);
    const fs::path new_dir = workflow_dir(new_id);
    std::error_code ec;
    fs::rename(old_dir, new_dir, ec);
    if (ec) {
        throw AcError("io", "W002", "cannot rename workflow directory: " + ec.message());
    }
    WorkflowDoc after = before;
    after.id = new_id;
    if (!new_name.empty()) after.name = new_name;
    else if (after.name == before.id) after.name = new_id;
    save_document(after);
    return unified_diff(format_workflow(before), format_workflow(after), id, new_id);
}

void WorkflowService::remove(const std::string& id) {
    const fs::path dir = workflow_dir(id);
    if (!fs::exists(dir)) throw AcError("io", "W001", "workflow not found: " + id);
    std::error_code ec;
    fs::remove_all(dir, ec);
    if (ec) throw AcError("io", "W003", "cannot remove workflow: " + ec.message());
}

std::string WorkflowService::apply(const std::string& id, const std::string& source) {
    WorkflowDoc before = load_document(id);
    WorkflowDoc after;
    const std::string trimmed = util::trim(source);
    if (!trimmed.empty() && trimmed.front() == '{') {
        std::string error;
        Json json = Json::parse(source, &error);
        if (!error.empty()) {
            throw AcError("validation", "V006", "invalid workflow JSON: " + error);
        }
        after = workflow_from_json(json, &error);
        if (!error.empty()) throw AcError("validation", "V007", error);
    } else {
        ParseResult parsed = parse_workflow_dsl(source);
        if (!parsed.ok) {
            throw AcError("validation", "V008",
                          "DSL line " + std::to_string(parsed.span.line) + ": " + parsed.error);
        }
        after = parsed.document;
    }
    after.uid = before.uid;
    after.id = before.id;
    if (after.name.empty()) after.name = before.name;
    return save_and_diff(before, after);
}

ValidationReport WorkflowService::validate(const std::string& id, bool mock) const {
    const WorkflowDoc document = load_document(id);
    ValidateContext context;
    context.capabilities = &workspace_.capabilities();
    context.apps = &workspace_.apps();
    context.drivers = &workspace_.drivers();
    context.locators = &workspace_.locators();
    context.check_drivers = true;
    context.mock = mock;
    return validate_workflow(document, context);
}

ExecutionPlan WorkflowService::plan(const std::string& id, const Json& params, bool mock,
                                    const std::string& run_id) const {
    const WorkflowDoc document = load_document(id);
    PlanContext context;
    context.capabilities = &workspace_.capabilities();
    context.apps = &workspace_.apps();
    context.drivers = &workspace_.drivers();
    context.mock = mock;
    return make_plan(document, params, context, run_id);
}

Json WorkflowService::view(const std::string& id, bool mock) const {
    const WorkflowDoc document = load_document(id);
    Json out = Json::object();
    out["workflow"] = workflow_to_json(document);
    out["dsl"] = format_workflow(document);
    out["validation"] = validate(id, mock).to_json();
    out["path"] = util::path_to_utf8(workflow_dir(id));
    return out;
}

std::string WorkflowService::step_add(
    const std::string& id, const std::string& step_id, const std::string& capability,
    const std::vector<std::pair<std::string, std::string>>& args, const std::string& as_session,
    const std::string& after) {
    WorkflowDoc before = load_document(id);
    if (!step_id.empty() && find_node(before.body, step_id)) {
        throw AcError("validation", "V011", "duplicate step id: " + step_id);
    }
    Node node = Node::make(NodeKind::Call, step_id);
    node.capability = capability;
    const auto names = known_names(before);
    for (const auto& [name, value] : args) {
        node.args.emplace_back(name, parse_cli_value(value, names));
    }
    node.asSession = as_session;
    if (after.empty()) {
        before.body.push_back(std::move(node));
    } else if (!insert_relative(before.body, after, std::move(node), false)) {
        throw AcError("validation", "V012", "step not found: " + after);
    }
    return save_and_diff(load_document(id), before);
}

std::string WorkflowService::step_modify(
    const std::string& id, const std::string& step_id, const StepPatch& patch,
    const std::vector<std::pair<std::string, std::string>>& args) {
    WorkflowDoc before = load_document(id);
    Node* node = find_node(before.body, step_id);
    if (!node) throw AcError("validation", "V013", "step not found: " + step_id);
    if (patch.has_timeout) node->timeoutMs = patch.timeout_ms;
    if (patch.has_note) node->note = patch.note;
    if (patch.has_disabled) node->disabled = patch.disabled;
    if (patch.has_as) node->asSession = patch.as_session;
    if (patch.has_capability) node->capability = patch.capability;
    const auto names = known_names(before);
    for (const auto& [name, value] : args) {
        bool replaced = false;
        for (auto& [existing, expr] : node->args) {
            if (existing == name) {
                expr = parse_cli_value(value, names);
                replaced = true;
                break;
            }
        }
        if (!replaced) node->args.emplace_back(name, parse_cli_value(value, names));
    }
    return save_and_diff(load_document(id), before);
}

std::string WorkflowService::step_move(const std::string& id, const std::string& step_id,
                                       const std::string& anchor, bool before) {
    WorkflowDoc doc = load_document(id);
    Node* node = find_node(doc.body, step_id);
    if (!node) throw AcError("validation", "V013", "step not found: " + step_id);
    if (step_id == anchor) return "";
    Node copy = *node;
    erase_node(doc.body, step_id);
    if (anchor.empty()) {
        doc.body.push_back(std::move(copy));
    } else if (!insert_relative(doc.body, anchor, std::move(copy), before)) {
        throw AcError("validation", "V012", "step not found: " + anchor);
    }
    return save_and_diff(load_document(id), doc);
}

std::string WorkflowService::step_delete(const std::string& id, const std::string& step_id) {
    WorkflowDoc doc = load_document(id);
    if (!find_node(doc.body, step_id)) {
        throw AcError("validation", "V013", "step not found: " + step_id);
    }
    erase_node(doc.body, step_id);
    return save_and_diff(load_document(id), doc);
}

std::string WorkflowService::step_enable(const std::string& id, const std::string& step_id,
                                         bool enabled) {
    WorkflowDoc doc = load_document(id);
    Node* node = find_node(doc.body, step_id);
    if (!node) throw AcError("validation", "V013", "step not found: " + step_id);
    node->disabled = !enabled;
    return save_and_diff(load_document(id), doc);
}

std::string WorkflowService::var_set(const std::string& id, const std::string& name,
                                     const std::string& expression) {
    if (name == "INPUT") {
        throw AcError("validation", "V013", "INPUT is a read-only system variable");
    }
    WorkflowDoc doc = load_document(id);
    Expr value;
    try {
        value = parse_expression_or_throw(expression);
    } catch (const DslError& error) {
        throw AcError("validation", "V014",
                      std::string("invalid expression: ") + error.what());
    }
    bool replaced = false;
    for (auto& [existing, expr] : doc.vars) {
        if (existing == name) {
            expr = value;
            replaced = true;
            break;
        }
    }
    if (!replaced) doc.vars.emplace_back(name, value);
    return save_and_diff(load_document(id), doc);
}

std::string WorkflowService::var_delete(const std::string& id, const std::string& name) {
    if (name == "INPUT") {
        throw AcError("validation", "V013", "INPUT is a read-only system variable");
    }
    WorkflowDoc doc = load_document(id);
    auto before_size = doc.vars.size();
    doc.vars.erase(std::remove_if(doc.vars.begin(), doc.vars.end(),
                                  [&](const auto& item) { return item.first == name; }),
                   doc.vars.end());
    if (doc.vars.size() == before_size) {
        throw AcError("validation", "V015", "variable not found: " + name);
    }
    return save_and_diff(load_document(id), doc);
}

bool WorkflowService::fmt(const std::string& id, bool check) {
    const WorkflowDoc document = load_document(id);
    const std::string formatted = format_workflow(document);
    const fs::path path = workflow_dir(id) / "workflow.cflow";
    if (check) {
        std::error_code ec;
        if (!fs::exists(path, ec)) return false;
        return util::read_file(path) == formatted;
    }
    save_document(document);
    return true;
}

std::string unified_diff(const std::string& before, const std::string& after,
                         const std::string& before_name, const std::string& after_name) {
    if (before == after) return "";
    const auto old_lines = split_lines(before);
    const auto new_lines = split_lines(after);
    const std::size_t n = old_lines.size();
    const std::size_t m = new_lines.size();

    std::vector<std::vector<int>> lcs(n + 1, std::vector<int>(m + 1, 0));
    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t j = m; j-- > 0;) {
            lcs[i][j] = old_lines[i] == new_lines[j]
                            ? lcs[i + 1][j + 1] + 1
                            : std::max(lcs[i + 1][j], lcs[i][j + 1]);
        }
    }

    std::ostringstream out;
    out << "--- " << before_name << "\n+++ " << after_name << "\n";
    out << "@@ -1," << n << " +1," << m << " @@\n";
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < n && j < m) {
        if (old_lines[i] == new_lines[j]) {
            out << " " << old_lines[i] << "\n";
            ++i;
            ++j;
        } else if (lcs[i + 1][j] >= lcs[i][j + 1]) {
            out << "-" << old_lines[i] << "\n";
            ++i;
        } else {
            out << "+" << new_lines[j] << "\n";
            ++j;
        }
    }
    while (i < n) out << "-" << old_lines[i++] << "\n";
    while (j < m) out << "+" << new_lines[j++] << "\n";
    return out.str();
}

}  // namespace ac
