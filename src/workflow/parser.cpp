#include "ac/parser.hpp"

#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

#include "ac/lexer.hpp"

namespace ac {
namespace {

int binary_precedence(const Token& token) {
    if (token.kind == TokenKind::Punct && token.text == "??") return 1;
    if (token.kind != TokenKind::Identifier && token.kind != TokenKind::Punct) return -1;
    const std::string& op = token.text;
    if (op == "or") return 2;
    if (op == "and") return 3;
    if (op == "==" || op == "!=" || op == ">" || op == ">=" || op == "<" || op == "<=") return 4;
    if (op == "+" || op == "-") return 5;
    if (op == "*" || op == "/") return 6;
    return -1;
}

class Parser {
public:
    explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    WorkflowDoc parse_workflow() {
        skip_trivia();
        expect_ident("workflow");
        WorkflowDoc doc;
        doc.schemaVersion = "2.0";
        doc.id = parse_compound_name("workflow id", "-.");
        doc.name = doc.id;

        if (match("(")) {
            skip_newlines();
            while (!check(")")) {
                const std::string key = expect_identifier("header option").text;
                expect(":");
                if (key == "version") {
                    Token value = advance();
                    if (value.kind != TokenKind::Number && value.kind != TokenKind::Identifier) {
                        fail("workflow version must be a number", value);
                    }
                    doc.version = value.kind == TokenKind::Number
                                      ? format_version(value.number)
                                      : value.text;
                } else if (key == "name") {
                    doc.name = expect_string("workflow name").text;
                } else {
                    fail("unknown workflow header option: " + key, current());
                }
                if (!match(",")) break;
                skip_newlines();
            }
            expect(")");
        }

        expect("{");
        skip_trivia();
        bool saw_params = false;
        bool saw_vars = false;
        bool saw_defaults = false;
        while (!check("}")) {
            if (current().kind == TokenKind::End) fail("unterminated workflow body", current());
            if (check_ident("params")) {
                if (saw_params) fail("duplicate params block", current());
                saw_params = true;
                parse_params(doc);
            } else if (check_ident("vars")) {
                if (saw_vars) fail("duplicate vars block", current());
                saw_vars = true;
                parse_vars(doc);
            } else if (check_ident("defaults")) {
                if (saw_defaults) fail("duplicate defaults block", current());
                saw_defaults = true;
                parse_defaults(doc);
            } else {
                doc.body.push_back(parse_statement());
            }
            skip_trivia();
        }
        expect("}");
        skip_trivia();
        if (current().kind != TokenKind::End) fail("unexpected content after workflow", current());
        return doc;
    }

    Expr parse_expression_only() {
        skip_trivia();
        Expr expr = parse_expression(0);
        skip_trivia();
        if (current().kind != TokenKind::End) fail("unexpected token after expression", current());
        return expr;
    }

private:
    // ----- token helpers -------------------------------------------------
    const Token& current() const { return tokens_[index_]; }
    const Token& peek(std::size_t ahead = 1) const {
        const std::size_t target = index_ + ahead;
        return target < tokens_.size() ? tokens_[target] : tokens_.back();
    }
    Token advance() {
        const Token token = tokens_[index_];
        if (index_ + 1 < tokens_.size()) ++index_;
        return token;
    }
    bool check(std::string_view text) const {
        return current().kind == TokenKind::Punct && current().text == text;
    }
    bool check_ident(std::string_view text) const {
        return current().kind == TokenKind::Identifier && current().text == text;
    }
    bool match(std::string_view text) {
        if (!check(text)) return false;
        advance();
        return true;
    }
    const Token& expect(std::string_view text) {
        if (!check(text)) {
            fail("expected '" + std::string(text) + "', found '" + describe(current()) + "'",
                 current());
        }
        return tokens_[index_++];
    }
    const Token& expect_ident(std::string_view text) {
        if (!check_ident(text)) {
            fail("expected '" + std::string(text) + "'", current());
        }
        return tokens_[index_++];
    }
    Token expect_identifier(const std::string& what) {
        if (current().kind != TokenKind::Identifier) {
            fail("expected " + what, current());
        }
        return advance();
    }
    Token expect_string(const std::string& what) {
        if (current().kind != TokenKind::String) fail("expected " + what, current());
        return advance();
    }
    Token expect_duration(const std::string& what) {
        if (current().kind != TokenKind::Duration && current().kind != TokenKind::Number) {
            fail("expected " + what, current());
        }
        return advance();
    }

