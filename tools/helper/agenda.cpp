// agenda.cpp — your events from local calendars, for the shell's calendar and CONTROL (services/Agenda.qml).
//   zoria-helper agenda [--from YYYY-MM-DD] [--days N] SOURCE...
// A SOURCE is an .ics file or a folder that holds them (a vdir, as vdirsyncer and khal keep them: one event per file,
// any depth). Nothing is fetched and nothing is written. Prints one JSON object:
//   {"events": [{"title", "start", "end", "allDay", "location", "calendar"}], "sources": N, "error": ""}
// Times are local, ISO 8601 with the offset, sorted by start. Repeating events (RRULE: daily, weekly, monthly, yearly;
// INTERVAL, COUNT, UNTIL, WKST, BYDAY with ordinals, BYMONTHDAY, BYMONTH, BYSETPOS) are expanded within the window, EXDATE
// and RDATE honoured, a moved occurrence (RECURRENCE-ID) replaces the one it moves. A TZID is read from the system's
// time zone data; one it does not know (some calendar programs write their own names) is taken as local time.
#include "common.hpp"
#include "parts.hpp"

#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

using namespace helper;

namespace agenda {

static const size_t MAX_FILES = 2000;
static const long long MAX_BYTES = 20LL * 1024 * 1024;

// ------------------------------------------------------------------------------------------------ time
// A moment as seconds since the epoch, or a whole day; times are turned into epochs as soon as they are read.
struct When {
    bool valid = false;
    bool allDay = false;
    long long epoch = 0;            // the moment; for a whole day: local midnight of that day
    int y = 0, m = 0, d = 0;        // the calendar date (local) it was written as
    int hh = 0, mm = 0, ss = 0;
    std::string tz;                 // "" local, "UTC", or a zone name
};

static long long epochIn(const std::string& tz, int y, int m, int d, int hh, int mm, int ss) {
    // mktime in the wanted zone: TZ is switched for the call (the helper has one thread here)
    std::string old = env("TZ");
    bool had = getenv("TZ") != nullptr;
    if (!tz.empty()) setenv("TZ", tz == "UTC" ? "UTC0" : (":" + tz).c_str(), 1);
    tzset();
    struct tm t{};
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = hh; t.tm_min = mm; t.tm_sec = ss; t.tm_isdst = -1;
    long long e = (long long)mktime(&t);
    if (!tz.empty()) { if (had) setenv("TZ", old.c_str(), 1); else unsetenv("TZ"); tzset(); }
    return e;
}

static bool knownZone(const std::string& tz) {
    if (tz.empty() || tz.find("..") != std::string::npos) return false;
    std::string dir = env("TZDIR", "/usr/share/zoneinfo");
    return exists(dir + "/" + tz);
}

static void fill(When& w) {
    if (w.allDay) w.epoch = epochIn("", w.y, w.m, w.d, 0, 0, 0);
    else w.epoch = epochIn(w.tz, w.y, w.m, w.d, w.hh, w.mm, w.ss);
    w.valid = true;
}

// a DATE or DATE-TIME value with its TZID parameter
static When parseWhen(const std::string& value, const std::map<std::string, std::string>& params) {
    When w;
    std::string v = trim(value);
    auto vp = params.find("VALUE");
    bool date = (vp != params.end() && vp->second == "DATE") || (v.size() == 8);
    if (v.size() < 8) return w;
    w.y = atoi(v.substr(0, 4).c_str()); w.m = atoi(v.substr(4, 2).c_str()); w.d = atoi(v.substr(6, 2).c_str());
    if (w.m < 1 || w.m > 12 || w.d < 1 || w.d > 31) return When{};          // the months' tables are asked with these
    if (date) { w.allDay = true; fill(w); return w; }
    if (v.size() < 15 || v[8] != 'T') return w;
    w.hh = atoi(v.substr(9, 2).c_str()); w.mm = atoi(v.substr(11, 2).c_str()); w.ss = atoi(v.substr(13, 2).c_str());
    if (v.size() > 15 && v[15] == 'Z') w.tz = "UTC";
    else {
        auto tp = params.find("TZID");
        if (tp != params.end()) {
            std::string tz = tp->second;
            if (!tz.empty() && tz[0] == '/') tz = tz.substr(1);       // "/Europe/Warsaw" as some programs write it
            if (knownZone(tz)) w.tz = tz;
        }
    }
    fill(w);
    return w;
}

// the same wall clock (or date) shifted by days or months, in the event's own zone (so a weekly 9:00 stays 9:00
// across a change of daylight saving time)
static When shifted(const When& base, int y, int m, int d) {
    When w = base;
    w.y = y; w.m = m; w.d = d;
    fill(w);
    return w;
}

static int daysIn(int y, int m) {
    static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : n[m - 1];
}
// 0 = Monday ... 6 = Sunday
static int weekday(int y, int m, int d) {
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    int s = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;     // 0 = Sunday
    return (s + 6) % 7;
}
static long long dayNumber(int y, int m, int d) {          // days since 1970-01-01 (proleptic Gregorian)
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static void fromDayNumber(long long z, int& y, int& m, int& d) {
    z += 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    long long doe = z - era * 146097;
    long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long yy = yoe + era * 400;
    long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long long mp = (5 * doy + 2) / 153;
    d = int(doy - (153 * mp + 2) / 5 + 1);
    m = int(mp < 10 ? mp + 3 : mp - 9);
    y = int(yy + (m <= 2));
}

static std::string iso(long long epoch) {
    time_t t = (time_t)epoch;
    struct tm lt;
    localtime_r(&t, &lt);
    char buf[64];
    long off = lt.tm_gmtoff;
    snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d%c%02ld:%02ld", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour,
             lt.tm_min, lt.tm_sec, off < 0 ? '-' : '+', labs(off) / 3600, (labs(off) % 3600) / 60);
    return buf;
}

// ------------------------------------------------------------------------------------------------ iCalendar
struct Prop { std::string name; std::map<std::string, std::string> params; std::string value; };
struct Comp { std::string kind; std::vector<Prop> props; std::vector<Comp> kids; };

static std::string unescape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char c = s[++i];
            out += c == 'n' || c == 'N' ? '\n' : c;
        } else out += s[i];
    }
    return out;
}

