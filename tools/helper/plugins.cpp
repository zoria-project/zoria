// plugins.cpp — ReviSH's local plugin packages (services/Plugins.qml). Installing never runs a plugin's code.
//   revish-helper plugins [--root DIR] list | export DIR | verify DIR | restore DIR | install FOLDER | remove ID | check FOLDER
// A package is a folder with plugin.json (id, name, version, author, license, description, entry, apiVersion 1) and
// its QML; the entry must be a .qml file inside the folder; no links and no special files are taken. It is copied
// into a staging folder next to the others, checked again there, then moved into place.
#include "common.hpp"
#include "parts.hpp"

#include <dirent.h>
#include <filesystem>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <regex>
#include <stdexcept>

using namespace helper;

namespace plugins {

static const std::regex ID("[a-z][a-z0-9]*(?:[.-][a-z0-9]+)*");

static std::string real(const std::string& p) {
    char buf[PATH_MAX];
    return realpath(p.c_str(), buf) ? std::string(buf) : p;
}

static void walk(const std::string& dir) {                  // no links, no sockets or devices, anywhere inside
    for (auto& n : listDir(dir)) {
        std::string p = dir + "/" + n;
        struct stat st;
        if (lstat(p.c_str(), &st) != 0) throw std::runtime_error("Cannot read " + n);
        if (S_ISLNK(st.st_mode)) throw std::runtime_error("Symlinks are not supported in plugin packages");
        if (S_ISDIR(st.st_mode)) walk(p);
        else if (!S_ISREG(st.st_mode)) throw std::runtime_error("Plugin contains a special file");
    }
}

static js::Value validate(const std::string& folderIn) {
    std::string folder = real(folderIn);
    std::string manifest = folder + "/plugin.json";
    struct stat st;
    if (stat(manifest.c_str(), &st) != 0) throw std::runtime_error("No plugin.json");
    if (st.st_size > 64 * 1024) throw std::runtime_error("Manifest exceeds 64 KiB");
    bool ok = false;
    js::Value data = js::parse(readFile(manifest), &ok);
    if (!ok || !data.isObj()) throw std::runtime_error("Manifest must be an object");
    for (auto key : {"id", "name", "version", "author", "license", "description", "entry"})
        if (!data[key].isStr() || trim(data[key].s).empty()) throw std::runtime_error(std::string("Missing or invalid ") + key);
    if (!std::regex_match(data["id"].s, ID)) throw std::runtime_error("Invalid plugin id");
    if (!data["apiVersion"].isNum() || data["apiVersion"].n != 1) throw std::runtime_error("Unsupported API version (expected 1)");
    std::string entryRaw = data["entry"].s;
    std::string entry = real(folder + "/" + entryRaw);
    if (entryRaw[0] == '/' || !startsWith(entry, folder + "/")) throw std::runtime_error("Entry must stay inside the plugin directory");
    if (!endsWith(entry, ".qml") || stat(entry.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) throw std::runtime_error("Entry must be an existing QML file");
    walk(folder);
    js::Value out = js::Value::object();
    for (auto key : {"id", "name", "version", "author", "license", "description", "entry"}) out.set(key, data[key]);
    out.set("apiVersion", 1);
    return out.set("path", folder).set("url", "file://" + entry).set("valid", true);
}

static js::Value discover(const std::string& root) {
    js::Value found = js::Value::array();
    auto names = listDir(root);
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        std::string p = root + "/" + n;
        struct stat st;
        if (lstat(p.c_str(), &st) != 0 || n[0] == '.') continue;
        bool link = S_ISLNK(st.st_mode);
        if (!link && !S_ISDIR(st.st_mode)) continue;
        if (link) { struct stat t; if (stat(p.c_str(), &t) != 0 || !S_ISDIR(t.st_mode)) continue; }
        try {
            if (link) throw std::runtime_error("Plugin directory must not be a symlink");
            js::Value item = validate(p);
            if (item["id"].s != n) throw std::runtime_error("Directory name must match plugin id");
            found.push(item);
        } catch (const std::exception& e) {
            js::Value bad = js::Value::object();
            found.push(bad.set("id", n).set("name", n).set("valid", false).set("error", e.what()));
        }
    }
    return found;
}

static bool copyTree(const std::string& from, const std::string& to) {
    if (mkdir(to.c_str(), 0755) != 0) return false;
    for (auto& n : listDir(from)) {
        std::string a = from + "/" + n, b = to + "/" + n;
        struct stat st;
        if (lstat(a.c_str(), &st) != 0) return false;
        if (S_ISDIR(st.st_mode)) { if (!copyTree(a, b)) return false; }
        else if (S_ISREG(st.st_mode)) {
            std::string data;
            if (!readFile(a, data) || !writeFileAtomic(b, data)) return false;
            chmod(b.c_str(), st.st_mode & 0755);
        } else return false;
    }
    return true;
}

static void removeTree(const std::string& p) {
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) { for (auto& n : listDir(p)) removeTree(p + "/" + n); rmdir(p.c_str()); }
    else unlink(p.c_str());
}

