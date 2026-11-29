#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ac/error.hpp"

namespace ac {

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

enum class ExprKind {
    Null,
    Bool,
    Number,
    String,
    List,
    Variable,
    Field,
    Call,
    Unary,
    Binary,
};

struct Expr {
    ExprKind kind = ExprKind::Null;
    std::string text;  // string literal, variable/field name, call name, operator
    double number = 0.0;
    bool boolean = false;
    bool duration = false;  // number is a duration in milliseconds
    std::vector<Expr> items;        // list literals
    std::vector<Expr> args;         // call arguments
    std::vector<std::string> argNames;  // parallel to args; empty means positional
    std::shared_ptr<Expr> target;   // receiver / callee / unary operand / binary lhs
    std::shared_ptr<Expr> right;    // binary rhs
    SourceSpan span;

    static Expr null() { return Expr{}; }
    static Expr boolean_lit(bool value);
    static Expr number_lit(double value);
    static Expr string_lit(std::string value);
    static Expr variable(std::string name);
    static Expr field(std::shared_ptr<Expr> target, std::string name);
    static Expr call(std::shared_ptr<Expr> callee);
    static Expr unary(std::string op, Expr operand);
    static Expr binary(std::string op, Expr left, Expr right);
    static Expr list(std::vector<Expr> items);

    bool is_literal() const;
    std::string name() const;  // variable name, field name, or call name when resolvable
};

std::string to_string(ExprKind kind);

// ---------------------------------------------------------------------------
// Workflow nodes
// ---------------------------------------------------------------------------

enum class NodeKind {
    Call,
    Let,
    If,
    Foreach,
    Try,
    Wait,
    Assert,
    Fail,
    Emit,
};

struct Node {
    NodeKind kind = NodeKind::Emit;
    std::string id;
    std::string note;
    SourceSpan span;
    bool disabled = false;

    // call
    std::string capability;
    std::vector<std::pair<std::string, Expr>> args;  // name, value (ordered)
    std::string asSession;

    // let / foreach / try
    std::string name;  // let target, foreach variable, or error variable

    // condition / value
    Expr value;  // let value; if/wait/assert condition; fail/emit message
    Expr in;     // foreach source
    std::string message;
    int timeoutMs = 0;

    // blocks
    std::vector<Node> body;     // if-then, foreach body, try body
    std::vector<Node> elseBody; // if-else
    std::vector<Node> onError;  // try on error

    static Node make(NodeKind kind, std::string id = "");
    const Expr& condition() const { return value; }
};

std::string to_string(NodeKind kind);

// ---------------------------------------------------------------------------
// Workflow document
// ---------------------------------------------------------------------------

struct ParamDecl {
    std::string name;
    std::string type = "string";  // string, number, bool, path, file, directory, list, map, session
    std::vector<std::string> extensions;  // e.g. [".brd"] for file[.brd]
    bool required = false;
    bool hasDefault = false;
    Expr defaultValue;
    SourceSpan span;
};

struct WorkflowDoc {
    std::string schemaVersion = "2.0";
    std::string uid;
    std::string id;
    std::string name;
    std::string version = "2.0.0";
    std::vector<ParamDecl> params;
    std::vector<std::pair<std::string, Expr>> vars;
    int defaultTimeoutMs = 180000;
    std::string defaultOnError = "stop";  // stop, continue, pause
    std::vector<Node> body;

    const ParamDecl* find_param(std::string_view name) const;
};

}  // namespace ac
