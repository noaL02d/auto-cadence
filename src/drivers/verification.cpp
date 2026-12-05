#include "ac/verification.hpp"

#include <cmath>
#include <regex>
#include <set>

#include "ac/agent_client.hpp"
#include "ac/util.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

namespace ac {
namespace {

void require(bool accepted, const std::string& message, const std::string& code = "PV001") {
    if (!accepted) throw AcError("verification", code, message);
}

bool contained(const fs::path& root, const fs::path& candidate) {
    const fs::path relative = candidate.lexically_relative(root);
    return !relative.empty() && relative != "." && *relative.begin() != "..";
}

fs::path relative_to(const fs::path& base, const std::string& value) {
    auto path = util::u8path(value);
    return fs::weakly_canonical(path.is_absolute() ? path : base / path);
}

bool artifact_name(const fs::path& name) {
    return !name.empty() && !name.has_root_path() && !name.has_parent_path() &&
           name != "." && name != ".." && name != "result.json";
}

void preserve_journals(const fs::path& source, const fs::path& output, const Json& journals) {
    for (const auto& entry : journals.elements()) {
        const auto name = util::u8path(entry.as_string());
        std::error_code ec;
        if (artifact_name(name) && fs::is_regular_file(source / name, ec)) {
            fs::copy_file(source / name, output / name, fs::copy_options::skip_existing, ec);
        }
    }
}

std::string regex_literal(const std::string& text) {
    return std::regex_replace(text, std::regex(R"([.^$|()\[\]{}*+?\\])"), R"(\$&)");
}

double number(std::string text) {
    text = util::trim(text);
    std::size_t consumed = 0;
    try {
        const double value = std::stod(text, &consumed);
        if (consumed == text.size() && std::isfinite(value)) return value;
    } catch (const std::exception&) {
    }
    throw AcError("verification", "PV004", "invalid measurement: " + text);
}

std::vector<std::vector<std::string>> csv_rows(const std::string& text, char separator) {
    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> row;
    std::string field;
    bool quoted = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char byte = text[i];
        if (byte == '"') {
            if (quoted && i + 1 < text.size() && text[i + 1] == '"') {
                field += '"';
                ++i;
            } else {
                quoted = !quoted;
            }
        } else if (!quoted && (byte == separator || byte == '\n' || byte == '\r')) {
            row.push_back(util::trim(field));
            field.clear();
            if (byte != separator) {
                if (byte == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
                rows.push_back(std::move(row));
                row.clear();
            }
        } else {
            field += byte;
        }
    }
    require(!quoted, "malformed quoted CSV result", "PV004");
    if (!field.empty() || !row.empty()) {
        row.push_back(util::trim(field));
        rows.push_back(std::move(row));
    }
    return rows;
}

Json text_metrics(const std::string& text, const Json& mapping) {
    const auto options = std::regex::ECMAScript | std::regex::icase;
    const auto reject = mapping.get_string("reject");
    require(reject.empty() || !std::regex_search(text, std::regex(reject, options)),
            "solver or report indicated failure", "PV004");
    const auto complete = mapping.get_string("complete");
    require(!complete.empty() && std::regex_search(text, std::regex(complete, options)),
            "completion marker missing from result", "PV004");

    Json metrics = Json::object();
    for (const auto& [name, pattern] : mapping["fields"].fields()) {
        std::smatch match;
        if (std::regex_search(text, match, std::regex(pattern.as_string(), options)) &&
            match.size() > 1) {
            metrics[name] = number(match[1].str());
        }
    }
    for (const auto& [name, pattern_text] : mapping["sumFields"].fields()) {
        const std::regex pattern(pattern_text.as_string(), options);
        double sum = 0;
        bool found = false;
        for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) {
            if (it->size() < 2) continue;
            sum += number((*it)[1].str());
            found = true;
        }
        if (found) metrics[name] = sum;
    }
    for (const auto& [name, pattern_text] : mapping["countFields"].fields()) {
        const std::regex pattern(pattern_text.as_string(), options);
        const auto count = std::distance(std::sregex_iterator(text.begin(), text.end(), pattern),
                                         std::sregex_iterator());
        if (count && !metrics.contains(name)) metrics[name] = static_cast<long long>(count);
    }
    for (const auto& [name, pattern] : mapping["zeroFields"].fields()) {
        if (!metrics.contains(name) && std::regex_search(text, std::regex(pattern.as_string(), options)))
            metrics[name] = 0;
    }
    const auto measurement = mapping.get_string("measurements");
    if (!measurement.empty()) {
        const std::regex pattern(measurement, options);
        for (std::sregex_iterator it(text.begin(), text.end(), pattern), end; it != end; ++it) {
            const auto& match = *it;
            if (match.size() < 3) continue;
            const auto key = util::lower(match[1].str());
            const auto value = number(match[2].str());
            require(!metrics.contains(key) || metrics[key].as_number() == value,
                    "multiple different results for measurement: " + key, "PV004");
            metrics[key] = value;
        }
    }
    return metrics;
}

Json csv_metrics(const std::string& text, const Json& mapping) {
    const auto separator = mapping.get_string("separator", ",");
    require(separator.size() == 1, "invalid CSV separator", "PV004");
    const auto rows = csv_rows(text, separator.front());
    require(rows.size() >= 2, "CSV result has no data rows", "PV004");
    Json metrics = Json::object();
    for (const auto& [name, spec] : mapping["columns"].fields()) {
        const auto pattern = std::regex(spec.get_string("header"), std::regex::icase);
        const auto aggregate = spec.get_string("aggregate", "max");
        std::size_t column = 0;
        while (column < rows.front().size() && !std::regex_match(rows.front()[column], pattern))
            ++column;
        if (column == rows.front().size()) continue;
        bool any = false;
        double result = 0;
        for (std::size_t row = 1; row < rows.size(); ++row) {
            if (rows[row].size() == 1 && rows[row].front().empty()) continue;
            require(column < rows[row].size() && !rows[row][column].empty(),
                    "missing data in CSV column " + rows.front()[column], "PV004");
            double value = number(rows[row][column]);
            if (aggregate == "maxAbs") value = std::abs(value);
            if (!any || (aggregate == "min" ? value < result : value > result)) result = value;
            any = true;
        }
        if (any) metrics[name] = result;
    }
    return metrics;
}

std::string report_text(const fs::path& file) {
    auto text = util::read_file(file);
    if (util::starts_with(text, "\xef\xbb\xbf")) return text.substr(3);
#ifdef _WIN32
    if (text.empty()) return text;
    std::wstring wide;
    const bool little = util::starts_with(text, "\xff\xfe");
    const bool big = util::starts_with(text, "\xfe\xff");
    if (little || big) {
        require(text.size() % 2 == 0, "invalid UTF-16 report length", "PV004");
        for (std::size_t i = 2; i < text.size(); i += 2) {
            const auto lo = static_cast<unsigned char>(text[i + (big ? 1 : 0)]);
            const auto hi = static_cast<unsigned char>(text[i + (big ? 0 : 1)]);
            wide.push_back(static_cast<wchar_t>(lo | (hi << 8)));
        }
    } else {
        const auto size = static_cast<int>(text.size());
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0))
            return text;
        const auto length = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS,
                                                text.data(), size, nullptr, 0);
        require(length > 0, "unrecognized report encoding", "PV004");
        wide.resize(length);
        MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, text.data(), size, wide.data(), length);
    }
    if (wide.empty()) return {};
    const auto size = static_cast<int>(wide.size());
    const auto length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), size,
                                            nullptr, 0, nullptr, nullptr);
    require(length > 0, "invalid Unicode report encoding", "PV004");
    text.resize(length);
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), size, text.data(), length,
                        nullptr, nullptr);
