// plumber.hpp — STYX, the object router for zoriafs (the file keeps its old name).
//
// Every desktop object (file path, URL, window id, SONAR host, plain text, or JSON object) can be written to
// /zoria/plumb (or passed to `zoria plumb`). Rules match by kind, regex, and optional verb, and emit concrete
// desktop actions (including chained pipelines separated by `|`).
//
// Default rules live here; users can extend or override them in ~/.config/revish/plumbing.rules (or live by writing
// to /zoria/plumb.rules).
#pragma once

#include "../helper/json.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace zoria {

struct PlumbRule {
    std::string kind;    // file | url | win | host | peer | text | any
    std::string pattern; // ECMAScript regex
    std::string verb;    // default | preview | lock | unlock | sign | verify | nox | send | download | block | clip | any
    std::string action;  // e.g. quicklook:open, locket:lock, nox:attach, raven:offer, win:focus, sonar:stage, open:url
    std::string raw;
    std::regex compiled;
    bool valid = false;
};

struct PlumbRequest {
    std::string kind;
    std::string verb = "default";
    std::string target;
    std::string extra; // optional argument (e.g. peer name for send:thinkpad)
};

struct PlumbMatch {
    bool matched = false;
    std::string kind;
    std::string verb;
    std::string target;
    std::string extra;
    std::string action;
    std::string ruleRaw;
};

inline std::string pTrim(std::string s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) a++;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}

inline std::string pLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::string defaultPlumbRulesText() {
    return
        "# zoriafs STYX routing rules\n"
        "# Format: kind=<kind> match=<regex> verb=<verb> -> <action>\n"
        "# Kinds:  file | url | win | host | peer | text | any\n"
        "# Verbs:  default | preview | open | edit | lock | unlock | sign | verify | nox | send | download | block | clip | notify | any\n"
        "\n"
        "kind=file  match=\\.(gpg|asc|pgp)$  verb=default   -> locket:unlock\n"
        "kind=file  match=\\.sig$            verb=default   -> locket:verify\n"
        "kind=file  match=.*                verb=lock      -> locket:lock\n"
        "kind=file  match=.*                verb=unlock    -> locket:unlock\n"
        "kind=file  match=.*                verb=sign      -> locket:sign\n"
        "kind=file  match=.*                verb=verify    -> locket:verify\n"
        "kind=file  match=.*                verb=nox       -> nox:attach\n"
        "kind=file  match=.*                verb=send      -> raven:send\n"
        "kind=file  match=.*                verb=edit      -> weles:open\n"
        "kind=file  match=.*                verb=preview   -> quicklook:open\n"
        "kind=file  match=.*                verb=open      -> open:file\n"
        "kind=file  match=:[0-9]+(:[0-9]+)?$  verb=default -> weles:open\n"
        "kind=file  match=\\.(pdf|png|jpe?g|webp|gif|svg|bmp|mp4|mkv|webm|mp3|flac|ogg|wav|txt|md|json|jsonc|qml|cpp|hpp|c|h|py|sh|fish|rs|go|toml|yaml|yml|ini|conf|log)$  verb=default -> quicklook:open\n"
        "kind=file  match=.*                verb=default   -> quicklook:open\n"
        "\n"
        "kind=url   match=^https?://        verb=download  -> download:add\n"
        "kind=url   match=^https?://        verb=nox       -> nox:ask\n"
        "kind=url   match=^https?://        verb=clip      -> clip:set\n"
        "kind=url   match=^https?://        verb=default   -> open:url\n"
        "\n"
        "kind=win   match=.*                verb=nox       -> nox:window\n"
        "kind=win   match=.*                verb=close     -> win:close\n"
        "kind=win   match=.*                verb=minimize  -> win:minimize\n"
        "kind=win   match=.*                verb=default   -> win:focus\n"
        "\n"
        "kind=host  match=.*                verb=block     -> sonar:stage\n"
        "kind=host  match=.*                verb=nox       -> nox:ask\n"
        "kind=host  match=.*                verb=default   -> sonar:inspect\n"
        "\n"
        "kind=peer  match=.*                verb=default   -> raven:open\n"
        "\n"
        "kind=text  match=.*                verb=nox       -> nox:ask\n"
        "kind=text  match=.*                verb=notify    -> alerts:notify\n"
        "kind=text  match=.*                verb=clip      -> clip:set\n"
        "kind=text  match=.*                verb=default   -> clip:set\n";
}

