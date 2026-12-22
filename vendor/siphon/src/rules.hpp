// rules.hpp — what SIPHON understands without fetching anything: a part of a recording ("1m30s", "1:30-2:45", the moment a
// link points at), a downloader's progress line, which tool a link is for, and the command that fetches it.
// Whole milliseconds throughout, so what is checked, shown and written into the file's name is one number.
#pragma once
#include <QJsonObject>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace rules {

using Re = QRegularExpression;
constexpr qint64 MaxMs = 1000LL * 3600 * 100000;

inline qint64 millis(const QString& text) {
    static const Re units(R"(^(?=\d)(?:(\d{1,9})\s*h)?\s*(?:(\d{1,9})\s*m(?:in)?)?\s*(?:(\d{1,9})\s*s?)?$)", Re::CaseInsensitiveOption);
    static const Re colons(R"(^(?:(?:(\d{1,9}):)?(\d{1,9}):)?(\d{1,9})(?:[.,](\d{1,3}))?$)");
    qint64 h, m, s, part = 0;
    if (const auto u = units.match(text); u.hasMatch() && text.contains(Re("[hms]", Re::CaseInsensitiveOption))) h = u.captured(1).toLongLong(), m = u.captured(2).toLongLong(), s = u.captured(3).toLongLong();
    else {
        const auto c = colons.match(text);
        if (!c.hasMatch()) return -1;
        h = c.captured(1).toLongLong(), m = c.captured(2).toLongLong(), s = c.captured(3).toLongLong();
        if ((!c.captured(2).isEmpty() && s >= 60) || (!c.captured(1).isEmpty() && m >= 60)) return -1;
        part = (c.captured(4) + "000").left(3).toLongLong();
    }
    const qint64 n = ((h * 60 + m) * 60 + s) * 1000 + part;
    return n <= MaxMs ? n : -1;
}

inline QString fraction(qint64 ms) {                                  // ".5" of 1500, "" of 1000
    if (!(ms % 1000)) return {};
    QString f = QString("%1").arg(ms % 1000, 3, 10, QChar('0'));
    while (f.endsWith('0')) f.chop(1);
    return "." + f;
}
inline QString seconds(qint64 ms) { return QString::number(ms / 1000) + fraction(ms); }
inline QString clock(qint64 ms) {
    const qint64 s = ms / 1000;
    const QString rest = QString("%1:%2").arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')) + fraction(ms);
    return s >= 3600 ? QString::number(s / 3600) + ":" + rest : rest;
}

struct Part { QString error, label, length, section, suffix; bool whole() const { return label.isEmpty(); } };

inline Part part(QString from, QString to) {
    from = from.trimmed(), to = to.trimmed();
    static const Re both(R"(^(\S.*?)\s*[-–—]\s*(\S.*)$)");             // "1:30-2:45" in the first field
    if (const auto m = both.match(from); to.isEmpty() && m.hasMatch()) { from = m.captured(1); to = m.captured(2); }
    if (from.isEmpty() && to.isEmpty()) return {"Enter a start or end time", {}, {}, {}, {}};
    const qint64 a = from.isEmpty() ? 0 : millis(from), b = to.isEmpty() ? 0 : millis(to);
    if (a < 0 || b < 0) return {"Use seconds, mm:ss, hh:mm:ss or 1m30s", {}, {}, {}, {}};
    if (!to.isEmpty() && b <= a) return {"End must be after start", {}, {}, {}, {}};
    Part p;
    p.label = clock(a) + " – " + (to.isEmpty() ? QString("end") : clock(b));
    p.length = to.isEmpty() ? QString("To end") : clock(b - a);
    p.section = "*" + seconds(a) + "-" + (to.isEmpty() ? QString("inf") : seconds(b));
    p.suffix = " [" + QString(p.label).replace(':', '-') + "]";
    return p;
}

// the moment a link points at (t=90, t=1m30s, start= and end=, #t=10,20), as the fields show it; both empty: none
inline std::pair<QString, QString> ofLink(const QString& url) {
    auto at = [&](const char* name) { return Re(QString("[?&#]%1=([^&#]+)").arg(name), Re::CaseInsensitiveOption).match(url).captured(1); };
    const QStringList t = (at("t").isEmpty() ? at("start") : at("t")).split(',');
    const QString end = t.value(1).isEmpty() ? at("end") : t.value(1);
    const qint64 a = t[0].isEmpty() ? -1 : millis(t[0]), b = end.isEmpty() ? -1 : millis(end);
    if (a <= 0 && b <= 0) return {};
    return {a > 0 ? clock(a) : QString(), b > std::max<qint64>(0, a) ? clock(b) : QString()};
}

// ---- progress --------------------------------------------------------------------------------------------------------
// One stream of several reaches 100 % before the file is there: only the end says 1.
inline double share(double n) { return std::isfinite(n) && n >= 0 ? std::min(0.99, n) : -1; }

