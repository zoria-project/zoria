// webapp.cpp — a web site as an application of its own: a launcher entry and a window without browser chrome.
//   zoria-helper webapp add NAME... URL    create (or replace) the app; prints the .desktop file
//   zoria-helper webapp rm NAME...         remove it (and, for Firefox, its private browser profile)
//   zoria-helper webapp list               NAME<TAB>URL per line
// A Chromium-family browser runs the site with --app. Firefox has no such mode, so each app gets a profile of its own
// (~/.local/share/zoria/webapps/<name>) whose userChrome.css hides the tab and address bars; its logins are separate
// from your main Firefox. The site's favicon is fetched with curl when it comes within a few seconds (Qt and GTK both
// read .ico); else the theme's web icon. Everything stays under your home directory.
#include "common.hpp"
#include "parts.hpp"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <regex>
#include <stdexcept>

using namespace helper;

namespace webapp {

static const char* CHROMIUM[] = {"chromium", "brave", "brave-browser", "google-chrome-stable", "google-chrome", "vivaldi-stable", "vivaldi",
                                 "microsoft-edge-stable", "thorium-browser", "ungoogled-chromium"};
static const char* FIREFOX[] = {"firefox", "librewolf", "firefox-developer-edition", "zen-browser"};
static const std::string PREFIX = "zoria-webapp-";
static const std::string USER_JS =
    "user_pref(\"toolkit.legacyUserProfileCustomizations.stylesheets\", true);\nuser_pref(\"browser.tabs.inTitlebar\", 0);\n"
    "user_pref(\"browser.shell.checkDefaultBrowser\", false);\nuser_pref(\"browser.aboutwelcome.enabled\", false);\n"
    "user_pref(\"datareporting.policy.dataSubmissionEnabled\", false);\n";
static const std::string USER_CHROME =
    "/* ZORIA web app: the page and nothing else */\n#TabsToolbar, #nav-bar, #PersonalToolbar, #sidebar-main, #sidebar-box { visibility: collapse !important; }\n";

static std::string dataHome() { return env("XDG_DATA_HOME", env("HOME") + "/.local/share"); }

static std::string which(const std::string& prog) {
    if (prog.find('/') != std::string::npos) return access(prog.c_str(), X_OK) == 0 ? prog : "";
    for (auto& d : split(env("PATH", "/usr/bin:/bin"), ':')) if (!d.empty() && access((d + "/" + prog).c_str(), X_OK) == 0) return d + "/" + prog;
    return "";
}

static std::string slug(const std::string& name) {
    std::string s;
    for (char c : lower(trim(name))) s += isalnum((unsigned char)c) ? c : '-';
    s = std::regex_replace(s, std::regex("-+"), "-");
    while (!s.empty() && s.front() == '-') s.erase(s.begin());
    while (!s.empty() && s.back() == '-') s.pop_back();
    if (s.empty()) throw std::runtime_error("the name needs at least one letter or digit");
    return s.substr(0, 48);
}

static std::pair<std::string, std::string> browser() {
    std::vector<std::string> names;
    std::string wanted = env("ZORIA_WEBAPP_BROWSER");
    if (!wanted.empty()) names.push_back(wanted);
    for (auto n : CHROMIUM) names.push_back(n);
    for (auto n : FIREFOX) names.push_back(n);
    for (auto& n : names) {
        std::string path = which(n);
        if (path.empty()) continue;
        bool fox = false;
        for (auto f : FIREFOX) fox = fox || baseName(n) == f;
        fox = fox || n.find("fox") != std::string::npos || n.find("wolf") != std::string::npos;
        return {fox ? "firefox" : "chromium", path};
    }
    throw std::runtime_error("no browser found (chromium, brave, firefox, ...)");
}

static std::string normalise(std::string url) {
    url = trim(url);
    static const std::regex scheme("^[a-z][a-z0-9+.-]*://", std::regex::icase), web("^(https?)://([^/?#]+)", std::regex::icase);
    if (!std::regex_search(url, scheme)) url = "https://" + url;
    std::smatch m;
    if (!std::regex_search(url, m, web) || url.find_first_of(" \"'\\\n\r`$") != std::string::npos) throw std::runtime_error("that is not a web address");
    return url;
}

static std::string fetchIcon(const std::string& url, const std::string& key) {
    static const std::regex origin("^(https?://[^/?#]+)", std::regex::icase);
    std::smatch m;
    if (env("ZORIA_WEBAPP_ICON") == "0" || which("curl").empty() || !std::regex_search(url, m, origin)) return "applications-internet";   // 0: tests, no network
    std::string target = dataHome() + "/icons/zoria-webapps/" + key + ".ico";
    makeDirs(target.substr(0, target.rfind('/')));
    int st = 0;
    run({"curl", "-fsSL", "--max-time", "4", "--max-filesize", "400000", "-A", "Mozilla/5.0", "-o", target, m[1].str() + "/favicon.ico"}, 6000, &st);
    struct stat s;
    if (st != 0 || stat(target.c_str(), &s) != 0 || s.st_size < 16) { unlink(target.c_str()); return "applications-internet"; }
    return target;
}

static std::string desktopFile(const std::string& key) { return dataHome() + "/applications/" + PREFIX + key + ".desktop"; }

static void updateDatabase(const std::string& dir) { if (!which("update-desktop-database").empty()) run({"update-desktop-database", dir}, 10000); }

static std::string add(const std::string& name, const std::string& rawUrl) {
    std::string key = slug(name), url = normalise(rawUrl);
    auto [kind, exe] = browser();
    std::string wmClass = "zoria-webapp-" + key, command;
    if (kind == "chromium") command = "\"" + exe + "\" --app=\"" + url + "\" --class=" + wmClass + " --name=" + wmClass;
    else {
        std::string profile = dataHome() + "/zoria/webapps/" + key;
        makeDirs(profile + "/chrome");
        writeFileAtomic(profile + "/user.js", USER_JS);
        writeFileAtomic(profile + "/chrome/userChrome.css", USER_CHROME);
        command = "\"" + exe + "\" --no-remote --profile \"" + profile + "\" --name " + wmClass + " --class " + wmClass + " \"" + url + "\"";
    }
    for (size_t p = 0; (p = command.find('%', p)) != std::string::npos; p += 2) command.insert(p, 1, '%');       // % is a field code in Exec
    std::string entry = desktopFile(key), clean = trim(name);
    std::replace_if(clean.begin(), clean.end(), [](unsigned char c) { return c < 32; }, ' ');
    makeDirs(entry.substr(0, entry.rfind('/')));
    writeFileAtomic(entry, "[Desktop Entry]\nType=Application\nName=" + clean + "\nComment=Web app: " + url + "\nExec=" + command + "\nIcon=" + fetchIcon(url, key) +
                               "\nStartupWMClass=" + wmClass + "\nCategories=Network;WebApp;\nX-ZORIA-WebApp=" + url + "\n");
    updateDatabase(entry.substr(0, entry.rfind('/')));
    return entry;
}

static void removeTree(const std::string& p) {
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) { for (auto& n : listDir(p)) removeTree(p + "/" + n); rmdir(p.c_str()); }
    else unlink(p.c_str());
}

