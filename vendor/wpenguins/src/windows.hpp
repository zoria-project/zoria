// windows.hpp: where the windows are, as the compositor tells it. Wayfire for now (its IPC: JSON, a little-endian length
// of four bytes before each message). Without one that is known the penguins have the ground and nothing else.
#pragma once
#include "flock.hpp"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QTimer>
#include <QtEndian>

#include <functional>

namespace windows {

struct Screen { flock::World world; bool full = false; };            // full: a window fills all of it and is in front
using Screens = QHash<QString, Screen>;                              // by the name of the output

inline flock::Rect rect(const QJsonObject& g) { return {g["x"].toDouble(), g["y"].toDouble(), g["width"].toDouble(), g["height"].toDouble()}; }

using Rest = QHash<qint64, QPointF>;                                 // from the middle of a window to the middle of its picture

// What list-outputs and list-views say, as worlds. While a window is carried Wayfire goes on telling its old geometry and
// only its picture (bbox) moves: then the window is where its picture is, less what lay between the two at rest.
inline Screens wayfire(const QJsonArray& outputs, const QJsonArray& views, bool carried, Rest& rest) {
    Screens all;
    for (const auto& v : outputs) {
        const QJsonObject o = v.toObject();
        const flock::Rect whole = rect(o["geometry"].toObject()), work = rect(o["workarea"].toObject());
        Screen s;
        s.world.width = whole.w, s.world.height = whole.h;
        s.world.top = work.h > 0 ? work.y : 0, s.world.ground = work.h > 0 ? work.bottom() : whole.h;
        all.insert(o["name"].toString(), s);
    }
    struct Seen { QString output; flock::Window w; bool above, full; double when; };
    std::vector<Seen> seen;
    Rest next;
    for (const auto& v : views) {
        const QJsonObject o = v.toObject();
        if (o["role"].toString() != "toplevel" || !o["mapped"].toBool() || o["minimized"].toBool()) continue;
        const auto s = all.constFind(o["output-name"].toString());
        flock::Rect r = rect(o["geometry"].toObject());               // from the corner of its output, on the workspace that is shown
        const flock::Rect seenAt = rect(o["bbox"].toObject());
        const QPointF apart(seenAt.x + seenAt.w / 2 - r.x - r.w / 2, seenAt.y + seenAt.h / 2 - r.y - r.h / 2);
        const qint64 id = o["id"].toInteger();
        if (!carried) next[id] = apart;
        else if (const auto was = rest.constFind(id); was != rest.constEnd()) r.x += std::round(apart.x() - was->x()), r.y += std::round(apart.y() - was->y());
        if (s == all.constEnd() || r.w < 1 || r.h < 1 || r.x >= s->world.width || r.y >= s->world.height || r.right() <= 0 || r.bottom() <= 0) continue;
        seen.push_back({s.key(), {id, r}, o["always-on-top"].toBool(), o["fullscreen"].toBool(), o["last-focus-timestamp"].toDouble()});
    }
    if (!carried) rest = next;
    // Wayfire brings to the front what it gives the keyboard to
    std::stable_sort(seen.begin(), seen.end(), [](const Seen& a, const Seen& b) { return a.above != b.above ? a.above : a.when > b.when; });
    for (const Seen& x : seen) { all[x.output].world.windows.push_back(x.w); all[x.output].full |= x.full; }
    return all;
}

class Wayfire : public QObject {
public:
    std::function<void(const Screens&)> tell;
    explicit Wayfire(const QString& path, QObject* parent = nullptr) : QObject(parent), m_path(path) {
        connect(&m_events, &QLocalSocket::connected, this, [this] { m_held.clear(), m_follow.stop(); send(m_events, "window-rules/events/watch"); ask(); });
        connect(&m_events, &QLocalSocket::readyRead, this, [this] { for (QJsonDocument d; take(m_events, m_heard, d);) heard(d.object()); });
        connect(&m_asks, &QLocalSocket::connected, this, [this] { m_open = 0, m_again = false; ask(); });
        connect(&m_asks, &QLocalSocket::readyRead, this, [this] { for (QJsonDocument d; take(m_asks, m_answer, d);) answered(d); });
        for (QLocalSocket* s : {&m_events, &m_asks}) connect(s, &QLocalSocket::stateChanged, this, [this](QLocalSocket::LocalSocketState st) { if (st == QLocalSocket::UnconnectedState) m_later.start(2000); });
        m_later.setSingleShot(true);
        connect(&m_later, &QTimer::timeout, this, [this] { join(); });
        connect(&m_follow, &QTimer::timeout, this, [this] { ask(); });
        join();
    }
    static QString socket() {
        if (const QString p = qEnvironmentVariable("WAYFIRE_SOCKET"); !p.isEmpty()) return p;
        const QString guess = qEnvironmentVariable("XDG_RUNTIME_DIR") + "/wayfire-" + qEnvironmentVariable("WAYLAND_DISPLAY") + "-.socket";
        return QFile::exists(guess) ? guess : QString();
    }

private:
    void join() {
        if (m_events.state() == QLocalSocket::UnconnectedState) m_heard.clear(), m_events.connectToServer(m_path);
        if (m_asks.state() == QLocalSocket::UnconnectedState) m_answer.clear(), m_asks.connectToServer(m_path);
    }
    static void send(QLocalSocket& s, const char* method) {
        const QByteArray b = QJsonDocument(QJsonObject{{"method", method}, {"data", QJsonObject{}}}).toJson(QJsonDocument::Compact);
        const quint32 n = qToLittleEndian(quint32(b.size()));
        s.write(reinterpret_cast<const char*>(&n), 4), s.write(b);
    }
    static bool take(QLocalSocket& s, QByteArray& in, QJsonDocument& out) {
        in += s.readAll();
        if (in.size() < 4) return false;
        const quint32 n = qFromLittleEndian<quint32>(in.constData());
        if (n > 64u << 20) { in.clear(); s.abort(); return false; }
        if (in.size() < qsizetype(n) + 4) return false;
        out = QJsonDocument::fromJson(in.mid(4, n)), in.remove(0, n + 4);
        return true;
    }
    // one question at a time; whatever happens meanwhile is one more question after it
    void ask() {
        if (m_asks.state() != QLocalSocket::ConnectedState) return;
        if (m_open) { m_again = true; return; }
        m_open = 2;
        send(m_asks, "window-rules/list-outputs");                    // Wayfire reads one message at a time: the next goes after the answer
    }
    void answered(const QJsonDocument& d) {
        if (m_open == 2) { m_outputs = d.array(), m_open = 1; send(m_asks, "window-rules/list-views"); return; }
        if (m_open != 1) return;
        m_open = 0;
        if (tell) tell(wayfire(m_outputs, d.array(), m_held.contains("move"), m_rest));
        if (std::exchange(m_again, false)) ask();
    }
    void heard(const QJsonObject& o) {
        const QString e = o["event"].toString();
        if (e == "plugin-activation-state-changed") {                  // while a window is carried it is asked for, also between its events
            const QString p = o["plugin"].toString();
            if (p != "move" && p != "resize") return;
            if (o["state"].toBool()) m_held.insert(p); else m_held.remove(p);
            if (m_held.isEmpty()) m_follow.stop(); else m_follow.start(80);
        }
        if (e == "view-title-changed" || e == "view-app-id-changed") return;
        ask();
    }

    QString m_path;
    QLocalSocket m_events, m_asks;
    QByteArray m_heard, m_answer;
    QJsonArray m_outputs;
    QSet<QString> m_held;
    Rest m_rest;
    QTimer m_later, m_follow;
    int m_open = 0;                                                   // answers still to come
    bool m_again = false;
};

}  // namespace windows
