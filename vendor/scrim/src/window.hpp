// window.hpp — SCRIM's window, as the user picked it on 2026-12-23: on the left what there is and the sources with their
// switches, in the middle the pictures, on the right the chosen one with its author and licence, and what to do with it.
#pragma once
#include "library.hpp"
#include "theme.hpp"

#include <QAbstractListModel>
#include <QApplication>
#include <QBoxLayout>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QThreadPool>
#include <QWidget>

namespace ui {

using library::Pic;
using library::Pics;

struct Ink { QColor bg, alt, raised, fg, dim, faint, line, lineDim, accent, onAccent, critical; int normal = 14, small = 12, large = 16, radius = 0; double u = 1; };
inline Ink ink;
inline int px(double n) { return qRound(n * ink.u); }
inline QFont sized(const QWidget*, int size, bool bold = false) { QFont f = qApp->font(); f.setPixelSize(std::max(8, size)); f.setBold(bold); return f; }
inline QColor mixed(QColor a, QColor b, double k) { return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * k), float(a.greenF() + (b.greenF() - a.greenF()) * k), float(a.blueF() + (b.blueF() - a.blueF()) * k)); }

// line drawings of 24 x 24, in the ink of whoever asks
enum class Mark { Grid, Play, Star, StarFull, Folder, Seal, Net, Plus, Clock, Look, Out };
inline void mark(QPainter& p, Mark m, QRectF r, QColor c) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(r.topLeft()), p.scale(r.width() / 24, r.height() / 24);
    p.setPen(QPen(c, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)), p.setBrush(Qt::NoBrush);
    QPainterPath q;
    auto lines = [&](std::initializer_list<QPointF> l, bool shut = false) { QPolygonF g; for (QPointF x : l) g << x; q.addPolygon(g); if (shut) q.closeSubpath(); };
    switch (m) {
    case Mark::Grid: for (QPointF o : {QPointF(4, 4), {13, 4}, {4, 13}, {13, 13}}) q.addRoundedRect(QRectF(o, QSizeF(7, 7)), 1, 1); break;
    case Mark::Play: lines({{8, 5}, {19, 12}, {8, 19}}, true); break;
    case Mark::Star: case Mark::StarFull: { QPolygonF g; for (int i = 0; i < 10; ++i) { const double a = -M_PI / 2 + i * M_PI / 5, l = i % 2 ? 3.9 : 9; g << QPointF(12 + l * std::cos(a), 12.6 + l * std::sin(a)); } q.addPolygon(g), q.closeSubpath(); if (m == Mark::StarFull) p.setBrush(c); break; }
    case Mark::Folder: lines({{3, 6}, {9, 6}, {11, 8}, {21, 8}, {21, 19}, {3, 19}}, true); break;
    case Mark::Seal: lines({{12, 3}, {19, 6}, {19, 12}, {16.5, 17.5}, {12, 21}, {7.5, 17.5}, {5, 12}, {5, 6}}, true), lines({{9, 12}, {11, 14}, {15, 10}}); break;
    case Mark::Net: q.addEllipse(QPointF(12, 12), 8.5, 8.5), q.addEllipse(QPointF(12, 12), 3.6, 8.5), lines({{3.5, 12}, {20.5, 12}}); break;
    case Mark::Plus: lines({{12, 5}, {12, 19}}), lines({{5, 12}, {19, 12}}); break;
    case Mark::Clock: q.addEllipse(QPointF(12, 12), 8.5, 8.5), lines({{12, 7}, {12, 12}, {15.5, 14}}); break;
    case Mark::Look: q.addEllipse(QPointF(11, 11), 6, 6), lines({{15.5, 15.5}, {20, 20}}); break;
    case Mark::Out: lines({{10, 5}, {5, 5}, {5, 19}, {19, 19}, {19, 14}}), lines({{13, 11}, {20, 4}}), lines({{14, 4}, {20, 4}, {20, 10}}); break;
    }
    p.drawPath(q);
    p.restore();
}
inline void lever(QPainter& p, QRectF r, bool on) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing), p.setPen(Qt::NoPen);
    p.setBrush(on ? ink.accent : mixed(ink.bg, ink.fg, .20)), p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const double d = r.height() - px(4);
    p.setBrush(on ? ink.onAccent : ink.dim), p.drawEllipse(QRectF(on ? r.right() - d - px(2) : r.left() + px(2), r.top() + px(2), d, d));
    p.restore();
}

// a row of the left side: chosen by a click, switched at its right end; or a switch with words
class Row : public QAbstractButton {
public:
    Mark sign; bool sw = false, chosen = false, plain = false; QString count, note;
    std::function<void(bool)> switched;
    Row(Mark m, const QString& text, QWidget* parent = nullptr) : QAbstractButton(parent), sign(m) { setText(text), setCursor(Qt::PointingHandCursor), setFocusPolicy(Qt::TabFocus), setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed), setMouseTracking(true); }
    void setSwitch(bool on) { setCheckable(true), setChecked(on), sw = true, update(); }
    QSize sizeHint() const override { return {px(200), px(plain ? 28 : 33)}; }
