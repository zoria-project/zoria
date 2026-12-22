// blocker.hpp — which requests of a page are advertising or tracking, by the filter lists the world's ad blockers share
// (Adblock Plus syntax: EasyList, EasyPrivacy and the like). TRAWL ships no list; it fetches the ones the settings name.
//
// Network rules: ||host^, |start, end|, *, ^, @@ exceptions, and the options for kinds of request, third parties,
// domains, `important` and `popup`. Rules that would rewrite a page or its headers (csp, removeparam, scriptlets…) are
// left out, not misread. Hiding rules: host##selector, ##selector, #@#; the ones browsers' own CSS cannot say are left out.
//
// A request is looked at once and quickly: rules for a whole host sit in a table by host; every other rule sits under one
// word that has to be in the address, so only the rules whose word is there are tried.
#pragma once
#include <QByteArray>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace blocker {

using sv = std::string_view;

enum Kind : uint32_t {
    Script = 1, Image = 2, Style = 4, Xhr = 8, Frame = 16, Font = 32, Media = 64, Object = 128, Ping = 256, Socket = 512, Other = 1024,
    Popup = 2048, Document = 4096, GenericHide = 8192, ElemHide = 16384,
    Usual = 2047,                                              // what a rule without a kind is about: never the page itself
};

inline bool wordChar(char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '%'; }
inline bool separator(char c) { return !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '%' || (c & 0x80)); }

inline std::string lower(sv s) {
    std::string out(s);
    for (char& c : out) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return out;
}

// the host of a (lower case) address
inline sv hostOf(sv url) {
    size_t a = url.find("://");
    if (a == sv::npos) return {};
    a += 3;
    size_t end = url.find_first_of("/?#", a);
    sv h = url.substr(a, end == sv::npos ? sv::npos : end - a);
    if (size_t at = h.rfind('@'); at != sv::npos) h.remove_prefix(at + 1);
    if (h.empty() || h[0] != '[') if (size_t colon = h.find(':'); colon != sv::npos) h = h.substr(0, colon);
    return h;
}

// the part of a host one owner has: example.com, example.co.uk
inline sv siteOf(sv host) {
    if (host.empty() || host[0] == '[' || host.find_first_not_of("0123456789.") == sv::npos) return host;
    size_t last = host.rfind('.');
    if (last == sv::npos || last == 0) return host;
    size_t second = host.rfind('.', last - 1);
    if (second == sv::npos) return host;
    sv mid = host.substr(second + 1, last - second - 1);
    static const std::unordered_set<sv> shared{"co", "com", "net", "org", "gov", "edu", "ac", "gob", "gouv", "or", "ne", "go", "info", "mil", "nom", "web"};
    if (host.size() - last - 1 == 2 && shared.count(mid)) {
        size_t third = second == 0 ? sv::npos : host.rfind('.', second - 1);
        return third == sv::npos ? host : host.substr(third + 1);
    }
    return host.substr(second + 1);
}

inline bool within(sv host, sv domain) {                       // host is the domain, or under it
    if (domain.empty() || host.size() < domain.size()) return false;
    if (host.substr(host.size() - domain.size()) != domain) return false;
    return host.size() == domain.size() || host[host.size() - domain.size() - 1] == '.';
}

// "a.com|~b.a.com": does the page's host belong? The longest name that fits decides.
inline bool domainsAllow(sv list, sv host, char sep) {
    if (list.empty()) return true;
    bool anyYes = false, verdict = false;
    size_t best = 0;
    while (!list.empty()) {
        size_t cut = list.find(sep);
        sv d = list.substr(0, cut);
        list = cut == sv::npos ? sv() : list.substr(cut + 1);
        while (!d.empty() && d[0] == ' ') d.remove_prefix(1);
        bool no = !d.empty() && d[0] == '~';
        if (no) d.remove_prefix(1); else anyYes = true;
        bool hit;
        if (d.size() > 2 && d.substr(d.size() - 2) == ".*") {   // example.*: any ending
            sv stem = d.substr(0, d.size() - 1), site = siteOf(host);
            hit = site.substr(0, stem.size()) == stem;
        } else hit = within(host, d);
        if (hit && d.size() >= best) best = d.size(), verdict = !no;
    }
    return best ? verdict : !anyYes;
}

struct Rule {
    sv pattern, domains;                                       // into the list's own text
    uint32_t kinds = Usual;
    bool host = false, start = false, end = false, important = false;
    int8_t party = 0;                                          // 1 third parties only, -1 the page's own only
};