static std::string install(const std::string& source, const std::string& root) {
    js::Value data = validate(source);
    makeDirs(root);
    std::string id = data["id"].s, target = root + "/" + id;
    struct stat st;
    if (lstat(target.c_str(), &st) == 0) throw std::runtime_error("Plugin already installed; disable and remove it before installing another version");
    std::string tmpl = root + "/.install-XXXXXX";
    std::vector<char> buf(tmpl.begin(), tmpl.end());
    buf.push_back('\0');
    if (!mkdtemp(buf.data())) throw std::runtime_error("Cannot stage the plugin");
    std::string staging = std::string(buf.data()) + "/" + id;
    try {
        if (!copyTree(real(source), staging)) throw std::runtime_error("Cannot copy the plugin");
        validate(staging);
        if (rename(staging.c_str(), target.c_str()) != 0) throw std::runtime_error("Cannot move the plugin into place");
    } catch (...) { removeTree(buf.data()); throw; }
    removeTree(buf.data());
    return "Installed " + data["name"].s + "; enable it in Settings → Plugins.";
}

namespace fs = std::filesystem;

// A portable directory, with a reproducible lock file independent of the host paths.
// Hash the entire package, including assets and hidden files, not just its QML entry.
static js::Value revision(const std::string& folder, const std::string& id) {
    auto data = validate(folder);
    if (data["id"].s != id) throw std::runtime_error("Mismatched plugin id: " + id);
    std::vector<std::string> paths;
    for (auto& f : fs::recursive_directory_iterator(folder))
        if (!f.is_directory()) paths.push_back(f.path().lexically_relative(folder).string());
    std::sort(paths.begin(), paths.end());
    js::Value hashes = js::Value::object();
    for (auto& path : paths) {
        int status = -1;
        auto out = run({"sha256sum", "--zero", "--", folder + "/" + path}, 30000, &status);
        if (status || out.size() < 65 || out[64] != ' ') throw std::runtime_error("Cannot hash " + id + "/" + path);
        hashes.set(path, out.substr(0, 64));
    }
    return js::Value::object().set("id", id).set("version", data["version"]).set("sha256", hashes);
}

struct Stage {
    std::string path;
    explicit Stage(const std::string& parent) : path(parent + "/.plugins-XXXXXX") {
        if (!mkdtemp(path.data())) throw std::runtime_error("Cannot stage plugin packages");
    }
    ~Stage() { if (!path.empty()) removeTree(path); }
};

static void publish(const std::string& from, const std::string& to) {
    if (renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE))
        throw std::runtime_error("Cannot publish without overwriting: " + to);
}