protected:
    void nextCheckState() override {}                                 // only the switch itself switches
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (sw && e->button() == Qt::LeftButton && rect().contains(e->pos()) && (plain || e->pos().x() > width() - px(46))) { setDown(false), flip(); return; }
        QAbstractButton::mouseReleaseEvent(e);
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (sw && (e->key() == Qt::Key_Space || (plain && (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)))) { flip(); return; }
        if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { click(); return; }
        QAbstractButton::keyPressEvent(e);
    }
    void flip() { setChecked(!isChecked()); if (switched) switched(isChecked()); update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double r = ink.radius ? height() / 2. : 0;
        if (!plain && (chosen || underMouse() || hasFocus())) p.setPen(hasFocus() && !chosen ? QPen(ink.dim) : QPen(Qt::NoPen)), p.setBrush(chosen ? mixed(ink.bg, ink.fg, .24) : mixed(ink.bg, ink.fg, .08)), p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), r, r);
        const bool off = sw && !isChecked() && !plain;
        const QColor c = off ? ink.dim : ink.fg;
        int x = px(plain ? 0 : 11);
        if (!plain) mark(p, sign, QRectF(x, (height() - px(18)) / 2., px(18), px(18)), c), x += px(29);
        int end = width() - px(plain ? 4 : 11);
        if (sw) { const QRectF t(end - px(26), (height() - px(14)) / 2., px(26), px(14)); lever(p, t, isChecked()); if (plain && hasFocus()) p.setPen(ink.dim), p.setBrush(Qt::NoBrush), p.drawRoundedRect(t.adjusted(-3, -3, 3, 3), px(9), px(9)); end = int(t.left()) - px(8); }
        if (!count.isEmpty()) { p.setFont(sized(this, ink.small)), p.setPen(ink.dim); const int w = p.fontMetrics().horizontalAdvance(count); p.drawText(QRect(end - w, 0, w, height()), Qt::AlignVCenter, count), end -= w + px(8); }
        p.setFont(sized(this, plain ? ink.small + 1 : ink.normal)), p.setPen(c);
        p.drawText(QRect(x, 0, end - x, height()), Qt::AlignVCenter, p.fontMetrics().elidedText(text(), Qt::ElideRight, end - x));
    }
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
};

// small pictures: read off the disk on other threads, or fetched; at most a few hundred are held
class Thumbs : public QObject {
public:
    std::function<void(QString)> ready;
    explicit Thumbs(sources::Net& n) : m_net(n) { m_pool.setMaxThreadCount(3); }
    ~Thumbs() override { m_pool.clear(), m_pool.waitForDone(); }
    QPixmap of(const Pic& p) {
        if (auto i = m_have.find(p.id); i != m_have.end()) return i->pix;
        if (m_have.size() > 700) for (int n = 0; n < 200 && !m_order.isEmpty(); ++n) m_have.remove(m_order.takeFirst());
        m_have[p.id] = {}, m_order << p.id;
        if (!p.file.isEmpty()) {
            m_pool.start([this, id = p.id, file = p.file] {
                QImageReader r(file);
                r.setAutoTransform(true);
                if (const QSize s = r.size(); s.isValid()) r.setScaledSize(s.scaled(640, 400, Qt::KeepAspectRatioByExpanding).boundedTo(s));
                const QImage i = r.read();
                QMetaObject::invokeMethod(this, [this, id, i] { put(id, i); }, Qt::QueuedConnection);
            });
        } else m_net.get(p.thumb, 7 * 86400, 6 << 20, [this, id = p.id](const QByteArray& b, const QString&) { put(id, QImage::fromData(b)); });
        return {};
    }
    void forget(const QString& id) { m_have.remove(id), m_order.removeAll(id); }
    bool failed(const QString& id) const { return m_have.value(id).bad; }
private:
    struct Held { QPixmap pix; bool bad = false; };
    void put(const QString& id, const QImage& i) { if (!m_have.contains(id)) return; m_have[id] = {QPixmap::fromImage(i), i.isNull()}; if (ready) ready(id); }
    sources::Net& m_net;
    QThreadPool m_pool;
    QHash<QString, Held> m_have;
    QStringList m_order;
};

