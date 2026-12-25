// model.hpp — how a model starts, under the list of them: its context and what that costs, the backend, the cards and how
// the layers are shared between them, when it runs. Drawn and answered here; what it means is llama.hpp's.
#pragma once
#include "llama.hpp"
#include "ui.hpp"

#include <QIntValidator>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>

namespace ui {

class ModelPanel : public QWidget {
public:
    QString model, program;                                         // the file, and the llama-server that will run it
    llama::Need need;
    llama::Choice c, was;                                           // what is chosen; what the service was given last
    llama::Now now;
    QList<llama::Card> cards;
    bool served = false, asked = false;                             // the service runs this very model; the cards were asked for
    QString warn;                                                   // why it cannot start as it stands
    std::function<void()> onChange, onLeave;
    std::function<void(int, int)> onRow;                            // the setting the keys are at: its top and height
    std::function<void(const QString&)> onSetup;                    // a backend that is not here
    std::function<void(bool)> onLogin;

    explicit ModelPanel(QWidget* parent = nullptr) : QWidget(parent), own(new QLineEdit(this)), port(new QLineEdit(this)) {
        setFocusPolicy(Qt::StrongFocus), setMouseTracking(true);
        setAccessibleName("How the model starts");
        for (QLineEdit* e : {own, port}) e->setFrame(false), e->setStyleSheet("background:transparent"), e->setAlignment(Qt::AlignRight | Qt::AlignVCenter), e->setValidator(new QIntValidator(1, 1 << 24, e)), e->installEventFilter(this);
        own->setAccessibleName("Context of your own, in tokens"), port->setAccessibleName("Port");
        QObject::connect(own, &QLineEdit::editingFinished, this, [this] { const int n = own->text().toInt(); if (n >= 256 && n != c.ctx) c.ctx = need.ctxMax > 0 ? std::min(n, need.ctxMax) : n, changed(); else fields(); });
        QObject::connect(port, &QLineEdit::editingFinished, this, [this] { const int n = port->text().toInt(); if (n >= 1024 && n <= 65535 && n != c.port) c.port = n, changed(); else fields(); });
    }
    void show(const llama::Choice& x) { c = x; tidy(); fields(); settle(); }
    QList<llama::Card> offered() const { return llama::through(cards, backend()); }
    QList<llama::Card> chosen() const { QList<llama::Card> l; for (const auto& d : offered()) if (c.cards.contains(d.id)) l << d; return l; }
    QString backend() const {                                       // of the first chosen card; what the processor alone was chosen from is remembered
        for (const auto& d : cards) if (c.cards.contains(d.id)) return through.isEmpty() ? d.backend : through;
        return through.isEmpty() && !cards.isEmpty() ? cards.first().backend : through;
    }
    llama::Plan plan() const { return llama::plan(need, c, chosen()); }
    void restyle() {
        for (QLineEdit* e : {own, port}) { e->setFont(face(13, true)); QPalette p = e->palette(); p.setColor(QPalette::Text, ink.fg), p.setColor(QPalette::Base, ink.alt); e->setPalette(p); }
        settle();
    }
    void settle() { setFixedHeight(high()); place(); update(); }
    void setBackend(const QString& b) {
        QStringList names;
        for (const auto& d : chosen()) names << d.name;
        const bool had = !names.isEmpty();
        through = b, c.cards.clear();
        const auto all = llama::through(cards, b);
        for (const auto& d : all) if (names.contains(d.name)) c.cards << d.id;
        if (!had || c.cards.isEmpty()) if (!all.isEmpty()) c.cards = {all.first().id};
        changed();
    }
    void alone() { c.cards.clear(), c.layers = c.split = -1; changed(); }
    void toggle(const QString& id) {
        if (!c.cards.removeOne(id)) { QStringList in; for (const auto& d : offered()) if (c.cards.contains(d.id) || d.id == id) in << d.id; c.cards = in; }
        if (c.cards.size() != 2) c.split = -1;
        if (c.cards.isEmpty()) c.layers = -1;
        changed();
    }
    void setLayers(int n) { c.layers = n < 0 ? -1 : std::min(n, need.layers); changed(); }
    void setSplit(int s) { c.split = s < 0 ? -1 : std::min(s, 100); changed(); }
    int splitNow() const {                                          // the first card's share as it falls out
        const auto p = plan();
        if (p.on.size() != 2 || p.on[0].layers + p.on[1].layers == 0) return 50;
        return qRound(100.0 * p.on[0].layers / (p.on[0].layers + p.on[1].layers));
    }
    int layersNow() const { int n = 0; for (const auto& x : plan().on) n += x.layers; return n; }

protected:
    enum { Ctx, Backend, Cards, Split, Layers, When };
    struct Hit { QRectF r; int row, item; std::function<void()> f; };
    QLineEdit *own, *port;
    QString through;
    QList<Hit> hits;
    int row = Ctx, item = 0, drag = -1;
    QRectF bars[2];                                                 // the sliders: split, layers

