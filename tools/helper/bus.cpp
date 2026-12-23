// bus.cpp — tells the shell that the session's message bus went away and came back (services/Settings.qml).
// A program holds one connection to the bus for its whole life. When the bus itself is started afresh (the kernel ended
// it for want of memory, 2026-12-23), the shell stays on the dead one: no players, no notifications, no tray icons, and
// no word about it. Only a new process gets a new connection.
//   zoria-helper bus-watch       prints "again" each time a bus it was connected to is lost and another one answers;
//                                asleep the rest of the time, and gone with the shell that reads it
#include "common.hpp"
#include "parts.hpp"

#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <cstring>

namespace bus {

static std::string decoded(const std::string& s) {          // %2F and the like, as the D-Bus specification writes addresses
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) { out += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
        else out += s[i];
    }
    return out;
}

// a socket to the first address of the list that answers, or -1
static int reach() {
    const char* named = getenv("DBUS_SESSION_BUS_ADDRESS");
    const char* run = getenv("XDG_RUNTIME_DIR");
    std::string list = named && *named ? named : run ? std::string("unix:path=") + run + "/bus" : "";
    for (size_t at = 0; at < list.size();) {
        size_t end = list.find(';', at);
        if (end == std::string::npos) end = list.size();
        std::string one = list.substr(at, end - at), name;
        at = end + 1;
        if (one.rfind("unix:", 0) != 0) continue;
        bool abstract = false;
        for (size_t p = 5; p < one.size();) {
            size_t q = one.find(',', p);
            if (q == std::string::npos) q = one.size();
            std::string part = one.substr(p, q - p);
            if (part.rfind("path=", 0) == 0) name = decoded(part.substr(5));
            else if (part.rfind("abstract=", 0) == 0) { name = decoded(part.substr(9)); abstract = true; }
            p = q + 1;
        }
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        if (name.empty() || name.size() + 1 >= sizeof a.sun_path) continue;
        memcpy(a.sun_path + (abstract ? 1 : 0), name.data(), name.size());
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return -1;
        if (connect(fd, reinterpret_cast<sockaddr*>(&a), socklen_t(offsetof(sockaddr_un, sun_path) + name.size() + 1)) == 0) return fd;
        close(fd);
    }
    return -1;
}

static bool say(int fd, const std::string& s) { return send(fd, s.data(), s.size(), MSG_NOSIGNAL) == ssize_t(s.size()); }

// org.freedesktop.DBus.Hello, the first message every connection sends
static std::string hello() {
    std::string fields;
    auto u32 = [](std::string& to, uint32_t v) { for (int i = 0; i < 4; i++) to += char(v >> (8 * i)); };
    auto field = [&](char code, char type, const std::string& v) {
        while (fields.size() % 8) fields += '\0';
        fields += code; fields += '\1'; fields += type; fields += '\0';
        u32(fields, uint32_t(v.size()));
        fields += v; fields += '\0';
    };
    field(1, 'o', "/org/freedesktop/DBus");
    field(2, 's', "org.freedesktop.DBus");
    field(3, 's', "Hello");
    field(6, 's', "org.freedesktop.DBus");
    std::string m = {'l', 1, 0, 1};
    u32(m, 0); u32(m, 1); u32(m, uint32_t(fields.size()));
    m += fields;
    while (m.size() % 8) m += '\0';
    return m;
}

// waits for something to read; false when the shell that reads our words is gone (or the time is up)
static bool readable(int fd, int ms) {
    pollfd p[2] = {{fd, POLLIN, 0}, {STDOUT_FILENO, 0, 0}};
    while (true) {
        int n = poll(p, 2, ms);
        if (n < 0 && errno == EINTR) continue;
        if (p[1].revents & (POLLERR | POLLHUP | POLLNVAL)) _exit(0);
        return n > 0;
    }
}

// a connection that the bus has taken in, or -1
static int join() {
    int fd = reach();
    if (fd < 0) return -1;
    std::string uid = std::to_string(getuid()), hex;
    for (char c : uid) { char b[3]; snprintf(b, sizeof b, "%02x", c); hex += b; }
    char buf[4096];
    if (say(fd, std::string(1, '\0') + "AUTH EXTERNAL " + hex + "\r\n") && readable(fd, 5000)) {
        ssize_t n = recv(fd, buf, sizeof buf, 0);
        if (n > 2 && !memcmp(buf, "OK", 2) && say(fd, "BEGIN\r\n" + hello()) && readable(fd, 5000) && recv(fd, buf, sizeof buf, 0) > 0) return fd;
    }
    close(fd);
    return -1;
}

int main(const std::vector<std::string>&) {
    signal(SIGPIPE, SIG_DFL);
    bool had = false;
    while (true) {
        int fd = join();
        if (fd < 0) {
            pollfd out{STDOUT_FILENO, 0, 0};                 // a second's rest, unless the shell is gone
            if (poll(&out, 1, had ? 1000 : 10000) > 0) return 0;
            continue;
        }
        if (had) { puts("again"); fflush(stdout); }
        had = true;
        char buf[4096];
        while (readable(fd, -1) && recv(fd, buf, sizeof buf, 0) > 0) {}
        close(fd);
    }
}

}  // namespace bus