// the pattern against the address from `u`; '*' anything, '^' a separator or the end
inline bool glob(sv p, sv u, bool toEnd) {
    size_t pi = 0, ui = 0, star = sv::npos, back = 0;
    for (;;) {
        if (pi == p.size()) {
            if (!toEnd || ui == u.size()) return true;
        } else if (p[pi] == '*') {
            star = pi++, back = ui;
            continue;
        } else if (ui < u.size() && (p[pi] == u[ui] || (p[pi] == '^' && separator(u[ui])))) {
            pi++, ui++;
            continue;
        } else if (p[pi] == '^' && ui == u.size()) {
            pi++;
            continue;
        }
        if (star == sv::npos || back >= u.size()) return false;
        pi = star + 1, ui = ++back;
    }
}

struct Request {
    std::string url;                                           // lower case
    sv host, page, pageSite;
    uint32_t kind;
    bool third;
    std::string pageHeld;
    Request(sv u, sv pageUrl, uint32_t k) : url(lower(u)), kind(k), pageHeld(lower(pageUrl)) {
        host = hostOf(url), page = hostOf(pageHeld), pageSite = siteOf(page);
        third = !page.empty() && siteOf(host) != pageSite;
    }
    Request(const Request&) = delete;
};

class Table {                                                  // the blocking rules, or the exceptions
public:
    void add(const Rule& r) {
        uint32_t id = uint32_t(rules.size());
        rules.push_back(r);
        if (r.host) {                                          // ||host^ alone
            size_t h = r.pattern.find_first_of("^/*?:");
            sv name = r.pattern.substr(0, h);
            if (h != sv::npos && r.pattern.substr(h) == "^" && name.find('.') != sv::npos) { byHost[name].push_back(id); return; }
        }
        sv best;
        size_t bestLoad = SIZE_MAX;
        for (size_t i = 0; i < r.pattern.size();) {
            if (!wordChar(r.pattern[i])) { i++; continue; }
            size_t j = i;
            while (j < r.pattern.size() && wordChar(r.pattern[j])) j++;
            bool openLeft = i == 0 ? !(r.host || r.start) : r.pattern[i - 1] == '*';
            bool openRight = j == r.pattern.size() ? !r.end : r.pattern[j] == '*';
            if (!openLeft && !openRight && j - i >= 3) {
                sv w = r.pattern.substr(i, j - i);
                auto it = byWord.find(w);
                size_t load = (it == byWord.end() ? 0 : it->second.size() * 8) + (common(w) ? 4096 : 0) + (w.size() < 5 ? 4 : 0);
                if (load < bestLoad) best = w, bestLoad = load;
            }
            i = j;
        }
        if (best.empty()) loose.push_back(id); else byWord[best].push_back(id);
    }
    template <class Want> const Rule* find(const Request& q, Want want) const {
        for (sv h = q.host; !h.empty();) {
            if (auto it = byHost.find(h); it != byHost.end())
                for (uint32_t id : it->second) if (want(rules[id]) && applies(rules[id], q)) return &rules[id];
            size_t dot = h.find('.');
            if (dot == sv::npos) break;
            h.remove_prefix(dot + 1);
        }
        sv u = q.url;
        for (size_t i = 0; i < u.size();) {
            if (!wordChar(u[i])) { i++; continue; }
            size_t j = i;
            while (j < u.size() && wordChar(u[j])) j++;
            if (j - i >= 3)
                if (auto it = byWord.find(u.substr(i, j - i)); it != byWord.end())
                    for (uint32_t id : it->second) if (want(rules[id]) && matches(rules[id], q)) return &rules[id];
            i = j;
        }
        for (uint32_t id : loose) if (want(rules[id]) && matches(rules[id], q)) return &rules[id];
        return nullptr;
    }
    size_t size() const { return rules.size(); }
    size_t looseCount() const { return loose.size(); }

private:
    static bool common(sv w) {
        static const std::unordered_set<sv> all{"http", "https", "www", "com", "net", "org", "js", "css", "html", "php", "jpg", "png", "gif", "images", "static"};
        return all.count(w) != 0;
    }
    static bool applies(const Rule& r, const Request& q) {
        if (!(r.kinds & q.kind)) return false;
        if (r.party && (r.party > 0) != q.third) return false;
        return domainsAllow(r.domains, q.page, '|');
    }
    static bool matches(const Rule& r, const Request& q) {
        if (!applies(r, q)) return false;
        sv u = q.url;
        if (r.start) return glob(r.pattern, u, r.end);
        if (r.host) {
            for (sv h = q.host; !h.empty();) {
                if (glob(r.pattern, u.substr(size_t(h.data() - u.data())), r.end)) return true;
                size_t dot = h.find('.');
                if (dot == sv::npos) break;
                h.remove_prefix(dot + 1);
            }
            return false;
        }
        if (r.pattern.empty()) return true;
        char first = r.pattern[0];
        for (size_t i = 0; i <= u.size(); i++) {
            if (first != '*' && first != '^') {
                i = u.find(first, i);
                if (i == sv::npos) return false;
            }
            if (glob(r.pattern, u.substr(i), r.end)) return true;
            if (first == '*') return false;                     // glob has tried every place already
        }
        return false;
    }
    std::vector<Rule> rules;
    std::unordered_map<sv, std::vector<uint32_t>> byHost, byWord;
    std::vector<uint32_t> loose;
};

