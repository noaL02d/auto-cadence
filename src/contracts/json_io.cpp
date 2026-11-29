#include "ac/json_io.hpp"

#include <string>

namespace ac {
namespace {

void put_span(Json& out, SourceSpan span) {
    if (span.line > 0) {
        out["line"] = span.line;
        out["column"] = span.column;
    }
}

SourceSpan read_span(const Json& json) {
    SourceSpan span;
    span.line = static_cast<int>(json.get_int("line", 0));
    span.column = static_cast<int>(json.get_int("column", 0));
    return span;
}

Json named_expr_to_json(const std::string& name, const Expr& expr) {
    Json out = Json::object();
    if (!name.empty()) out["name"] = name;
    out["value"] = expr_to_json(expr);
    return out;
}

Json node_list_to_json(const std::vector<Node>& nodes) {
    Json out = Json::array();
    for (const auto& node : nodes) out.push(node_to_json(node));
    return out;
}

bool kind_from_name(const std::string& name, NodeKind& kind) {
    if (name == "call") kind = NodeKind::Call;
    else if (name == "let") kind = NodeKind::Let;
    else if (name == "if") kind = NodeKind::If;
    else if (name == "foreach") kind = NodeKind::Foreach;
    else if (name == "try") kind = NodeKind::Try;
    else if (name == "wait") kind = NodeKind::Wait;
    else if (name == "assert") kind = NodeKind::Assert;
    else if (name == "fail") kind = NodeKind::Fail;
    else if (name == "emit") kind = NodeKind::Emit;
    else return false;
    return true;
}

}  // namespace

Json expr_to_json(const Expr& expr) {
    Json out = Json::object();
    switch (expr.kind) {
    case ExprKind::Null:
        out["t"] = "null";
        break;
    case ExprKind::Bool:
        out["t"] = "bool";
        out["v"] = expr.boolean;
        break;
    case ExprKind::Number:
        out["t"] = "number";
        out["v"] = expr.number;
        if (expr.duration) out["duration"] = true;
        break;
    case ExprKind::String:
        out["t"] = "string";
        out["v"] = expr.text;
        break;
    case ExprKind::List: {
        out["t"] = "list";
        Json items = Json::array();
        for (const auto& item : expr.items) items.push(expr_to_json(item));
        out["items"] = std::move(items);
        break;
    }
    case ExprKind::Variable:
        out["t"] = "var";
        out["name"] = expr.text;
        break;
    case ExprKind::Field:
        out["t"] = "field";
        out["target"] = expr.target ? expr_to_json(*expr.target) : Json();
        out["name"] = expr.text;
        break;
    case ExprKind::Call: {
        out["t"] = "call";
        out["callee"] = expr.target ? expr_to_json(*expr.target) : Json();
        Json args = Json::array();
        for (std::size_t i = 0; i < expr.args.size(); ++i) {
            const std::string name = i < expr.argNames.size() ? expr.argNames[i] : "";
            args.push(named_expr_to_json(name, expr.args[i]));
        }
        out["args"] = std::move(args);
        break;
    }
    case ExprKind::Unary:
        out["t"] = "unary";
        out["op"] = expr.text;
        out["x"] = expr.target ? expr_to_json(*expr.target) : Json();
        break;
    case ExprKind::Binary:
        out["t"] = "binary";
        out["op"] = expr.text;
        out["l"] = expr.target ? expr_to_json(*expr.target) : Json();
        out["r"] = expr.right ? expr_to_json(*expr.right) : Json();
        break;
    }
    put_span(out, expr.span);
    return out;
}

Expr expr_from_json(const Json& json, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error && error->empty()) *error = message;
        return Expr{};
    };
    if (!json.is_object()) return fail("expression must be a JSON object");
    const std::string type = json.get_string("t");
    Expr expr;
    expr.span = read_span(json);
    if (type == "null") {
        expr.kind = ExprKind::Null;
    } else if (type == "bool") {
        expr.kind = ExprKind::Bool;
        expr.boolean = json.get_bool("v");
    } else if (type == "number") {
        expr.kind = ExprKind::Number;
        expr.number = json.get_number("v");
        expr.duration = json.get_bool("duration", false);
    } else if (type == "string") {
        expr.kind = ExprKind::String;
        expr.text = json.get_string("v");
    } else if (type == "list") {
        expr.kind = ExprKind::List;
        for (const auto& item : json["items"].elements()) {
            expr.items.push_back(expr_from_json(item, error));
            if (error && !error->empty()) return Expr{};
        }
    } else if (type == "var") {
        expr.kind = ExprKind::Variable;
        expr.text = json.get_string("name");
        if (expr.text.empty()) return fail("variable expression has no name");
    } else if (type == "field") {
        expr.kind = ExprKind::Field;
        expr.text = json.get_string("name");
        expr.target = std::make_shared<Expr>(expr_from_json(json["target"], error));
        if (error && !error->empty()) return Expr{};
        if (expr.text.empty()) return fail("field expression has no name");
    } else if (type == "call") {
        expr.kind = ExprKind::Call;
        expr.target = std::make_shared<Expr>(expr_from_json(json["callee"], error));
        if (error && !error->empty()) return Expr{};
        for (const auto& item : json["args"].elements()) {
            expr.argNames.push_back(item.get_string("name"));
            expr.args.push_back(expr_from_json(item["value"], error));
            if (error && !error->empty()) return Expr{};
        }
    } else if (type == "unary") {
        expr.kind = ExprKind::Unary;
        expr.text = json.get_string("op");
        expr.target = std::make_shared<Expr>(expr_from_json(json["x"], error));
        if (error && !error->empty()) return Expr{};
    } else if (type == "binary") {
        expr.kind = ExprKind::Binary;
        expr.text = json.get_string("op");
        expr.target = std::make_shared<Expr>(expr_from_json(json["l"], error));
        if (error && !error->empty()) return Expr{};
        expr.right = std::make_shared<Expr>(expr_from_json(json["r"], error));
        if (error && !error->empty()) return Expr{};
    } else {
        return fail("unknown expression type: " + type);
    }
    return expr;
}

