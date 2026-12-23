// paste.cpp — Ctrl+V pressed once in the window that has the keyboard (services/Notifs.qml: an answer put into the chat it
// belongs to), through the compositor's virtual keyboard. Spoken to the compositor directly, with the keys' own codes:
// wtype numbers its keys from 1, which is Esc, so Wayfire took its Ctrl+V for Ctrl+Esc.
//   zoria-helper type       types the words on its stdin there (services/Voice.qml), never an Enter or any other key; the same answers
//   zoria-helper paste      0: pressed; 3: the compositor has no virtual keyboard (Plasma); 1: anything else
#include "common.hpp"
#include "parts.hpp"

#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace paste {

static const char KEYMAP[] = R"(xkb_keymap {
xkb_keycodes "zoria" { minimum = 8; maximum = 255; <LCTL> = 37; <AB04> = 55; };
xkb_types "zoria" { include "complete" };
xkb_compat "zoria" { include "complete" };
xkb_symbols "zoria" { key <LCTL> { [ Control_L ] }; key <AB04> { [ v, V ] }; modifier_map Control { <LCTL> }; };
};
)";
enum : uint32_t { DISPLAY = 1, REGISTRY, SYNC, SEAT, MANAGER, KEYBOARD, LATER };
enum : uint32_t { KEY_LEFTCTRL = 29, KEY_V = 47, CONTROL = 4 };

struct Wire {
    int fd = -1;
    std::string in;
    uint32_t seat = 0, manager = 0;      // their names in the registry
    bool failed = false;
    uint32_t done = 0;                   // the last callback that answered

    bool open() {
        const char *name = getenv("WAYLAND_DISPLAY"), *dir = getenv("XDG_RUNTIME_DIR");
        if (!name || !*name) return false;
        std::string path = *name == '/' ? name : std::string(dir ? dir : "") + "/" + name;
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        if (path.size() >= sizeof a.sun_path) return false;
        memcpy(a.sun_path, path.c_str(), path.size() + 1);
        fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        return fd >= 0 && connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0;
    }
    static void put(std::string &s, uint32_t v) { s.append(reinterpret_cast<const char *>(&v), 4); }
    static void put(std::string &s, const std::string &v) {
        put(s, uint32_t(v.size() + 1));
        s += v;
        s.append(4 - v.size() % 4, '\0');
    }
    void send(uint32_t object, uint32_t request, const std::string &args, int pass = -1) {
        std::string m;
        put(m, object);
        put(m, uint32_t(m.size() + 4 + args.size()) << 16 | request);
        m += args;
        iovec io{m.data(), m.size()};
        msghdr h{};
        h.msg_iov = &io;
        h.msg_iovlen = 1;
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int))] = {};
        if (pass >= 0) {
            h.msg_control = control;
            h.msg_controllen = sizeof control;
            cmsghdr *c = CMSG_FIRSTHDR(&h);
            c->cmsg_level = SOL_SOCKET;
            c->cmsg_type = SCM_RIGHTS;
            c->cmsg_len = CMSG_LEN(sizeof(int));
            memcpy(CMSG_DATA(c), &pass, sizeof(int));
        }
        if (sendmsg(fd, &h, MSG_NOSIGNAL) != ssize_t(m.size())) failed = true;
    }
    void event(uint32_t object, uint32_t what, const char *p, size_t n) {
        const auto word = [&](size_t at) { uint32_t v = 0; if (at + 4 <= n) memcpy(&v, p + at, 4); return v; };
        if (object == DISPLAY && what == 0) failed = true;
        else if (object == REGISTRY && what == 0 && n >= 12) {
            const uint32_t len = word(4);
            if (len == 0 || 8 + size_t(len) > n) return;
            const std::string iface(p + 8, len - 1);
            if (iface == "wl_seat" && !seat) seat = word(0);
            if (iface == "zwp_virtual_keyboard_manager_v1") manager = word(0);
        } else if (object >= LATER || object == SYNC) done = object;
    }
    // everything sent so far has been read by the compositor
    bool settle(uint32_t callback) {
        std::string a;
        put(a, callback);
        send(DISPLAY, 0, a);
        while (!failed && done != callback) {
            pollfd w{fd, POLLIN, 0};
            if (poll(&w, 1, 3000) <= 0) return false;
            char buf[4096];
            const ssize_t got = read(fd, buf, sizeof buf);
            if (got <= 0) return false;
            in.append(buf, size_t(got));
            while (in.size() >= 8) {
                uint32_t object, head;
                memcpy(&object, in.data(), 4);
                memcpy(&head, in.data() + 4, 4);
                const size_t size = head >> 16;
                if (size < 8) return false;
                if (in.size() < size) break;
                event(object, head & 0xffff, in.data() + 8, size - 8);
                in.erase(0, size);
            }
        }
        return !failed;
    }
};