    [[noreturn]] void fail(const std::string& message, const Token& token) {
        throw DslError(message, token.span);
    }

    static std::string describe(const Token& token) {
        if (token.kind == TokenKind::End) return "end of input";
        if (token.kind == TokenKind::Newline) return "newline";
        if (token.kind == TokenKind::Comment) return "comment";
        return token.text;
    }

    static std::string format_version(double value) {
        // 2 -> "2.0.0", 2.1 -> "2.1.0"
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%g", value);
        std::string text = buffer;
        if (text.find('.') == std::string::npos) text += ".0";
        text += ".0";
        return text;
    }

    // ----- trivia --------------------------------------------------------
    void skip_newlines() {
        while (current().kind == TokenKind::Newline) advance();
    }

    void skip_trivia() {
        while (true) {
            if (current().kind == TokenKind::Newline) {
                advance();
            } else if (current().kind == TokenKind::Comment) {
                const std::string text = trim_comment(advance().text);
                if (!text.empty()) {
                    if (!pending_note_.empty()) pending_note_ += " ";
                    pending_note_ += text;
                }
            } else {
                break;
            }
        }
    }

    static std::string trim_comment(std::string text) {
        while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
            text.erase(text.begin());
        }
        while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
            text.pop_back();
        }
        return text;
    }

    void end_statement(Node* node = nullptr) {
        if (match(";")) return;
        if (current().kind == TokenKind::Comment) {
            const std::string text = trim_comment(advance().text);
            if (node && node->note.empty() && !text.empty()) node->note = text;
        }
        if (current().kind == TokenKind::Newline) {
            advance();
            return;
        }
        if (check("}") || current().kind == TokenKind::End) return;
        fail("expected end of statement", current());
    }

    // ----- declarations --------------------------------------------------
    void parse_params(WorkflowDoc& doc) {
        expect_ident("params");
        expect("{");
        skip_trivia();
        while (!check("}")) {
            if (current().kind == TokenKind::End) fail("unterminated params block", current());
            ParamDecl param;
            Token name = expect_identifier("parameter name");
            param.name = name.text;
            param.span = name.span;
            expect(":");
            Token type = expect_identifier("parameter type");
            param.type = type.text;
            if (match("[")) {
                skip_newlines();
                while (!check("]")) {
                    std::string extension;
                    if (match(".")) {
                        extension = "." + expect_identifier("file extension").text;
                    } else {
                        Token ext = advance();
                        if (ext.kind != TokenKind::Identifier && ext.kind != TokenKind::String) {
                            fail("expected file extension", ext);
                        }
                        extension = ext.text;
                        if (!extension.empty() && extension.front() != '.') extension = "." + extension;
                    }
                    param.extensions.push_back(std::move(extension));
                    if (!match(",")) break;
                    skip_newlines();
                }
                expect("]");
            }
            if (check_ident("required")) {
                advance();
                param.required = true;
            }
            if (match("=")) {
                param.hasDefault = true;
                param.defaultValue = parse_expression(0);
            }
            doc.params.push_back(std::move(param));
            end_statement();
            skip_trivia();
        }
        expect("}");
        skip_trivia();
    }