static Prop parseLine(const std::string& line) {
    Prop p;
    // NAME;PARAM=V;PARAM="V:x":VALUE — the value starts at the first colon outside quotes
    size_t i = 0;
    bool quoted = false;
    size_t colon = std::string::npos;
    for (; i < line.size(); i++) {
        if (line[i] == '"') quoted = !quoted;
        else if (line[i] == ':' && !quoted) { colon = i; break; }
    }
    std::string head = colon == std::string::npos ? line : line.substr(0, colon);
    p.value = colon == std::string::npos ? "" : line.substr(colon + 1);
    auto parts = split(head, ';');
    p.name = lower(parts[0]);
    for (auto& c : p.name) c = char(toupper((unsigned char)c));
    for (size_t k = 1; k < parts.size(); k++) {
        auto eq = parts[k].find('=');
        if (eq == std::string::npos) continue;
        std::string key = parts[k].substr(0, eq), val = parts[k].substr(eq + 1);
        for (auto& c : key) c = char(toupper((unsigned char)c));
        if (val.size() >= 2 && val.front() == '"' && val.back() == '"') val = val.substr(1, val.size() - 2);
        p.params[key] = val;
    }
    return p;
}

static bool parseCalendar(const std::string& text, Comp& root) {
    // unfold: a line starting with a space or a tab continues the one before
    std::vector<std::string> lines;
    for (auto& raw : split(text, '\n')) {
        std::string l = raw;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (!l.empty() && (l[0] == ' ' || l[0] == '\t') && !lines.empty()) lines.back() += l.substr(1);
        else if (!l.empty()) lines.push_back(l);
    }
    std::vector<Comp*> stack;
    root.kind = "ROOT";
    stack.push_back(&root);
    for (auto& l : lines) {
        Prop p = parseLine(l);
        if (p.name == "BEGIN") {
            Comp c;
            c.kind = trim(p.value);
            for (auto& ch : c.kind) ch = char(toupper((unsigned char)ch));
            stack.back()->kids.push_back(c);
            stack.push_back(&stack.back()->kids.back());
        } else if (p.name == "END") {
            if (stack.size() > 1) stack.pop_back();
        } else stack.back()->props.push_back(p);
    }
    for (auto& k : root.kids) if (k.kind == "VCALENDAR") return true;
    return false;
}

