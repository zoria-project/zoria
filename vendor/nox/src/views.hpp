// views.hpp — NOX's work, drawn four ways from what it did (core.hpp): the tasks as a network, the files as a tree, the
// flow of tokens, and the matrices one layer of the model multiplies by, to scale. Each draws itself small, for the strip
// at the side, or large. Nothing in them is made up: what the server does not tell is said, not guessed.
#pragma once
#include "core.hpp"
#include "theme.hpp"

#include <QHelpEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QWheelEvent>
#include <QWidget>

#include <cmath>

namespace ui {
using namespace nox;

struct Look {
    apptheme::Theme t;
    QColor bg, alt, raised, fg, dim, faint, line, lineDim, accent, onAccent, critical, amber;
    QFont font, small;
    int radius = 0;
    void from(const apptheme::Theme& th) {
        t = th;
        bg = QColor(t.bg), alt = QColor(t.bgAlt), raised = QColor(t.bgRaised), fg = QColor(t.fg), dim = QColor(t.fgDim), faint = QColor(t.fgFaint), line = QColor(t.line), lineDim = QColor(t.lineDim);
        accent = QColor(t.accent), onAccent = QColor(t.onAccent), critical = QColor(t.critical), amber = QColor(t.amber);
        font = QFont(t.font), font.setPixelSize(t.fontNormal);            // the shell writes the sizes scaled; uiScale is for lengths
        small = QFont(t.font), small.setPixelSize(std::max(9, t.fontSmall));
        radius = std::min(t.radius, 8);
    }
    QColor mix(const QColor& a, const QColor& b, double f) const { return QColor(apptheme::mix(a.name(), b.name(), f)); }
    QColor half() const { return mix(faint, dim, .5); }               // words that matter less, yet are read
};

enum Which { Tasks, Files, Flow, Matrices };
inline const char* title(int w) { static const char* n[] = {"TASKS", "FILES", "FLOW", "MATRICES"}; return n[w]; }
inline QString seconds(double ms) { return ms >= 60000 ? QString::number(qRound(ms / 60000)) + " min" : QString::number(ms / 1000, 'f', ms >= 10000 ? 0 : 1) + " s"; }
inline QString grouped(double n) { return QLocale(QLocale::English).toString(qint64(n)); }

class Drawn {
public:
    Drawn(const Core& core, const Look& look) : c(core), k(look) {}
    double walk = 0;                                                  // how far the walk through the layers has come, in layers
    int scroll = 0;
    QList<QPair<QRectF, QString>> tips, places;                       // places: the files of the tree that open, where they are drawn
    QString under;                                                    // the one under the pointer

    // the few words beside a view's name
    QString aside(int w) const {
        if (w == Tasks) { int all = 0, done = 0; for (const Task& t : c.tasks) if (t.id != "goal" && t.state != "dropped") { ++all; if (t.state == "done") ++done; } return all ? QString("%1 / %2").arg(done).arg(all) : QString(); }
        if (w == Files) { int n = 0; for (const Touched& f : c.files) n += f.changed(); return n ? QString("%1 changed").arg(n) : c.files.isEmpty() ? QString() : QString("%1 read").arg(c.files.size()); }
        if (w == Flow) return c.totals.n ? shortNumber(c.totals.prompt + c.totals.cache) + " in, " + shortNumber(c.totals.predicted) + " out" : QString();
        if (c.shape.isEmpty()) return {};
        return c.computing() ? QString("layer %1 / %2").arg(int(walk) % layers() + 1).arg(layers()) : QString("still");
    }
    void paint(QPainter& p, const QRectF& r, int w, bool small) {
        tips.clear(), places.clear();
        p.setRenderHint(QPainter::Antialiasing);
        p.setFont(k.small);
        if (w == Tasks) tasks(p, r, small); else if (w == Files) files(p, r, small); else if (w == Flow) flow(p, r, small); else matrices(p, r, small);
    }
    int layers() const { return std::max(1, c.shape.value("layers").toInt()); }
    // The walk is a drawing: the machine is hundreds of times faster. It keeps the machine's pace, slowed down: a slow
    // model walks slowly, a quick one quickly. This is how long one layer takes in it, in seconds.
    double layerSeconds() const { return c.phase == "write" && c.rate > 0 ? std::clamp(500.0 / (c.rate * layers()), .4, 3.0) : .5; }

private:
    const Core& c;
    const Look& k;