#endif
    return text;
}

Json effective_limits(const VerificationCase& job, const Json& recipe, const std::string& name) {
    Json limits = recipe.get_object("defaultLimits");
    const Json job_limits = job.data.get_object("limits");
    const Json& additions = job_limits[name];
    require(additions.is_null() || additions.is_object(), "limits for " + name + " must be an object");
    for (const auto& [metric, bounds] : additions.fields()) {
        limits[metric] = bounds;
    }
    return limits;
}

Json stage_inputs(const VerificationCase& job, const Json& recipe, const std::string& check,
                  const fs::path& work, const fs::path& output, const fs::path& run_dir) {
    Json values = Json::object();
    values["work"] = util::path_to_utf8(work);
    values["output"] = util::path_to_utf8(output);
    values["report"] = util::path_to_utf8(output / recipe.get_string("rawFile"));
    const Json settings = job.data.get_object("settings").get_object(check);

    fs::path project_root;
    if (recipe.get_bool("stageCapture")) {
        const auto capture = job.data.get_string("captureProject");
        require(!capture.empty(), "captureProject is required");
        const auto source = relative_to(job.file.parent_path(), capture);
        require(fs::is_regular_file(source) && util::lower(util::path_to_utf8(source.extension())) == ".opj",
                "Capture project must be a readable .opj");
        project_root = relative_to(job.file.parent_path(),
                                   job.data.get_string("projectRoot", util::path_to_utf8(source.parent_path())));
        require(contained(project_root, source), "projectRoot must contain the .opj");
        const auto copy = work / "project";
        fs::create_directories(copy);
        for (fs::recursive_directory_iterator item(project_root), last; item != last; ++item) {
            const auto& entry = *item;
            const bool directory = entry.is_directory();
            if (directory && (fs::equivalent(entry.path(), output) ||
                              (!run_dir.empty() && fs::equivalent(entry.path(), run_dir)))) {
                item.disable_recursion_pending();
                continue;
            }
            const auto target = copy / entry.path().lexically_relative(project_root);
            require(!entry.is_symlink() && contained(project_root, fs::weakly_canonical(entry.path())),
                    "project contains a link outside its root: " + util::path_to_utf8(entry.path()));
            if (directory) fs::create_directories(target);
            const auto extension = util::lower(util::path_to_utf8(entry.path().extension()));
            if (entry.is_regular_file() && extension != ".lck" && extension != ".dsnlck" &&
                extension != ".opjlck" && extension != ".brdlck") {
                fs::copy_file(entry.path(), target);
                fs::permissions(target, fs::perms::owner_write, fs::perm_options::add);
            }
        }
        values["captureProject"] = util::path_to_utf8(copy / source.lexically_relative(project_root));
        values["captureName"] = regex_literal(util::path_to_utf8(source.stem()));
    }

    if (recipe.get_bool("stageBoard")) {
        const auto board = job.data.get_string("board");
        require(!board.empty(), "board is required");
        const auto source = relative_to(job.file.parent_path(), board);
        require(fs::is_regular_file(source) && util::lower(util::path_to_utf8(source.extension())) == ".brd",
                "board must be a readable .brd");
        auto copy = work / source.filename();
        if (recipe.get_bool("linkStagedBoard")) {
            const auto root = work / "project";
            const auto relative = settings.get_string("layoutPath", "allegro/" +
                                                      util::path_to_utf8(source.filename()));
            copy = relative_to(root, relative);
            require(contained(root, copy) && util::lower(util::path_to_utf8(copy.extension())) == ".brd",
                    "linked board must be a .brd inside the staged project");
            fs::create_directories(copy.parent_path());
        }
        fs::copy_file(source, copy, fs::copy_options::overwrite_existing);
        fs::permissions(copy, fs::perms::owner_write, fs::perm_options::add);
        for (const auto& entry : recipe["boardJournals"].elements()) {
            fs::remove(copy.parent_path() / util::u8path(entry.as_string()));
        }
        values["board"] = util::path_to_utf8(copy);
        values["boardName"] = regex_literal(util::path_to_utf8(copy.filename()));
        values["boardPathPattern"] = regex_literal(util::path_to_utf8(copy));
    }
    for (const auto& [name, type] : recipe["inputs"].fields()) {
        const auto value = settings.get_string(name, recipe["inputDefaults"].get_string(name));
        require(!value.empty() && value.find_first_of("\r\n") == std::string::npos,
                "missing or invalid settings." + check + "." + name);
        if (type.as_string() == "file") {
            const auto source = relative_to(job.file.parent_path(), value);
            require(fs::is_regular_file(source), "settings file missing: " + util::path_to_utf8(source));
            const auto target = work / ("setting-" + util::random_hex(3) + util::path_to_utf8(source.extension()));
            fs::copy_file(source, target);
            values[name] = util::path_to_utf8(target);
        } else if (type.as_string() == "projectOutput") {
            const auto root = work / "project";
            const auto target = relative_to(root, value);
            require(contained(root, target) && !fs::is_directory(target),
                    "generated file must be inside the staged project: " + value);
            fs::remove(target);
            values[name] = util::path_to_utf8(target);
            values[name + "Name"] = regex_literal(util::path_to_utf8(target.filename()));
        } else {
            values[name] = value;
            values[name + "Pattern"] = regex_literal(value);
        }
    }
    return values;
}

}  // namespace