class Shelf : public QAbstractListModel {
public:
    Pics all;
    int rowCount(const QModelIndex& p = {}) const override { return p.isValid() ? 0 : int(all.size()); }
    QVariant data(const QModelIndex& i, int role) const override {
        if (!i.isValid() || i.row() >= all.size()) return {};
        const Pic& p = all[i.row()];
        if (role == Qt::DisplayRole || role == Qt::AccessibleTextRole) return p.title;
        if (role == Qt::ToolTipRole) return p.title.toHtmlEscaped();
        return {};
    }
    void set(const Pics& l) { beginResetModel(), all = l, endResetModel(); }
    void add(const Pics& l) {
        QSet<QString> have;
        for (const Pic& p : all) have << p.id;
        Pics fresh;
        for (const Pic& p : l) if (!have.contains(p.id)) have << p.id, fresh << p;
        if (fresh.isEmpty()) return;
        beginInsertRows({}, int(all.size()), int(all.size() + fresh.size()) - 1), all += fresh, endInsertRows();
    }
    int find(const QString& id) const { for (int i = 0; i < all.size(); ++i) if (all[i].id == id) return i; return -1; }
};

class Card : public QStyledItemDelegate {
public:
    Shelf& shelf; Thumbs& thumbs; const QStringList& kept; const QString& shown; int width = 280;
    Card(Shelf& s, Thumbs& t, const QStringList& k, const QString& n, QObject* parent) : QStyledItemDelegate(parent), shelf(s), thumbs(t), kept(k), shown(n) {}
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {width, (width - px(14)) * 9 / 16 + px(44)}; }
    void paint(QPainter* p, const QStyleOptionViewItem& o, const QModelIndex& i) const override {
        const Pic& pic = shelf.all[i.row()];
        const bool on = o.state & QStyle::State_Selected, over = o.state & QStyle::State_MouseOver;
        p->save();
        p->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const double round = std::min(ink.radius, px(10));
        const QRectF r = QRectF(o.rect).adjusted(px(2), px(2), -px(2), -px(2));
        if (on || over) p->setPen(Qt::NoPen), p->setBrush(mixed(ink.bg, ink.fg, on ? .20 : .08)), p->drawRoundedRect(r, round, round);
        const QRectF im(r.left() + px(5), r.top() + px(5), r.width() - px(10), (r.width() - px(10)) * 9 / 16);
        QPainterPath cut;
        cut.addRoundedRect(im, std::max(0., round - px(3)), std::max(0., round - px(3)));
        p->fillPath(cut, mixed(ink.bg, ink.fg, .06));
        if (const QPixmap m = thumbs.of(pic); !m.isNull()) {
            p->save(), p->setClipPath(cut);
            const QSizeF s = QSizeF(m.size()).scaled(im.size(), Qt::KeepAspectRatioByExpanding);
            p->drawPixmap(QRectF(im.center() - QPointF(s.width() / 2, s.height() / 2), s), m, QRectF(m.rect()));
            p->restore();
        } else if (thumbs.failed(pic.id)) p->setPen(ink.dim), p->setFont(sized(o.widget, ink.small)), p->drawText(im, Qt::AlignCenter, "no preview");
        auto badge = [&](const QString& s, Mark m, bool right) {
            p->setFont(sized(o.widget, ink.small - 1));
            const double w = px(24) + p->fontMetrics().horizontalAdvance(s) + (s.isEmpty() ? -px(2) : px(5)), h = px(20);
            const QRectF b(right ? im.right() - w - px(6) : im.left() + px(6), im.bottom() - h - px(6), w, h);
            p->setPen(Qt::NoPen), p->setBrush(QColor(0, 0, 0, 190)), p->drawRoundedRect(b, std::min<double>(round, h / 2), std::min<double>(round, h / 2));
            mark(*p, m, QRectF(b.left() + px(5), b.center().y() - px(6), px(12), px(12)), Qt::white);
            p->setPen(Qt::white), p->drawText(b.adjusted(px(21), 0, 0, 0), Qt::AlignVCenter, s);
        };
        if (!pic.scene.isEmpty()) badge("living", Mark::Play, false);
        if (kept.contains(pic.path()) && !pic.path().isEmpty()) badge("", Mark::StarFull, true);
        if (!pic.path().isEmpty() && pic.path() == shown) p->setPen(QPen(ink.accent, px(2))), p->setBrush(Qt::NoBrush), p->drawPath(cut);
        QRectF t(im.left(), im.bottom() + px(4), im.width(), r.bottom() - im.bottom() - px(6));
        const QString side = !pic.preset.isEmpty() ? pic.preset : pic.source == "zoria" ? "" : pic.size.isValid() && !pic.size.isEmpty() ? QString("%1×%2").arg(pic.size.width()).arg(pic.size.height()) : QString();
        p->setFont(sized(o.widget, ink.small - 1)), p->setPen(ink.dim);
        const double sw = side.isEmpty() ? 0 : p->fontMetrics().horizontalAdvance(side) + px(8);
        p->drawText(t, Qt::AlignRight | Qt::AlignVCenter, side);
        p->setFont(sized(o.widget, ink.small + 1)), p->setPen(ink.fg);
        p->drawText(t.adjusted(0, 0, -sw, 0), Qt::AlignVCenter, p->fontMetrics().elidedText(pic.title, Qt::ElideRight, int(t.width() - sw)));
        p->restore();
    }
};