struct Progress { bool is = false; double pct = -1; bool sized = false; QString speed, eta, size; };
inline Progress progress(const QString& line) {
    static const Re media(R"(^PROG\s+([^|]*)\|([^|]*)\|([^|]*)\|(.*)$)"), percent(R"((\d+(?:[.,]\d+)?)%)"),
        aria(R"(\[#\w+\s+[^/]+/([^ (\]]+)(?:\((\d+)%\))?.*?\])"), dl(R"(\bDL:([^\s\]]+))"), eta(R"(\bETA:([^\s\]]+))"), bar(R"(^#*\s*(\d+(?:[.,]\d+)?)%$)");
    auto number = [](QString s) { return s.replace(',', '.').toDouble() / 100; };
    Progress p;
    if (const auto m = media.match(line); m.hasMatch()) {
        auto clean = [](const QString& s) { const QString t = s.trimmed(); return t.compare("NA", Qt::CaseInsensitive) && t.compare("N/A", Qt::CaseInsensitive) && t.compare("Unknown", Qt::CaseInsensitive) ? t : QString(); };
        const auto n = percent.match(m.captured(1));
        p.is = p.sized = true, p.pct = n.hasMatch() ? share(number(n.captured(1))) : -1;
        p.speed = clean(m.captured(2)), p.eta = clean(m.captured(3)), p.size = clean(m.captured(4));
    } else if (const auto a = aria.match(line); a.hasMatch()) {
        p.is = p.sized = true, p.pct = a.captured(2).isEmpty() ? -1 : share(number(a.captured(2)));
        p.size = a.captured(1), p.eta = eta.match(line).captured(1);
        if (const auto s = dl.match(line); s.hasMatch()) p.speed = s.captured(1) + "/s";
    } else if (const auto b = bar.match(line); b.hasMatch()) p.is = true, p.pct = share(number(b.captured(1)));
    return p;
}

// ---- which tool, and how it is started -------------------------------------------------------------------------------
inline bool link(const QString& url) {
    static const Re ok(R"(^(https?|ftp|magnet):\S+$)", Re::CaseInsensitiveOption);
    return url.size() <= 8192 && ok.match(url).hasMatch();
}
inline QString toolFor(const QString& url, const QString& mode, const QStringList& has) {
    static const Re file(R"(\.(iso|img|zip|7z|rar|tar|gz|xz|zst|bz2|exe|msi|deb|rpm|appimage|pkg|pdf|epub|mp3|flac|ogg|wav|jpg|jpeg|png|gif|webp|torrent|apk|dmg|bin)(\?.*)?$)", Re::CaseInsensitiveOption);
    static const Re torrent(R"(^magnet:|\.torrent(\?|$))", Re::CaseInsensitiveOption);
    auto one = [&](const char* t) { return has.contains(t) ? QString(t) : QString(); };
    const QString plain = has.contains("aria2c") ? "aria2c" : one("curl");
    if (torrent.match(url).hasMatch()) return one("aria2c");
    if (mode == "video" || mode == "audio") return one("yt-dlp");
    if (mode == "file" || file.match(url).hasMatch() || !has.contains("yt-dlp")) return plain;
    return "yt-dlp";
}
// Why it failed, out of what the downloader said: aria2 ends with advice, its reason stands before that
inline QString why(const QStringList& lines) {
    static const QRegularExpression code(R"(errorCode=\d+\s+(.+)$)"), own(R"(^(?:ERROR:|curl: \(\d+\))\s*(.+)$)");
    for (const auto* re : {&code, &own})
        for (auto i = lines.crbegin(); i != lines.crend(); ++i) if (const auto m = re->match(*i); m.hasMatch()) return m.captured(1);
    return lines.isEmpty() ? QString() : lines.last();
}
inline QStringList command(const QString& tool, const QString& url, const QString& mode, const Part& part, const QString& dir) {
    if (tool == "aria2c") return {tool, "--dir=" + dir, "--summary-interval=1", "--console-log-level=notice", "--download-result=hide", "--seed-time=0", "--auto-file-renaming=true", url};
    if (tool == "curl") return {tool, "-fL", "--remote-name", "--remote-header-name", "--progress-bar", "-w", "FILE %{filename_effective}\\n", url};   // in the folder
    const bool audio = mode == "audio";
    QStringList a{tool, "--progress", "--newline", "--no-colors", "--no-playlist", "-P", dir, "-o", "%(title).180B" + part.suffix + ".%(ext)s",
                  "--progress-template", "download:PROG %(progress._percent_str)s|%(progress._speed_str)s|%(progress._eta_str)s|%(progress._total_bytes_str)s",
                  "--print", "before_dl:TITLE %(title)s", "--print", "after_move:FILE %(filepath)s"};
    if (!part.whole()) {
        a << "--download-sections" << part.section << "--force-keyframes-at-cuts";
        if (audio) a << "-f" << "bestaudio/best";
    }
    if (audio) a << "-x" << "--audio-format" << "mp3";
    return a << url;
}

}  // namespace rules