static const Prop* prop(const Comp& c, const std::string& name) {
    for (auto& p : c.props) if (p.name == name) return &p;
    return nullptr;
}

// a DURATION such as P1D, PT1H30M, -P1W
static long long duration(const std::string& s) {
    long long sign = 1, total = 0, n = 0;
    bool time = false;
    for (char c : s) {
        if (c == '-') sign = -1;
        else if (c == 'P' || c == '+') {}
        else if (c == 'T') time = true;
        else if (isdigit((unsigned char)c)) n = n * 10 + (c - '0');
        else {
            if (c == 'W') total += n * 7 * 86400;
            else if (c == 'D') total += n * 86400;
            else if (c == 'H' && time) total += n * 3600;
            else if (c == 'M' && time) total += n * 60;
            else if (c == 'S' && time) total += n;
            n = 0;
        }
    }
    return sign * total;
}

// ------------------------------------------------------------------------------------------------ repeats
struct Rule {
    std::string freq;
    int interval = 1, count = -1, wkst = 0;     // wkst: the weekday a week begins with, it decides which week is the "second" one
    bool hasUntil = false;
    When until;
    std::vector<std::pair<int, int>> byday;     // (ordinal, weekday 0=Mon); ordinal 0 = every
    std::vector<int> bymonthday, bymonth, bysetpos;
};