VerificationCase load_verification_case(const fs::path& file) {
    require(util::lower(util::path_to_utf8(file.extension())) == ".acverify", "expected an .acverify file");
    VerificationCase job;
    job.file = fs::canonical(file);
    job.data = load_json_file(job.file);
    job.id = job.data.get_string("id");
    require(job.data.get_string("schemaVersion") == "1.0" && !job.id.empty(),
            "case requires schemaVersion 1.0 and a nonempty id");
    std::set<std::string> checks;
    for (const auto& value : job.data["checks"].elements()) {
        require(value.is_string() && !value.as_string().empty() && checks.insert(value.as_string()).second,
                "case contains an invalid or repeated check");
        job.checks.push_back(value.as_string());
    }
    require(!job.checks.empty(), "case has no checks");
    for (const auto* name : {"settings", "limits"}) {
        require(!job.data.contains(name) || job.data[name].is_object(),
                std::string("case ") + name + " must be an object");
    }
    return job;
}

fs::path pack_file(const fs::path& root, const std::string& name) {
    const auto file = util::u8path(name);
    require(!name.empty() && file.is_relative() && !file.has_root_name(), "invalid pack file: " + name);
    const auto absolute = fs::weakly_canonical(root / file);
    require(contained(root, absolute) && fs::is_regular_file(absolute), "pack file not found: " + name);
    return absolute;
}