Json node_to_json(const Node& node) {
    Json out = Json::object();
    out["kind"] = to_string(node.kind);
    if (!node.id.empty()) out["id"] = node.id;
    if (!node.note.empty()) out["note"] = node.note;
    if (node.disabled) out["disabled"] = true;
    put_span(out, node.span);

    switch (node.kind) {
    case NodeKind::Call: {
        out["capability"] = node.capability;
        Json args = Json::array();
        for (const auto& [name, value] : node.args) args.push(named_expr_to_json(name, value));
        out["args"] = std::move(args);
        if (!node.asSession.empty()) out["as"] = node.asSession;
        break;
    }
    case NodeKind::Let:
        out["name"] = node.name;
        out["value"] = expr_to_json(node.value);
        break;
    case NodeKind::If:
        out["condition"] = expr_to_json(node.value);
        out["then"] = node_list_to_json(node.body);
        if (!node.elseBody.empty()) out["else"] = node_list_to_json(node.elseBody);
        break;
    case NodeKind::Foreach:
        out["var"] = node.name;
        out["in"] = expr_to_json(node.in);
        out["body"] = node_list_to_json(node.body);
        break;
    case NodeKind::Try:
        out["body"] = node_list_to_json(node.body);
        out["error"] = node.name;
        out["onError"] = node_list_to_json(node.onError);
        break;
    case NodeKind::Wait:
        out["condition"] = expr_to_json(node.value);
        if (node.timeoutMs > 0) out["timeoutMs"] = node.timeoutMs;
        break;
    case NodeKind::Assert:
        out["condition"] = expr_to_json(node.value);
        if (!node.message.empty()) out["message"] = node.message;
        break;
    case NodeKind::Fail:
    case NodeKind::Emit:
        out["message"] = expr_to_json(node.value);
        break;
    }
    return out;
}

Node node_from_json(const Json& json, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error && error->empty()) *error = message;
        return Node{};
    };
    if (!json.is_object()) return fail("workflow node must be a JSON object");
    Node node;
    const std::string kind_name = json.get_string("kind");
    if (!kind_from_name(kind_name, node.kind)) return fail("unknown node kind: " + kind_name);
    node.id = json.get_string("id");
    node.note = json.get_string("note");
    node.disabled = json.get_bool("disabled", false);
    node.span = read_span(json);

    switch (node.kind) {
    case NodeKind::Call: {
        node.capability = json.get_string("capability");
        if (node.capability.empty()) return fail("call node has no capability");
        for (const auto& item : json["args"].elements()) {
            node.args.emplace_back(item.get_string("name"), expr_from_json(item["value"], error));
            if (error && !error->empty()) return Node{};
        }
        node.asSession = json.get_string("as");
        break;
    }
    case NodeKind::Let:
        node.name = json.get_string("name");
        if (node.name.empty()) return fail("let node has no name");
        node.value = expr_from_json(json["value"], error);
        break;
    case NodeKind::If:
        node.value = expr_from_json(json["condition"], error);
        if (error && !error->empty()) return Node{};
        for (const auto& item : json["then"].elements()) {
            node.body.push_back(node_from_json(item, error));
            if (error && !error->empty()) return Node{};
        }
        for (const auto& item : json["else"].elements()) {
            node.elseBody.push_back(node_from_json(item, error));
            if (error && !error->empty()) return Node{};
        }
        break;
    case NodeKind::Foreach:
        node.name = json.get_string("var");
        if (node.name.empty()) return fail("foreach node has no var");
        node.in = expr_from_json(json["in"], error);
        if (error && !error->empty()) return Node{};
        for (const auto& item : json["body"].elements()) {
            node.body.push_back(node_from_json(item, error));
            if (error && !error->empty()) return Node{};
        }
        break;
    case NodeKind::Try:
        node.name = json.get_string("error", "e");
        for (const auto& item : json["body"].elements()) {
            node.body.push_back(node_from_json(item, error));
            if (error && !error->empty()) return Node{};
        }
        for (const auto& item : json["onError"].elements()) {
            node.onError.push_back(node_from_json(item, error));
            if (error && !error->empty()) return Node{};
        }
        break;
    case NodeKind::Wait:
        node.value = expr_from_json(json["condition"], error);
        node.timeoutMs = static_cast<int>(json.get_int("timeoutMs", 0));
        break;
    case NodeKind::Assert:
        node.value = expr_from_json(json["condition"], error);
        node.message = json.get_string("message");
        break;
    case NodeKind::Fail:
    case NodeKind::Emit:
        node.value = expr_from_json(json["message"], error);
        break;
    }
    return node;
}

