#include "ac/verification.hpp"

#include <algorithm>
#include <chrono>
#include <regex>
#include <set>
#include <thread>

#include "ac/registry.hpp"
#include "ac/sha256.hpp"
#include "ac/util.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

namespace ac {
namespace {

using Clock = std::chrono::steady_clock;

class ManagedJob {
public:
    ManagedJob() : name_("Local\\auto-cadence-pcb-" + util::random_hex(12)) {
#ifdef _WIN32
        const auto wide_name = fs::path(name_).wstring();
        handle_ = CreateJobObjectW(nullptr, wide_name.c_str());
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!handle_ || !SetInformationJobObject(handle_, JobObjectExtendedLimitInformation,
                                                 &limits, sizeof(limits))) {
            if (handle_) CloseHandle(handle_);
            throw AcError("desktop", "PV020", "cannot create the managed Cadence process job");
        }
#endif
    }

    ~ManagedJob() {
#ifdef _WIN32
        if (handle_) {
            TerminateJobObject(handle_, 1);
            for (int attempt = 0; attempt < 25; ++attempt) {
                JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
                if (!QueryInformationJobObject(handle_, JobObjectBasicAccountingInformation,
                                               &accounting, sizeof(accounting), nullptr) ||
                    accounting.ActiveProcesses == 0) break;
                Sleep(50);
            }
            CloseHandle(handle_);
        }
#endif
    }

    const std::string& name() const { return name_; }

private:
    std::string name_;
#ifdef _WIN32
    HANDLE handle_ = nullptr;
#endif
};

bool matches(const std::string& text, const std::string& pattern) {
    return pattern.empty() || std::regex_search(text, std::regex(pattern, std::regex::icase));
}

std::string substitute(const std::string& text, const Json& values) {
    static const std::regex field(R"(\$\{([a-zA-Z][a-zA-Z0-9]*)\})");
    std::string out;
    std::size_t cursor = 0;
    for (std::sregex_iterator it(text.begin(), text.end(), field), end; it != end; ++it) {
        const auto& match = *it;
        const auto key = match[1].str();
        if (!values[key].is_string()) throw AcError("pack", "PV021", "unbound recipe field: " + key);
        out.append(text, cursor, match.position() - cursor);
        out += values[key].as_string();
        cursor = match.position() + match.length();
    }
    out.append(text, cursor);
    return out;
}

std::string read_ui_text(const Json& elements) {
    std::string text;
    for (const auto& element : elements.elements()) {
        if (element.get_bool("offscreen")) continue;
        const auto name = element.get_string("name");
        const auto value = element.get_string("value");
        if (name.empty() && value.empty()) continue;
        text += name;
        if (!value.empty() && value != name) text += (name.empty() ? "" : ": ") + value;
        text += '\n';
    }
    return text;
}

class DesktopRecipe {
public:
    DesktopRecipe(const DesktopCall& call, const Json& recipe, const AppProfile& app,
                  const Json& values, const fs::path& output, int timeout_ms,
                  DriverResult& result, const LocatorStore* locators)
        : call_(call), recipe_(recipe), app_(app), values_(values), output_(output),
          end_(Clock::now() + std::chrono::milliseconds(timeout_ms)), result_(result),
          locators_(locators) {}