bool is_verification(const Capability& capability) {
    for (const auto& driver : capability.drivers) {
        if (driver.kind == "desktop" && driver.action == "verification") return true;
    }
    return false;
}

Json load_verification_recipe(const Capability& capability) {
    const auto name = capability.raw.get_string("recipe");
    const Json recipe = load_json_file(pack_file(capability.pack_root, name));
    const auto check = capability.raw.get_string("check");
    require(recipe.get_string("schemaVersion") == "1.0" && !check.empty() &&
                check.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos,
            "invalid verification recipe: " + name);
    require(recipe["steps"].is_array() && !recipe["steps"].empty(), "recipe has no steps: " + name);
    const std::set<std::string> operations = {
        "wait", "absent", "menu", "click", "command", "set", "key", "read", "file", "copy"};
    for (const auto& step : recipe["steps"].elements()) {
        require(step.is_object() && operations.contains(step.get_string("op")) &&
                    step.get_int("timeoutMs", 15000) > 0 && step.get_int("timeoutMs", 15000) <= 3600000,
                "invalid desktop step in " + name);
    }
    for (const auto& [field, kind] : recipe["inputs"].fields()) {
        require(std::regex_match(field, std::regex("[a-zA-Z][a-zA-Z0-9]*")) &&
                    (kind == Json("text") || kind == Json("file") || kind == Json("projectOutput")),
                "invalid recipe input: " + field);
    }
    for (const auto& [field, value] : recipe["inputDefaults"].fields()) {
        require(recipe["inputs"].contains(field) && value.is_string() && !value.as_string().empty(),
                "invalid default for recipe input: " + field);
    }
    for (const auto& driver : capability.drivers) {
        require((driver.kind == "desktop" && driver.action == "verification") ||
                    driver.kind == "mock",
                "verification capabilities require GUI or mock drivers");
    }
    const auto file = util::u8path(recipe.get_string("rawFile"));
    require(artifact_name(file),
            "rawFile must be a distinct filename in " + name);
    for (const auto& entry : recipe["boardJournals"].elements()) {
        const auto journal = util::u8path(entry.as_string());
        require(artifact_name(journal) && journal != file &&
                    util::lower(util::path_to_utf8(journal.extension())) == ".log",
                "board journal must be a distinct .log filename in " + name);
    }
    const auto mapping = recipe.get_object("mapping").get_string("kind");
    require(mapping == "text" || mapping == "csv", "result mapping is missing in " + name);
    return recipe;
}

bool rejected_verdict(const Json& outputs) {
    const auto verdict = outputs.get_string("verdict");
    return verdict == "fail" || verdict == "error";
}

Json assess_verification(const Json& metrics, const Json& limits) {
    require(metrics.is_object() && limits.is_object(), "expected metrics and limits objects", "PV004");
    Json checks = Json::object();
    bool passed = true;
    for (const auto& [name, bounds] : limits.fields()) {
        require(metrics[name].is_number() && std::isfinite(metrics[name].as_number()),
                "configured metric is missing: " + name, "PV004");
        require(bounds.is_object() && !bounds.empty(), "invalid limits for " + name);
        const double actual = metrics[name].as_number();
        bool within = true;
        for (const auto& [kind, bound] : bounds.fields()) {
            require((kind == "min" || kind == "max") && bound.is_number() &&
                        std::isfinite(bound.as_number()), "invalid bound for " + name);
            within = within && (kind == "min" ? actual >= bound.as_number() : actual <= bound.as_number());
        }
        require(!bounds.contains("min") || !bounds.contains("max") ||
                    bounds["min"].as_number() <= bounds["max"].as_number(),
                "min exceeds max for " + name);
        passed = passed && within;
        checks[name] = Json::Object{{"actual", actual}, {"limits", bounds}, {"pass", within}};
    }
    return Json::Object{{"verdict", limits.empty() ? "not_evaluated" : (passed ? "pass" : "fail")},
                        {"metrics", metrics}, {"criteria", checks}};
}