// the chosen one at the top of the right side; a scene moves here too
class Preview : public QWidget {
public:
    explicit Preview(Thumbs& t) : m_thumbs(t) {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(&m_tick, &QTimer::timeout, this, [this] { if (isVisible() && !window()->isMinimized() && m_studio) m_frame = m_studio->at(m_clock.elapsed() / 1000.), update(); });
    }
    void take(const Pic& p, bool move) {
        if (p.id == m_pic.id && move == m_move) return;
        m_pic = p, m_move = move, m_frame = {}, m_tick.stop();
        if (!p.scene.isEmpty()) {
            const scene::Scene s = scene::load(p.scene);
            if (!m_studio) m_studio = std::make_unique<scene::Studio>(QSize(640, 360));
            if (m_studio->take(s)) { m_frame = m_studio->at(1.5), m_clock.start(); if (move) m_tick.start(1000 / std::clamp(s.fps, 1, 20)); }
        }
        update();
    }
    void again() { update(); }
    int heightForWidth(int w) const override { return w * 9 / 16; }
    bool hasHeightForWidth() const override { return true; }
    QSize sizeHint() const override { return {px(300), px(300) * 9 / 16}; }
    bool moving() const { return m_tick.isActive(); }
protected:
    void resizeEvent(QResizeEvent*) override { setFixedHeight(width() * 9 / 16); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QPainterPath cut;
        cut.addRoundedRect(rect(), std::min(ink.radius, px(10)), std::min(ink.radius, px(10)));
        p.fillPath(cut, mixed(ink.bg, ink.fg, .06)), p.setClipPath(cut);
        if (m_pic.id.isEmpty()) return;
        const QPixmap m = m_frame.isNull() ? m_thumbs.of(m_pic) : QPixmap::fromImage(m_frame);
        if (m.isNull()) return;
        const QSizeF s = QSizeF(m.size()).scaled(size(), Qt::KeepAspectRatioByExpanding);
        p.drawPixmap(QRectF(QRectF(rect()).center() - QPointF(s.width() / 2, s.height() / 2), s), m, QRectF(m.rect()));
    }
private:
    Thumbs& m_thumbs;
    Pic m_pic;
    bool m_move = false;
    std::unique_ptr<scene::Studio> m_studio;
    QImage m_frame;
    QTimer m_tick;
    QElapsedTimer m_clock;
};

class Window : public QWidget {
public:
    place::Settings set = place::Settings::load();
    sources::Net net;
    sources::Search search{net};
    Thumbs thumbs{net};
    Shelf shelf;
    QString place = "all", shown;                                     // all | living | kept | yours | zoria | a source's key
    QListView* grid; QLineEdit* find; QLabel *said, *title, *facts, *empty; Preview* preview; QPushButton *go, *keepIt, *colours, *page, *every; QList<Row*> rows, rests;
    Pic chosen;
    QPointer<QNetworkReply> fetching;

    Window() {
        setWindowTitle("SCRIM"), setObjectName("scrim"), resize(1240, 780), setMinimumSize(760, 460);
        dress(apptheme::load());
        apptheme::watch(this, [this](const apptheme::Theme& t) { dress(t); });
        auto* across = new QHBoxLayout(this);
        across->setContentsMargins(0, 0, 0, 0), across->setSpacing(0);
        across->addWidget(left()), across->addWidget(middle(), 1), across->addWidget(right());
        search.found = [this](const Pics& l) { shelf.add(l), counts(); if (!chosen.id.size()) choose(0); };
        search.silent = [this](const QString& k, const QString& why) { const auto* s = sources::byKey(k); say((s ? s->name : k) + ": " + why); };
        search.settled = [this] { counts(); };
        thumbs.ready = [this](const QString& id) { grid->viewport()->update(); if (id == chosen.id) preview->again(); };
        for (auto [keys, f] : std::initializer_list<std::pair<QKeySequence, std::function<void()>>>{
                 {QKeySequence("/"), [this] { find->setFocus(), find->selectAll(); }}, {QKeySequence::Find, [this] { find->setFocus(), find->selectAll(); }}, {QKeySequence("S"), [this] { star(); }}, {QKeySequence("F5"), [this] { fill(); }}, {QKeySequence("Ctrl+V"), [this] { address(QApplication::clipboard()->text().trimmed()); }}})
            connect(new QShortcut(keys, this), &QShortcut::activated, this, f);
        shown = library::shown();
        fill();
    }

    void bring() { showNormal(), raise(), activateWindow(); }
    void go_(const QString& where) { place = where; for (Row* r : rows) r->chosen = r->property("key").toString() == where, r->update(); fill(); }

