// parts.hpp — what the helper's parts offer each other and main().
#pragma once
#include "json.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace wf {
std::string socketPath();
js::Value call(const std::string& method, const js::Value& data, bool* ok);
int hold(const std::string& method, const js::Value& data);          // the connection stays open: what is bound lives as long
bool next(int fd, std::string& body);                                // the next message on it
int main(const std::vector<std::string>& args);
}  // namespace wf

namespace hypr {
std::string request(const std::string& cmd);                     // raw reply, "" when Hyprland is not there
js::Value json(const std::string& what);                         // "clients" -> j/clients
// send a dispatcher in whichever form this Hyprland takes: the Lua expression, else the classic name and argument
bool dispatch(const std::string& lua, const std::string& classic, const std::string& arg);
}  // namespace hypr

namespace procs {
struct Proc {
    int ppid = 0;
    long long ticks = 0;      // user + system time, in clock ticks
    long long start = 0;      // since boot, in clock ticks
    long long priv = 0;       // private (anonymous) memory, bytes
    std::string comm;
};
using Table = std::unordered_map<int, Proc>;
bool parseStat(const std::string& text, Proc& p);
Table read(const std::string& root = "/proc");
std::unordered_map<int, std::vector<int>> children(const Table& t);
std::vector<int> tree(int pid, const std::unordered_map<int, std::vector<int>>& kids);
long long bootTime(const std::string& root = "/proc");
int owner(int pid, const std::string& root = "/proc");
std::unordered_map<int, int> parseSsCounts(const std::string& text);   // pid -> established sockets
extern const long CLK;
extern const long PAGE;
}  // namespace procs

namespace scan { int main(const std::vector<std::string>& args); }
namespace tui { int main(const std::vector<std::string>& args); }
namespace jobs { int main(const std::vector<std::string>& args); }
namespace sonar { int main(const std::vector<std::string>& args); }
namespace bus { int main(const std::vector<std::string>& args); }
namespace idle { int main(const std::vector<std::string>& args); }
namespace paste { int main(const std::vector<std::string>& args); int type(const std::vector<std::string>& args); }
namespace styx { int main(const std::vector<std::string>& args); }
namespace agenda { int main(const std::vector<std::string>& args); }
namespace finder { int main(const std::vector<std::string>& args); }
namespace carry { int main(const std::vector<std::string>& args); }
namespace sched { int main(const std::vector<std::string>& args); }
namespace plugins { int main(const std::vector<std::string>& args); }
namespace shellicons { int main(const std::vector<std::string>& args); }
namespace keyboard { int main(const std::vector<std::string>& args); }
namespace kwindesktops { int main(const std::vector<std::string>& args); }
namespace displays { int main(const std::vector<std::string>& args); }
namespace diag { int main(const std::vector<std::string>& args); }
namespace netmap { int main(const std::vector<std::string>& args); }
namespace webapp { int main(const std::vector<std::string>& args); }
namespace synclive { int main(const std::vector<std::string>& args); }
namespace tapps { int main(const std::vector<std::string>& args); }
namespace consents { int main(const std::vector<std::string>& args); }
namespace alerts { int main(const std::vector<std::string>& args); }
namespace icons { bool monochrome(const std::string& theme); int main(const std::vector<std::string>& args); int resolveMain(const std::vector<std::string>& args); }