    Json run() {
        try {
            launch();
            for (const auto& step : recipe_["steps"].elements()) {
                label_ = step.get_string("id", step.get_string("op"));
                const auto start = Clock::now();
                try {
                    execute(step);
                } catch (const AcError& error) {
                    if (!step.get_bool("optional") ||
                        (error.info().code != "PV022" && error.info().code != "PV027")) throw;
                    trace("skipped", start, error.what());
                    continue;
                }
                trace("ok", start, step.get_string("op"));
            }
            if (!file_ready(values_.get_string("report")))
                throw AcError("desktop", "PV026", "no fresh report was produced");
            if (recipe_.get_bool("requireCompanionProduct") && companion_products_.empty())
                throw AcError("license", "PV024", "required companion license could not be verified");
            adopt_viewer();
        } catch (const std::exception& error) {
            trace("failed", Clock::now(), error.what());
            try {
                adopt_viewer();
            } catch (const std::exception&) {
            }
            collect_failure();
            close();
            throw;
        }
        close();
        return Json::Object{{"selectedProduct", launch_.get_string("selectedProduct")},
                            {"licenseVerified", launch_.get_bool("licenseVerified")},
                            {"title", launch_.get_string("title")},
                            {"companionProducts", companion_products_}};
    }

private:
    int remaining(const Clock::time_point deadline) const {
        return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::min(deadline, end_) - Clock::now()).count());
    }

    Json request(const std::string& command, Json args, int timeout_ms, bool own = true) const {
        if (timeout_ms <= 0)
            throw AcError("timeout", "PV022", "desktop recipe timed out at " + label_);
        if (own) args["job"] = job_.name();
        Error error;
        Json value = call_(command, args, timeout_ms, &error);
        if (!error.code.empty()) {
            error.locator = label_;
            throw AcError(std::move(error));
        }
        return value;
    }

    Json companion_baseline(const std::string& key, bool reserve) const {
        const auto companion = app_.executables.get_string(key);
        if (companion.empty()) return Json::object();
        const auto exe = util::path_to_utf8(fs::canonical(util::u8path(util::expand_env(companion))));
        const auto baseline = request("companion-baseline", Json::Object{{"exe", exe}},
                                      std::min(5000, remaining(end_)), false);
        if (!baseline.get_bool("existing") && !baseline.get_string("start").empty())
            return Json::Object{{"exe", exe}, {"start", baseline.get_string("start")}};
        if (reserve)
            throw AcError("desktop", "PV028", "a pre-existing Cadence companion is using this desktop session");
        return Json::object();
    }

    void launch() {
        label_ = "launch";
        const auto probe = request("probe", Json::object(), std::min(5000, remaining(end_)), false);
        if (!probe.get_bool("interactive"))
            throw AcError("desktop", "PV020", "a usable interactive Windows desktop is required");
        if (fs::exists(util::u8path(values_.get_string("report"))))
            throw AcError("desktop", "PV026", "report existed before this solver invocation");
        const auto* window = app_.main_window();
        if (!window) throw AcError("pack", "PV021", "missing app main window profile");
        const auto exe = util::expand_env(app_.executables.get_string("editor"));
        if (exe.empty() || !fs::is_regular_file(util::u8path(exe)))
            throw AcError("environment", "PV023", "cannot resolve Cadence GUI executable: " + exe);
        detached_manager_ = companion_baseline("detachedCompanion", true);
        if (values_.contains("waveformName"))
            detached_viewer_ = companion_baseline("detachedViewer", false);
        Json arguments = Json::array();
        for (const auto& arg : recipe_["launchArgs"].elements()) {
            arguments.push(substitute(arg.as_string(), values_));
        }
        const int timeout = std::min(static_cast<int>(recipe_.get_int("launchTimeoutMs", 45000)),
                                     remaining(end_) - 1000);
        const auto evidence = app_.raw.get_string("licenseEvidence");
        const auto cwd = app_.raw.get_string("launchWorkingDirectory") == "executable"
            ? util::path_to_utf8(util::u8path(exe).parent_path()) : values_.get_string("work");
        launch_ = request("launch", Json::Object{{"exe", exe}, {"cwd", cwd},
                               {"waitTitle", window->titleRegex}, {"args", arguments},
                               {"productDialog", window->productDialog},
                               {"productStrategy", window->productStrategy},
                               {"requiredProduct", app_.raw.get_string("requiredProduct")},
                               {"foregroundProducts", app_.raw.get_bool("foregroundProducts")},
                               {"startupDialog", app_.raw.get_string("startupDialog")},
                               {"startupButton", app_.raw.get_string("startupButton")},
                               {"startupFailureDialog", app_.raw.get_string("startupFailureDialog")},
                               {"licenseEvidence", evidence}, {"timeoutMs", timeout}},
                          timeout + 1000);
        main_ = launch_.get_int("handle");
        if (launch_.get_bool("startupCrash"))
            throw AcError("desktop", "PV029", "Cadence displayed its startup crash dialog");
        const auto product = launch_.get_string("selectedProduct");
        if (!main_ || !launch_.get_bool("licenseVerified") ||
            (!product.empty() && !matches(product, app_.raw.get_string("requiredProduct")))) {
            throw AcError("license", "PV024", "required Cadence product could not be verified" +
                          (product.empty() ? std::string{} : ": " + product));
        }
        if (product.empty()) launch_["selectedProduct"] = launch_.get_string("title");
        trace("ok", Clock::now(), product.empty() ? launch_.get_string("title") : product);
    }

    Json selector(const Json& step) const {
        const auto id = step.get_string("locator");
        Json match = step.get_object("match");
        if (!id.empty()) {
            const auto* locator = locators_ ? locators_->find(id) : nullptr;
            if (!locator) throw AcError("pack", "PV021", "unknown locator: " + id);
            match = locator->match;
        }
        for (auto& [key, value] : match.fields()) {
            if (value.is_string()) value = substitute(value.as_string(), values_);
        }
        return match;
    }

    Json windows(int timeout) const {
        return request("list-windows", Json::object(), timeout);
    }

    void select_companion(const Json& rows, int timeout) {
        const auto dialog = app_.raw.get_string("companionProductDialog");
        if (dialog.empty()) return;
        Json candidates = rows;
        if (!detached_manager_.empty() && !detached_adopted_) {
            auto arguments = detached_manager_;
            arguments["title"] = dialog;
            const auto companion = request("adopt-companion", arguments, timeout);
            if (companion.get_int("handle")) {
                detached_adopted_ = true;
                candidates.push(companion);
                trace("ok", Clock::now(), "a newly started Cadence companion joined the managed job");
            }
        }
        for (const auto& row : candidates.elements()) {
            const auto handle = row.get_int("handle");
            if (!row.get_bool("visible") || !matches(row.get_string("title"), dialog) ||
                selected_dialogs_.contains(handle)) continue;
            const auto name = app_.raw.get_string("requiredCompanionProduct");
            Json response;
            try {
                response = request("select-product", Json::Object{{"hwnd", handle}, {"item", name},
                    {"highest", true}, {"mode", "foreground"}, {"waitMs", 5000}},
                    std::min(15000, remaining(end_)));
            } catch (const AcError& error) {
                throw AcError("license", "PV024", error.what());
            }
            if (response.empty() || !matches(response.elements().front().get_string("name"), name))
                throw AcError("license", "PV024", "required companion license could not be verified");
            selected_dialogs_.insert(handle);
            companion_products_.push(response.elements().front().get_string("name"));
        }
    }

    void adopt_viewer() {
        if (detached_viewer_.empty() || viewer_ || !file_ready(values_.get_string("waveform"))) return;
        auto arguments = detached_viewer_;
        arguments["title"] = substitute(app_.raw.get_string("detachedViewerTitle"), values_);
        const auto deadline = Clock::now() + std::chrono::milliseconds(3500);
        while (Clock::now() < deadline) {
            const auto response = request("adopt-companion", arguments, 2500);
            viewer_ = response.get_int("handle");
            if (viewer_) {
                trace("ok", Clock::now(), "the waveform viewer joined the managed job");
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(180));
        }
    }

    void handle_known_dialogs(const Json& rows, const Json& rules) {
        for (const auto& row : rows.elements()) {
            if (!row.get_bool("visible")) continue;
            const auto hwnd = row.get_int("handle");
            if (!hwnd || handled_dialogs_.contains(hwnd)) continue;
            for (const auto& rule : rules.elements()) {
                const auto title = rule.get_string("title");
                const auto guard = rule.get_string("guard");
                const auto choice = rule.get_string("choice");
                const auto button = rule.get_string("buttonId");
                const auto failure = rule.get_string("error");
                if (title.empty() || guard.empty() || (button.empty() && failure.empty()) ||
                    !matches(row.get_string("title"), title)) continue;
                const auto controls = dump(hwnd, std::min(remaining(end_), 5000));
                const auto contents = read_ui_text(controls);
                if (!matches(contents, guard)) continue;
                if (!failure.empty()) throw AcError("desktop", "PV030", failure);
                if (!choice.empty()) {
                    request("uia-click", Json::Object{{"hwnd", hwnd}, {"name", choice},
                        {"type", "ListItem"}, {"includeOffscreen", true}, {"mode", "foreground"},
                        {"scrollWithin", rule.get_string("listId")}}, std::min(remaining(end_), 5000));
                }
                request("uia-click", Json::Object{{"hwnd", hwnd}, {"id", button},
                    {"type", "Button"}, {"mouse", true}, {"mode", "foreground"}},
                    std::min(remaining(end_), 5000));
                handled_dialogs_.insert(hwnd);
                trace("ok", Clock::now(), "handled an expected dialog in the working copy");
                break;
            }
        }
    }

    long long find_window(const std::string& pattern, const std::string& process, int timeout) {
        if (pattern.empty() && process.empty() && app_.raw.get_string("companionProductDialog").empty() &&
            app_.raw["knownDialogs"].empty() && recipe_["knownDialogs"].empty())
            return main_;
        const auto rows = windows(timeout);
        const auto crash = app_.raw.get_string("startupFailureDialog");
        if (!crash.empty() && label_ == recipe_.get_string("startupRetryStep")) {
            for (const auto& row : rows.elements()) {
                if (row.get_bool("visible") && matches(row.get_string("title"), crash))
                    throw AcError("desktop", "PV029", "Cadence displayed its startup crash dialog");
            }
        }
        select_companion(rows, timeout);
        handle_known_dialogs(rows, app_.raw["knownDialogs"]);
        handle_known_dialogs(rows, recipe_["knownDialogs"]);
        if (pattern.empty() && process.empty()) return main_;
        for (const auto& row : rows.elements()) {
            if (row.get_bool("visible") && matches(row.get_string("title"), pattern) &&
                matches(row.get_string("processName"), process)) return row.get_int("handle");
        }
        return 0;
    }

    Json dump(long long hwnd, int timeout, const std::string& type = "") const {
        return request("uia-dump", Json::Object{{"hwnd", hwnd}, {"max", 4000}, {"type", type}}, timeout);
    }

    bool contains_control(const Json& elements, const Json& match) const {
        for (const auto& item : elements.elements()) {
            if (item.get_bool("offscreen")) continue;
            if (matches(item.get_string("name"), match.get_string("name")) &&
                matches(item.get_string("automationId"), match.get_string("id")) &&
                matches(item.get_string("controlType"), match.get_string("type")) &&
                matches(item.get_string("value"), match.get_string("value")) &&
                (!match.get_bool("enabled") || item.get_bool("enabled")) &&
                (!match.contains("toggle") || match.get_int("toggle") == item.get_int("toggle", -1)))
                return true;
        }
        return false;
    }

    long long await_window(const Json& step, const Json& match, Clock::time_point deadline) {
        const auto pattern = substitute(step.get_string("window"), values_);
        const auto process = step.get_string("process");
        const auto skip_window = substitute(step.get_string("skipWhenWindow"), values_);
        while (remaining(deadline) > 200) {
            try {
                const auto timeout = std::min(remaining(deadline), 5000);
                const auto hwnd = find_window(pattern, process, timeout);
                if (!hwnd && !skip_window.empty() &&
                    find_window(skip_window, process, std::min(remaining(deadline), 5000))) {
                    throw AcError("desktop", "PV027", "the document loaded without this dialog");
                }
                if (step.get_string("op") == "absent" && !hwnd) return main_;
                if (step.get_string("op") != "absent" && hwnd) {
                    const auto guard = substitute(step.get_string("guard"), values_);
                    const auto pending = substitute(step.get_string("blockWhile"), values_);
                    if (match.empty() && guard.empty() && pending.empty()) return hwnd;
                    const auto needed = guard.empty() && pending.empty() ? match.get_string("type") : "";
                    const auto controls = dump(hwnd, std::min(remaining(deadline), 12000), needed);
                    const auto text = read_ui_text(controls);
                    if ((match.empty() || contains_control(controls, match)) &&
                        matches(text, guard) && (pending.empty() || !matches(text, pending))) return hwnd;
                }
            } catch (const AcError& error) {
                if (error.info().code != "D003") throw;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(160));
        }
        Error error{"timeout", "PV022", "expected window or control did not appear: " + label_};
        error.locator = label_;
        throw AcError(std::move(error));
    }

    bool file_ready(const std::string& name) const {
        if (name.empty()) return false;
        const auto path = util::u8path(name);
        std::error_code ec;
        return fs::is_regular_file(path, ec) && fs::file_size(path, ec) > 0 && !ec;
    }

    void await_file(const std::string& name, Clock::time_point deadline, const Json& step) {
        const auto path = util::u8path(name);
        const auto complete = step.get_string("complete");
        const auto reject = step.get_string("reject");
        while (remaining(deadline) > 0) {
            if (!app_.raw.get_string("companionProductDialog").empty()) {
                const int timeout = std::min(remaining(deadline), 3000);
                select_companion(windows(timeout), timeout);
            }
            if (file_ready(name)) {
                std::error_code ec;
                const auto first = fs::last_write_time(path, ec);
                const auto size = fs::file_size(path, ec);
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
                if (!ec && first == fs::last_write_time(path, ec) &&
                    size == fs::file_size(path, ec) && !ec) {
                    if (complete.empty() && reject.empty()) return;
                    const auto text = util::read_file(path);
                    if (matches(text, complete) || (!reject.empty() && matches(text, reject)))
                        return;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(160));
        }
        throw AcError("desktop", "PV026", "fresh output file was not produced: " + name);
    }

    fs::path artifact(const std::string& name) const {
        const auto path = util::u8path(name);
        if (path.empty() || path.has_parent_path() || path.has_root_path() ||
            path == "." || path == ".." || path == "result.json")
            throw AcError("pack", "PV021", "artifact needs a plain filename: " + name);
        const auto destination = output_ / path;
        if (fs::exists(destination))
            throw AcError("desktop", "PV026", "artifact is already present: " + name);
        return destination;
    }

    void execute(const Json& step) {
        const auto op = step.get_string("op");
        const auto deadline = Clock::now() + std::chrono::milliseconds(step.get_int("timeoutMs", 15000));
        if (op == "copy" || op == "file") {
            const auto source = substitute(step.get_string("source"), values_);
            await_file(source, deadline, step);
            if (op == "copy") fs::copy_file(util::u8path(source), artifact(step.get_string("to")));
            return;
        }

        const auto match = selector(step);
        const auto hwnd = await_window(step, match, deadline);
        if (op == "wait" || op == "absent") return;
        Json args = Json::Object{{"hwnd", hwnd}};
        const int timeout = std::min(10000, remaining(deadline));
        if (op == "menu") {
            args["path"] = substitute(step.get_string("path"), values_);
            try {
                request("click-menu", args, timeout);
            } catch (const AcError& error) {
                if (error.info().code != "D004" ||
                    !util::ends_with(error.info().message, "menu item not found")) throw;
                request("press-key", Json::Object{{"hwnd", hwnd}, {"key", 27}},
                        std::min(2500, remaining(deadline)));
                trace("ok", Clock::now(), "retrying the menu after dismissing its popup");
                request("click-menu", args, std::min(10000, remaining(deadline)));
            }
        } else if (op == "click" || op == "command") {
            if (match.empty()) throw AcError("pack", "PV021", "click needs a control locator");
            for (const auto* field : {"id", "name", "type"}) {
                if (match.contains(field)) args[field] = match[field];
            }
            args["mode"] = "foreground";
            args["scrollWithin"] = step.get_string("scrollWithin");
            args["mouse"] = step.get_bool("mouse");
            try {
                request("uia-click", args, timeout);
            } catch (const AcError& error) {
                const auto modal = step.get_string("opens");
                if (modal.empty() || error.info().code != "D003") throw;
                await_window(Json::Object{{"op", "wait"}, {"window", modal}},
                             Json::object(), deadline);
                trace("ok", Clock::now(), "the expected dialog opened during the UIA invocation");
            }
            if (op == "command") {
                const auto text = step.get_string("text");
                if (text.empty() || text.find_first_of("\r\n") != std::string::npos)
                    throw AcError("pack", "PV021", "command must be a single native command");
                request("type", Json::Object{{"hwnd", hwnd}, {"text", text}}, timeout);
                request("press-key", Json::Object{{"hwnd", hwnd}, {"key", 13}}, timeout);
            }
        } else if (op == "set") {
            if (match.get_string("id").empty() && match.get_string("name").empty())
                throw AcError("pack", "PV021", "set needs a control name or id");
            args["id"] = match.get_string("id");
            args["name"] = match.get_string("name");
            args["type"] = match.get_string("type");
            args["text"] = substitute(step.get_string("text"), values_);
            request("uia-set-text", args, timeout);
        } else if (op == "key") {
            args["key"] = step.get_int("key");
            args["modifier"] = step.get_int("modifier");
            request("press-key", args, timeout);
        } else if (op == "read") {
            const auto elements = dump(hwnd, timeout);
            const auto text = read_ui_text(elements);
            if (text.empty()) throw AcError("desktop", "PV025", "no readable result controls");
            const auto destination = artifact(step.get_string("to"));
            util::atomic_write(destination, text);
            util::atomic_write(artifact(step.get_string("to") + ".uia.json"), elements.dump(2) + "\n");
        } else {
            throw AcError("pack", "PV021", "unknown desktop operation: " + op);
        }
    }

    void trace(const std::string& status, Clock::time_point start, const std::string& message) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
        result_.attempts.push_back({"desktop", "desktop", label_, status, message, 1, elapsed.count(), ""});
    }

    void collect_failure() {
        try {
            const auto rows = windows(2000);
            util::atomic_write(output_ / "failure-windows.json", rows.dump(2) + "\n");
            const Json* target = nullptr;
            for (const auto& row : rows.elements()) {
                if (!row.get_bool("visible")) continue;
                if (!target || row.get_bool("foreground")) target = &row;
            }
            if (!target) return;
            const auto hwnd = target->get_int("handle");
            try {
                util::atomic_write(output_ / "failure.uia.json", dump(hwnd, 2400).dump(2) + "\n");
            } catch (const std::exception&) {
            }
            const auto path = output_ / "failure.png";
            request("capture", Json::Object{{"hwnd", hwnd}, {"out", util::path_to_utf8(path)}}, 2500);
            if (!result_.attempts.empty()) result_.attempts.back().screenshotHash = Sha256::hash_file(path);
        } catch (const std::exception&) {
        }
    }

    void close() {
        if (!main_) return;
        label_ = "close";
        try {
            if (viewer_) request("close-window", Json::Object{{"hwnd", viewer_}}, 1400);
            request("close-window", Json::Object{{"hwnd", main_}}, 1400);
            const auto deadline = Clock::now() + std::chrono::seconds(7);
            while (Clock::now() < deadline) {
                bool visible = false;
                const auto rows = windows(1500);
                for (const auto& row : rows.elements()) {
                    if (!row.get_bool("visible")) continue;
                    visible = true;
                    const auto hwnd = row.get_int("handle");
                    if (hwnd == main_) continue;
                    const auto names = read_ui_text(dump(hwnd, 1600));
                    const auto save = "Do you want to save|Save changes to|是否要保存";
                    if (matches(names, save)) {
                        request("uia-click", Json::Object{{"hwnd", hwnd},
                            {"name", "^(?:&?No|否)(?:\\(|$)"}, {"type", "Button"},
                            {"mode", "foreground"}}, 1800);
                    }
                }
                if (!visible) {
                    trace("ok", Clock::now(), "managed application closed");
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            trace("ok", Clock::now(), "remaining managed processes will be stopped with their job");
        } catch (const std::exception& error) {
            trace("failed", Clock::now(), error.what());
        }
        // The job handle terminates any process still alive, even if a save dialog blocks closing.
    }

    const DesktopCall& call_;
    const Json& recipe_;
    const AppProfile& app_;
    const Json& values_;
    fs::path output_;
    Clock::time_point end_;
    DriverResult& result_;
    const LocatorStore* locators_;
    ManagedJob job_;
    Json launch_;
    Json companion_products_ = Json::array();
    std::set<long long> selected_dialogs_;
    std::set<long long> handled_dialogs_;
    Json detached_manager_;
    Json detached_viewer_;
    long long viewer_ = 0;
    bool detached_adopted_ = false;
    long long main_ = 0;
    std::string label_;
};

}  // namespace