static Rule parseRule(const std::string& value) {
    Rule r;
    static const char* names[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
    for (auto& part : split(value, ';')) {
        auto eq = part.find('=');
        if (eq == std::string::npos) continue;
        std::string k = part.substr(0, eq), v = part.substr(eq + 1);
        for (auto& c : k) c = char(toupper((unsigned char)c));
        if (k == "FREQ") r.freq = v;
        else if (k == "INTERVAL") r.interval = std::max(1, atoi(v.c_str()));
        else if (k == "COUNT") r.count = atoi(v.c_str());
        else if (k == "UNTIL") { r.until = parseWhen(v, {}); r.hasUntil = r.until.valid; if (r.until.allDay) r.until.epoch += 86399; }
        else if (k == "BYDAY")
            for (auto& d : split(v, ',')) {
                if (d.size() < 2) continue;
                std::string name = d.substr(d.size() - 2);
                int ord = d.size() > 2 ? atoi(d.substr(0, d.size() - 2).c_str()) : 0;
                for (int w = 0; w < 7; w++) if (name == names[w]) r.byday.push_back({ord, w});
            }
        else if (k == "WKST") { for (int w = 0; w < 7; w++) if (trim(v) == names[w]) r.wkst = w; }
        else if (k == "BYMONTHDAY") for (auto& d : split(v, ',')) r.bymonthday.push_back(atoi(d.c_str()));
        else if (k == "BYMONTH") for (auto& d : split(v, ',')) r.bymonth.push_back(atoi(d.c_str()));
        else if (k == "BYSETPOS") for (auto& d : split(v, ',')) r.bysetpos.push_back(atoi(d.c_str()));
    }
    return r;
}

static bool hasMonth(const Rule& r, int m) { return r.bymonth.empty() || std::find(r.bymonth.begin(), r.bymonth.end(), m) != r.bymonth.end(); }

// BYSETPOS: only the 1st, the last (-1) … of a sorted set
template <class T> static void pick(std::vector<T>& set, const std::vector<int>& places) {
    if (places.empty()) return;
    std::vector<T> keep;
    for (int p : places) {
        int i = p > 0 ? p - 1 : int(set.size()) + p;
        if (i >= 0 && i < (int)set.size()) keep.push_back(set[size_t(i)]);
    }
    std::sort(keep.begin(), keep.end());
    keep.erase(std::unique(keep.begin(), keep.end()), keep.end());
    set = keep;
}

// the days of one month a monthly (or yearly-by-month) rule picks
static std::vector<int> monthDays(const Rule& r, int y, int m, int startDay) {
    std::vector<int> out;
    int n = daysIn(y, m);
    if (!r.byday.empty()) {
        for (auto& [ord, wd] : r.byday) {
            std::vector<int> all;
            for (int d = 1; d <= n; d++) if (weekday(y, m, d) == wd) all.push_back(d);
            if (ord == 0) out.insert(out.end(), all.begin(), all.end());
            else if (ord > 0 && ord <= (int)all.size()) out.push_back(all[ord - 1]);
            else if (ord < 0 && -ord <= (int)all.size()) out.push_back(all[all.size() + ord]);
        }
        if (!r.bymonthday.empty()) {
            std::vector<int> keep;
            for (int d : out)
                for (int md : r.bymonthday) if (d == (md > 0 ? md : n + md + 1)) keep.push_back(d);
            out = keep;
        }
    } else if (!r.bymonthday.empty()) {
        for (int md : r.bymonthday) { int d = md > 0 ? md : n + md + 1; if (d >= 1 && d <= n) out.push_back(d); }
    } else if (startDay <= n) out.push_back(startDay);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    pick(out, r.bysetpos);
    return out;
}

// the days of one year a yearly rule picks, as day numbers. Without BYMONTH a weekday is counted through the whole year
// ("the last Friday of the year"), and a day of the month is meant in every month.
static std::vector<long long> yearDays(const Rule& r, int y, const When& start) {
    std::vector<long long> out;
    if (!r.byday.empty() && r.bymonth.empty() && r.bymonthday.empty()) {
        const long long first = dayNumber(y, 1, 1), last = dayNumber(y, 12, 31);
        for (auto& [ord, wd] : r.byday) {
            const long long from = first + (wd - weekday(y, 1, 1) + 7) % 7, n = (last - from) / 7 + 1;
            if (ord == 0) for (long long k = 0; k < n; k++) out.push_back(from + 7 * k);
            else if (std::abs(ord) <= n) out.push_back(from + 7 * (ord > 0 ? ord - 1 : n + ord));
        }
    } else {
        Rule inMonth = r;
        inMonth.bysetpos.clear();
        std::vector<int> months = r.bymonth;
        if (months.empty() && !r.bymonthday.empty()) for (int m = 1; m <= 12; m++) months.push_back(m);
        if (months.empty()) months.push_back(start.m);
        for (int m : months)
            if (m >= 1 && m <= 12) for (int d : monthDays(inMonth, y, m, start.d)) out.push_back(dayNumber(y, m, d));
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    pick(out, r.bysetpos);
    return out;
}

// every start of the series up to `end` (the first one included), honouring COUNT and UNTIL
static std::vector<When> expand(const When& start, const Rule& r, long long end) {
    std::vector<When> out;
    int count = 0;
    auto take = [&](const When& w) -> bool {          // false: the series is over
        if (r.hasUntil && w.epoch > r.until.epoch) return false;
        if (r.count >= 0 && count >= r.count) return false;
        if (w.epoch < start.epoch) return true;     // before DTSTART: not an occurrence, not counted
        count++;
        if (w.epoch > end) return false;
        out.push_back(w);
        return true;
    };
    long long day0 = dayNumber(start.y, start.m, start.d);
    const int LIMIT = 5000;                         // periods to look at: enough for years of daily events
    if (r.freq == "DAILY") {
        for (int i = 0; i < LIMIT * 4; i++) {
            int y, m, d;
            fromDayNumber(day0 + (long long)i * r.interval, y, m, d);
            if (!hasMonth(r, m)) continue;
            if (!r.byday.empty()) { bool ok = false; for (auto& bd : r.byday) ok = ok || bd.second == weekday(y, m, d); if (!ok) continue; }
            if (!r.bymonthday.empty()) { bool ok = false; for (int md : r.bymonthday) ok = ok || md == d || (md < 0 && d == daysIn(y, m) + md + 1); if (!ok) continue; }
            if (!take(shifted(start, y, m, d))) break;
        }
    } else if (r.freq == "WEEKLY") {
        auto place = [&](int wd) { return (wd - r.wkst + 7) % 7; };      // in the event's own week
        const int first = place(weekday(start.y, start.m, start.d));
        std::vector<int> days;
        for (auto& bd : r.byday) days.push_back(place(bd.second));
        if (days.empty()) days.push_back(first);
        std::sort(days.begin(), days.end());
        days.erase(std::unique(days.begin(), days.end()), days.end());
        bool going = true;
        for (int i = 0; i < LIMIT && going; i++)
            for (int wd : days) {
                int y, m, d;
                fromDayNumber(day0 - first + (long long)i * 7 * r.interval + wd, y, m, d);
                if (!hasMonth(r, m)) continue;
                if (!take(shifted(start, y, m, d))) { going = false; break; }
            }
    } else if (r.freq == "MONTHLY") {
        bool going = true;
        for (int i = 0; i < LIMIT && going; i++) {
            int total = (start.y * 12 + start.m - 1) + i * r.interval;
            int y = total / 12, m = total % 12 + 1;
            if (!hasMonth(r, m)) continue;
            for (int d : monthDays(r, y, m, start.d))
                if (!take(shifted(start, y, m, d))) { going = false; break; }
        }
    } else if (r.freq == "YEARLY") {
        bool going = true;
        for (int i = 0; i < LIMIT && going; i++) {
            for (long long n : yearDays(r, start.y + i * r.interval, start)) {
                int y, m, d;
                fromDayNumber(n, y, m, d);
                if (!take(shifted(start, y, m, d))) { going = false; break; }
            }
        }
    } else take(start);
    return out;
}

// ------------------------------------------------------------------------------------------------ events
struct Event { std::string title, start, end, location, calendar; long long s = 0; bool allDay = false; };

static void collect(const Comp& cal, const std::string& name, long long from, long long to, std::vector<Event>& out) {
    // the moved occurrences: UID -> start of the occurrence they replace
    std::map<std::string, std::set<long long>> moved;
    std::vector<const Comp*> events;
    for (auto& k : cal.kids) {
        if (k.kind != "VEVENT") continue;
        events.push_back(&k);
        const Prop* rid = prop(k, "RECURRENCE-ID");
        const Prop* uid = prop(k, "UID");
        if (rid && uid) moved[uid->value].insert(parseWhen(rid->value, rid->params).epoch);
    }
    for (const Comp* ev : events) {
        const Prop* ds = prop(*ev, "DTSTART");
        if (!ds) continue;
        When s = parseWhen(ds->value, ds->params);
        if (!s.valid) continue;
        const Prop* st = prop(*ev, "STATUS");
        if (st && lower(trim(st->value)) == "cancelled") continue;
        long long len;
        if (const Prop* de = prop(*ev, "DTEND")) { When e = parseWhen(de->value, de->params); len = e.valid ? e.epoch - s.epoch : 3600; }
        else if (const Prop* du = prop(*ev, "DURATION")) len = duration(du->value);
        else len = s.allDay ? 86400 : 3600;
        const Prop* sum = prop(*ev, "SUMMARY");
        const Prop* loc = prop(*ev, "LOCATION");
        std::string title = trim(sum ? unescape(sum->value) : "");
        if (title.empty()) title = "(no title)";
        std::string where = trim(loc ? unescape(loc->value) : "");
        std::vector<When> starts;
        const Prop* rr = prop(*ev, "RRULE");
        if (rr && !prop(*ev, "RECURRENCE-ID")) {
            starts = expand(s, parseRule(rr->value), to);
            for (auto& p : ev->props)
                if (p.name == "RDATE")
                    for (auto& v : split(p.value, ',')) { When w = parseWhen(v, p.params); if (w.valid) starts.push_back(shifted(w, w.y, w.m, w.d)); }
            std::set<long long> skip;
            for (auto& p : ev->props)
                if (p.name == "EXDATE")
                    for (auto& v : split(p.value, ',')) { When w = parseWhen(v, p.params); if (w.valid) skip.insert(w.epoch); }
            const Prop* uid = prop(*ev, "UID");
            if (uid && moved.count(uid->value)) skip.insert(moved[uid->value].begin(), moved[uid->value].end());
            std::vector<When> keep;
            for (auto& w : starts) if (!skip.count(w.epoch)) keep.push_back(w);
            starts = keep;
        } else starts.push_back(s);
        for (auto& w : starts) {
            long long e = w.epoch + len;
            if (w.allDay) {                                 // whole days end at a local midnight (a DST change makes a day 23 or 25 h)
                int y, m, d;
                fromDayNumber(dayNumber(w.y, w.m, w.d) + (long long)((len + 43200) / 86400), y, m, d);
                e = epochIn("", y, m, d, 0, 0, 0);
            }
            if (e <= from || w.epoch >= to) continue;
            out.push_back({title, iso(w.epoch), iso(e), where, name, w.epoch, w.allDay});
        }
    }
}

static void files(const std::string& path, std::vector<std::string>& out) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || out.size() >= MAX_FILES) return;
    if (S_ISREG(st.st_mode)) { if (endsWith(lower(path), ".ics")) out.push_back(path); return; }
    if (!S_ISDIR(st.st_mode)) return;
    auto names = listDir(path);
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        if (out.size() >= MAX_FILES) return;
        std::string p = path + "/" + n;
        if (stat(p.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) files(p, out);
        else if (S_ISREG(st.st_mode) && endsWith(lower(n), ".ics")) out.push_back(p);
    }
}

