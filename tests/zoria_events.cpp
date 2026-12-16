// Drive the same snapshot reader and virtual files as FUSE without mounting anything.
// c++ -std=c++17 tests/zoria_events.cpp $(pkg-config --cflags --libs fuse3) -pthread -o /tmp/zoria-events
#define main zoriafs_main
#include "../tools/fs/zoriafs.cpp"
#undef main
#include <cassert>

int main() {
    g_d.st.rules = parsePlumbRules(defaultPlumbRulesText());
    assert(matchSelection("https://example.org").action == "open:url");
    assert(matchSelection("/tmp/notes with spaces.md").action == "quicklook:open");
    assert(matchSelection("https://example.org\r\n").action == "open:url");
    assert(matchSelection("  /tmp/demo.txt\n").target == "/tmp/demo.txt");
    assert(matchSelection("win:42").action == "win:focus");
    for (std::string value : {"close | win:42", R"({"verb":"close","target":"win:42"})",
                              "zażółć\nhttps://example.org", " tekst "}) {
        auto m = matchSelection(value);
        assert(m.action == "clip:set" && m.target == value && m.verb == "default");
    }
    assert(!matchSelection("  ").matched && !matchSelection(std::string(16385, 'x')).matched);
    struct fuse_file_info acme{};
    acme.flags = O_WRONLY;
    assert(z_open("/selection", &acme) == 0);
    assert(z_write("/selection", "wide", 16385, 0, &acme) == -EFBIG);
    assert(z_write("/selection", "close | ", 8, 0, &acme) == 8);
    assert(z_write("/selection", "win:42", 6, 8, &acme) == 6);
    assert(z_flush("/selection", &acme) == 0);
    assert(z_flush("/selection", &acme) == 0);
    assert(z_release("/selection", &acme) == 0);
    assert(g_d.st.plumbLog.empty());
    auto state = js::parse(R"({"preset":"ATTACHE","workspace":1,"windows":[{"id":"7","focused":true,
        "title":"private"}],"panels":[{"key":"net","open":false}],"sonar":{"notifications":true}})");
    applyStateJsonLocked(state);
    applyStateJsonLocked(state);
    assert(resolveNodeLocked({"events"}).content.empty());
    assert(resolveNodeLocked({"sonar","notifications"}).content == "on\n");
    state = js::parse(R"({"preset":"BENTO","workspace":2,"windows":[{"id":"8","focused":true,
        "title":"private"}],"panels":[{"key":"net","open":true}],"sonar":{"notifications":false,
        "hosts":"private"},"clip":{"now":"private"}})");
    applyStateJsonLocked(state);
    applyStateJsonLocked(state);
    assert(resolveNodeLocked({"sonar","notifications"}).content == "off\n");
    fuse_file_info fi{};
    fi.flags = O_WRONLY | O_TRUNC;
    assert(z_open("/clip/now", &fi) == 0);
    const std::string text = "żółć\n🐇\n\n";
    assert(z_write("/clip/now", text.data(), text.size(), 0, &fi) == int(text.size()));
    assert(z_release("/clip/now", &fi) == 0);
    assert(resolveNodeLocked({"clip","now"}).content == text);
    assert(z_open("/clip/now", &fi) == 0);
    assert(z_release("/clip/now", &fi) == 0);
    assert(resolveNodeLocked({"clip","now"}).content.empty());
    auto log = resolveNodeLocked({"events"});
    assert(!log.writable && log.content.find("private") == std::string::npos);
    assert(g_d.events.size() == 5);
    assert(js::parse(g_d.events.front())["topic"].str() == "preset");
    assert(js::parse(g_d.events.back())["key"].str() == "net");
    for (int i = 3; i <= 202; ++i)
        applyStateJsonLocked(js::Value::object().set("workspace",i));
    assert(g_d.events.size() == 128);
    auto rotated = resolveNodeLocked({"events"}).content;
    assert(rotated != log.content && rotated == g_d.eventLog);
    assert(resolveNodeLocked({"events"}).content == rotated);
    assert(std::count(rotated.begin(), rotated.end(), '\n') == 128);
    assert(js::parse(g_d.events.front())["seq"].integer() == 78);
    assert(js::parse(g_d.events.back())["seq"].integer() == 205);

    // Exercise session controls through the same file handles as a mounted tree.
    auto configure = [&](std::string bytes, int expected) {
        fuse_file_info fh{};
        fh.flags = O_WRONLY;
        assert(z_open("/wires/ctl", &fh) == 0);
        auto n = bytes.size()/2;
        assert(z_write("/wires/ctl", bytes.data(), n, 0, &fh) == int(n));
        assert(z_write("/wires/ctl", bytes.data()+n, bytes.size()-n, n, &fh) == int(bytes.size()-n));
        assert(z_flush("/wires/ctl", &fh) == expected);
        assert(z_flush("/wires/ctl", &fh) == 0);
        assert(z_release("/wires/ctl", &fh) == 0);
    };
    auto status = [] { return js::parse(resolveNodeLocked({"wires","status"}).content); };
    assert(!status()["active"].truthy());
    configure(R"({"version":1,"rules":[{"id":"note","on":{"topic":"workspace","value":"3"},
        "when":{"preset":"GHOST"},"action":{"path":"panels/net/ctl","value":"open"}},
        {"id":"pause","on":{"topic":"panel","key":"net","value":"open"},
        "when":{"workspace":"3"},"action":{"path":"media/ctl","value":"pause"}}]})", 0);
    assert(status()["sent"].integer() == 0);
    configure("bad syntax", -EINVAL);
    assert(status()["rules"].a.size() == 2);
    applyStateJsonLocked(js::parse(R"({"workspace":3,"panels":[{"key":"net","open":false}]})"));
    assert(status()["sent"].integer() == 0); // preset mismatch
    applyStateJsonLocked(js::parse(R"({"workspace":2})"));
    applyStateJsonLocked(js::parse(R"({"workspace":3,"preset":"GHOST","panels":[{"key":"net","open":true}]})"));
    assert(status()["sent"].integer() == 2 && status()["last"].str() == "pause");
    applyStateJsonLocked(js::parse(R"({"workspace":2})"));
    applyStateJsonLocked(js::parse(R"({"workspace":3})"));
    assert(status()["sent"].integer() == 2); // cooldown
    assert(status()["details"].a[0]["throttled"].integer() == 1);
    configure("pause absent", -ENOENT);
    configure("pause note\n", 0);
    assert(status()["details"].a[0]["paused"].truthy());
    g_d.sessionRules[0].next = {};
    g_d.sessionRules[1].next = {};
    applyStateJsonLocked(js::parse(R"({"workspace":2,"panels":[{"key":"net","open":false}]})"));
    applyStateJsonLocked(js::parse(R"({"workspace":3,"panels":[{"key":"net","open":true}]})"));
    assert(status()["details"].a[0]["sent"].integer() == 1);
    assert(status()["details"].a[1]["sent"].integer() == 2);
    configure("resume note", 0);
    assert(!status()["details"].a[0]["paused"].truthy());
    assert(status()["sent"].integer() == 3);
    applyStateJsonLocked(js::parse(R"({"workspace":2})"));
    applyStateJsonLocked(js::parse(R"({"workspace":3})"));
    assert(status()["sent"].integer() == 4);
    configure(R"({"version":1,"rules":[{"id":"missing","on":{"topic":"workspace"},
        "action":{"path":"panels/absent/ctl","value":"open"}}]})", 0);
    applyStateJsonLocked(js::parse(R"({"workspace":2})"));
    assert(status()["sent"].integer() == 0);
    assert(status()["details"].a[0]["missingPanel"].integer() == 1);
    configure("stop\n", 0);
    assert(!status()["active"].truthy() && status()["rules"].a.empty());
}
