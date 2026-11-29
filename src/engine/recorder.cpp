#include "ac/recorder.hpp"

#include <algorithm>

#include "ac/util.hpp"

namespace ac {

RunRecorder::RunRecorder(fs::path runDir, std::string runId)
    : run_dir_(std::move(runDir)), run_id_(std::move(runId)) {
    artifacts_dir_ = run_dir_ / "artifacts";
    util::ensure_dir(run_dir_);
    util::ensure_dir(artifacts_dir_);
}

void RunRecorder::plan(const ExecutionPlan& plan) {
    util::atomic_write(run_dir_ / "plan.json", plan.to_json().dump(2) + "\n");
}

void RunRecorder::event(const std::string& type, const std::string& level,
                        const std::string& message, Json data) {
    Json entry = Json::object();
    entry["ts"] = util::now_iso8601();
    entry["runId"] = run_id_;
    entry["type"] = type;
    entry["level"] = level;
    entry["message"] = message;
    entry["data"] = std::move(data);
    util::append_file(run_dir_ / "events.jsonl", entry.dump(-1) + "\n");
}

void RunRecorder::ui_attempt(const std::string& node, const std::string& capability,
                             const DriverAttempt& attempt) {
    Json entry = Json::object();
    entry["ts"] = util::now_iso8601();
    entry["runId"] = run_id_;
    entry["node"] = node;
    entry["capability"] = capability;
    entry["driver"] = attempt.driver;
    entry["kind"] = attempt.kind;
    if (!attempt.locator.empty()) entry["locator"] = attempt.locator;
    entry["status"] = attempt.status;
    if (!attempt.message.empty()) entry["message"] = attempt.message;
    entry["confidence"] = attempt.confidence;
    entry["durationMs"] = attempt.durationMs;
    if (!attempt.screenshotHash.empty()) entry["screenshotHash"] = attempt.screenshotHash;
    util::append_file(run_dir_ / "ui-trace.jsonl", entry.dump(-1) + "\n");
}

void RunRecorder::session(const Json& snapshot) {
    util::atomic_write(run_dir_ / "session.json", snapshot.dump(2) + "\n");
}

void RunRecorder::complete(const RunSummary& summary) {
    Json out = summary.to_json();
    Json artifact_list = Json::array();
    for (const auto& path : artifacts_) artifact_list.push(Json(path));
    out["artifacts"] = std::move(artifact_list);
    util::atomic_write(run_dir_ / "run.json", out.dump(2) + "\n");
}

void RunRecorder::artifact(const std::string& path) {
    if (path.empty()) return;
    if (std::find(artifacts_.begin(), artifacts_.end(), path) == artifacts_.end()) {
        artifacts_.push_back(path);
    }
}

}  // namespace ac