int main(const std::vector<std::string>& args) {
    std::string since;
    int days = 92;
    std::vector<std::string> sources;
    for (size_t i = 0; i < args.size(); i++) {
        if (args[i] == "--from" && i + 1 < args.size()) since = args[++i];
        else if (args[i] == "--days" && i + 1 < args.size()) days = std::max(1, atoi(args[++i].c_str()));
        else sources.push_back(args[i]);
    }
    tzset();
    int y, m, d;
    if (since.size() >= 10) { y = atoi(since.substr(0, 4).c_str()); m = atoi(since.substr(5, 2).c_str()); d = atoi(since.substr(8, 2).c_str()); }
    else {                                           // the first of last month's... a month before the first of this one
        time_t t = time(nullptr);
        struct tm lt;
        localtime_r(&t, &lt);
        fromDayNumber(dayNumber(lt.tm_year + 1900, lt.tm_mon + 1, 1) - 31, y, m, d);
    }
    long long from = epochIn("", y, m, d, 0, 0, 0);
    int ey, em, ed;
    fromDayNumber(dayNumber(y, m, d) + days, ey, em, ed);
    long long to = epochIn("", ey, em, ed, 0, 0, 0);

    std::vector<std::string> found;
    for (auto& s : sources) {
        std::string p = s;
        if (startsWith(p, "~/")) p = env("HOME") + p.substr(1);
        files(p, found);
    }
    if (found.size() > MAX_FILES) found.resize(MAX_FILES);
    std::vector<Event> events;
    std::vector<std::string> errors;
    for (auto& f : found) {
        struct stat st;
        if (stat(f.c_str(), &st) != 0 || st.st_size > MAX_BYTES) continue;
        Comp root;
        if (!parseCalendar(readFile(f), root)) { errors.push_back(baseName(f) + ": not a calendar"); continue; }
        for (auto& cal : root.kids) {
            if (cal.kind != "VCALENDAR") continue;
            const Prop* cn = prop(cal, "X-WR-CALNAME");
            std::string name = cn ? trim(unescape(cn->value)) : "";
            if (name.empty()) {                       // a vdir's folder names the calendar; a lone file its stem
                std::string dir = f.substr(0, f.rfind('/'));
                std::string parent = baseName(dir);
                name = parent != "system" && !parent.empty() ? parent : baseName(f).substr(0, baseName(f).rfind('.'));
            }
            collect(cal, name, from, to, events);
        }
    }
    std::sort(events.begin(), events.end(), [](const Event& a, const Event& b) {
        if (a.s != b.s) return a.s < b.s;
        if (a.allDay != b.allDay) return a.allDay;
        return a.title < b.title;
    });
    js::Value list = js::Value::array();
    for (auto& e : events) {
        js::Value v = js::Value::object();
        list.push(v.set("title", e.title).set("start", e.start).set("end", e.end).set("allDay", e.allDay).set("location", e.location).set("calendar", e.calendar));
    }
    std::string err;
    for (size_t i = 0; i < errors.size() && i < 3; i++) err += (i ? "; " : "") + errors[i];
    js::Value out = js::Value::object();
    printf("%s\n", js::dump(out.set("events", list).set("sources", (long long)found.size()).set("error", err)).c_str());
    return 0;
}

}  // namespace agenda