DesktopLease::DesktopLease(int timeout_ms) {
#ifdef _WIN32
    mutex_ = CreateMutexW(nullptr, FALSE, L"Local\\auto-cadence-desktop-verification");
    const auto status = mutex_ ? WaitForSingleObject(mutex_, static_cast<DWORD>(std::max(1, timeout_ms)))
                               : WAIT_FAILED;
    if (status != WAIT_OBJECT_0 && status != WAIT_ABANDONED) {
        if (mutex_) CloseHandle(mutex_);
        mutex_ = nullptr;
        throw AcError("desktop", "PV020", "the desktop is unavailable or busy with another validation run");
    }
#else
    (void)timeout_ms;
#endif
}

DesktopLease::~DesktopLease() {
#ifdef _WIN32
    if (mutex_) {
        ReleaseMutex(mutex_);
        CloseHandle(mutex_);
    }
#endif
}

Json execute_desktop_recipe(const DesktopCall& call, const Json& recipe, const AppProfile& app,
                            const Json& values, const fs::path& output, int timeout_ms,
                            DriverResult& result, const LocatorStore* locators) {
    const auto start = Clock::now();
    int attempts = 0;
    for (;;) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
        try {
            DesktopRecipe executor(call, recipe, app, values, output,
                                   timeout_ms - static_cast<int>(elapsed.count()), result, locators);
            return executor.run();
        } catch (const AcError& error) {
            const bool exited = error.info().locator == "launch" &&
                error.info().message.find("process exited before a window appeared") != std::string::npos;
            const bool crashed = error.info().code == "PV029";
            const bool productUnavailable = error.info().code == "PV024" &&
                error.info().message == "required Cadence product could not be verified";
            const bool projectUnavailable = error.info().code == "PV022" &&
                !error.info().locator.empty() && error.info().locator == recipe.get_string("startupRetryStep");
            if (attempts >= app.raw.get_int("startupRetries") ||
                (!exited && !crashed && !productUnavailable && !projectUnavailable))
                throw;
            ++attempts;
            const auto work = values.get_string("work");
            if (recipe.get_bool("stageCapture") && !work.empty()) {
                for (const auto& entry : fs::recursive_directory_iterator(util::u8path(work) / "project")) {
                    const auto ext = util::lower(util::path_to_utf8(entry.path().extension()));
                    if (!entry.is_symlink() && entry.is_regular_file() &&
                        (ext == ".dsnlck" || ext == ".opjlck")) fs::remove(entry.path());
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(700));
        }
    }
}

}  // namespace ac