    void say(QPainter& p, const QRectF& r, const QString& t) { p.setPen(k.half()); p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, t); }
    void text(QPainter& p, double x, double y, double w, const QString& t, const QColor& col, Qt::Alignment a = Qt::AlignLeft, Qt::TextElideMode e = Qt::ElideRight) {
        const QFontMetricsF m(p.font());
        p.setPen(col);
        p.drawText(QRectF(x, y, w, m.height()), int(a | Qt::AlignVCenter) | Qt::TextSingleLine, m.elidedText(t, e, w));
    }

    // ------------------------------------------------------------------------------------------ the tasks
    struct Node { Task t; int depth = 0, row = 0, rows = 1; QPointF at; };
    void tasks(QPainter& p, const QRectF& r, bool small) {
        QList<Node> all;
        for (const Task& t : c.tasks) { Node n; n.t = t; all << n; }
        if (all.isEmpty()) { if (!small || !c.busy) say(p, r, "Its tasks appear here as it plans them."); return; }
        QHash<QString, int> at;
        for (int i = 0; i < all.size(); ++i) at.insert(all[i].t.id, i);
        QHash<QString, int> depth;
        std::function<int(const QString&, QStringList)> d = [&](const QString& id, QStringList seen) -> int {
            if (depth.contains(id)) return depth[id];
            if (id == "goal") return depth[id] = 0;
            if (seen.contains(id)) return 1;                          // a loop in what the model wrote: cut it
            seen << id;
            int m = 0;
            for (const QString& x : all[at[id]].t.deps) if (at.contains(x)) m = std::max(m, d(x, seen));
            return depth[id] = m + 1;
        };
        int deepest = 0;
        QMap<int, int> rows;
        for (Node& n : all) { n.depth = d(n.t.id, {}); n.row = rows[n.depth]++; deepest = std::max(deepest, n.depth); }
        const double inset = small ? 10 : 70, top = small ? 6 : 18, bottom = small ? 6 : 34;
        for (Node& n : all) {
            n.rows = rows[n.depth];
            n.at = {r.left() + inset + (deepest ? n.depth * (r.width() - 2 * inset) / deepest : 0), r.top() + top + (n.row + .5) * (r.height() - top - bottom) / n.rows};
        }
        const Node* active = nullptr;
        for (const Node& n : all) if (n.t.state == "doing" && n.t.id != "goal") { active = &n; break; }
        for (const Node& n : all) {
            QStringList deps;
            for (const QString& x : n.t.deps) if (at.contains(x)) deps << x;
            if (deps.isEmpty() && n.t.id != "goal" && at.contains("goal")) deps << "goal";
            for (const QString& x : deps) {
                const QPointF a = all[at[x]].at, b = n.at;
                QPainterPath path(a);
                path.cubicTo({(a.x() + b.x()) / 2, a.y()}, {(a.x() + b.x()) / 2, b.y()}, b);
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(&n == active ? k.accent : n.t.state == "todo" || n.t.state == "dropped" ? k.lineDim : k.faint, 1, n.t.state == "todo" || n.t.state == "dropped" ? Qt::DashLine : Qt::SolidLine));
                p.drawPath(path);
            }
        }
        if (active && !small) {                                       // its tool calls circle the task in hand
            QList<const Tool*> mine;
            for (const Tool& t : c.tools) if (t.task == active->t.id) mine << &t;
            while (mine.size() > 8) mine.removeFirst();
            for (int i = 0; i < mine.size(); ++i) {
                const double a = -M_PI / 2 + i * 2 * M_PI / double(mine.size());
                const QPointF dir(std::cos(a), std::sin(a)), s = active->at + dir * 30;
                const QString& st = mine[i]->state;
                const QColor col = st == "running" ? k.accent : st == "error" ? k.critical : st == "waiting" ? k.amber : st == "denied" ? k.faint : k.dim;
                p.setPen(QPen(k.lineDim, 1));
                p.drawLine(active->at + dir * 9, s);
                p.setPen(Qt::NoPen), p.setBrush(col);
                p.drawEllipse(s, 4, 4);
                tips << qMakePair(QRectF(s.x() - 7, s.y() - 7, 14, 14), mine[i]->name + (mine[i]->summary.isEmpty() ? QString() : " · " + mine[i]->summary) + " · " + st);
            }
        }
        for (const Node& n : all) {
            const bool hot = &n == active, done = n.t.state == "done", no = n.t.state == "dropped", goal = n.t.id == "goal";
            const double rad = small ? (hot ? 5 : 4) : hot ? 9 : 7.5;
            p.setBrush(done || goal ? k.dim : k.bg);
            p.setPen(QPen(hot ? k.accent : done || goal ? k.dim : k.faint, hot ? 2 : 1));
            p.drawEllipse(n.at, rad, rad);
            if (no) p.drawLine(n.at + QPointF(-rad - 2, rad + 2), n.at + QPointF(rad + 2, -rad - 2));
            if (small) continue;
            const double w = std::clamp((r.width() - 2 * inset) / std::max(1, deepest) - 12, 90.0, 190.0);
            const QRectF box(std::clamp(n.at.x() - w / 2, r.left(), std::max(r.left(), r.right() - w)), n.at.y() + (hot ? 38 : 14), w, 2 * QFontMetricsF(k.small).height());
            p.setPen(hot ? k.fg : done || goal ? k.dim : k.half());
            // neighbours one step apart may stand close: every other column of a single row says its name above
            const bool above = n.rows == 1 && n.depth % 2 == 1 && deepest > 3;
            p.drawText(above ? box.translated(0, -(hot ? 76 : 28) - box.height()) : box, int(Qt::AlignHCenter | (above ? Qt::AlignBottom : Qt::AlignTop)) | Qt::TextWordWrap, goal ? p.fontMetrics().elidedText(n.t.title, Qt::ElideRight, int(w * 1.8)) : n.t.title);
            tips << qMakePair(QRectF(n.at.x() - 10, n.at.y() - 10, 20, 20), n.t.title + " · " + n.t.state);
        }
    }

    // ------------------------------------------------------------------------------------------ the files
    struct Row { QString branch, name; bool dir; const Touched* f; };
    QList<Row> rows() const {
        struct Dir { QMap<QString, Dir> dirs; QMap<QString, const Touched*> files; const Touched* f = nullptr; };
        Dir top;
        for (const Touched& f : c.files) {
            QStringList parts = f.path.split('/', Qt::SkipEmptyParts);
            parts.removeAll(".");
            if (parts.isEmpty()) continue;
            Dir* d = &top;
            for (int i = 0; i + 1 < parts.size(); ++i) d = &d->dirs[parts[i]];
            // only "ls" says it is a folder when nothing inside it was touched
            if (f.ops.size() == 1 && f.ops.contains("ls")) d->dirs[parts.last()].f = &f; else d->files[parts.last()] = &f;
        }
        QList<Row> out;
        std::function<void(Dir&, const QString&)> walkIn = [&](Dir& d, const QString& pre) {
            for (auto i = d.dirs.begin(); i != d.dirs.end(); ++i) if (const Touched* f = d.files.take(i.key())) i->f = f;       // a folder it searched is its folder's row
            qsizetype left = d.dirs.size() + d.files.size();
            for (auto i = d.dirs.begin(); i != d.dirs.end(); ++i) { const bool last = --left == 0; out << Row{pre + (last ? "└─ " : "├─ "), i.key() + "/", true, i->f}; walkIn(*i, pre + (last ? "   " : "│  ")); }
            for (auto i = d.files.begin(); i != d.files.end(); ++i) { const bool last = --left == 0; out << Row{pre + (last ? "└─ " : "├─ "), i.key(), false, *i}; }
        };
        walkIn(top, "");
        return out;
    }
    void files(QPainter& p, const QRectF& r, bool small) {
        const QList<Row> list = rows();
        if (list.isEmpty()) { say(p, r, "The files it reads and changes grow here."); return; }
        const double h = QFontMetricsF(k.small).height() + (small ? 3 : 6), head = small ? 0 : h;
        if (!small) text(p, r.left(), r.top(), r.width(), tilde(c.workspace) + "/", k.half(), Qt::AlignLeft, Qt::ElideLeft);
        const int fit = std::max(1, int((r.height() - head) / h));
        scroll = std::clamp(scroll, 0, std::max(0, int(list.size()) - fit));
        const Touched* latest = c.files.isEmpty() ? nullptr : &c.files.last();
        int from = scroll;
        if (small && list.size() > fit) { int mark = 0; for (int i = 0; i < list.size(); ++i) if (list[i].f == latest) mark = i; from = std::clamp(mark - fit / 2, 0, int(list.size()) - fit); }      // the strip follows the last one touched
        for (int i = from; i < list.size() && i < from + fit; ++i) {
            const Row& w = list[i];
            const double y = r.top() + head + (i - from) * h;
            const bool edited = w.f && w.f->changed();
            QString what;
            if (edited) what = QString("+%1 −%2").arg(w.f->added).arg(w.f->removed); else if (w.f) what = w.f->ops.contains("read") ? "read" : w.f->ops.contains("grep") ? "searched" : "listed";
            const double right = what.isEmpty() ? 0 : QFontMetricsF(k.small).horizontalAdvance(what) + 10;
            QFont f = k.small;
            f.setUnderline(w.f && w.f == latest);
            const double b = QFontMetricsF(k.small).horizontalAdvance(w.branch);
            if (!small && w.f && !w.dir) {                            // a click opens it: its text, and what changed in it
                const QRectF row(r.left() - 4, y - 2, r.width() + 8, h);
                places << qMakePair(row, w.f->path);
                if (under == w.f->path) p.fillRect(row, k.alt);
            }
            text(p, r.left(), y, b, w.branch, k.faint);
            p.setFont(f);
            text(p, r.left() + b, y, std::max(10.0, r.width() - right - b), w.name, edited || (!small && w.f && under == w.f->path) ? k.fg : w.dir ? k.half() : k.dim, Qt::AlignLeft, Qt::ElideMiddle);
            p.setFont(k.small);
            if (right > 0) text(p, r.right() - right, y, right, what, edited ? k.accent : k.half(), Qt::AlignRight);
        }
    }

    // ------------------------------------------------------------------------------------------ the flow
    static QString sourceName(const QString& s) { return s.startsWith("attach:") ? s.mid(7) : s.startsWith("file:") ? s.mid(5).section('/', -1) : s.startsWith("tool:") ? s.mid(5) + " (tool)" : s == "user" ? "your words" : s == "assistant" ? "its answers" : s; }
    void flow(QPainter& p, const QRectF& r, bool small) {
        QList<Source> in;
        for (const Source& s : c.context) if (s.tokens > 0) in << s;
        std::sort(in.begin(), in.end(), [](const Source& a, const Source& b) { return a.tokens > b.tokens; });
        if (in.size() > 6) { int rest = 0; while (in.size() > 5) rest += in.takeLast().tokens; in << Source{"other", rest}; }
        QList<QPair<QString, double>> outs;
        for (const auto& o : {qMakePair(QString("answer"), c.wrote.answer), qMakePair(QString("reasoning"), c.wrote.reasoning), qMakePair(QString("tool calls"), c.wrote.tools)}) if (o.second > 0) outs << o;
        if (in.isEmpty() && outs.isEmpty()) { say(p, r, "What it reads and writes flows here."); return; }
        const double lineH = QFontMetricsF(k.small).height(), label = small ? 0 : std::min(150.0, r.width() * .26), top = r.top() + (small ? 4 : lineH + 10), bottom = r.bottom() - (small ? 4 : lineH + 10);
        const double x0 = r.left() + label + (small ? 0 : 8), mx = r.left() + r.width() * (small ? .58 : .5) - 6, mw = small ? 8 : 12, x2 = r.right() - label - (small ? 0 : 8), H = bottom - top;
        auto ribbon = [&](double ax, double ay, double ah, double bx, double by, double bh, const QColor& col) {
            QPainterPath q({ax, ay});
            const double m = (ax + bx) / 2;
            q.cubicTo({m, ay}, {m, by}, {bx, by});
            q.lineTo(bx, by + bh);
            q.cubicTo({m, by + bh}, {m, ay + ah}, {ax, ay + ah});
            q.closeSubpath();
            p.fillPath(q, col);
        };
        double sum = 0;
        for (const Source& s : in) sum += s.tokens;
        const double gap = small ? 4 : 7, room = std::max(10.0, H - gap * double(std::max<qsizetype>(0, in.size() - 1)));
        double y = top, my = top, prev = -1e9;
        QList<double> ly;
        QList<QPair<double, double>> bars;
        for (const Source& s : in) {
            const double h = std::max(1.5, room * s.tokens / sum), mh = H * s.tokens / sum;
            const bool yours = s.name == "user" || s.name.startsWith("attach:");
            const QColor col = yours ? k.accent : s.name == "desktop" ? k.amber : k.mix(k.bg, k.dim, s.name == "system" || s.name == "assistant" || s.name == "other" ? .45 : .75);
            ribbon(x0, y, h, mx, my, mh, yours ? k.mix(k.bg, col, .85) : k.mix(k.bg, col, .7));
            prev = std::max(y + h / 2 - lineH / 2, prev + lineH), ly << prev;
            bars << qMakePair(y, h);
            y += h + gap, my += mh;
        }
        if (!small) {                                                 // the names never on top of each other: pushed down, then back up from the bottom
            double next = r.bottom() - 2 * lineH;
            for (qsizetype i = ly.size() - 1; i >= 0; --i) { ly[i] = std::min(ly[i], next); next = ly[i] - lineH; }
            for (qsizetype i = 0; i < in.size(); ++i) text(p, r.left(), ly[i], label, sourceName(in[i].name) + "  " + shortNumber(in[i].tokens), k.dim, Qt::AlignRight, Qt::ElideLeft);
        }
        p.setPen(QPen(k.line, 1)), p.setBrush(k.bg);
        p.drawRect(QRectF(mx + .5, top + .5, mw, H - 1));
        double ot = 0;
        for (const auto& o : outs) ot += o.second;
        const double oroom = H * .6 - 8 * double(std::max<qsizetype>(0, outs.size() - 1));
        double oy = top + H * .2, sy = top + H * .2 + 4 * double(std::max<qsizetype>(0, outs.size() - 1));
        prev = -1e9;
        for (const auto& o : outs) {
            const double h = std::max(1.5, oroom * o.second / ot);
            const QColor col = o.first == "answer" ? k.fg : o.first == "reasoning" ? k.faint : k.dim;
            ribbon(mx + mw + 1, sy, h, x2, oy, h, k.mix(k.bg, col, .85));
            prev = std::max(oy + h / 2 - lineH / 2, prev + lineH);
            if (!small) text(p, x2 + 8, prev, label, o.first, o.first == "answer" ? k.fg : k.dim);
            oy += h + 8, sy += h;
        }
        if (small || !c.totals.n) return;
        QString readLine = "read " + shortNumber(c.totals.prompt) + (c.totals.promptMs > 0 ? " in " + seconds(c.totals.promptMs) + ", " + shortNumber(c.totals.prompt * 1000 / c.totals.promptMs) + " a second" : "") + (c.totals.cache > 0 ? "; " + shortNumber(c.totals.cache) + " it still knew" : "");
        text(p, r.left(), r.top(), r.width(), readLine, k.dim, Qt::AlignHCenter);
        text(p, r.left(), r.bottom() - lineH, r.width(), "wrote " + shortNumber(c.totals.predicted) + (c.totals.predictedMs > 0 ? " in " + seconds(c.totals.predictedMs) + ", " + QString::number(c.totals.predicted * 1000 / c.totals.predictedMs, 'f', 1) + " a second" : ""), k.dim, Qt::AlignHCenter);
    }

    // ------------------------------------------------------------------------------------------ the matrices
    void matrices(QPainter& p, const QRectF& r, bool small) {
        const QJsonArray mats = c.shape.value("mats").toArray();
        const double lineH = QFontMetricsF(k.small).height();
        const bool on = c.computing();
        auto contextBar = [&](double y) {
            const int used = c.contextTokens();
            text(p, r.left(), y, r.width(), "context", k.dim);
            text(p, r.left(), y, r.width(), (c.contextUsed || !used ? QString() : QString("about ")) + grouped(used) + (c.nCtx ? " / " + grouped(c.nCtx) : QString()), k.fg, Qt::AlignRight);
            p.setPen(QPen(k.faint, 1)), p.setBrush(Qt::NoBrush);
            const QRectF bar(r.left() + .5, std::floor(y + lineH + 4) + .5, r.width() - 1, 12);
            p.drawRect(bar);
            if (c.nCtx) p.fillRect(QRectF(bar.left() + .5, bar.top() + .5, (bar.width() - 1) * std::min(1.0, double(used) / c.nCtx), 11), k.dim);
        };
        if (mats.isEmpty()) {
            const QString why = !c.connected ? "The model's matrices are drawn here, to scale, once a model answers." : c.destination != "local" ? "A model on someone else's computer does not say what it is made of." : "This server does not say what its model is made of, so there is nothing true to draw.";
            say(p, small ? r : r.adjusted(0, 0, 0, -3 * lineH), why);
            if (!small && c.connected) contextBar(r.bottom() - lineH - 20);
            return;
        }
        // the sizes: every rectangle as wide as what goes out of it and as high as what comes in, the longer side lying down
        struct M { QString n, part; double w, h, in, out; };
        QList<M> att, ff;
        for (const auto& v : mats) {
            const QJsonObject o = v.toObject();
            M m{o.value("n").toString(), o.value("part").toString(), 0, 0, o.value("in").toDouble(), o.value("out").toDouble()};
            const bool first = m.part == "att" || m.part == "out";
            m.w = first ? (m.part == "out" ? m.in : m.out) : std::max(m.in, m.out), m.h = first ? (m.part == "out" ? m.out : m.in) : std::min(m.in, m.out);
            (first ? att : ff) << m;
        }
        const double strip = small ? 12 : 22, gap = small ? 5 : 14, between = att.isEmpty() || ff.isEmpty() ? 0 : small ? 12 : 30, rowGap = small ? 4 : 10;
        const double top = r.top() + (small ? 0 : 2 * lineH + 12), foot = small ? 0 : 3 * lineH + 46;
        double aw = 0, ah = 0, fw = 0, fh = 0;
        for (const M& m : att) aw += m.w, ah = std::max(ah, m.h);
        for (const M& m : ff) fw = std::max(fw, m.w), fh += m.h;
        const double wide = r.width() - strip - gap - between - (small ? 4 : 18) - gap * double(att.size()), high = r.bottom() - foot - top;
        const double scale = std::max(1e-6, std::min(wide / std::max(1.0, aw + fw), std::min((high - rowGap * double(std::max<qsizetype>(0, ff.size() - 1))) / std::max(1.0, fh), high / std::max(1.0, ah))));

        // where in the layer the walk is, each part taking its share of the multiplications
        double qa = 0, o = 0, up = 0, down = 0;
        for (const M& m : att) (m.part == "out" ? o : qa) += m.in * m.out;
        for (const M& m : ff) (m.part == "down" ? down : up) += m.in * m.out;
        const double all = std::max(1.0, qa + o + up + down), at = walk - std::floor(walk);
        const int layer = int(walk) % layers();
        double from = 0;
        QHash<QString, double> done;
        for (const auto& [part, share] : QList<QPair<QString, double>>{{"att", qa / all}, {"out", o / all}, {"up", up / all}, {"down", down / all}}) { done[part] = share > 0 ? std::clamp((at - from) / share, 0.0, 1.0) : 1; from += share; }
        const double pen = small ? 1.5 : c.phase == "read" ? 5 : 2;   // reading takes many tokens at once
        auto draw = [&](const M& m, double x, double y) {
            const QRectF b(std::floor(x) + .5, std::floor(y) + .5, std::max(2.0, std::round(m.w * scale)), std::max(2.0, std::round(m.h * scale)));
            const double f = on ? done[m.part] : 0;
            const bool hot = on && f > 0 && f < 1;
            p.fillRect(b, k.alt);
            if (f > 0) p.fillRect(QRectF(b.left(), b.top(), b.width() * f, b.height()), hot ? k.mix(k.bg, k.fg, .17) : k.raised);
            p.setBrush(Qt::NoBrush), p.setPen(QPen(hot ? k.fg : k.half(), 1));
            p.drawRect(b);
            if (hot) p.fillRect(QRectF(b.left() + (b.width() - pen) * f, b.top(), pen, b.height()), k.accent);
            return b;
        };
        double x = r.left();
        p.fillRect(QRectF(x, top, on && c.phase == "read" ? (small ? 3 : 8) : 2, std::max(2.0, ah * scale)), on ? k.accent : k.faint);      // what comes in
        x += small ? 4 : 18;
        for (const M& m : att) {
            const QRectF b = draw(m, x, top);
            if (!small) {
                const double w = std::max(b.width(), 28.0);
                text(p, b.center().x() - w / 2, top - lineH - 4, w, m.n, k.dim, Qt::AlignHCenter);
                tips << qMakePair(b, QString("%1: %2 × %3").arg(m.n, grouped(m.in), grouped(m.out)));
            }
            x = b.right() + gap;
        }
        const double fx = x + between;
        double y = top;
        const double experts = c.shape.value("experts").toDouble(), usedExperts = c.shape.value("used").toDouble();
        for (const M& m : ff) {
            const QRectF b = draw(m, fx, y);
            const QString size = m.n + "  " + grouped(m.in) + " × " + grouped(m.out) + (experts > 0 && usedExperts > 0 ? QString("  × %1 of %2 experts").arg(usedExperts).arg(experts) : QString());
            if (!small && b.height() > lineH + 4) text(p, b.left() + 6, b.top() + 3, b.width() - 12, size, on && done[m.part] > 0 && done[m.part] < 1 ? k.fg : k.dim);
            if (!small) tips << qMakePair(b, size);
            y = b.bottom() + rowGap;
        }
        const double height = std::max(std::max(2.0, ah * scale), y - rowGap - top), step = height / layers();
        const double sx = small ? r.right() - strip : std::min(r.right() - strip, fx + fw * scale + (small ? 6 : 16));
        for (int i = 0; i < layers(); ++i) p.fillRect(QRectF(sx, top + i * step, strip, std::max(.7, step * .72)), on && i == layer ? k.accent : on && i < layer ? k.dim : k.lineDim);
        if (small) return;
        if (!att.isEmpty()) text(p, r.left(), r.top(), fx - r.left() - 10, "attention", k.dim);
        if (!ff.isEmpty()) text(p, fx, r.top(), 160, "feed-forward", k.dim);
        text(p, sx + strip - 160, r.top(), 160, on ? QString("layer %1 / %2").arg(layer + 1).arg(layers()) : QString("%1 layers").arg(layers()), k.fg, Qt::AlignRight);
        // the heads, under the attention's matrices, when there is room for the words
        const double heads = c.shape.value("heads").toDouble(), kv = c.shape.value("kv").toDouble(), under = top + ah * scale + 10;
        if (heads > 0 && under + lineH < r.bottom() - foot) text(p, r.left(), under, std::max(60.0, fx - r.left() - 12), kv > 0 && kv != heads ? QString("%1 heads, %2 for K and V").arg(heads).arg(kv) : QString("%1 heads").arg(heads), k.dim);
        const double cy = std::min(std::max(y - rowGap, top + ah * scale + 10 + lineH) + 24, r.bottom() - foot + 14);
        contextBar(cy);
        // the weights' count, and attention's, which grows with every token already in the conversation
        const double n = c.contextTokens(), window = c.shape.value("window").toDouble();
        const double looking = c.shape.value("attn").toDouble() * n + c.shape.value("attnWindow").toDouble() * (window > 0 ? std::min(n, window) : n);
        const double mults = c.shape.value("mults").toDouble() + looking, fy = std::min(cy + 2 * lineH + 26, r.bottom() - lineH);
        QString said = shortNumber(mults) + " multiplications a token";
        if (looking >= 1) said += " (" + shortNumber(looking) + " of them attention over " + grouped(n) + " tokens)";
        if (const int loops = c.shape.value("loops").toInt(); loops > 1)
            said += QString(" · blocks %1–%2 run %3×").arg(c.shape.value("loopFrom").toInt() + 1).arg(c.shape.value("loopTo").toInt()).arg(loops);
        if (on && c.rate > 0) said += ", " + shortNumber(mults * c.rate) + " a second";
        if (c.rate > 0 && on) said += QString(" · %1 tokens/s %2").arg(c.rate, 0, 'f', c.rate < 10 ? 1 : 0).arg(c.phase == "read" ? "read" : "written");
        else if (c.lastWrite > 0) said += QString(" · last answer %1 tokens/s").arg(c.lastWrite, 0, 'f', c.lastWrite < 10 ? 1 : 0) + (c.lastRead > 0 ? QString(", prompt %1").arg(c.lastRead, 0, 'f', 0) : QString());
        text(p, r.left(), fy, r.width() * .62, said, k.dim);
        if (on) text(p, r.left() + r.width() * .55, fy, r.width() * .45, c.phase == "write" && c.rate > 0 ? "a drawing, " + grouped(std::round(layers() * layerSeconds() * c.rate)) + "× slower than it is" : "the walk is a drawing", k.half(), Qt::AlignRight);
        else text(p, r.left() + r.width() * .55, fy, r.width() * .45, "nothing is computed", k.half(), Qt::AlignRight);
    }
};