Json parse_verification_metrics(const fs::path& file, const Json& mapping) {
    const auto text = report_text(file);
    return mapping.get_string("kind") == "csv" ? csv_metrics(text, mapping) : text_metrics(text, mapping);
}

DriverResult execute_verification(const DriverRequest& request, AgentClient* agent) {
    DriverResult result;
    auto base = request.args.get_string("out");
    const auto parent = base.empty() ? request.artifactsDir : util::u8path(base);
    const auto check = request.capability->raw.get_string("check");
    fs::path output;
    Json report = Json::object();
    Json prepared;
    Json recipe;
    Json outputs_to_preserve;
    report["check"] = check;
    report["mock"] = request.mock;
    try {
        const auto case_path = util::u8path(request.args.get_string("input"));
        const auto job = load_verification_case(case_path);
        report["caseId"] = job.id;
        report["input"] = util::path_to_utf8(job.file);
        require(std::find(job.checks.begin(), job.checks.end(), check) != job.checks.end(),
                check + " is not enabled for case " + job.id);
        output = fs::absolute(parent / (check + "-" + util::random_hex(5)));
        fs::create_directories(output);
        recipe = load_verification_recipe(*request.capability);
        Json metrics;
        if (request.mock) {
            metrics = recipe.get_object("mockMetrics");
            result.attempts.push_back({"mock", "mock", check, "ok", "simulated measurements", 1, 0, ""});
        } else {
            require(agent && request.appProfile, "desktop agent or app profile is missing", "PV002");
            const DesktopLease exclusive_desktop(request.timeoutMs);
            const auto work = output / "work";
            fs::create_directories(work);
            prepared = stage_inputs(job, recipe, check, work, output, request.runDir);
            outputs_to_preserve = recipe.get_object("inputs");
            report["desktop"] = execute_desktop_recipe(
                [agent](const auto& command, const auto& args, int timeout, Error* error) {
                    return agent->call(command, args, timeout, error);
                }, recipe, *request.appProfile, prepared, output, request.timeoutMs, result,
                request.locators);
            metrics = parse_verification_metrics(util::u8path(prepared.get_string("report")),
                                                 recipe.get_object("mapping"));
        }
        require(!metrics.empty() || recipe.get_bool("allowEmptyMetrics"),
                "report did not contain any recognized measurements", "PV004");
        const auto assessed = assess_verification(metrics, effective_limits(job, recipe, check));
        for (const auto& [name, value] : assessed.fields()) report[name] = value;
    } catch (const AcError& error) {
        report["verdict"] = "error";
        report["error"] = error.info().to_json();
    } catch (const std::exception& error) {
        report["verdict"] = "error";
        report["error"] = Error{"verification", "PV005", error.what()}.to_json();
    }
    if (output.empty()) {
        output = fs::absolute(parent / (check + "-" + util::random_hex(5)));
        fs::create_directories(output);
    }
    if (report.get_string("verdict") == "error") {
        for (const auto& [name, type] : outputs_to_preserve.fields()) {
            if (type.as_string() != "projectOutput") continue;
            const auto raw = util::u8path(prepared.get_string(name));
            std::error_code ec;
            if (!raw.empty() && fs::is_regular_file(raw, ec)) {
                fs::copy_file(raw, output / ("partial-" + name + util::path_to_utf8(raw.extension())),
                              fs::copy_options::skip_existing, ec);
            }
        }
    }
    const auto staged = prepared.get_string("work");
    if (!staged.empty() && request.appProfile) {
        preserve_journals(util::u8path(staged), output, request.appProfile->raw["journals"]);
    }
    const auto board = prepared.get_string("board");
    if (!board.empty()) {
        preserve_journals(util::u8path(board).parent_path(), output, recipe["boardJournals"]);
    }
    Json artifacts = Json::array();
    for (const auto& entry : fs::directory_iterator(output)) {
        if (entry.is_regular_file()) artifacts.push(util::path_to_utf8(entry.path()));
    }
    report["artifacts"] = artifacts;
    const auto report_path = output / "result.json";
    util::atomic_write(report_path, report.dump(2) + "\n");
    result.ok = true;
    result.outputs = report;
    result.outputs["report"] = util::path_to_utf8(report_path);
    result.message = check + ": " + report.get_string("verdict");
    return result;
}

}  // namespace ac