    // what the middle shows for the place and the words
    void fill() {
        const QString words = find->text().simplified(), was = chosen.id;
        const bool net_ = sources::byKey(place) != nullptr;
        const Pics living = library::scenes(), own = library::own(), yours = library::yours(set);
        Pics l;
        auto count = [&](const char* k, qsizetype n) { for (Row* r : rows) if (r->property("key").toString() == k) r->count = n ? QString::number(n) : QString(), r->update(); };
        count("all", living.size() + own.size() + yours.size()), count("living", living.size()), count("yours", yours.size()), count("zoria", own.size());
        const Pics every_ = living + yours + own;
        Pics keptOnes;
        for (const Pic& p : every_) if (set.kept.contains(p.path())) keptOnes << p;
        count("kept", keptOnes.size());
        if (place == "all") l = every_; else if (place == "living") l = living; else if (place == "kept") l = keptOnes; else if (place == "yours") l = yours; else if (place == "zoria") l = own;
        if (!words.isEmpty()) l.removeIf([&](const Pic& p) { for (const QString& w : words.split(' ')) if (!(p.title + ' ' + p.author + ' ' + p.preset + ' ' + QFileInfo(p.file).fileName()).contains(w, Qt::CaseInsensitive)) return true; return false; });
        search.stop();
        shelf.set(l), say({});
        // the net is asked only for words, or when one source was opened by itself; and only a source that is on
        QStringList ask;
        if (place == "all" && !words.isEmpty()) ask = set.on; else if (net_ && set.on.contains(place)) ask << place;
        chosen = {};
        if (!ask.isEmpty()) search.ask(ask, words);
        const int at = shelf.find(was.isEmpty() ? shown : was);
        choose(std::max(0, at));
        counts();
    }
    void say(const QString& s) { said->setText(s); }
    void counts() {
        const auto* s = sources::byKey(place);
        const QString t = s && !set.on.contains(place) ? s->name + " is off.\n" + s->about + ".\n\nNothing is asked there until you turn it on, with the switch beside its name."
            : shelf.all.isEmpty() ? search.busy() ? "Looking…" : place == "kept" ? "Nothing kept yet.\nThe star, or S, keeps the chosen one." : place == "yours" && find->text().isEmpty() ? "No pictures in " + set.folders.join(", ").replace(QDir::homePath(), "~") + "." : "Nothing found." : QString();
        empty->setText(t), empty->setVisible(!t.isEmpty()), empty->setGeometry(grid->viewport()->rect());
    }
    void choose(int row) {
        if (row < 0 || row >= shelf.all.size()) { chosen = {}, show_(); return; }
        const QModelIndex i = shelf.index(row);
        grid->setCurrentIndex(i), grid->scrollTo(i);
        chosen = shelf.all[row], show_();
    }

    void put() {
        if (chosen.id.isEmpty() || fetching) return;
        if (!chosen.path().isEmpty()) { up(chosen.path()); return; }
        fetch(chosen, chosen.full);
    }
    void fetch(Pic p, const QUrl& from) {
        go->setText("Stop");
        say("Fetching…");
        fetching = net.get(from, 0, 80 << 20, [this, p](const QByteArray& b, const QString& why) {
            fetching = nullptr;
            QString no = why;
            const QString file = why.isEmpty() ? library::keep(p, b, set.folders.value(0, place::Settings::home()), &no) : QString();
            if (file.isEmpty()) { show_(), say(no == "stopped" ? "Stopped." : "It was not fetched: " + no + "."); return; }
            for (Pic& s : shelf.all) if (s.id == p.id) s.file = file;
            if (chosen.id == p.id) chosen.file = file;
            up(file);
        }, [this](qint64 n, qint64 of) { say(of > 0 ? QString("Fetching… %1 of %2 MB").arg(n / 1048576., 0, 'f', 1).arg(of / 1048576., 0, 'f', 1) : QString("Fetching… %1 MB").arg(n / 1048576., 0, 'f', 1)); });
    }
    void up(const QString& path) {
        QString why;
        const bool ok = library::put(path, colours->isChecked(), &why);
        if (ok) shown = path, set.changed = place::Settings::load().changed;
        show_(), grid->viewport()->update();
        say(ok ? "It is up." : "It is not up: " + why + ".");
    }
    void star() {
        if (chosen.id.isEmpty()) return;
        if (chosen.path().isEmpty()) { say("Put it up first: only what is on this computer can be kept."); return; }
        if (!set.kept.removeOne(chosen.path())) set.kept << chosen.path();
        set.save(), show_(), grid->viewport()->update();
        for (Row* r : rows) if (r->property("key").toString() == "kept") r->count = set.kept.isEmpty() ? QString() : QString::number(set.kept.size()), r->update();
        if (place == "kept") fill();
    }
    void address(const QString& text) {
        const QUrl u(text);
        if (!u.isValid() || u.scheme() != "https" || u.host().isEmpty()) { if (!text.isEmpty()) say("Only an https address of a picture can be fetched."); return; }
        if (fetching) return;
        Pic p;
        p.id = u.toString(), p.source = "address", p.title = QFileInfo(u.path()).completeBaseName(), p.page = p.id, p.full = u;
        fetch(p, u);
    }

protected:
    void keyPressEvent(QKeyEvent* e) override { if (e->key() == Qt::Key_Escape) { if (find->hasFocus() || !find->text().isEmpty()) find->clear(), fill(), grid->setFocus(); else close(); } else QWidget::keyPressEvent(e); }
    void resizeEvent(QResizeEvent*) override { side_->setVisible(width() >= px(900)); QTimer::singleShot(0, this, [this] { measure(); }); }
    bool eventFilter(QObject* o, QEvent* e) override {
        if (o == grid->viewport() && e->type() == QEvent::Resize) measure();
        if (o == grid && e->type() == QEvent::KeyPress) { const int k = static_cast<QKeyEvent*>(e)->key(); if (k == Qt::Key_Return || k == Qt::Key_Enter) { put(); return true; } }
        return QWidget::eventFilter(o, e);
    }

private:
    QWidget* side_ = nullptr;
    Card* m_card = nullptr;