// a view as large as it gets, with what stands under the pointer said
class Large : public QWidget {
public:
    int which = Matrices;
    Drawn d;
    std::function<void(const QString&)> opened = [](const QString&) {};
    Large(const Core& c, const Look& k) : d(c, k) { setMinimumSize(280, 200); setMouseTracking(true); }
protected:
    QString at(const QPointF& p) const { if (which == Files) for (const auto& f : d.places) if (f.first.contains(p)) return f.second; return {}; }
    void point(const QString& to) { if (to == d.under) return; d.under = to; if (to.isEmpty()) unsetCursor(); else setCursor(Qt::PointingHandCursor); update(); }
    void mouseMoveEvent(QMouseEvent* e) override { point(at(e->position())); }
    void leaveEvent(QEvent*) override { point({}); }
    void mouseReleaseEvent(QMouseEvent* e) override { if (const QString f = at(e->position()); e->button() == Qt::LeftButton && !f.isEmpty()) point({}), opened(f); }
    void paintEvent(QPaintEvent*) override { QPainter p(this); d.paint(p, QRectF(rect()).adjusted(0, 0, -1, -1), which, false); }
    void wheelEvent(QWheelEvent* e) override { if (which != Files) { e->ignore(); return; } d.scroll -= e->angleDelta().y() / 40; update(); }
    bool event(QEvent* e) override {
        if (e->type() == QEvent::ToolTip) {
            auto* h = static_cast<QHelpEvent*>(e);
            for (const auto& t : d.tips) if (t.first.contains(h->pos())) { QToolTip::showText(h->globalPos(), t.second.toHtmlEscaped(), this); return true; }
            QToolTip::hideText();
            return true;
        }
        return QWidget::event(e);
    }
};

}  // namespace ui