    void parse_vars(WorkflowDoc& doc) {
        expect_ident("vars");
        expect("{");
        skip_trivia();
        while (!check("}")) {
            if (current().kind == TokenKind::End) fail("unterminated vars block", current());
            Token name = expect_identifier("variable name");
            if (!match(":") && !match("=")) fail("expected ':' or '=' after variable name", current());
            Expr value = parse_expression(0);
            doc.vars.emplace_back(name.text, std::move(value));
            end_statement();
            skip_trivia();
        }
        expect("}");
        skip_trivia();
    }

    void parse_defaults(WorkflowDoc& doc) {
        expect_ident("defaults");
        expect("{");
        skip_trivia();
        while (!check("}")) {
            if (current().kind == TokenKind::End) fail("unterminated defaults block", current());
            Token key = expect_identifier("default name");
            expect(":");
            if (key.text == "timeout") {
                Token value = expect_duration("timeout duration");
                doc.defaultTimeoutMs = static_cast<int>(value.kind == TokenKind::Duration
                                                            ? value.number
                                                            : value.number);
            } else if (key.text == "on_error") {
                doc.defaultOnError = expect_identifier("on_error policy").text;
            } else {
                fail("unknown default: " + key.text, key);
            }
            end_statement();
            skip_trivia();
        }
        expect("}");
        skip_trivia();
    }

    // ----- statements ----------------------------------------------------
    std::vector<Node> parse_block() {
        expect("{");
        skip_trivia();
        std::vector<Node> body;
        while (!check("}")) {
            if (current().kind == TokenKind::End) fail("unterminated block", current());
            body.push_back(parse_statement());
            skip_trivia();
        }
        expect("}");
        return body;
    }

    Node parse_statement() {
        const std::string note = std::move(pending_note_);
        pending_note_.clear();

        bool disabled = false;
        if (check_ident("disable")) {
            advance();
            disabled = true;
        }
        std::string id;
        if (match("[")) {
            id = parse_compound_name("node id", "-");
            expect("]");
        }

        if (check_ident("call")) return parse_call(id, note, disabled);
        if (check_ident("let")) return parse_let(id, note, disabled);
        if (check_ident("if")) return parse_if(id, note, disabled);
        if (check_ident("foreach")) return parse_foreach(id, note, disabled);
        if (check_ident("try")) return parse_try(id, note, disabled);
        if (check_ident("wait")) return parse_wait(id, note, disabled);
        if (check_ident("assert")) return parse_assert(id, note, disabled);
        if (check_ident("fail")) return parse_simple_value(NodeKind::Fail, id, note, disabled);
        if (check_ident("emit")) return parse_simple_value(NodeKind::Emit, id, note, disabled);
        fail("unknown statement: " + describe(current()), current());
    }

    Node base_node(NodeKind kind, const std::string& id, const std::string& note,
                   bool disabled, SourceSpan span) {
        Node node = Node::make(kind, id);
        node.note = note;
        node.disabled = disabled;
        node.span = span;
        return node;
    }

    std::string parse_compound_name(const std::string& what, const std::string& separators) {
        std::string name = expect_identifier(what).text;
        while (current().kind == TokenKind::Punct && current().text.size() == 1 &&
               separators.find(current().text[0]) != std::string::npos) {
            const std::string separator = advance().text;
            name += separator + expect_identifier(what).text;
        }
        return name;
    }

    std::string parse_dotted_name() {
        std::string name = expect_identifier("capability name").text;
        while (match(".")) name += "." + expect_identifier("capability name segment").text;
        return name;
    }

    std::vector<std::pair<std::string, Expr>> parse_call_args() {
        std::vector<std::pair<std::string, Expr>> args;
        expect("(");
        skip_newlines();
        while (!check(")")) {
            std::string name;
            if (current().kind == TokenKind::Identifier && peek().text == ":") {
                name = advance().text;
                expect(":");
            }
            Expr value = parse_expression(0);
            for (const auto& existing : args) {
                if (!name.empty() && existing.first == name) {
                    fail("duplicate argument: " + name, current());
                }
            }
            args.emplace_back(std::move(name), std::move(value));
            if (!match(",")) break;
            skip_newlines();
        }
        skip_newlines();
        expect(")");
        return args;
    }