static bool remove(const std::string& name) {
    std::string key = slug(name), entry = desktopFile(key);
    bool found = exists(entry);
    unlink(entry.c_str());
    removeTree(dataHome() + "/zoria/webapps/" + key);
    for (auto ext : {".ico", ".png"}) unlink((dataHome() + "/icons/zoria-webapps/" + key + ext).c_str());
    updateDatabase(entry.substr(0, entry.rfind('/')));
    return found;
}

int main(const std::vector<std::string>& args) {
    auto join = [&](size_t from, size_t to) { std::string s; for (size_t i = from; i < to; i++) s += (i > from ? " " : "") + args[i]; return s; };
    try {
        if (args.size() >= 3 && args[0] == "add") { printf("%s\n", add(join(1, args.size() - 1), args.back()).c_str()); return 0; }
        if (args.size() >= 2 && (args[0] == "rm" || args[0] == "remove")) {
            if (!remove(join(1, args.size()))) { fprintf(stderr, "no web app of that name\n"); return 1; }
            printf("removed\n");
            return 0;
        }
        if (args.empty() || args[0] == "list") {
            std::string dir = dataHome() + "/applications";
            auto names = listDir(dir);
            std::sort(names.begin(), names.end());
            static const std::regex nameRe("^Name=(.*)$", std::regex::multiline), urlRe("^X-ZORIA-WebApp=(.*)$", std::regex::multiline);
            for (auto& n : names) {
                if (!startsWith(n, PREFIX) || !endsWith(n, ".desktop")) continue;
                std::string text = readFile(dir + "/" + n);
                std::smatch a, b;
                std::string nm = std::regex_search(text, a, nameRe) ? a[1].str() : n.substr(0, n.size() - 8);
                std::string u = std::regex_search(text, b, urlRe) ? b[1].str() : "";
                printf("%s\t%s\n", nm.c_str(), u.c_str());
            }
            return 0;
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "%s\n", e.what());
        return 1;
    }
    fprintf(stderr, "usage: zoria-helper webapp add NAME URL | rm NAME | list\n");
    return 1;
}

}  // namespace webapp
