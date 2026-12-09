// ns.hpp — Real Linux Namespaces (Plan 9 per-process /zaiac views) for zaiacfs.
//
// Runs any command (including an interactive `fish` shell, a script, or a local agent) inside an unprivileged Linux
// user + mount (and optionally network) namespace via bubblewrap (`bwrap`), exposing ONLY the chosen subtrees of
// the live zaiacfs mount at `/zaiac` while masking the raw host mountpoint so the child genuinely cannot see
// excluded desktop surfaces (e.g. hiding `locket/`, `clip/`, `ctl`, or `peers/` from untrusted tools or agents).
#pragma once

#include "../helper/json.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace zaiac {

struct NsProfile {
    std::string name;
    std::string about;
    std::vector<std::string> rw;  // entries under /zaiac bound read-write
    std::vector<std::string> ro;  // entries under /zaiac bound read-only
    bool airgap = false;          // Linux --unshare-net
};

inline std::vector<NsProfile> builtinNamespaces() {
    return {
        {
            "full",
            "Complete /zaiac desktop filesystem (read-write, all subsystems)",
            {"README", "ctl", "desktop.md", "preset", "workspace", "plumb", "plumb.log", "plumb.rules",
             "win", "clip", "media", "alerts", "sonar", "peers", "nox", "locket", "strata", "ns"},
            {},
            false,
        },
        {
            "work",
            "Project workspace namespace: full /zaiac except locket and raw ctl",
            {"plumb", "win", "clip", "media", "alerts", "sonar", "peers", "nox", "strata"},
            {"README", "desktop.md", "preset", "workspace", "plumb.log", "plumb.rules", "ns"},
            false,
        },
        {
            "nox",
            "Agent-safe namespace: desktop state, windows, SONAR, STRATA and Plumber (no locket, no clip, no peers, no ctl)",
            {"plumb"},
            {"README", "desktop.md", "preset", "workspace", "win", "sonar", "strata", "plumb.log", "ns"},
            false,
        },
        {
            "minimal",
            "Read-only minimal view: README, desktop.md, preset and workspace only",
            {},
            {"README", "desktop.md", "preset", "workspace", "ns"},
            false,
        },
        {
            "airgap",
            "Network-isolated Linux netns (--unshare-net) with read-only minimal /zaiac view",
            {},
            {"README", "desktop.md", "preset", "workspace", "ns"},
            true,
        },
    };
}

inline const NsProfile* findNamespace(const std::vector<NsProfile>& list, const std::string& name) {
    for (const auto& p : list)
        if (p.name == name) return &p;
    return nullptr;
}

inline std::string namespaceSpecText(const NsProfile& p) {
    js::Value o = js::Value::object();
    o.set("name", p.name);
    o.set("about", p.about);
    o.set("airgap", p.airgap);
    js::Value rw = js::Value::array();
    for (const auto& x : p.rw) rw.push(x);
    js::Value ro = js::Value::array();
    for (const auto& x : p.ro) ro.push(x);
    o.set("rw", rw);
    o.set("ro", ro);
    return js::dump(o) + "\n";
}

inline std::string namespacesIndexText() {
    std::string out;
    for (const auto& p : builtinNamespaces()) {
        out += p.name + "\t" + (p.airgap ? "airgap" : "net") + "\t" + p.about + "\n";
    }
    return out;
}

inline std::vector<std::string> splitComma(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i <= s.size()) {
        size_t j = s.find(',', i);
        std::string item = j == std::string::npos ? s.substr(i) : s.substr(i, j - i);
        while (!item.empty() && item.front() == ' ') item.erase(item.begin());
        while (!item.empty() && item.back() == ' ') item.pop_back();
        if (!item.empty() && item.find('/') == std::string::npos && item != "." && item != "..")
            out.push_back(item);
        if (j == std::string::npos) break;
        i = j + 1;
    }
    return out;
}

