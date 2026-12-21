// WIRES: local, declarative desktop rules. No command strings or background service.
#pragma once
#include "ninep.hpp"
#include <chrono>
#include <fstream>
#include <set>
#include <map>

namespace wires {
using ninep::Error;
using std::string;
using Clock = std::chrono::steady_clock;

struct Rule {
    string id, topic, key, value, path, command, workspace, preset;
    Clock::time_point next{};
    bool paused = false;
    long long sent = 0, throttled = 0, missingPanel = 0;
};

inline void fields(const js::Value& obj, std::initializer_list<string> allowed) {
    if (!obj.isObj()) throw Error("expected a JSON object");
    for (auto& pair : obj.o)
        if (std::find(allowed.begin(), allowed.end(), pair.first) == allowed.end())
            throw Error("unknown field: " + pair.first);
}
inline string text(const js::Value& obj, const string& key, bool optional = false, size_t most = 128) {
    if (optional && !obj.has(key)) return "";
    auto value = obj[key].str();
    if (value.empty() || value.size() > most || value.find_first_of("\r\n") != string::npos)
        throw Error("expected a non-empty string for " + key);
    return value;
}

inline string readRules(const string& path) {
    std::ifstream in(path);
    if (!in) throw Error("cannot open rules: " + path);
    string bytes(65537, 0);
    in.read(bytes.data(), bytes.size());
    bytes.resize(in.gcount());
    if (in.bad() || bytes.size() > 65536) throw Error("cannot read rules (64 KiB maximum)");
    return bytes;
}

// Things that happen at a moment, told by the shell ({"cmd":"happened"}); the other topics are states that change.
inline bool moment(const string& topic, const string& value) {
    if (topic == "job" || topic == "download") return value == "done" || value == "failed";
    if (topic == "build") return value == "ended";
    return topic == "shot" && value == "text";
}
// What only this session's rules may do, never a rule sent over 9P (zoria wires run and test): the shell's own commands,
// a question to NOX, and a command of the patchbay. That one is not in the rule: the shell runs the command it keeps for
// the cable with this rule's id, so a rule written to wires/ctl cannot bring one.
inline bool localAction(const string& path) { return path == "ctl" || path == "nox/ask" || path == "jobs/run"; }
inline void validateLocal(const string& path, const string& value) {
    if (path == "jobs/run" && value != "cable") throw Error("jobs/run takes only: cable");
    if (path != "ctl") return;
    const auto sp = value.find(' ');
    const auto verb = value.substr(0, sp), rest = sp == string::npos ? "" : value.substr(sp + 1);
    if (verb == "lock" ? !rest.empty() : (verb != "notify" && verb != "preset") || rest.empty())
        throw Error("expected notify TEXT, preset NAME or lock");
}

inline std::vector<Rule> parse(const string& bytes) {
    if (bytes.size() > 65536) throw Error("rules exceed 64 KiB");
    bool ok = false;
    auto config = js::parse(bytes, &ok);
    if (!ok) throw Error("invalid rules JSON");
    fields(config, {"version", "rules"});
    const auto& list = config["rules"];
    if (config["version"].num() != 1 || !list.isArr() || list.a.empty() || list.a.size() > 64)
        throw Error("expected version 1 and 1..64 rules");
    std::vector<Rule> rules;
    std::set<string> names;
    std::map<string, std::vector<string>> edges;
    for (auto& row : list.a) {
        fields(row, {"id", "on", "when", "action"});
        Rule r;
        r.id = text(row, "id");
        if (!ninep::identifier(r.id) || !names.insert(r.id).second) throw Error("invalid or duplicate rule id: " + r.id);
        const auto& trigger = row["on"];
        fields(trigger, {"topic", "key", "value"});
        r.topic = text(trigger, "topic");
        r.key = text(trigger, "key", true);
        r.value = text(trigger, "value", true);
        if (r.topic != "workspace" && r.topic != "preset" && r.topic != "focus" &&
            r.topic != "panel" && r.topic != "sonar" && r.topic != "audio" && r.topic != "timer" && r.topic != "tasks" &&
            r.topic != "job" && r.topic != "download" && r.topic != "build" && r.topic != "shot")
            throw Error("unknown topic: " + r.topic);
        if (r.topic == "panel") {
            if (!ninep::identifier(r.key)) throw Error("panel events need a key");
            if (!r.value.empty() && r.value != "open" && r.value != "closed") throw Error("expected open or closed");
        } else if (r.topic == "focus") {                 // key: the application in front (its id); the event says only the window
            if (!r.key.empty() && !r.value.empty()) throw Error("focus takes a key (the application) or a value (the window)");
        } else if (!r.key.empty()) throw Error("only panel and focus events use key");
        if ((r.topic == "job" || r.topic == "download" || r.topic == "build" || r.topic == "shot") && !r.value.empty() && !moment(r.topic, r.value))
            throw Error("unknown value for " + r.topic + ": " + r.value);
        if (r.topic == "workspace" && !r.value.empty()) ninep::validateAction("workspace", r.value);
        if (r.topic == "sonar" && !r.value.empty() && r.value != "on" && r.value != "off")
            throw Error("expected sonar on or off");
        if (r.topic == "audio" && !r.value.empty() && r.value != "muted" && r.value != "unmuted")
            throw Error("expected audio muted or unmuted");
        if (r.topic == "timer" && !r.value.empty() && r.value != "active" && r.value != "idle" && r.value != "done")
            throw Error("expected timer active, idle or done");
        if (r.topic == "tasks" && !r.value.empty() && (r.value.size() > 4 || r.value.find_first_not_of("0123456789") != string::npos))
            throw Error("expected the number of open tasks");
        if (row.has("when")) {
            const auto& when = row["when"];
            fields(when, {"workspace", "preset"});
            r.workspace = text(when, "workspace", true);
            r.preset = text(when, "preset", true);
            if (!r.workspace.empty()) ninep::validateAction("workspace", r.workspace);
        }
        const auto& action = row["action"];
        fields(action, {"path", "value"});
        r.path = text(action, "path");
        r.command = text(action, "value", false, localAction(r.path) ? 600 : 128);      // a notice's or a question's words
        if (localAction(r.path)) validateLocal(r.path, r.command);
        else ninep::validateAction(r.path, r.command);
        // Reject direct and transitive feedback, even if conditions differ.
        auto from = r.topic == "panel" ? "panels/" + r.key + "/ctl" : r.topic == "audio" ? "audio/ctl" : r.topic;
        edges[from].push_back(r.path == "ctl" && r.command.rfind("preset ", 0) == 0 ? "preset" : r.path);
        rules.push_back(r);
    }
    std::set<string> active, complete;
    std::function<void(const string&)> visit = [&](const string& node) {
        if (complete.count(node)) return;
        if (!active.insert(node).second) throw Error("rule cycle at " + node);
        auto it = edges.find(node);
        if (it != edges.end()) for (const auto& dest : it->second) visit(dest);
        active.erase(node);
        complete.insert(node);
    };
    for (const auto& edge : edges) visit(edge.first);
    return rules;
}

inline string lower(string s) { for (char& c : s) c = char(tolower((unsigned char)c)); return s; }
template<class Read>
bool matches(const Rule& r, const js::Value& event, Read read) {
    return r.topic == event["topic"].str() &&
        (r.topic == "focus" ? r.key.empty() || lower(read("app")) == lower(r.key) : r.key == event["key"].str()) &&
        (r.value.empty() || r.value == event["value"].str()) &&
        (r.workspace.empty() || read("workspace") == r.workspace) &&
        (r.preset.empty() || read("preset") == r.preset);
}

// Session rules are local to the mounted daemon. The 9P export cannot modify them.
inline void session(const string& root, const string& command) {
    ninep::Fd dir(open(root.c_str(), O_DIRECTORY | O_PATH | O_NOFOLLOW | O_CLOEXEC));
    if (dir.fd < 0) throw Error("ZORIAFS is not mounted");
    struct open_how how{};
    how.resolve = RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_XDEV;
    how.flags = O_CLOEXEC | O_NONBLOCK | (command.empty() ? O_RDONLY : O_WRONLY);
    auto path = command.empty() ? "wires/status" : "wires/ctl";
    ninep::Fd file(syscall(SYS_openat2, dir.fd, path, &how, sizeof how));
    struct stat st{};
    if (file.fd < 0 || fstat(file.fd, &st) || !S_ISREG(st.st_mode) || st.st_nlink != 1)
        throw Error("WIRES unavailable. Remount ZORIAFS with the updated daemon.");
    if (command.empty()) {
        char buf[4096];
        ssize_t n;
        while ((n = read(file.fd, buf, sizeof buf)) > 0) std::cout.write(buf, n);
        if (n < 0) throw Error("cannot read WIRES status");
    } else {
        if (write(file.fd, command.data(), command.size()) != ssize_t(command.size()))
            throw Error("could not send session rules");
        const auto fd = file.fd;
        file.fd = -1;
        if (close(fd)) throw Error("daemon rejected session rules");
    }
}

inline string current(ninep::Client& client, const string& path) {
    std::ostringstream data;
    client.fetch(path == "app" ? "win/current/app" : path, false, data);
    auto value = data.str();
    if (!value.empty() && value.back() == '\n') value.pop_back();
    return value;
}

inline int command(const string& root, const std::vector<string>& args) {
    try {
        string mode = args.empty() ? "" : args[0];
        if (mode == "pause" || mode == "resume") {
            if (args.size() != 2 || !ninep::identifier(args[1])) throw Error("expected a rule id");
            session(root, mode + " " + args[1]);
            session(root, "");
            return 0;
        }
        if (args.size() == 1 && (mode == "stop" || mode == "status")) {
            if (mode == "stop") session(root, "stop");
            session(root, "");
            return 0;
        }
        if ((mode != "start" && mode != "check" && mode != "preview" && mode != "run" && mode != "test") ||
            args.size() != (mode == "test" ? 3u : 2u))
            throw Error("usage: zoria wires check|preview|run|start FILE | test FILE ID | pause|resume ID | status | stop");
        auto bytes = readRules(args[1]);
        auto rules = parse(bytes);
        if (mode == "start") {
            session(root, bytes);
            session(root, "");
            return 0;
        }
        if (mode == "check") {
            std::cout << rules.size() << " rules OK\n";
            return 0;
        }
        return ninep::command(root, true, {}, [&](ninep::Client& client) {
            auto fire = [&](Rule& r, const js::Value& event) {
                if (mode != "preview" && localAction(r.path)) throw Error(r.path + " works only in session rules: zoria wires start FILE");
                auto result = js::Value::object();
                result.set("rule", r.id).set("path", r.path).set("value", r.command);
                if (event.isObj()) result.set("event", event);
                if (mode != "preview") client.control(r.path, r.command);
                result.set("status", mode == "preview" ? "preview" : "accepted");
                std::cout << js::dump(result) << std::endl;
            };
            if (mode == "test") {
                for (auto& r : rules) if (r.id == args[2]) return fire(r, {});
                throw Error("unknown rule: " + args[2]);
            }
            client.watch("", [&](const js::Value& event) {
                // Read each condition at most once per event. Drop the cache
                // before the next event so changes are never held across polls.
                std::map<string, string> conditions;
                auto read = [&](const string& path) -> const string& {
                    auto [it, fresh] = conditions.try_emplace(path);
                    if (fresh) it->second = current(client, path);
                    return it->second;
                };
                for (auto& r : rules) {
                    if (mode == "run" && Clock::now() < r.next) continue;
                    if (!matches(r, event, read)) continue;
                    fire(r, event);
                    // A panel may indirectly cause a focus event.
                    r.next = Clock::now() + std::chrono::seconds(2);
                }
            }, mode == "preview");
        });
    } catch (const Error& e) {
        std::cerr << "wires: " << e.what() << '\n';
        return 1;
    }
}
} // namespace wires