class Lists {
public:
    size_t skipped = 0;

    void add(const QByteArray& text) {
        texts.push_back(std::make_unique<std::string>(text.constData(), size_t(text.size())));
        sv all = *texts.back();
        while (!all.empty()) {
            size_t nl = all.find('\n');
            sv line = all.substr(0, nl);
            all = nl == sv::npos ? sv() : all.substr(nl + 1);
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
            while (!line.empty() && line.front() == ' ') line.remove_prefix(1);
            if (line.size() < 3 || line[0] == '!' || line[0] == '[') continue;
            if (!hiding(line)) network(line);
        }
    }

    // the request is to be stopped
    bool blocks(const Request& q) const {
        if (block.find(q, [](const Rule& r) { return r.important; })) return true;
        if (!block.find(q, [](const Rule& r) { return !r.important; })) return false;
        return !allow.find(q, [](const Rule&) { return true; });
    }
    // an exception for the page itself: Document (leave it alone), GenericHide, ElemHide
    bool pageExcepted(sv url, uint32_t what) const {
        Request q(url, url, what);
        return allow.find(q, [](const Rule&) { return true; }) != nullptr;
    }

    // what to hide on this host only, and what the rules for everywhere must leave alone there
    QStringList hideOn(sv host) const { return pick(special, host); }
    QStringList keepOn(sv host) const { return pick(spared, host); }
    // what to hide on every page
    QStringList hideEverywhere() const {
        QStringList out;
        out.reserve(qsizetype(generic.size()));
        for (auto& [sel, not_on] : generic) if (!sparedAll.count(sel) && not_on.empty()) out << QString::fromUtf8(sel.data(), qsizetype(sel.size()));
        return out;
    }
    size_t count() const { return block.size() + allow.size() + generic.size() + special.size(); }
    size_t loose() const { return block.looseCount() + allow.looseCount(); }

private:
    struct Hide { sv selector, domains; };
    using ByHost = std::unordered_map<sv, std::vector<Hide>>;

    static QStringList pick(const ByHost& from, sv host) {
        QStringList out;
        QSet<QString> seen;
        for (sv h = host; !h.empty();) {
            if (auto it = from.find(h); it != from.end())
                for (const Hide& r : it->second) if (domainsAllow(r.domains, host, ',')) {
                    QString s = QString::fromUtf8(r.selector.data(), qsizetype(r.selector.size()));
                    if (!seen.contains(s)) seen.insert(s), out << s;
                }
            size_t dot = h.find('.');
            if (dot == sv::npos) break;
            h.remove_prefix(dot + 1);
        }
        return out;
    }

    // true when the line was a hiding rule (kept or left out)
    bool hiding(sv line) {
        size_t at = line.find('#');
        while (at != sv::npos && at + 1 < line.size()) {
            sv rest = line.substr(at);
            bool plain = rest.substr(0, 2) == "##", spare = rest.substr(0, 3) == "#@#";
            if (plain || spare) {
                sv sel = rest.substr(plain ? 2 : 3), domains = line.substr(0, at);
                if (domains.find_first_of("/ ") != sv::npos) return domains.find(' ') != sv::npos;
                keep(sel, domains, spare);
                return true;
            }
            if (rest.substr(0, 3) == "#?#" || rest.substr(0, 3) == "#$#" || rest.substr(0, 3) == "#%#" || rest.substr(0, 4) == "#@?#" ||
                rest.substr(0, 4) == "#@$#" || rest.substr(0, 4) == "#$?#" || rest.substr(0, 4) == "#@%#") { skipped++; return true; }
            at = line.find('#', at + 1);
        }
        return line[0] == '#' ;                                 // a comment of a hosts file
    }
    void keep(sv sel, sv domains, bool spare) {
        static const char* beyond[] = {":has-text(", ":matches-", ":upward(", ":xpath(", ":remove(", ":style(", ":-abp-", ":others(", ":watch-attr",
                                       ":min-text-length", ":nth-ancestor", ":remove-attr", ":remove-class", ":contains(", ":if(", ":if-not(", ":shadow("};
        if (sel.empty() || sel[0] == '+' || sel[0] == '^' || sel.find_first_of("{}") != sv::npos) { skipped++; return; }
        for (const char* b : beyond) if (sel.find(b) != sv::npos) { skipped++; return; }
        bool named = false;
        for (sv rest = domains; !rest.empty();) {
            size_t cut = rest.find(',');
            sv d = rest.substr(0, cut);
            rest = cut == sv::npos ? sv() : rest.substr(cut + 1);
            if (d.empty() || d[0] == '~') continue;
            named = true;
            if (d.size() > 2 && d.substr(d.size() - 2) == ".*") continue;
            (spare ? spared : special)[d].push_back({sel, domains});
        }
        if (named) return;
        if (spare) sparedAll.insert(sel); else generic.push_back({sel, domains});
    }

