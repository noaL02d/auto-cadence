#include "ac/init_service.hpp"

#include <system_error>
#include <vector>

#include "ac/ast.hpp"
#include "ac/error.hpp"
#include "ac/formatter.hpp"
#include "ac/json_io.hpp"
#include "ac/model.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

std::string rel_name(const std::filesystem::path& path) {
    return util::path_to_utf8(path.filename());
}

std::filesystem::path find_pack_root() {
    std::vector<std::filesystem::path> candidates;
    const std::string env = util::get_env("AC_PACK_ROOT");
    if (!env.empty()) candidates.push_back(util::u8path(env));
    const std::filesystem::path exe_dir = util::executable_path().parent_path();
    candidates.push_back(exe_dir / "share" / "auto-cadence");
    candidates.push_back(exe_dir / ".." / "share" / "auto-cadence");
    candidates.push_back(exe_dir / ".." / "..");
    candidates.push_back(exe_dir / ".." / ".." / "..");
    candidates.push_back(std::filesystem::current_path());
    std::error_code ec;
    for (auto& candidate : candidates) {
        if (!candidate.empty() &&
            std::filesystem::is_directory(candidate / "capabilities", ec)) {
            return std::filesystem::weakly_canonical(candidate, ec);
        }
    }
    return {};
}

void copy_tree(const std::filesystem::path& source, const std::filesystem::path& target,
               std::vector<std::string>& copied) {
    std::error_code ec;
    if (!std::filesystem::is_directory(source, ec)) return;
    if (std::filesystem::weakly_canonical(source, ec) ==
        std::filesystem::weakly_canonical(target, ec)) {
        return;
    }
    std::size_t files = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(source, ec)) {
        const auto relative = std::filesystem::relative(entry.path(), source, ec);
        if (relative.empty()) continue;
        const std::filesystem::path destination = target / relative;
        if (entry.is_directory(ec)) {
            util::ensure_dir(destination);
        } else if (entry.is_regular_file(ec)) {
            util::ensure_dir(destination.parent_path());
            std::filesystem::copy_file(entry.path(), destination,
                                       std::filesystem::copy_options::overwrite_existing, ec);
            if (!ec) ++files;
        }
    }
    if (files > 0) {
        copied.push_back(rel_name(source) + " (" + std::to_string(files) + " files)");
    }
}

void write_hello_workflow(const std::filesystem::path& workflows_dir) {
    WorkflowDoc doc;
    doc.schemaVersion = "2.0";
    doc.uid = util::random_hex(16);
    doc.id = "hello";
    doc.name = "Hello auto-cadence";
    doc.version = "1.0.0";
    Node emit;
    emit.kind = NodeKind::Emit;
    emit.value = Expr::string_lit("hello from auto-cadence");
    doc.body.push_back(emit);

    const auto directory = workflows_dir / "hello";
    util::ensure_dir(directory);
    util::atomic_write(directory / "workflow.json", workflow_to_json(doc).dump(2) + "\n");
    util::atomic_write(directory / "workflow.cflow", format_workflow(doc));
}

void copy_template_workflow(const std::filesystem::path& pack_root,
                            const std::filesystem::path& workflows_dir,
                            const std::string& workflow_id, std::vector<std::string>& copied) {
    std::error_code ec;
    const auto source = pack_root / "workflows" / workflow_id;
    if (!pack_root.empty() && std::filesystem::is_directory(source, ec)) {
        copy_tree(source, workflows_dir / workflow_id, copied);
        return;
    }
    write_hello_workflow(workflows_dir);
}

}  // namespace

Json init_workspace(const std::filesystem::path& directory, bool force,
                    const std::string& template_name, bool no_packs) {
    std::error_code ec;
    const std::filesystem::path home =
        directory.empty() ? std::filesystem::current_path(ec) : directory;
    if (std::filesystem::exists(home, ec) && !std::filesystem::is_empty(home, ec) && !force) {
        throw AcError("usage", "I001",
                      "directory is not empty: " + util::path_to_utf8(home) + " (use --force)");
    }
    util::ensure_dir(home);
    util::ensure_dir(home / "workflows");
    util::ensure_dir(home / "runs");

    Json created = Json::array();
    const auto config_path = home / "config.json";
    if (!std::filesystem::exists(config_path, ec) || force) {
        Config config;
        util::atomic_write(config_path, config.to_json().dump(2) + "\n");
        created.push(Json("config.json"));
    }
    const auto gitignore = home / ".gitignore";
    if (!std::filesystem::exists(gitignore, ec) || force) {
        util::atomic_write(gitignore,
                           "runs/\n.test-runs/\nbuild/\nconfig.json\n.ac_history\n.ac-state.json\n*.log\n");
        created.push(Json(".gitignore"));
    }

    Json packs = Json::array();
    const std::filesystem::path pack_root = find_pack_root();
    if (!no_packs && !pack_root.empty()) {
        std::vector<std::string> copied;
        copy_tree(pack_root / "capabilities", home / "capabilities", copied);
        copy_tree(pack_root / "apps", home / "apps", copied);
        copy_tree(pack_root / "schemas", home / "schemas", copied);
        copy_tree(pack_root / "strategies", home / "strategies", copied);
        copy_tree(pack_root / "packs", home / "packs", copied);
        for (const auto& item : copied) packs.push(Json(item));
    }

    const std::string chosen = template_name.empty() ? "minimal" : template_name;
    if (chosen != "minimal" && chosen != "allegro" && chosen != "router") {
        throw AcError("usage", "I002", "unknown template: " + chosen);
    }
    if (chosen == "minimal") {
        write_hello_workflow(home / "workflows");
        created.push(Json("workflows/hello"));
    } else {
        std::vector<std::string> copied;
        std::string id = chosen == "allegro" ? "allegro-open-close" : "router-autoroute";
        if (chosen == "router" && !pack_root.empty() &&
            !std::filesystem::is_directory(pack_root / "workflows" / id, ec) &&
            std::filesystem::is_directory(pack_root / "workflows" / "default-router", ec)) {
            id = "default-router";
        }
        copy_template_workflow(pack_root, home / "workflows", id, copied);
        created.push(Json("workflows/" + (copied.empty() ? std::string("hello") : id)));
    }

    Json out = Json::object();
    out["home"] = util::path_to_utf8(home);
    out["created"] = std::move(created);
    out["packs"] = std::move(packs);
    out["template"] = chosen;
    out["packsFound"] = !pack_root.empty();
    return out;
}

}  // namespace ac
