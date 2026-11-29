#pragma once

#include <string>

#include "ac/error.hpp"
#include "ac/json.hpp"

namespace ac::cli {

void set_json_output(bool enabled);
bool json_output();
void set_verbose(bool enabled);
bool verbose();

void print_json(const Json& value);
void print_line(const std::string& text);
void print_stderr(const std::string& text);

Json envelope_ok(Json data);
Json envelope_error(const Error& error, int exit_code);
void print_error(const AcError& error);

int exit_code_for(const Error& error);
int exit_code_for(const AcError& error);

}  // namespace ac::cli