    void network(sv line) {
        Rule r;
        bool exception = line.substr(0, 2) == "@@";
        if (exception) line.remove_prefix(2);
        // options after the last $ (a $ inside a regular expression is not one)
        size_t dollar = line.rfind('$');
        bool regex = line.size() > 1 && line[0] == '/' && (line.back() == '/' || (dollar != sv::npos && dollar > 1 && line[dollar - 1] == '/'));
        sv options;
        if (dollar != sv::npos && dollar + 1 < line.size() && line[dollar + 1] != '/' && !(regex && line.back() == '/')) options = line.substr(dollar + 1), line = line.substr(0, dollar);
        if (regex || line.empty()) { skipped++; return; }
        if (line.substr(0, 8) == "0.0.0.0 " || line.substr(0, 10) == "127.0.0.1 ") {        // a hosts file
            line = line.substr(line.find(' ') + 1);
            if (line.find_first_of(" #") != sv::npos || line == "localhost" || line == "0.0.0.0") return;
            texts.push_back(std::make_unique<std::string>(lower(line) + "^"));
            r.pattern = *texts.back(), r.host = true;
            block.add(r);
            return;
        }
        uint32_t yes = 0, no = 0;
        while (!options.empty()) {
            size_t cut = options.find(',');
            sv o = options.substr(0, cut);
            options = cut == sv::npos ? sv() : options.substr(cut + 1);
            bool neg = !o.empty() && o[0] == '~';
            if (neg) o.remove_prefix(1);
            static const std::unordered_map<sv, uint32_t> kinds{
                {"script", Script}, {"image", Image}, {"stylesheet", Style}, {"css", Style}, {"xmlhttprequest", Xhr}, {"xhr", Xhr}, {"subdocument", Frame},
                {"frame", Frame}, {"font", Font}, {"media", Media}, {"object", Object}, {"ping", Ping}, {"beacon", Ping}, {"websocket", Socket}, {"other", Other},
                {"popup", Popup}, {"popunder", Popup}, {"document", Document}, {"doc", Document}, {"generichide", GenericHide}, {"ghide", GenericHide},
                {"elemhide", ElemHide}, {"ehide", ElemHide}, {"all", Usual | Popup}};
            if (auto it = kinds.find(o); it != kinds.end()) { (neg ? no : yes) |= it->second; continue; }
            if (o == "third-party" || o == "3p") { r.party = neg ? -1 : 1; continue; }
            if (o == "first-party" || o == "1p") { r.party = neg ? 1 : -1; continue; }
            if (o == "important") { r.important = true; continue; }
            if (o.substr(0, 7) == "domain=") { r.domains = o.substr(7); continue; }
            if (o.substr(0, 5) == "from=") { r.domains = o.substr(5); continue; }
            if (o == "match-case" || o.substr(0, 9) == "redirect=" || o == "_") continue;
            skipped++;                                          // a rule that does something else: not guessed at
            return;
        }
        if (yes || no) r.kinds = yes ? (yes & ~no) : (uint32_t(Usual) & ~no);
        if (!exception) r.kinds &= ~uint32_t(Document | GenericHide | ElemHide);
        if (!r.kinds) { skipped++; return; }
        if (line.substr(0, 2) == "||") r.host = true, line.remove_prefix(2);
        else if (line[0] == '|') r.start = true, line.remove_prefix(1);
        if (!line.empty() && line.back() == '|') r.end = true, line.remove_suffix(1);
        while (!line.empty() && line.back() == '*') r.end = false, line.remove_suffix(1);
        if (!r.host && !r.start) while (!line.empty() && line[0] == '*') line.remove_prefix(1);
        if (line.empty() && r.domains.empty() && !(r.kinds & (Document | ElemHide | GenericHide))) { skipped++; return; }
        if (std::any_of(line.begin(), line.end(), [](char c) { return c >= 'A' && c <= 'Z'; })) {
            texts.push_back(std::make_unique<std::string>(lower(line)));
            line = *texts.back();
        }
        r.pattern = line;
        (exception ? allow : block).add(r);
    }

    std::vector<std::unique_ptr<std::string>> texts;
    Table block, allow;
    std::vector<std::pair<sv, sv>> generic;
    std::unordered_set<sv> sparedAll;
    ByHost special, spared;
};

}  // namespace blocker