    Node parse_call(const std::string& id, const std::string& note, bool disabled) {
        Token keyword = expect_ident("call");
        Node node = base_node(NodeKind::Call, id, note, disabled, keyword.span);
        node.capability = parse_dotted_name();
        node.args = parse_call_args();
        if (check_ident("as")) {
            advance();
            node.asSession = expect_identifier("session variable").text;
        }
        end_statement(&node);
        return node;
    }

    Node parse_let(const std::string& id, const std::string& note, bool disabled) {
        Token keyword = expect_ident("let");
        Node node = base_node(NodeKind::Let, id, note, disabled, keyword.span);
        node.name = expect_identifier("variable name").text;
        expect("=");
        node.value = parse_expression(0);
        end_statement(&node);
        return node;
    }

    Node parse_if(const std::string& id, const std::string& note, bool disabled) {
        Token keyword = expect_ident("if");
        Node node = base_node(NodeKind::If, id, note, disabled, keyword.span);
        node.value = parse_expression(0);
        skip_newlines();
        node.body = parse_block();
        // Look past newlines/comments for an else branch.
        const std::size_t saved_index = index_;
        const std::string saved_note = pending_note_;
        skip_trivia();
        if (check_ident("else")) {
            advance();
            skip_newlines();
            node.elseBody = parse_block();
        } else {
            index_ = saved_index;
            pending_note_ = saved_note;
        }
        return node;
    }

    Node parse_foreach(const std::string& id, const std::string& note, bool disabled) {
        Token keyword = expect_ident("foreach");
        Node node = base_node(NodeKind::Foreach, id, note, disabled, keyword.span);
        node.name = expect_identifier("loop variable").text;
        expect_ident("in");
        node.in = parse_expression(0);
        skip_newlines();
        node.body = parse_block();
        return node;
    }

    Node parse_try(const std::string& id, const std::string& note, bool disabled) {
        Token keyword = expect_ident("try");
        Node node = base_node(NodeKind::Try, id, note, disabled, keyword.span);
        node.name = "e";
        skip_newlines();
        node.body = parse_block();
        skip_trivia();
        expect_ident("on");
        expect_ident("error");
        if (current().kind == TokenKind::Identifier) node.name = advance().text;
        skip_newlines();
        node.onError = parse_block();
        return node;
    }

    Node parse_wait(const std::string& id, const std::string& note, bool disabled) {
        Token keyword = expect_ident("wait");
        Node node = base_node(NodeKind::Wait, id, note, disabled, keyword.span);
        node.value = parse_expression(0);
        if (check_ident("timeout")) {
            advance();
            Token value = expect_duration("wait timeout");
            node.timeoutMs = static_cast<int>(value.number);
        }
        end_statement(&node);
        return node;
    }

    Node parse_assert(const std::string& id, const std::string& note, bool disabled) {
        Token keyword = expect_ident("assert");
        Node node = base_node(NodeKind::Assert, id, note, disabled, keyword.span);
        node.value = parse_expression(0);
        if (match(",")) node.message = expect_string("assertion message").text;
        end_statement(&node);
        return node;
    }

    Node parse_simple_value(NodeKind kind, const std::string& id, const std::string& note,
                            bool disabled) {
        Token keyword = advance();
        Node node = base_node(kind, id, note, disabled, keyword.span);
        node.value = parse_expression(0);
        end_statement(&node);
        return node;
    }

    // ----- expressions ---------------------------------------------------
    Expr parse_expression(int min_precedence) {
        Expr left = parse_unary();
        while (true) {
            const Token& op = current();
            const int precedence = binary_precedence(op);
            if (precedence < min_precedence || precedence < 0) break;
            const std::string op_text = op.text;
            const SourceSpan op_span = op.span;
            advance();
            skip_newlines();
            Expr right = parse_expression(precedence + 1);
            Expr combined = Expr::binary(op_text, std::move(left), std::move(right));
            combined.span = op_span;
            left = std::move(combined);
        }
        return left;
    }

