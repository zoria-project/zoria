// Isolated login and peer checks. Link with --wrap to intercept all signal requests.
#include "tools/helper/wf.cpp"
#include <cassert>
#include <cstdarg>
static int signals = 0;
static std::string name = "wayfire", group = "0::/user.slice/user-1000.slice/session-42.scope\n";
namespace helper {
std::string env(const char* key,const std::string& def) {
    if (std::string(key) == "REVISH_REAL_SESSION") return "1";
    if (std::string(key) == "WAYFIRE_SOCKET") return "mock";
    return def;
}
bool exists(const std::string&) { return false; }
int connectUnix(const std::string& path) {
    assert(path == "mock");
    return dup(STDOUT_FILENO);
}
std::string readFile(const std::string& path) { return endsWith(path,"/comm") ? name : group; }
bool endsWith(const std::string& s,const std::string& end) {return s.substr(s.size()-end.size()) == end;}
std::string trim(const std::string& s) {return s.substr(0,s.find_first_of("\n"));}
}
static uid_t owner = getuid();
extern "C" int __wrap_getsockopt(int, int level, int option, void *data, socklen_t *len) {
    assert(level == SOL_SOCKET && option == SO_PEERCRED && *len == sizeof(ucred));
    *static_cast<ucred*>(data) = {getpid(), owner, getgid()};
    return 0;
}
extern "C" long __wrap_syscall(long op, ...) {
    va_list args;
    va_start(args, op);
    int target = va_arg(args,int);
    if (op == SYS_pidfd_open) {
        assert(target == getpid());
        va_end(args);
        return dup(STDOUT_FILENO);
    }
    assert(op == SYS_pidfd_send_signal && va_arg(args,int) == SIGTERM);
    va_end(args);
    signals++;
    return 0;
}
int main() {
    assert(wf::logout("42") == 0 && signals == 1);
    assert(wf::logout("4") != 0 && signals == 1);
    assert(wf::logout("") != 0 && signals == 1);
    owner++;
    assert(wf::logout("42") != 0 && signals == 1);
    owner--;
    name = "sddm-helper";
    assert(wf::logout("42") != 0 && signals == 1);
    name = "wayfire";
    group = "0::/user.slice/user-1000.slice/session-42.scope/app.scope\n";
    assert(wf::logout("42") == 0 && signals == 2);
}