inline int runInNamespace(const std::string& mountDir, const std::vector<std::string>& args) {
    auto profiles = builtinNamespaces();
    std::string profileName = "work";
    std::vector<std::string> customRw, customRo;
    std::string workDir;
    std::string ephemeralDir;
    std::vector<std::pair<std::string, std::string>> extraBinds;
    bool forceAirgap = false;
    bool dryRun = false;
    std::vector<std::string> cmd;

    for (size_t i = 0; i < args.size(); i++) {
        const std::string& a = args[i];
        if (a == "--") {
            cmd.assign(args.begin() + static_cast<long>(i + 1), args.end());
            break;
        } else if ((a == "--profile" || a == "-p") && i + 1 < args.size()) {
            profileName = args[++i];
        } else if (a == "--allow" && i + 1 < args.size()) {
            customRw = splitComma(args[++i]);
        } else if (a == "--allow-ro" && i + 1 < args.size()) {
            customRo = splitComma(args[++i]);
        } else if (a == "--work" && i + 1 < args.size()) {
            workDir = args[++i];
        } else if (a == "--ephemeral" && i + 1 < args.size()) {
            ephemeralDir = args[++i];
        } else if (a == "--bind" && i + 1 < args.size()) {
            std::string spec = args[++i];
            size_t c = spec.find(':');
            if (c != std::string::npos) extraBinds.push_back({spec.substr(0, c), spec.substr(c + 1)});
            else extraBinds.push_back({spec, spec});
        } else if (a == "--airgap") {
            forceAirgap = true;
        } else if (a == "--dry-run") {
            dryRun = true;
        } else {
            cmd.assign(args.begin() + static_cast<long>(i), args.end());
            break;
        }
    }

    const NsProfile* prof = findNamespace(profiles, profileName);
    if (!prof) {
        fprintf(stderr, "zaiacfs ns: unknown profile '%s' (available: full, work, nox, minimal, airgap)\n", profileName.c_str());
        return 2;
    }

    if (cmd.empty()) {
        const char* sh = std::getenv("SHELL");
        if (access("/usr/bin/fish", X_OK) == 0) cmd = {"/usr/bin/fish"};
        else cmd = {sh && *sh ? sh : "/bin/sh"};
    }

    std::error_code ec;
    if (!dryRun && !std::filesystem::is_directory(mountDir, ec)) {
        fprintf(stderr, "zaiacfs ns: mount directory '%s' is not mounted (start zaiacfs serve first)\n", mountDir.c_str());
        return 1;
    }

    std::vector<std::string> rw = (!customRw.empty() || !customRo.empty()) ? customRw : prof->rw;
    std::vector<std::string> ro = (!customRw.empty() || !customRo.empty()) ? customRo : prof->ro;
    bool airgap = prof->airgap || forceAirgap;

    std::vector<std::string> argv = {
        "bwrap",
        "--die-with-parent",
    };

    // Build a clean tmpfs `/` (automatic in bwrap when `/` itself is not bound) by replicating top-level host entries.
    // Because `/` is a user-owned tmpfs inside the mount namespace, unprivileged bwrap can create `/zaiac` and `/work`
    // directly at `/` without root.
    if (dryRun) {
        argv.insert(argv.end(), {"--ro-bind", "/usr", "/usr", "--symlink", "usr/bin", "/bin",
                                 "--symlink", "usr/lib", "/lib", "--symlink", "usr/lib", "/lib64",
                                 "--ro-bind", "/etc", "/etc", "--bind", "/tmp", "/tmp", "--bind", "/run", "/run"});
    } else {
        for (const auto& entry : std::filesystem::directory_iterator("/", ec)) {
            std::string name = entry.path().filename().string();
            if (name == "dev" || name == "proc" || name == "zaiac" || name == "work") continue;
            std::string full = "/" + name;
            std::error_code lec;
            auto st = std::filesystem::symlink_status(entry.path(), lec);
            if (lec) continue;
            if (std::filesystem::is_symlink(st)) {
                auto target = std::filesystem::read_symlink(entry.path(), lec);
                if (!lec) {
                    argv.push_back("--symlink");
                    argv.push_back(target.string());
                    argv.push_back(full);
                }
            } else if (std::filesystem::is_directory(st)) {
                bool roTop = (name == "usr" || name == "etc" || name == "opt" || name == "sys" || name == "boot");
                argv.push_back(roTop ? "--ro-bind" : "--bind");
                argv.push_back(full);
                argv.push_back(full);
            }
        }
    }
    argv.insert(argv.end(), {"--dev", "/dev", "--proc", "/proc"});

    if (airgap) argv.push_back("--unshare-net");

    // Mask the unfiltered host mountpoint first so the process cannot bypass /zaiac by reading XDG_RUNTIME_DIR/zaiac.
    // Because bwrap evaluates mounts sequentially from the host filesystem (for source paths) into the new root
    // (for destination paths), we mask mountDir AFTER binding allowed entries from host mountDir into /zaiac.
    argv.push_back("--tmpfs");
    argv.push_back("/zaiac");

    for (const auto& entry : rw) {
        std::string src = mountDir + "/" + entry;
        if (dryRun || std::filesystem::exists(src, ec)) {
            argv.push_back("--bind");
            argv.push_back(src);
            argv.push_back("/zaiac/" + entry);
        }
    }
    for (const auto& entry : ro) {
        std::string src = mountDir + "/" + entry;
        if (dryRun || std::filesystem::exists(src, ec)) {
            argv.push_back("--ro-bind");
            argv.push_back(src);
            argv.push_back("/zaiac/" + entry);
        }
    }

    // Hide the unfiltered host mountpoint inside the child's mount namespace.
    if (mountDir != "/zaiac") {
        argv.push_back("--tmpfs");
        argv.push_back(mountDir);
    }

    if (!workDir.empty()) {
        std::string canon = std::filesystem::weakly_canonical(workDir, ec).string();
        argv.push_back("--bind");
        argv.push_back(canon.empty() ? workDir : canon);
        argv.push_back("/work");
        argv.push_back("--chdir");
        argv.push_back("/work");
    }

    if (!ephemeralDir.empty()) {
        std::string canon = std::filesystem::weakly_canonical(ephemeralDir, ec).string();
        std::string d = canon.empty() ? ephemeralDir : canon;
        argv.push_back("--overlay-src");
        argv.push_back(d);
        argv.push_back("--tmp-overlay");
        argv.push_back(d);
    }

    for (const auto& [s, d] : extraBinds) {
        argv.push_back("--bind");
        argv.push_back(s);
        argv.push_back(d);
    }

    argv.push_back("--setenv"); argv.push_back("ZAIAC_FS"); argv.push_back("/zaiac");
    argv.push_back("--setenv"); argv.push_back("ZAIAC_NS"); argv.push_back(profileName);
    argv.push_back("--");
    for (const auto& c : cmd) argv.push_back(c);

    if (dryRun) {
        for (size_t i = 0; i < argv.size(); i++) {
            if (i) putchar(' ');
            fputs(argv[i].c_str(), stdout);
        }
        putchar('\n');
        return 0;
    }

    std::vector<char*> cargv;
    cargv.reserve(argv.size() + 1);
    for (auto& s : argv) cargv.push_back(const_cast<char*>(s.c_str()));
    cargv.push_back(nullptr);

    execvp("bwrap", cargv.data());
    perror("zaiacfs ns: execvp(bwrap)");
    return 127;
}

}  // namespace zaiac