inline std::vector<PlumbRule> parsePlumbRules(const std::string& text) {
    std::vector<PlumbRule> rules;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::string s = pTrim(line);
        if (s.empty() || s[0] == '#') continue;
        size_t arrow = s.find("->");
        if (arrow == std::string::npos) continue;
        std::string lhs = pTrim(s.substr(0, arrow));
        std::string rhs = pTrim(s.substr(arrow + 2));
        if (rhs.empty()) continue;

        PlumbRule r;
        r.kind = "any";
        r.pattern = ".*";
        r.verb = "any";
        r.action = rhs;
        r.raw = s;

        std::istringstream tok(lhs);
        std::string part;
        while (tok >> part) {
            size_t eq = part.find('=');
            if (eq == std::string::npos) continue;
            std::string k = pLower(part.substr(0, eq));
            std::string v = part.substr(eq + 1);
            if (k == "kind") r.kind = pLower(v);
            else if (k == "match") r.pattern = v;
            else if (k == "verb") r.verb = pLower(v);
        }
        try {
            r.compiled = std::regex(r.pattern, std::regex::ECMAScript | std::regex::icase);
            r.valid = true;
            rules.push_back(std::move(r));
        } catch (const std::regex_error&) {
            // Skip malformed user regex safely without crashing the daemon.
        }
    }
    return rules;
}

inline std::string expandTilde(const std::string& p) {
    if (p.size() >= 2 && p[0] == '~' && p[1] == '/') {
        const char* home = std::getenv("HOME");
        if (home && *home) return std::string(home) + p.substr(1);
    }
    return p;
}

inline bool splitFileLocation(const std::string& raw, std::string& pathPart, std::string& locSuffix) {
    // Strip trailing :<line> or :<line>:<col> when <line>/<col> are positive integers.
    auto stripNum = [](const std::string& s, size_t& colonPos) -> bool {
        size_t c = s.rfind(':');
        if (c == std::string::npos || c == 0 || c + 1 >= s.size() || s.size() - c > 10) return false;
        if (s[c + 1] == '0') return false;
        for (size_t i = c + 1; i < s.size(); i++)
            if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
        colonPos = c;
        return true;
    };
    size_t c1 = 0;
    if (!stripNum(raw, c1)) return false;
    std::string head = raw.substr(0, c1);
    size_t c2 = 0;
    if (stripNum(head, c2)) {
        pathPart = head.substr(0, c2);
        locSuffix = raw.substr(c2);
    } else {
        pathPart = head;
        locSuffix = raw.substr(c1);
    }
    return !pathPart.empty();
}

inline std::string inferKind(const std::string& rawTarget, std::string& cleanTarget) {
    std::string t = pTrim(rawTarget);
    cleanTarget = t;
    if (t.rfind("win:", 0) == 0) { cleanTarget = t.substr(4); return "win"; }
    if (t.rfind("host:", 0) == 0) { cleanTarget = t.substr(5); return "host"; }
    if (t.rfind("peer:", 0) == 0) { cleanTarget = t.substr(5); return "peer"; }
    if (t.rfind("file://", 0) == 0) { cleanTarget = t.substr(7); return "file"; }
    if (t.rfind("http://", 0) == 0 || t.rfind("https://", 0) == 0) return "url";
    const std::string expanded = expandTilde(t);
    std::error_code ec;
    std::string basePath, locSuffix;
    if (!expanded.empty() && !std::filesystem::exists(expanded, ec) && splitFileLocation(expanded, basePath, locSuffix)) {
        if (std::filesystem::exists(basePath, ec) && !std::filesystem::is_directory(basePath, ec)) {
            const std::string resolved = basePath[0] == '/' ? basePath : std::filesystem::weakly_canonical(basePath, ec).string();
            cleanTarget = resolved + locSuffix;
            return "file";
        }
        if (basePath[0] == '/') {
            cleanTarget = basePath + locSuffix;
            return "file";
        }
    }
    if (!t.empty() && (t[0] == '/' || (t.size() >= 2 && t[0] == '~' && t[1] == '/'))) {
        cleanTarget = expanded;
        return "file";
    }
    if (!t.empty() && std::filesystem::exists(t, ec)) {
        cleanTarget = std::filesystem::weakly_canonical(t, ec).string();
        return "file";
    }
    // Simple IPv4 check -> host
    static const std::regex ipv4("^([0-9]{1,3}\\.){3}[0-9]{1,3}$");
    if (std::regex_match(t, ipv4)) return "host";
    return "text";
}

// A selection is one object. End-of-line whitespace from selecting a whole
// line is not a second object. Preserve the exact bytes for ordinary text.
inline PlumbRequest literalSelection(const std::string& text) {
    PlumbRequest req;
    const auto trimmed = pTrim(text);
    if (text.size() > 16384 || text.find('\0') != std::string::npos || trimmed.empty()) return req;
    req.kind = trimmed.find_first_of("\r\n") == std::string::npos ? inferKind(trimmed, req.target) : "text";
    if (req.kind == "text") req.target = text;
    return req;
}