    void measure() {
        const int room = grid->viewport()->width() - px(4), n = std::max(1, room / px(270));
        if (const int w = room / n; w != m_card->width) m_card->width = w, grid->doItemsLayout();
        empty->setGeometry(grid->viewport()->rect().adjusted(px(30), 0, -px(30), 0));
    }
    void dress(const apptheme::Theme& t) {
        ink.bg = t.bg, ink.alt = t.bgAlt, ink.raised = t.bgRaised, ink.fg = t.fg, ink.dim = t.fgDim, ink.faint = t.fgFaint, ink.line = t.line, ink.lineDim = t.lineDim, ink.accent = t.accent, ink.onAccent = t.onAccent, ink.critical = t.critical;
        ink.normal = t.fontNormal, ink.small = t.fontSmall, ink.large = t.fontLarge, ink.u = std::clamp(t.uiScale, 50, 300) / 100., ink.radius = px(t.radius);
        QFont f(t.font);
        f.setPixelSize(ink.normal);
        qApp->setFont(f);
        QPalette p;
        p.setColor(QPalette::Window, ink.bg), p.setColor(QPalette::Base, ink.bg), p.setColor(QPalette::WindowText, ink.fg), p.setColor(QPalette::Text, ink.fg), p.setColor(QPalette::Highlight, ink.accent), p.setColor(QPalette::HighlightedText, ink.onAccent), p.setColor(QPalette::PlaceholderText, ink.dim);
        qApp->setPalette(p);
        const QString field = mixed(ink.bg, ink.fg, .10).name(), deep = mixed(ink.bg, t.dark ? QColor(Qt::black) : ink.fg, t.dark ? .35 : .04).name(), r = QString::number(std::min(ink.radius, px(8))) + "px";
        qApp->setStyleSheet(QString(
            "* { outline: none; } QWidget#scrim { background: %1; } QLabel { color: %2; background: transparent; }"
            "QLineEdit, QPushButton { background: %3; color: %2; border: 1px solid %3; border-radius: %4; padding: %5px %6px; }"
            "QLineEdit:focus, QPushButton:focus { border-color: %7; } QPushButton:hover { background: %8; } QPushButton:checked { border-color: %9; }"
            "QPushButton#go { background: %9; color: %10; border-color: %9; font-weight: bold; } QPushButton#go:disabled { background: %3; color: %7; border-color: %3; }"
            "QListView { background: %11; border: none; border-radius: %4; } QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }"
            "QScrollBar:vertical { background: transparent; width: 9px; margin: 0; } QScrollBar::handle:vertical { background: %8; border-radius: 4px; min-height: 30px; } QScrollBar::handle:vertical:disabled { background: transparent; } QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; height: 0; }"
            "QMenu { background: %3; color: %2; border: 1px solid %8; padding: 4px; } QMenu::item { padding: 5px 22px; } QMenu::item:selected { background: %9; color: %10; } QToolTip { background: %3; color: %2; border: 1px solid %8; padding: 3px; }")
            .arg(ink.bg.name(), ink.fg.name(), field, r).arg(px(7)).arg(px(11)).arg(ink.dim.name(), mixed(ink.bg, ink.fg, .18).name(), ink.accent.name(), ink.onAccent.name(), deep));
        for (QWidget* w : findChildren<QWidget*>()) { if (const int s = w->property("size").toInt()) w->setFont(sized(this, s == 1 ? ink.small : ink.large, s == 2)); w->updateGeometry(), w->update(); }
        if (side_) side_->setFixedWidth(px(310)), findChild<QWidget*>("left")->setFixedWidth(px(258)), measure();
    }
    QLabel* label(const QString& s, int size = 0) { auto* l = new QLabel(s); l->setProperty("size", size), l->setTextFormat(Qt::PlainText); if (size) l->setFont(sized(this, size == 1 ? ink.small : ink.large, size == 2)); return l; }
    Row* row(QBoxLayout* v, Mark m, const QString& name, const QString& key) {
        auto* r = new Row(m, name);
        r->setProperty("key", key), r->chosen = key == place, r->setObjectName("row-" + key);
        connect(r, &QAbstractButton::clicked, this, [this, key] { go_(key); });
        v->addWidget(r), rows << r;
        return r;
    }
    QWidget* left() {
        auto* w = new QWidget;
        w->setObjectName("left"), w->setFixedWidth(px(258));
        auto* v = new QVBoxLayout(w);
        v->setContentsMargins(px(10), px(14), px(10), px(12)), v->setSpacing(px(1));
        auto* name = label("SCRIM", 2);
        name->setContentsMargins(px(10), 0, 0, px(10));
        v->addWidget(name);
        row(v, Mark::Grid, "Everything", "all"), row(v, Mark::Play, "Living", "living"), row(v, Mark::Star, "Kept", "kept");
        auto head = [&](const QString& s) { auto* l = label(s, 1); l->setContentsMargins(px(10), px(14), 0, px(4)), l->setEnabled(false), v->addWidget(l); };
        head("Here");
        row(v, Mark::Folder, "Your folders", "yours");
        if (!library::setFolders().isEmpty()) row(v, Mark::Seal, "ZORIA set", "zoria");
        head("On the net, when you ask");
        for (const auto& s : sources::all()) {
            Row* r = row(v, Mark::Net, s.name, s.key);
            r->setSwitch(set.on.contains(s.key)), r->setToolTip(s.about);
            r->switched = [this, key = s.key](bool on) { set.on.removeAll(key); if (on) set.on << key; set.save(); if (on) go_(key); else if (place == key || place == "all") fill(); };
        }
        v->addSpacing(px(8));
        auto* more = new Row(Mark::Plus, "Paste an address…");
        more->setObjectName("paste");
        connect(more, &QAbstractButton::clicked, this, [this] {
            bool ok = false;
            const QString clip = QApplication::clipboard()->text().trimmed();
            const QString t = QInputDialog::getText(this, "SCRIM", "The https address of a picture:", QLineEdit::Normal, clip.startsWith("https://") ? clip : QString(), &ok).trimmed();
            if (ok) address(t);
        });
        v->addWidget(more), v->addStretch(1);
        return w;
    }
    QWidget* middle() {
        auto* w = new QWidget;
        auto* v = new QVBoxLayout(w);
        v->setContentsMargins(0, px(10), 0, px(10)), v->setSpacing(px(9));
        auto* top = new QHBoxLayout;
        find = new QLineEdit, find->setObjectName("find"), find->setPlaceholderText("Search here, and the sources that are on"), find->setClearButtonEnabled(true);
        connect(find, &QLineEdit::returnPressed, this, [this] { fill(), grid->setFocus(); });
        connect(find, &QLineEdit::textChanged, this, [this](const QString& s) { if (s.isEmpty()) fill(); });
        every = new QPushButton, every->setObjectName("every");
        auto name = [this] { every->setText(set.every == "hour" ? "Another every hour" : set.every == "day" ? "Another every day" : "Stays until changed"); };
        name();
        auto* m = new QMenu(every);
        for (auto [k, s] : {std::pair{"off", "Stays until changed"}, {"hour", "Another every hour"}, {"day", "Another every day"}})
            connect(m->addAction(s), &QAction::triggered, this, [this, k = QString(k), name] { set.every = k, set.changed = QDateTime::currentSecsSinceEpoch(), set.save(), name(); if (k != "off") say(set.kept.size() > 1 ? "Chosen from what you kept." : "Chosen from your folders, until two or more are kept."); });
        every->setMenu(m);
        top->addWidget(find, 1), top->addWidget(every);
        grid = new QListView;
        grid->setObjectName("grid"), grid->setModel(&shelf), grid->setItemDelegate(m_card = new Card(shelf, thumbs, set.kept, shown, grid));
        grid->setViewMode(QListView::IconMode), grid->setMovement(QListView::Static), grid->setResizeMode(QListView::Adjust), grid->setUniformItemSizes(true), grid->setMouseTracking(true), grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel), grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), grid->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn), grid->verticalScrollBar()->setSingleStep(px(40)), grid->setFrameShape(QFrame::NoFrame);
        grid->viewport()->installEventFilter(this), grid->installEventFilter(this);
        connect(grid->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& i) { if (i.isValid()) chosen = shelf.all[i.row()], show_(); });
        connect(grid->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int most) { grid->verticalScrollBar()->setEnabled(most > 0); });
        connect(grid, &QListView::doubleClicked, this, [this] { put(); });
        connect(grid->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int at) { if (at > grid->verticalScrollBar()->maximum() - px(500)) search.more(); });
        empty = new QLabel(grid->viewport()), empty->setObjectName("empty"), empty->setAlignment(Qt::AlignCenter), empty->setWordWrap(true), empty->setTextFormat(Qt::PlainText), empty->setAttribute(Qt::WA_TransparentForMouseEvents);
        v->addLayout(top), v->addWidget(grid, 1);
        return w;
    }
    QWidget* right() {
        side_ = new QScrollArea;
        auto* area = static_cast<QScrollArea*>(side_);
        area->setWidgetResizable(true), area->setFixedWidth(px(310)), area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), area->setFrameShape(QFrame::NoFrame), area->setFocusPolicy(Qt::NoFocus);
        auto* w = new QWidget;
        auto* v = new QVBoxLayout(w);
        v->setContentsMargins(px(14), px(10), px(14), px(12)), v->setSpacing(px(8));
        preview = new Preview(thumbs), title = label("", 2), facts = label(""), said = label("", 1);
        title->setWordWrap(true), facts->setWordWrap(true), said->setWordWrap(true), title->setObjectName("title"), facts->setObjectName("facts"), said->setObjectName("said"), facts->setTextInteractionFlags(Qt::TextSelectableByMouse);
        go = new QPushButton("Put it up"), go->setObjectName("go");
        keepIt = new QPushButton("Keep"), keepIt->setObjectName("keep"), page = new QPushButton("Its page"), page->setObjectName("page");
        colours = new QPushButton("Take the colours from it too"), colours->setCheckable(true), colours->setObjectName("colours"), colours->setVisible(!library::zoria().isEmpty());
        connect(go, &QPushButton::clicked, this, [this] { if (fetching) fetching->setProperty("stopped", true), fetching->abort(); else put(); });
        connect(keepIt, &QPushButton::clicked, this, [this] { star(); });
        connect(page, &QPushButton::clicked, this, [this] { if (const QUrl u(chosen.page); u.scheme() == "https") QDesktopServices::openUrl(u); });
        auto* two = new QHBoxLayout;
        two->setSpacing(px(8)), two->addWidget(keepIt, 1), two->addWidget(page, 1);
        v->addWidget(preview), v->addWidget(title), v->addWidget(facts), v->addWidget(go), v->addLayout(two), v->addWidget(colours), v->addWidget(said);
        auto* head = label("Living ones rest", 1);
        head->setContentsMargins(0, px(10), 0, 0), v->addWidget(head);
        const bool told = !library::zoria().isEmpty();                // only a desktop that says when can make them rest
        head->setVisible(told);
        for (auto [s, b] : {std::pair{"on battery", &set.restBattery}, {"behind a fullscreen window", &set.restFull}, {"while locked", &set.restLocked}, {"with reduced motion", &set.restStill}}) {
            auto* r = new Row(Mark::Play, s);
            r->plain = true, r->setSwitch(*b), r->switched = [this, b = b](bool on) { *b = on, set.save(); };
            r->setVisible(told), v->addWidget(r), rests << r;
        }
        v->addStretch(1);
        area->setWidget(w);
        return side_;
    }
    void show_() {
        const bool is = !chosen.id.isEmpty();
        preview->take(chosen, true);
        title->setText(is ? chosen.title : QString());
        QStringList f;
        const auto* s = sources::byKey(chosen.source);
        if (!chosen.author.isEmpty()) f << "by " + chosen.author;
        if (is) f << (chosen.licence.isEmpty() ? QString("Licence: not known") : "Licence: " + chosen.licence);
        if (s) f << "From " + s->name; else if (chosen.source == "zoria" || (chosen.source == "scenes" && !chosen.preset.isEmpty())) f << (chosen.preset.isEmpty() ? QString("ZORIA's own") : "ZORIA's own, for " + chosen.preset);
        else if (chosen.source == "yours") f << QFileInfo(chosen.file).path().replace(QDir::homePath(), "~");
        if (chosen.scene.isEmpty() && !chosen.size.isEmpty() && chosen.size.isValid()) f << QString("%1 × %2").arg(chosen.size.width()).arg(chosen.size.height());
        facts->setText(f.join('\n'));
        go->setEnabled(is), go->setText(fetching ? "Stop" : is && chosen.path().isEmpty() ? "Fetch and put it up" : is && chosen.path() == shown ? "It is up" : "Put it up");
        keepIt->setEnabled(is), keepIt->setText(is && !chosen.path().isEmpty() && set.kept.contains(chosen.path()) ? "Kept ★" : "Keep");
        page->setVisible(chosen.page.startsWith("https://"));
        if (!fetching) say({});
    }
};

}  // namespace ui
