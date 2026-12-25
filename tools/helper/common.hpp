// common.hpp — files, text, processes and sockets for the helper's parts.
#pragma once
#include "json.hpp"

#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

namespace helper {

// where the checkout (or /usr/share/zoria) is: the parent of the bin/ the helper was started from
extern std::string g_root;

double now();
std::string env(const char* name, const std::string& def = "");
bool readFile(const std::string& path, std::string& out);
std::string readFile(const std::string& path);
std::string readStdin();
bool writeFileAtomic(const std::string& path, const std::string& content);
bool makeDirs(const std::string& path);
bool exists(const std::string& path);
std::string sbin(const std::string& name);       // a program that may lie in /sbin, which a user's PATH often leaves out
bool systemd();                                 // whether systemd starts this machine (else OpenRC, mostly); ZORIA_INIT says it instead
std::vector<std::string> power(const std::string& what);      // suspend, reboot…: systemctl's, or elogind's loginctl's
std::vector<std::string> listDir(const std::string& path);

std::vector<std::string> splitWs(const std::string& s);
std::vector<std::string> split(const std::string& s, char sep);
std::string trim(const std::string& s);
bool startsWith(const std::string& s, const std::string& p);
bool endsWith(const std::string& s, const std::string& p);
std::string lower(std::string s);
std::string baseName(const std::string& path);
std::string shellQuote(const std::string& s);                 // like Python's shlex.quote
std::string shellJoin(const std::vector<std::string>& argv);  // like shlex.join

// run a program, wait, return what it printed (stdout); "" when it could not run
std::string run(const std::vector<std::string>& argv, int timeoutMs = 5000, int* status = nullptr);
// start a program in the background, return its pid (or -1)
int spawn(const std::vector<std::string>& argv, bool detached = false);   // detached: no stdin/out/err of ours

// a unix socket: connect, send all, read until the peer closes (Hyprland) or a framed reply (Wayfire)
int connectUnix(const std::string& path);
// waits until fd can be read; false when the time is up (ms, -1: never). A process that only tells somebody things ends
// here when nobody reads its words any more: the session has SIGPIPE ignored, so writing into nothing would not end it.
bool waitInput(int fd, int ms = -1);
bool sendAll(int fd, const std::string& data);
bool recvExact(int fd, std::string& out, size_t n);
std::string recvAll(int fd);

// an INI file as [section] -> key -> value (comments with # or ;, the last value of a repeated key wins)
std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> readIni(const std::string& text);
std::string iniGet(const std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>>& ini,
                   const std::string& section, const std::string& key, const std::string& def = "");
using Ini = std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>>;
void iniSet(Ini& ini, const std::string& section, const std::string& key, const std::string& value);   // the section made when missing
// as Python's configparser writes it: "[section]", "key = value" (or "key=value"), a blank line after each section
std::string writeIni(const Ini& ini, bool spaced = true);
// the places icon themes live in, in the order they are searched
std::vector<std::string> iconRoots();
std::string stateHome();     // $XDG_STATE_HOME or ~/.local/state
std::string configHome();    // $ZORIA_BASE_CONFIG_HOME, $XDG_CONFIG_HOME or ~/.config

}  // namespace helper