// Parse one line written to /zoria/plumb into one or more pipeline stages.
// Accepted inputs:
//   1) JSON object: {"kind":"file","verb":"lock","target":"/tmp/a.txt","extra":"..."}
//   2) Pipeline syntax: "verb1 | verb2:arg | /path/to/file"  OR  "verb:arg /path/to/file"
//   3) Bare object: "/path/to/file", "https://...", "win:1", "host:1.2.3.4", "plain text"
inline std::vector<PlumbRequest> parsePlumbInput(const std::string& input) {
    std::string s = pTrim(input);
    if (s.empty()) return {};

    // 1. JSON form
    if (s.front() == '{') {
        bool ok = false;
        js::Value v = js::parse(s, &ok);
        if (ok && v.isObj()) {
            PlumbRequest req;
            std::string rawTarget = v["target"].str();
            if (rawTarget.empty()) rawTarget = v["data"].str();
            std::string clean;
            std::string inferred = inferKind(rawTarget, clean);
            req.kind = v["kind"].str().empty() ? inferred : pLower(v["kind"].str());
            req.verb = v["verb"].str().empty() ? "default" : pLower(v["verb"].str());
            req.target = clean;
            req.extra = v["extra"].str();
            if (req.target.empty()) return {};
            return {req};
        }
    }

    // 2. Pipeline syntax with `|` (e.g. "lock | send:thinkpad | /tmp/doc.pdf" or "nox | explain this")
    if (s.find('|') != std::string::npos) {
        std::vector<std::string> parts;
        size_t start = 0;
        while (start <= s.size()) {
            size_t pos = s.find('|', start);
            std::string piece = pTrim(pos == std::string::npos ? s.substr(start) : s.substr(start, pos - start));
            if (!piece.empty()) parts.push_back(piece);
            if (pos == std::string::npos) break;
            start = pos + 1;
        }
        if (parts.size() >= 2) {
            // Last segment is the target; preceding segments are verbs (optionally verb:extra)
            std::string clean;
            std::string kind = inferKind(parts.back(), clean);
            std::vector<PlumbRequest> out;
            for (size_t i = 0; i + 1 < parts.size(); i++) {
                PlumbRequest req;
                req.kind = kind;
                req.target = clean;
                size_t colon = parts[i].find(':');
                if (colon != std::string::npos) {
                    req.verb = pLower(pTrim(parts[i].substr(0, colon)));
                    req.extra = pTrim(parts[i].substr(colon + 1));
                } else {
                    req.verb = pLower(parts[i]);
                }
                if (req.verb.empty()) req.verb = "default";
                out.push_back(std::move(req));
            }
            return out;
        }
    }

    // 3. Explicit prefix "verb=<v> <target>"
    if (s.rfind("verb=", 0) == 0) {
        size_t sp = s.find(' ');
        if (sp != std::string::npos) {
            std::string vspec = s.substr(5, sp - 5);
            std::string rest = pTrim(s.substr(sp + 1));
            std::string clean;
            PlumbRequest req;
            req.kind = inferKind(rest, clean);
            req.target = clean;
            size_t colon = vspec.find(':');
            if (colon != std::string::npos) {
                req.verb = pLower(vspec.substr(0, colon));
                req.extra = vspec.substr(colon + 1);
            } else {
                req.verb = pLower(vspec);
            }
            if (req.verb.empty()) req.verb = "default";
            if (!req.target.empty()) return {req};
        }
    }

    // 4. Bare object
    PlumbRequest req;
    req.kind = inferKind(s, req.target);
    req.verb = "default";
    return {req};
}

inline PlumbMatch matchPlumb(const std::vector<PlumbRule>& rules, const PlumbRequest& req) {
    PlumbMatch out;
    out.kind = req.kind;
    out.verb = req.verb;
    out.target = req.target;
    out.extra = req.extra;
    for (const auto& r : rules) {
        if (!r.valid) continue;
        if (r.kind != "any" && r.kind != req.kind) continue;
        if (r.verb != "any" && r.verb != req.verb) continue;
        if (!std::regex_search(req.target, r.compiled)) continue;
        out.matched = true;
        out.action = r.action;
        out.ruleRaw = r.raw;
        return out;
    }
    return out;
}

inline std::string nowStamp() {
    char buf[32];
    std::time_t t = std::time(nullptr);
    struct tm tmBuf {};
    localtime_r(&t, &tmBuf);
    std::strftime(buf, sizeof buf, "%H:%M:%S", &tmBuf);
    return buf;
}

}  // namespace zoria