    Expr parse_unary() {
        if (check_ident("not") || check("!") || check("-")) {
            const Token op = advance();
            Expr operand = parse_unary();
            Expr expr = Expr::unary(op.text, std::move(operand));
            expr.span = op.span;
            return expr;
        }
        return parse_postfix();
    }

    Expr parse_postfix() {
        Expr expr = parse_primary();
        while (true) {
            if (match(".")) {
                const Token name = expect_identifier("field name");
                Expr field = Expr::field(std::make_shared<Expr>(std::move(expr)), name.text);
                field.span = name.span;
                expr = std::move(field);
            } else if (check("(")) {
                auto args = parse_call_args();
                Expr call = Expr::call(std::make_shared<Expr>(std::move(expr)));
                for (auto& [name, value] : args) {
                    call.argNames.push_back(name);
                    call.args.push_back(std::move(value));
                }
                expr = std::move(call);
            } else {
                break;
            }
        }
        return expr;
    }

    Expr parse_primary() {
        const Token token = advance();
        switch (token.kind) {
        case TokenKind::String: {
            Expr expr = Expr::string_lit(token.text);
            expr.span = token.span;
            return expr;
        }
        case TokenKind::Number: {
            Expr expr = Expr::number_lit(token.number);
            expr.span = token.span;
            return expr;
        }
        case TokenKind::Duration: {
            Expr expr = Expr::number_lit(token.number);
            expr.duration = true;
            expr.text = token.text;
            expr.span = token.span;
            return expr;
        }
        case TokenKind::Identifier: {
            if (token.text == "true" || token.text == "false") {
                Expr expr = Expr::boolean_lit(token.text == "true");
                expr.span = token.span;
                return expr;
            }
            if (token.text == "null") {
                Expr expr;
                expr.span = token.span;
                return expr;
            }
            Expr expr = Expr::variable(token.text);
            expr.span = token.span;
            return expr;
        }
        case TokenKind::Punct:
            if (token.text == "(") {
                skip_newlines();
                Expr expr = parse_expression(0);
                skip_newlines();
                expect(")");
                return expr;
            }
            if (token.text == "[") {
                skip_newlines();
                std::vector<Expr> items;
                while (!check("]")) {
                    items.push_back(parse_expression(0));
                    if (!match(",")) break;
                    skip_newlines();
                }
                skip_newlines();
                expect("]");
                Expr expr = Expr::list(std::move(items));
                expr.span = token.span;
                return expr;
            }
            break;
        default:
            break;
        }
        fail("unexpected token in expression: " + describe(token), token);
    }

    std::vector<Token> tokens_;
    std::size_t index_ = 0;
    std::string pending_note_;
};

}  // namespace

ParseResult parse_workflow_dsl(std::string_view source) {
    ParseResult result;
    try {
        Parser parser(lex_dsl(source));
        result.document = parser.parse_workflow();
        result.ok = true;
    } catch (const DslError& error) {
        result.error = error.what();
        result.span = error.span;
    } catch (const std::exception& error) {
        result.error = error.what();
    }
    return result;
}

ParseResult parse_expression_dsl(std::string_view source) {
    ParseResult result;
    try {
        Parser parser(lex_dsl(source));
        result.expression = parser.parse_expression_only();
        result.ok = true;
    } catch (const DslError& error) {
        result.error = error.what();
        result.span = error.span;
    } catch (const std::exception& error) {
        result.error = error.what();
    }
    return result;
}

Expr parse_expression_or_throw(std::string_view source) {
    Parser parser(lex_dsl(source));
    return parser.parse_expression_only();
}

}  // namespace ac
