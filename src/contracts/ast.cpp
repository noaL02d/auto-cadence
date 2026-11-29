#include "ac/ast.hpp"

namespace ac {

Expr Expr::boolean_lit(bool value) {
    Expr e;
    e.kind = ExprKind::Bool;
    e.boolean = value;
    return e;
}

Expr Expr::number_lit(double value) {
    Expr e;
    e.kind = ExprKind::Number;
    e.number = value;
    return e;
}

Expr Expr::string_lit(std::string value) {
    Expr e;
    e.kind = ExprKind::String;
    e.text = std::move(value);
    return e;
}

Expr Expr::variable(std::string name) {
    Expr e;
    e.kind = ExprKind::Variable;
    e.text = std::move(name);
    return e;
}

Expr Expr::field(std::shared_ptr<Expr> target, std::string name) {
    Expr e;
    e.kind = ExprKind::Field;
    e.text = std::move(name);
    e.target = std::move(target);
    return e;
}

Expr Expr::call(std::shared_ptr<Expr> callee) {
    Expr e;
    e.kind = ExprKind::Call;
    e.target = std::move(callee);
    return e;
}

Expr Expr::unary(std::string op, Expr operand) {
    Expr e;
    e.kind = ExprKind::Unary;
    e.text = std::move(op);
    e.target = std::make_shared<Expr>(std::move(operand));
    return e;
}

Expr Expr::binary(std::string op, Expr left, Expr right) {
    Expr e;
    e.kind = ExprKind::Binary;
    e.text = std::move(op);
    e.target = std::make_shared<Expr>(std::move(left));
    e.right = std::make_shared<Expr>(std::move(right));
    return e;
}

Expr Expr::list(std::vector<Expr> list_items) {
    Expr e;
    e.kind = ExprKind::List;
    e.items = std::move(list_items);
    return e;
}

bool Expr::is_literal() const {
    return kind == ExprKind::Null || kind == ExprKind::Bool || kind == ExprKind::Number ||
           kind == ExprKind::String || kind == ExprKind::List;
}

std::string Expr::name() const {
    if (kind == ExprKind::Variable || kind == ExprKind::Field) return text;
    if (kind == ExprKind::Call) {
        if (target && target->kind == ExprKind::Variable) return target->text;
        if (target && target->kind == ExprKind::Field) {
            const std::string receiver = target->target ? target->target->name() : "";
            return receiver.empty() ? target->text : receiver + "." + target->text;
        }
    }
    return text;
}

std::string to_string(ExprKind kind) {
    switch (kind) {
    case ExprKind::Null: return "null";
    case ExprKind::Bool: return "bool";
    case ExprKind::Number: return "number";
    case ExprKind::String: return "string";
    case ExprKind::List: return "list";
    case ExprKind::Variable: return "variable";
    case ExprKind::Field: return "field";
    case ExprKind::Call: return "call";
    case ExprKind::Unary: return "unary";
    case ExprKind::Binary: return "binary";
    }
    return "?";
}

Node Node::make(NodeKind kind, std::string id) {
    Node node;
    node.kind = kind;
    node.id = std::move(id);
    return node;
}

std::string to_string(NodeKind kind) {
    switch (kind) {
    case NodeKind::Call: return "call";
    case NodeKind::Let: return "let";
    case NodeKind::If: return "if";
    case NodeKind::Foreach: return "foreach";
    case NodeKind::Try: return "try";
    case NodeKind::Wait: return "wait";
    case NodeKind::Assert: return "assert";
    case NodeKind::Fail: return "fail";
    case NodeKind::Emit: return "emit";
    }
    return "?";
}

const ParamDecl* WorkflowDoc::find_param(std::string_view name) const {
    for (const auto& param : params) {
        if (param.name == name) return &param;
    }
    return nullptr;
}

}  // namespace ac