static void registry(const std::string& action, const std::string& root, const std::string& input) {
    const bool exporting = action == "export";
    if (input.empty()) throw std::runtime_error("Missing registry path");
    auto destination = fs::absolute(input);
    if (!destination.has_filename()) destination = destination.parent_path();
    const auto dir = destination.string();
    const std::string packages = dir + "/packages";
    const std::string source = exporting ? root : packages;
    if (fs::is_symlink(source) || !fs::is_directory(source)) throw std::runtime_error("No plugin directory: " + source);
    auto parent = destination.parent_path();
    if (exporting && fs::exists(dir)) throw std::runtime_error("Choose a new export directory");
    auto stagingParent = exporting ? parent : action == "restore" ? fs::absolute(root) : fs::temp_directory_path();
    auto relative = fs::weakly_canonical(stagingParent).lexically_relative(fs::canonical(source));
    if (relative.empty() || *relative.begin() != "..") throw std::runtime_error("Destination inside source");
    if (action == "restore") makeDirs(root);
    Stage stage(stagingParent.string());
    auto staged = stage.path + "/packages";
    fs::create_directory(staged);
    std::vector<std::string> ids;
    for (auto& entry : fs::directory_iterator(source)) {
        auto id = entry.path().filename().string();
        if (exporting && (id.front() == '.' || fs::is_regular_file(entry.symlink_status()))) continue;
        if (!std::regex_match(id, ID) || !fs::is_directory(entry.symlink_status()))
            throw std::runtime_error("Invalid package directory: " + id);
        ids.push_back(id);
    }
    if (ids.empty()) throw std::runtime_error("No plugins to export or restore");
    std::sort(ids.begin(), ids.end());
    auto records = js::Value::array();
    std::vector<std::string> missing;
    for (auto& id : ids) {
        const auto src = source + "/" + id, copy = staged + "/" + id;
        if (!copyTree(src, copy)) throw std::runtime_error("Cannot copy package: " + id);
        auto record = revision(copy, id);
        if (exporting && js::dump(record) != js::dump(revision(src, id)))
            throw std::runtime_error("Package changed during export: " + id);
        records.push(record);
        if (action != "restore") continue;
        auto target = root + "/" + id;
        auto status = fs::symlink_status(target);
        if (!fs::exists(status)) missing.push_back(id);
        else if (!fs::is_directory(status) || js::dump(revision(target, id)) != js::dump(record))
            throw std::runtime_error("Installed plugin differs: " + id + ". No packages restored.");
    }
    auto lock = js::dump(js::Value::object().set("format", 1).set("plugins", records)) + "\n";
    if (exporting) {
        if (!writeFileAtomic(stage.path + "/plugins.lock.json", lock)) throw std::runtime_error("Cannot write plugin lock");
        publish(stage.path, dir);
        stage.path.clear();
        printf("Exported %zu plugins.\n", ids.size());
        return;
    }
    auto file = dir + "/plugins.lock.json";
    if (!fs::is_regular_file(fs::symlink_status(file)) || fs::file_size(file) != lock.size() || readFile(file) != lock)
        throw std::runtime_error("Package set does not match plugins.lock.json");
    if (action == "verify") {
        printf("Verified %zu plugins.\n", ids.size());
        return;
    }
    size_t installed = 0;
    try {
        for (auto& id : missing) {
            publish(staged + "/" + id, root + "/" + id);
            ++installed;
        }
    } catch (...) {
        while (installed) {
            auto& id = missing[--installed];
            rename((root + "/" + id).c_str(), (staged + "/" + id).c_str());
        }
        throw;
    }
    printf("Restored %zu plugins, %zu already identical. Enable trusted plugins in TUNER.\n", installed, ids.size() - installed);
}

int main(const std::vector<std::string>& argsIn) {
    std::vector<std::string> args = argsIn;
    std::string root = env("XDG_DATA_HOME", env("HOME") + "/.local/share") + "/revish/plugins";
    if (args.size() >= 2 && args[0] == "--root") { root = args[1]; args.erase(args.begin(), args.begin() + 2); }
    try {
        if (args.size() == 2 && (args[0] == "export" || args[0] == "verify" || args[0] == "restore")) {
            registry(args[0], root, args[1]);
            return 0;
        }
        if (args.size() == 1 && args[0] == "list") { printf("%s\n", js::dump(discover(root)).c_str()); return 0; }
        if (args.size() == 2 && args[0] == "install") { printf("%s\n", install(args[1], root).c_str()); return 0; }
        if (args.size() == 2 && args[0] == "check") { printf("%s\n", js::dump(validate(args[1])).c_str()); return 0; }
        if (args.size() == 2 && args[0] == "remove") {
            if (!std::regex_match(args[1], ID)) throw std::runtime_error("Invalid plugin id");
            std::string target = root + "/" + args[1];
            struct stat st;
            if (lstat(target.c_str(), &st) != 0) throw std::runtime_error("No such plugin: " + args[1]);
            if (S_ISLNK(st.st_mode)) throw std::runtime_error("Refusing a symlink");
            removeTree(target);
            printf("Removed %s\n", args[1].c_str());
            return 0;
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: revish-helper plugins [--root DIR] list | export DIR | verify DIR | restore DIR | install FOLDER | remove ID\n");
    return 2;
}

}  // namespace plugins
