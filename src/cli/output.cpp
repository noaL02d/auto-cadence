#include "ac/cli/output.hpp"

#include <iostream>

namespace ac::cli {
namespace {

bool g_json = false;
bool g_verbose = false;

}  // namespace

void set_json_output(bool enabled) { g_json = enabled; }
bool json_output() { return g_json; }
void set_verbose(bool enabled) { g_verbose = enabled; }
bool verbose() { return g_verbose; }

void print_json(const Json& value) {
    std::cout << value.dump(2) << "\n";
}

void print_line(const std::string& text) {
    std::cout << text << "\n";
}

void print_stderr(const std::string& text) {
    std::cerr << text << "\n";
}

Json envelope_ok(Json data) {
    Json out = Json::object();
    out["ok"] = true;
    out["data"] = std::move(data);
    return out;
}

Json envelope_error(const Error& error, int code) {
    Json out = Json::object();
    out["ok"] = false;
    out["exitCode"] = code;
    out["error"] = error.to_json();
    return out;
}

int exit_code_for(const Error& error) {
    if (error.category == "usage") return 2;
    if (error.category == "validation" || error.category == "assertion") return 10;
    if (error.category == "io" || error.category == "desktop" || error.category == "environment") {
        return 30;
    }
    return 20;
}

int exit_code_for(const AcError& error) {
    return exit_code_for(error.info());
}

void print_error(const AcError& error) {
    const int code = exit_code_for(error);
    if (g_json) {
        print_json(envelope_error(error.info(), code));
    } else {
        print_stderr(std::string(error.info().category.empty() ? "error" : error.info().category) +
                     (error.info().code.empty() ? "" : " " + error.info().code) + ": " +
                     error.what());
    }
}

}  // namespace ac::cli