Json workflow_to_json(const WorkflowDoc& doc) {
    Json out = Json::object();
    out["schemaVersion"] = doc.schemaVersion;
    out["uid"] = doc.uid;
    out["id"] = doc.id;
    out["name"] = doc.name;
    out["version"] = doc.version;

    Json params = Json::object();
    for (const auto& param : doc.params) {
        Json entry = Json::object();
        entry["type"] = param.type;
        if (!param.extensions.empty()) {
            Json extensions = Json::array();
            for (const auto& ext : param.extensions) extensions.push(Json(ext));
            entry["extensions"] = std::move(extensions);
        }
        if (param.required) entry["required"] = true;
        if (param.hasDefault) entry["default"] = expr_to_json(param.defaultValue);
        put_span(entry, param.span);
        params[param.name] = std::move(entry);
    }
    out["params"] = std::move(params);

    Json vars = Json::object();
    for (const auto& [name, value] : doc.vars) vars[name] = expr_to_json(value);
    out["vars"] = std::move(vars);

    Json defaults = Json::object();
    defaults["timeoutMs"] = doc.defaultTimeoutMs;
    defaults["onError"] = doc.defaultOnError;
    out["defaults"] = std::move(defaults);

    out["body"] = node_list_to_json(doc.body);
    return out;
}

WorkflowDoc workflow_from_json(const Json& json, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error && error->empty()) *error = message;
        return WorkflowDoc{};
    };
    if (!json.is_object()) return fail("workflow must be a JSON object");
    WorkflowDoc doc;
    doc.schemaVersion = json.get_string("schemaVersion", "2.0");
    doc.uid = json.get_string("uid");
    doc.id = json.get_string("id");
    doc.name = json.get_string("name", doc.id);
    doc.version = json.get_string("version", "2.0.0");
    if (doc.id.empty()) return fail("workflow.id is required");
    if (doc.schemaVersion != "2.0") {
        return fail("unsupported workflow schemaVersion " + doc.schemaVersion + " (expected 2.0)");
    }

    const Json& params = json["params"];
    for (const auto& [name, value] : params.fields()) {
        ParamDecl param;
        param.name = name;
        param.type = value.get_string("type", "string");
        param.required = value.get_bool("required", false);
        param.span = read_span(value);
        for (const auto& ext : value["extensions"].elements()) {
            if (ext.is_string()) param.extensions.push_back(ext.as_string());
        }
        if (const Json* def = value.find("default")) {
            param.hasDefault = true;
            param.defaultValue = expr_from_json(*def, error);
            if (error && !error->empty()) return WorkflowDoc{};
        }
        doc.params.push_back(std::move(param));
    }

    for (const auto& [name, value] : json["vars"].fields()) {
        Expr expr = expr_from_json(value, error);
        if (error && !error->empty()) return WorkflowDoc{};
        doc.vars.emplace_back(name, std::move(expr));
    }

    const Json& defaults = json["defaults"];
    doc.defaultTimeoutMs = static_cast<int>(defaults.get_int("timeoutMs", 180000));
    doc.defaultOnError = defaults.get_string("onError", "stop");

    for (const auto& item : json["body"].elements()) {
        doc.body.push_back(node_from_json(item, error));
        if (error && !error->empty()) return WorkflowDoc{};
    }
    return doc;
}

}  // namespace ac