// a keyboard of the compositor's for us; the answers are main's
static int keyboard(Wire &w) {
    if (!w.open()) return 1;
    std::string a;
    Wire::put(a, REGISTRY);
    w.send(DISPLAY, 1, a);
    if (!w.settle(SYNC)) return 1;
    if (!w.seat || !w.manager) return 3;
    const auto bind = [&](uint32_t name, const char *iface, uint32_t id) {
        std::string b;
        Wire::put(b, name);
        Wire::put(b, std::string(iface));
        Wire::put(b, 1u);
        Wire::put(b, id);
        w.send(REGISTRY, 0, b);
    };
    bind(w.seat, "wl_seat", SEAT);
    bind(w.manager, "zwp_virtual_keyboard_manager_v1", MANAGER);
    a.clear();
    Wire::put(a, SEAT);
    Wire::put(a, KEYBOARD);
    w.send(MANAGER, 0, a);
    return 0;
}
static bool layout(Wire &w, const std::string &text, uint32_t callback) {
    const int map = memfd_create("zoria-keymap", MFD_CLOEXEC);
    if (map < 0 || write(map, text.c_str(), text.size() + 1) != ssize_t(text.size() + 1)) return false;
    std::string a;
    Wire::put(a, 1u);                              // XKB_V1
    Wire::put(a, uint32_t(text.size() + 1));
    w.send(KEYBOARD, 0, a, map);
    const bool ok = w.settle(callback);
    close(map);
    return ok;
}

// The words, a letter a key: each letter that occurs gets a key of its own among those that print, so that whatever layout
// you have, the letters are right, and no key is one a compositor listens for by itself.
int type(const std::vector<std::string> &) {
    std::vector<uint32_t> text;
    const std::string in = helper::readStdin();
    for (size_t i = 0; i < in.size();) {
        const unsigned char c = in[i];
        const int more = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : -1;
        if (more < 0 || i + size_t(more) >= in.size() + (more == 0)) { i++; continue; }
        uint32_t u = more == 0 ? c : c & (0x3f >> more);
        for (int k = 1; k <= more; k++) u = u << 6 | (static_cast<unsigned char>(in[i + size_t(k)]) & 0x3f);
        i += size_t(more) + 1;
        if (u == '\n' || u == '\t') u = ' ';
        if (u >= 0x20 && (u < 0x7f || u >= 0xa0)) text.push_back(u);
    }
    std::vector<uint32_t> keys;
    for (auto [from, to] : {std::pair<uint32_t, uint32_t>{2, 13}, {16, 27}, {30, 41}, {43, 53}}) for (uint32_t k = from; k <= to; k++) keys.push_back(k);
    Wire w;
    if (const int bad = keyboard(w)) return bad;
    uint32_t callback = LATER, time = 1;
    for (size_t at = 0; at < text.size();) {
        std::vector<uint32_t> known;
        size_t end = at;
        for (; end < text.size(); end++)
            if (std::find(known.begin(), known.end(), text[end]) == known.end()) { if (known.size() == keys.size()) break; known.push_back(text[end]); }
        std::string codes, symbols;
        for (size_t i = 0; i < known.size(); i++) {
            char u[16];
            snprintf(u, sizeof u, "U%04X", known[i]);
            const std::string n = "<Z" + std::to_string(i) + ">";
            codes += " " + n + " = " + std::to_string(keys[i] + 8) + ";";
            symbols += " key " + n + " { [ " + u + " ] };";
        }
        if (!layout(w, "xkb_keymap {\nxkb_keycodes \"zoria\" { minimum = 8; maximum = 255;" + codes + " };\nxkb_types \"zoria\" { include \"complete\" };\n"
                       "xkb_compat \"zoria\" { include \"complete\" };\nxkb_symbols \"zoria\" {" + symbols + " };\n};\n", callback++)) return 1;
        usleep(40000);                             // a program reads the new keys before the first of them
        for (; at < end; at++) {
            const uint32_t code = keys[size_t(std::find(known.begin(), known.end(), text[at]) - known.begin())];
            for (const uint32_t down : {1u, 0u}) {
                std::string k;
                Wire::put(k, time += 4);
                Wire::put(k, code);
                Wire::put(k, down);
                w.send(KEYBOARD, 1, k);
                if (!w.settle(callback++)) return 1;
                usleep(2500);
            }
        }
        usleep(40000);
    }
    w.send(KEYBOARD, 3, "");
    return w.settle(callback++) ? 0 : 1;
}

int main(const std::vector<std::string> &) {
    Wire w;
    if (const int bad = keyboard(w)) return bad;
    uint32_t callback = LATER, time = 1;
    if (!layout(w, KEYMAP, callback++)) return 1;
    const auto key = [&](uint32_t code, uint32_t down, uint32_t mods) {
        std::string k, m;
        Wire::put(k, time += 10);
        Wire::put(k, code);
        Wire::put(k, down);
        w.send(KEYBOARD, 1, k);
        for (const uint32_t v : {mods, 0u, 0u, 0u}) Wire::put(m, v);
        w.send(KEYBOARD, 2, m);
        const bool ok = w.settle(callback++);
        usleep(12000);
        return ok;
    };
    // whatever went wrong half way, nothing is left held down
    bool ok = key(KEY_LEFTCTRL, 1, CONTROL) && key(KEY_V, 1, CONTROL);
    ok = key(KEY_V, 0, CONTROL) && ok;
    ok = key(KEY_LEFTCTRL, 0, 0) && ok;
    w.send(KEYBOARD, 3, "");
    ok = w.settle(callback++) && ok;
    return ok ? 0 : 1;
}

} // namespace paste
