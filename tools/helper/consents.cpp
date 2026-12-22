// consents.cpp — what apps were allowed or denied once and for all (Settings → System → Permissions).
//   zoria-helper consents list                  JSON: [{ table, id, app, allowed }], for the kinds the page names
//   zoria-helper consents remove TABLE ID APP   the answer is forgotten; the app is asked about again the next time
// The system keeps them (xdg-desktop-portal's permission store, asked with busctl), a "no" as well as a "yes": a window
// closed without an answer is kept as a no too, and never asked again. Nothing is granted from here.
#include "common.hpp"
#include "parts.hpp"

#include <cstdio>

using namespace helper;

namespace consents {

static const std::vector<std::pair<std::string, std::string>> KINDS = {
    {"screenshot", "screenshot"}, {"devices", "camera"}, {"devices", "microphone"}, {"devices", "speakers"}, {"location", "location"},
    {"wallpaper", "wallpaper"}, {"background", "background"}, {"notifications", "notification"}};

static std::string store(const std::vector<std::string>& call, int& status) {
    std::vector<std::string> argv = {"busctl", "--user", "--json=short", "--timeout=5", "--", "call", "org.freedesktop.impl.portal.PermissionStore",
                                     "/org/freedesktop/impl/portal/PermissionStore", "org.freedesktop.impl.portal.PermissionStore"};
    argv.insert(argv.end(), call.begin(), call.end());
    return run(argv, 8000, &status);
}

int main(const std::vector<std::string>& args) {
    if (args.size() == 1 && args[0] == "list") {
        js::Value out = js::Value::array();
        for (auto& [table, id] : KINDS) {
            int status = 0;
            js::Value v = js::parse(store({"Lookup", "ss", table, id}, status));
            if (status != 0) continue;                             // nobody was asked about this yet
            for (auto& [app, answer] : v["data"][size_t(0)].o) {
                std::string first = answer[size_t(0)].str();
                if (first.empty() || first == "ask") continue;     // no answer kept
                js::Value one = js::Value::object();
                one.set("table", table).set("id", id).set("app", app).set("allowed", first != "no" && first != "NONE");
                out.a.push_back(one);
            }
        }
        printf("%s\n", js::dump(out).c_str());
        return 0;
    }
    if (args.size() == 4 && args[0] == "remove") {
        for (auto& [table, id] : KINDS) {
            if (table != args[1] || id != args[2]) continue;
            int status = 0;
            store({"DeletePermission", "sss", table, id, args[3]}, status);
            if (status == 0) return 0;
            fprintf(stderr, "zoria-helper consents: the system did not take it back\n");
            return 1;
        }
        fprintf(stderr, "zoria-helper consents: not a permission shown here\n");
        return 2;
    }
    fprintf(stderr, "usage: zoria-helper consents list | remove TABLE ID APP\n");
    return 2;
}

}  // namespace consents