    void tidy() {                                                   // cards that are gone (another build, a card unplugged) are not chosen
        QStringList in;
        for (const auto& d : cards) if (c.cards.contains(d.id)) in << d.id;
        if (asked) c.cards = in;
        if (!in.isEmpty()) { QString b; for (const auto& d : cards) if (d.id == in.first()) b = d.backend; if (in.size() == 1 || through.isEmpty()) through = b; }
        if (c.cards.size() != 2) c.split = -1;
        if (need.known() && c.layers > need.layers) c.layers = need.layers;
        if (need.ctxMax > 0) c.ctx = std::min(c.ctx, need.ctxMax);
        if (!rows().contains(row)) row = Ctx, item = 0;
    }
    void changed() { tidy(), fields(), settle(); if (onChange) onChange(); }
    void fields() { if (!own->hasFocus()) own->setText(QString::number(c.ctx)); if (!port->hasFocus()) port->setText(QString::number(c.port)); }
    QList<int> rows() const {
        QList<int> r{Ctx, Backend};
        if (!offered().isEmpty()) r << Cards;
        if (c.cards.size() == 2) r << Split;
        if (!c.cards.isEmpty() && need.known()) r << Layers;
        return r << When;
    }
    static int h(int r, int n) { return r == Ctx ? px(64) : r == Backend ? px(55) : r == Cards ? px(43) + n * px(50) : r == Split ? px(51) : r == Layers ? px(58) : px(56); }
    int high() const { int y = px(30); for (int r : rows()) y += h(r, int(offered().size())); return y + px(30) + (warn.isEmpty() ? 0 : px(20)); }
    int top(int want) const { int y = px(30); for (int r : rows()) { if (r == want) return y; y += h(r, int(offered().size())); } return y; }
    QRect portBox() const { return {width() - px(10) - px(70), top(When) + px(27), px(70), px(22)}; }
    void place() {
        own->setGeometry(width() - px(15) - px(64), top(Ctx) + px(27), px(64), px(28));
        const QRect p = portBox();
        port->setGeometry(p.adjusted(px(6), 1, -px(6), -1));
    }
    void resizeEvent(QResizeEvent*) override { place(); }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        hits.clear();
        panel(p, rect(), ink.alt);
        const int in = px(10), w = width() - 2 * in;
        const auto dev = offered();
        const auto use = chosen();
        const auto pl = plan();
        auto put = [&](QRectF r, int flags, const QString& s, QColor col, int size = 12, bool bold = false) { p.setFont(face(size, bold)), p.setPen(col), text(p, r, flags | Qt::AlignVCenter, s); };
        auto wide = [&](const QString& s, int size = 12, bool bold = false) { return QFontMetrics(face(size, bold)).horizontalAdvance(s); };
        auto head = [&](int r, const QString& name, const QString& note) {
            const int y = top(r);
            p.fillRect(in, y, w, 1, ink.lineDim);
            put(QRectF(in, y + px(6), w, px(16)), Qt::AlignLeft, name, hasFocus() && row == r ? ink.accent : ink.dim, 12, true);
            put(QRectF(in + wide(name, 12, true) + px(14), y + px(6), w - wide(name, 12, true) - px(14), px(16)), Qt::AlignRight, note, ink.faint);
            return y + px(26);
        };
        auto chip = [&](QRectF r, int ro, int it, bool on, bool off, std::function<void()> f) {
            const bool over = r.contains(mapFromGlobal(QCursor::pos())) && underMouse(), here = hasFocus() && row == ro && item == it;
            panel(p, r, on ? ink.accent : over ? ink.raised : QColor(Qt::transparent), on ? ink.accent : here ? ink.fg : off ? ink.lineDim : ink.line);
            hits << Hit{r, ro, it, std::move(f)};
        };
        // the title
        const QString title = "HOW IT STARTS: " + QFileInfo(model).completeBaseName();
        put(QRectF(in, px(6), w, px(18)), Qt::AlignLeft, title, ink.fg, 13, true);
        put(QRectF(in + std::min(w, wide(title, 13, true) + px(12)), px(6), std::max(0, w - wide(title, 13, true) - px(12)), px(18)), Qt::AlignRight,
            (need.known() ? QString("%1 layers").arg(need.layers) + (need.ctxMax ? "  ·  reads up to " + llama::k(need.ctxMax) : QString()) : QString("its file does not say what it needs")) + (hasFocus() ? "" : "  ·  → to change"), ink.dim);
        // the context
        int y = head(Ctx, "CONTEXT", "how much it keeps in mind, and what that costs");
        const QList<int> sizes = llama::contexts(need.ctxMax);
        const int ownW = px(150), gap = px(6), each = std::min(px(104), int((w - ownW) / std::max<qsizetype>(1, sizes.size())) - gap);
        for (int i = 0; i < sizes.size(); ++i) {
            const QRectF r(in + i * (each + gap), y, each, px(30));
            const bool on = sizes[i] == c.ctx;
            chip(r, Ctx, i, on, false, [this, n = sizes[i]] { c.ctx = n; changed(); });
            const QString cost = need.known() && need.context(sizes[i]) > 0 ? "+" + llama::gb(need.context(sizes[i])) : QString();
            put(r.adjusted(px(8), 0, -px(7), 0), Qt::AlignLeft, llama::k(sizes[i]), on ? ink.onAccent : ink.fg, 14, true);
            if (each >= px(72)) put(r.adjusted(px(8), 0, -px(7), 0), Qt::AlignRight, cost, on ? faded(ink.onAccent, .75) : ink.dim);
        }
        const QRectF mine(width() - in - ownW + gap, y, ownW - gap, px(30));
        panel(p, mine, Qt::transparent, own->hasFocus() ? ink.fg : ink.line);
        put(mine.adjusted(px(8), 0, 0, 0), Qt::AlignLeft, "your own:", ink.dim);
        // the backend
        y = head(Backend, "BACKEND", asked ? "what this llama-server can use; + installs one" : "asking llama-server…");
        double x = in;
        int it = 0;
        const QStringList have = llama::backends(cards);
        QStringList known{"Vulkan", "CUDA", "ROCm"};
        for (const QString& b : have) if (!known.contains(b)) known << b;
        auto tag = [&](const QString& s, bool on, bool off, std::function<void()> f) {
            const QRectF r(x, y, wide(s, 12, true) + px(18), px(23));
            chip(r, Backend, it++, on, off, std::move(f));
            put(r, Qt::AlignHCenter, s, on ? ink.onAccent : off ? ink.dim : ink.fg, 12, true);
            x += r.width() + gap;
        };
        for (const QString& b : known) {
            const bool here = have.contains(b);
            tag((here ? "" : "+ ") + b.toUpper(), here && !c.cards.isEmpty() && backend() == b, !here, [this, b, here] { if (here) setBackend(b); else if (onSetup) onSetup(b); });
        }
        tag("PROCESSOR ONLY", c.cards.isEmpty(), false, [this] { alone(); });
        // the cards
        if (!dev.isEmpty()) {
            y = head(Cards, "CARDS", dev.size() > 1 ? "pick both to share the model between them" : "");
            int at = 0;
            for (int i = 0; i < dev.size(); ++i, y += px(50)) {
                const auto& d = dev[i];
                const bool on = c.cards.contains(d.id);
                const QRectF r(in, y, w, px(46));
                chip(r, Cards, i, false, false, [this, id = d.id] { toggle(id); });
                if (on) panel(p, r, ink.raised, hasFocus() && row == Cards && item == i ? ink.accent : ink.dim);
                const QRectF tick(in + px(10), y + px(9), px(12), px(12));
                p.setPen(on ? ink.fg : ink.line), p.setBrush(Qt::NoBrush), p.drawRect(tick);
                if (on) p.fillRect(tick.adjusted(px(3), px(3), -px(3) + 1, -px(3) + 1), ink.accent);
                const llama::Place pa = on && at < pl.on.size() ? pl.on[at++] : llama::Place{};
                const double others = std::max(0.0, d.total - d.free), used = others + pa.weights + pa.context, spare = d.total - used;
                const bool tight = on && spare < 0;
                const QRectF line = r.adjusted(px(32), px(5), -px(10), -px(21));
                put(line, Qt::AlignLeft, d.name, ink.fg, 13, true);
                QString note = llama::gb(used) + " of " + llama::gb(d.total);
                if (on && need.known()) note = QString("%1 layers  ·  ").arg(pa.layers) + note + (tight ? "  ·  " + llama::gb(-spare) + " too much" : "  ·  " + llama::gb(spare) + " spare");
                const int nameW = wide(d.name, 13, true) + px(12), noteW = wide(note);
                put(line, Qt::AlignRight, note, tight ? ink.critical : on ? ink.fg : ink.dim);
                put(line.adjusted(nameW, 0, -noteW - px(10), 0), Qt::AlignLeft, d.id, ink.faint);
                const QRectF b(r.x() + px(32), r.y() + px(30), r.width() - px(42), px(7));
                p.fillRect(b, ink.lineDim);
                double bx = b.x();
                const double whole = std::max(d.total, used);
                for (const auto& [v, col] : {std::pair(others, ink.faint), std::pair(pa.weights, tight ? ink.critical : ink.accent), std::pair(pa.context, ink.dim)}) { const double bw = whole > 0 ? b.width() * v / whole : 0; if (bw > 1) p.fillRect(QRectF(bx, b.y(), bw - 1, b.height()), col); bx += bw; }
            }
            double lx = in;
            for (const auto& [t, col] : {std::pair(QString("taken by others"), ink.faint), std::pair(QString("the model"), ink.accent), std::pair(QString("its context"), ink.dim), std::pair(QString("spare"), ink.lineDim)}) { p.fillRect(QRectF(lx, y + px(3), px(8), px(8)), col); put(QRectF(lx + px(13), y, px(140), px(14)), Qt::AlignLeft, t, ink.dim, 11); lx += wide(t, 11) + px(32); }
        }
        // the two sliders
        auto slider = [&](int r, int which, bool automatic, double share, const QString& value, std::function<void()> f) {
            const int y0 = top(r) + px(24);
            const QRectF a(in, y0, wide("AUTO", 12, true) + px(18), px(21));
            chip(a, r, 0, automatic, false, std::move(f));
            put(a, Qt::AlignHCenter, "AUTO", automatic ? ink.onAccent : ink.fg, 12, true);
            const double x0 = a.right() + px(16), v = wide(value, 12, true) + px(16);
            const QRectF s(x0, y0, std::max(10.0, width() - in - v - px(12) - x0), px(21));
            bars[which] = s;
            p.fillRect(QRectF(s.x(), s.center().y() - px(2), s.width(), px(5)), ink.lineDim);
            p.fillRect(QRectF(s.x(), s.center().y() - px(2), s.width() * share, px(5)), automatic ? ink.dim : ink.accent);
            p.fillRect(QRectF(s.x() + s.width() * share - px(3), s.y() + px(1), px(7), px(19)), ink.fg);
            put(QRectF(width() - in - v, y0, v, px(21)), Qt::AlignRight, value, ink.fg, 12, true);
            return s;
        };
        bars[0] = bars[1] = {};
        if (use.size() == 2) {
            const int s = c.split >= 0 ? c.split : splitNow();
            head(Split, "SHARED BETWEEN THEM", c.split < 0 ? "the faster card first, the rest goes to the other" : use[0].name + " takes the first part of the layers");
            slider(Split, 0, c.split < 0, s / 100.0, QString("%1 : %2").arg(s).arg(100 - s), [this] { setSplit(c.split < 0 ? splitNow() : -1); });
        }
        if (!use.isEmpty() && need.known()) {
            const int n = layersNow();
            head(Layers, "LAYERS ON THE CARD" + QString(use.size() > 1 ? "S" : ""), (c.layers < 0 ? "about " : "") + (n >= need.layers ? QString("all of it, the fastest way") : QString("%1 there, %2 on the processor (%3 of memory)").arg(n).arg(need.layers - n).arg(llama::gb(pl.cpu.weights + pl.cpu.context))));
            const QRectF s = slider(Layers, 1, c.layers < 0, double(n) / need.layers, QString::number(n), [this] { setLayers(c.layers < 0 ? layersNow() : -1); });
            if (pl.most < need.layers) {                            // where the room ends
                const double lx = s.x() + s.width() * pl.most / need.layers;
                p.fillRect(QRectF(lx, s.y() + px(2), 1, px(17)), ink.amber);
                const QString t = QString("no room past %1").arg(pl.most);
                const bool right = lx + px(5) + wide(t, 11) < s.right();
                put(QRectF(right ? lx + px(5) : lx - px(5) - px(200), s.bottom() + px(1), px(200), px(13)), right ? Qt::AlignLeft : Qt::AlignRight, t, ink.amber, 11);
            }
        }
        // when, and where
        y = head(When, "WHEN AND WHERE", "one address for NOX, Hermeticus and any other program");
        x = in, it = 0;
        auto sw = [&](const QString& s, bool on, bool can, std::function<void()> f) {
            const QRectF r(x, y + px(2), px(30) + px(8) + wide(s), px(18)), b(x, y + px(4), px(28), px(14));
            hits << Hit{r, When, it, can ? std::move(f) : std::function<void()>([] {})};
            const bool here = hasFocus() && row == When && item == it++;
            panel(p, b, on ? ink.accent : QColor(Qt::transparent), here || on ? ink.fg : ink.line);
            p.fillRect(QRectF(on ? b.right() - px(12) : b.x() + px(3), b.y() + px(3), px(9), b.height() - 2 * px(3) + 1), on ? ink.onAccent : ink.dim);
            put(QRectF(b.right() + px(8), y, wide(s) + px(4), px(22)), Qt::AlignLeft, s, can ? ink.fg : ink.faint);
            x = r.right() + px(20);
        };
        const bool login = llama::init() != llama::Init::None;
        sw("starts with the session", now.atLogin, login, [this] { if (onLogin) onLogin(!now.atLogin); });
        sw("lets the memory go after 10 min of rest", c.idle > 0, true, [this] { c.idle = c.idle > 0 ? 0 : 10; changed(); });
        const QRect pb = portBox();
        panel(p, pb, Qt::transparent, port->hasFocus() ? ink.fg : ink.line);
        put(QRectF(x, pb.y(), pb.x() - x - px(6), pb.height()), Qt::AlignRight, "http://127.0.0.1:", ink.dim);
        // the same in one line
        y = top(When) + h(When, 0);
        p.fillRect(in, y, w, 1, ink.lineDim);
        put(QRectF(in, y + px(6), w, px(18)), Qt::AlignLeft, line(), ink.fg);
        if (!warn.isEmpty()) put(QRectF(in, y + px(26), w, px(18)), Qt::AlignLeft, warn, ink.amber);
    }
public:
    QString status() const {
        return now.runs() ? (served ? (c == was ? "It runs like this now." : "It runs with " + llama::k(was.ctx) + " now: restarting takes a few seconds.") : QString("The service runs another model now: starting this one replaces it.")) : QString("It does not run now.");
    }
    QString args(bool port = false) const {                         // what a hand would type for the same
        static const QMap<QString, QString> flag{{"LLAMA_ARG_CTX_SIZE", "-c"}, {"LLAMA_ARG_DEVICE", "--device"}, {"LLAMA_ARG_N_GPU_LAYERS", "-ngl"}, {"LLAMA_ARG_TENSOR_SPLIT", "-ts"}, {"LLAMA_ARG_PORT", "--port"}};
        QStringList s;
        for (const auto& [key, v] : llama::vars(model, c, need, chosen())) if (flag.contains(key) && (port || key != "LLAMA_ARG_PORT")) s << flag[key] + " " + v;
        return s.join(' ');
    }
    QString line() const { return (program.isEmpty() ? QString("llama-server") : QFileInfo(program).fileName()) + " -m " + QFileInfo(model).fileName() + " " + args(true) + " " + llama::extra(c).join(' '); }
protected:
    void slide(double x) {
        const QRectF& b = bars[drag];
        if (b.width() < 2) return;
        const double share = std::clamp((x - b.x()) / b.width(), 0.0, 1.0);
        if (drag == 0) { if (const int s = qRound(share * 100); s != c.split) setSplit(s); }
        else if (const int n = qRound(share * need.layers); n != c.layers) setLayers(n);
    }
    void mousePressEvent(QMouseEvent* e) override {
        setFocus();
        if (e->button() != Qt::LeftButton) return;
        for (int i : {0, 1}) if (bars[i].adjusted(-px(5), 0, px(5), 0).contains(e->position())) { drag = i, row = i ? Layers : Split, item = 0; slide(e->position().x()); return; }
        for (const Hit& x : std::as_const(hits)) if (x.r.contains(e->position())) { row = x.row, item = x.item; const auto f = x.f; f(); update(); return; }
        update();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (drag >= 0) return slide(e->position().x());
        bool hand = false;
        for (const Hit& x : std::as_const(hits)) hand |= x.r.contains(e->position());
        for (const QRectF& b : bars) hand |= b.contains(e->position());
        setCursor(hand ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    void mouseReleaseEvent(QMouseEvent*) override { drag = -1; }
    void leaveEvent(QEvent*) override { update(); }
    void focusInEvent(QFocusEvent*) override { update(); }
    void focusOutEvent(QFocusEvent*) override { update(); }
    int items(int r) const { int n = 0; for (const Hit& x : hits) if (x.row == r) n = std::max(n, x.item + 1); return std::max(1, n); }
    void keyPressEvent(QKeyEvent* e) override {
        const QList<int> r = rows();
        const int at = std::max(0, int(r.indexOf(row))), by = e->key() == Qt::Key_Right ? 1 : -1, far = e->modifiers() & Qt::ShiftModifier ? 5 : 1;
        switch (e->key()) {
        case Qt::Key_Up: if (at == 0) { if (onLeave) onLeave(); return; } row = r[at - 1], item = 0; break;
        case Qt::Key_Down: if (at + 1 < r.size()) row = r[at + 1], item = 0; break;
        case Qt::Key_Escape: if (onLeave) onLeave(); return;
        case Qt::Key_Left: case Qt::Key_Right:
            if (row == Ctx) {
                const QList<int> s = llama::contexts(need.ctxMax);
                int i = 0;
                while (i < s.size() && (by > 0 ? s[i] <= c.ctx : s[i] < c.ctx)) ++i;
                if (by < 0) --i;
                if (i >= 0 && i < s.size()) c.ctx = s[i], item = i, changed();
            } else if (row == Split) setSplit(std::clamp((c.split < 0 ? splitNow() : c.split) + by * far, 0, 100));
            else if (row == Layers) setLayers(std::clamp(layersNow() + by * far, 0, need.layers));
            else item = std::clamp(item + by, 0, items(row) - 1);
            break;
        case Qt::Key_Space: case Qt::Key_Return: case Qt::Key_Enter:
            for (const Hit& x : std::as_const(hits)) if (x.row == row && x.item == item) { const auto f = x.f; f(); break; }
            break;
        default: QWidget::keyPressEvent(e); return;
        }
        if (onRow) onRow(top(row), h(row, int(offered().size())));
        update();
    }
    bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::KeyPress) if (const int k = static_cast<QKeyEvent*>(e)->key(); k == Qt::Key_Escape || k == Qt::Key_Return || k == Qt::Key_Enter) {
            if (k == Qt::Key_Escape) static_cast<QLineEdit*>(o)->setText(QString::number(o == own ? c.ctx : c.port));
            setFocus();
            return true;
        }
        return QWidget::eventFilter(o, e);
    }
};

}  // namespace ui
