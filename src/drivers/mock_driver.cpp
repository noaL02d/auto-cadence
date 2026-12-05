#include "ac/drivers.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>

#include "ac/util.hpp"
#include "ac/verification.hpp"

namespace ac {
namespace {

const unsigned char kPngPixel[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D,
    0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
    0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4, 0x89, 0x00, 0x00, 0x00,
    0x0D, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0xFC, 0xCF, 0xC0, 0x50,
    0x0F, 0x00, 0x05, 0x83, 0x02, 0x7F, 0x94, 0x4E, 0x5C, 0x48, 0x00, 0x00,
    0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};

std::string default_extension(const std::string& name, const CapabilityPort& port) {
    if (!port.extensions.empty()) return port.extensions.front();
    if (name == "image" || name == "screenshot") return ".png";
    if (name == "report" || name == "summary") return ".txt";
    if (name == "route") return ".rte";
    if (name == "status") return ".sts";
    if (name == "manifest" || name == "result") return ".json";
    return ".dat";
}

std::string output_path(const DriverRequest& request, const std::string& name,
                        const CapabilityPort& port, std::size_t file_outputs) {
    if (const Json* direct = request.args.find(name)) {
        if (direct->is_string() && !direct->as_string().empty()) return direct->as_string();
    }
    std::string base;
    if (const Json* out = request.args.find("out")) {
        if (out->is_string()) base = out->as_string();
    }
    if (!base.empty()) {
        const fs::path base_path = util::u8path(base);
        if (file_outputs == 1 && !base_path.extension().empty() &&
            base_path.extension() != ".brd" && base_path.extension() != ".dsn") {
            return base;
        }
        return util::path_to_utf8(base_path / (name + default_extension(name, port)));
    }
    return util::path_to_utf8(request.artifactsDir / (name + default_extension(name, port)));
}

Json mock_value(const Capability& capability, const std::string& name, const CapabilityPort& port,
                const DriverRequest& request) {
    if (const Json* override = capability.raw.find("mock")) {
        if (override->is_object() && override->contains(name)) return (*override)[name];
    }
    const std::string& type = port.type;
    if (type == "session") {
        Json session = Json::object();
        session["__session"] = "mock-" + util::random_hex(4);
        session["app"] = capability.app;
        session["state"] = "ready";
        session["title"] = capability.app + " (mock)";
        return session;
    }
    if (type == "number") {
        if (name == "completion") return Json(100.0);
        if (name == "unconnected") return Json(0);
        if (name == "vias") return Json(123);
        if (name == "confidence") return Json(1.0);
        return Json(0);
    }
    if (type == "bool") return Json(true);
    if (type == "list") return Json::array();
    if (type == "map") return Json::object();
    if (type == "string") {
        if (name == "status") return Json("success");
        if (name == "message") return Json("mock result");
        return Json("mock");
    }
    if (type == "directory") {
        std::string path = util::path_to_utf8(request.artifactsDir / name);
        if (const Json* out = request.args.find("out")) {
            if (out->is_string()) path = out->as_string();
        }
        util::ensure_dir(util::u8path(path));
        return Json(path);
    }
    // file / path / image
    std::size_t file_outputs = 0;
    for (const auto& output : capability.outputs) {
        if (output.type == "file" || output.type == "path" || output.type == "image") ++file_outputs;
    }
    const std::string path = output_path(request, name, port, file_outputs);
    const fs::path fs_path = util::u8path(path);
    util::ensure_dir(fs_path.parent_path());
    if (util::ends_with(util::lower(path), ".png")) {
        std::string bytes(reinterpret_cast<const char*>(kPngPixel), sizeof(kPngPixel));
        util::write_file(fs_path, bytes);
    } else if (util::ends_with(util::lower(path), ".json")) {
        Json body = Json::object();
        body["mock"] = true;
        body["capability"] = capability.id;
        body["output"] = name;
        util::write_file(fs_path, body.dump(2) + "\n");
    } else {
        util::write_file(fs_path, "mock artifact for " + capability.id + ":" + name + "\n");
    }
    return Json(path);
}

}  // namespace

DriverProbe MockDriver::probe(const AppProfile*) {
    return DriverProbe{DriverProbe::Status::Available, "in-process mock"};
}

DriverResult MockDriver::execute(const DriverRequest& request) {
    DriverResult result;
    const DriverAttempt start{"mock", "mock", "", "ok", "simulated", 1.0, 0, ""};
    result.attempts.push_back(start);

    if (!request.capability) {
        result.error = Error{"capability", "M001", "mock driver needs a capability manifest"};
        result.message = result.error.message;
        return result;
    }
    const Capability& capability = *request.capability;

    bool fail = false;
    const std::string mock_fail = util::get_env("AC_MOCK_FAIL");
    if (!mock_fail.empty()) {
        fail = mock_fail == "*" || mock_fail == capability.id;
    }
    if (const Json* flag = request.args.find("mock_fail")) {
        if (flag->is_bool() && flag->as_bool()) fail = true;
    }
    if (fail) {
        result.error = Error{"mock", "M002", "mock failure requested for " + capability.id};
        result.message = result.error.message;
        result.attempts.back().status = "failed";
        result.attempts.back().message = result.error.message;
        return result;
    }

    if (is_verification(capability)) return execute_verification(request, nullptr);

    Json outputs = Json::object();
    for (const auto& port : capability.outputs) {
        outputs[port.name] = mock_value(capability, port.name, port, request);
    }
    if (const Json* session = outputs.find("session")) {
        if (session->is_object() && session->contains("__session")) {
            result.sessionId = (*session)["__session"].as_string();
            result.state = "ready";
        }
    }
    if (util::ends_with(capability.id, ".close")) result.state = "closed";

    result.ok = true;
    result.message = "mock execution of " + capability.id;
    result.outputs = std::move(outputs);
    result.confidence = 1.0;
    return result;
}

Json MockDriver::health(const AppProfile*) {
    Json out = Json::object();
    out["driver"] = "mock";
    out["available"] = true;
    return out;
}

}  // namespace ac
