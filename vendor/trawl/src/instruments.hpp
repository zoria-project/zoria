// instruments.hpp — what the window says about where it is: the trawler in the corner that hauls while a page loads, the
// line at the foot with what is really happening, and the dial of years with a page's earlier copies.
#pragma once
#include "port.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QUrlQuery>
#include <QWidget>

#include <functional>
#include <optional>

// ---------------------------------------------------------------- the trawler: still in harbour, hauling on the way
class Trawler : public QWidget {
public:
    std::function<void()> onPress;
    int step = 0;
    explicit Trawler(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedSize(60, 26);
        setToolTip("the start page");
        setCursor(Qt::PointingHandCursor);
        clock.setInterval(140);
        connect(&clock, &QTimer::timeout, this, [this] { step++; update(); });
    }
    bool hauling() const { return clock.isActive(); }
    void haul(bool on) {
        if (on == hauling()) return;
        if (on) clock.start(); else clock.stop();
        update();
    }
protected:
    void mousePressEvent(QMouseEvent* e) override { if (e->button() == Qt::LeftButton && onPress) onPress(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(QColor(T.lineDim)), p.setBrush(QColor(T.bgAlt));
        p.drawRect(0, 0, width() - 1, height() - 1);
        p.translate(1, 1);
        const QColor ink(T.dark ? T.fg : T.fg);
        auto dot = [&](int x, int y, int w = 1, int h = 1) { p.fillRect(x * 2, y * 2, w * 2, h * 2, ink); };
        const int up = hauling() && step % 8 > 3 ? 1 : 0;
        const int y = 1 + up;
        dot(16, y + 5, 10), dot(17, y + 6, 8), dot(21, y + 2, 3, 3), dot(18, y, 1, 5);
        for (int x = 0; x < 29; x++) if ((x + step) % 4 < 2 && !(x > 16 && x < 25 && up)) dot(x, 8);
        if (!hauling()) return;
        for (int i = 0; i < 6; i++) dot(16 - i, y + 5 + i * 2 / 3);
        const int in = step / 4 % 3;                             // the net comes and goes a little
        for (int i = 0; i < 6; i++) for (int j = -1; j <= 1; j++) if ((i + j + step / 2) % 2 == 0) dot(10 - i - in, 10 + j);
    }
private:
    QTimer clock;
};

// ---------------------------------------------------------------- the line at the foot
class StatusLine : public QWidget {
public:
    struct Cell { QString text; bool strong = false; int bar = -1; };       // bar: 0..100, drawn after the words
    std::function<void()> onPress;
    explicit StatusLine(QWidget* parent = nullptr) : QWidget(parent) { setObjectName("status"); }
    QSize sizeHint() const override { return {200, QFontMetrics(font()).height() + 9}; }
    void show(const QList<Cell>& c) { cells = c; update(); }
    void point(const QString& address) { pointed = address; update(); }       // where the link under the pointer goes
    QString words() const { QStringList s; for (auto& c : cells) s << c.text; return s.join(" | "); }
    QString pointed;
protected:
    void mousePressEvent(QMouseEvent* e) override { if (e->button() == Qt::LeftButton && onPress) onPress(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(T.bg));
        p.fillRect(0, 0, width(), 1, QColor(T.lineDim));
        const QFontMetrics fm(font());
        const QRect in = rect().adjusted(0, 1, 0, 0);
        if (!pointed.isEmpty()) {
            p.setPen(QColor(T.fg));
            p.drawText(in.adjusted(12, 0, -12, 0), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(pointed, Qt::ElideMiddle, width() - 24));
            return;
        }
        int x = 0;
        for (const Cell& c : cells) {
            QFont f = font();
            f.setBold(c.strong);
            p.setFont(f);
            const int bar = c.bar < 0 ? 0 : 14 * 5 + 10, w = QFontMetrics(f).horizontalAdvance(c.text) + bar + 24;
            if (x + w > width()) break;
            p.setPen(QColor(c.strong ? T.fg : T.fgDim));
            p.drawText(QRect(x + 12, in.top(), w, in.height()), Qt::AlignVCenter | Qt::AlignLeft, c.text);
            for (int i = 0; bar && i < 14; i++) p.fillRect(x + w - 12 - 14 * 5 + i * 5, in.center().y() - 3, 4, 8, QColor(i * 100 < c.bar * 14 ? T.accent : T.lineDim));
            x += w;
            p.fillRect(x, in.top(), 1, in.height(), QColor(T.lineDim));
        }
    }
private:
    QList<Cell> cells;
};

// ---------------------------------------------------------------- the years
// The Internet Archive's copies of a page. It is told the page's address, and only when the dial is opened for it.
class Years : public QWidget {
public:
    std::function<void(const QUrl&)> go;
    QUrl page;                                                 // the page as it is today
    QStringList copies;                                        // their moments: YYYYMMDDhhmmss, oldest first
    QString words;                                             // instead of the dial: asking, none, no answer
    int at = -1;
    bool asks = false;                                         // waits for a press before it tells the archive

    explicit Years(QWidget* parent) : QWidget(parent) { setFocusPolicy(Qt::StrongFocus); setMouseTracking(true); hide(); }
    static QString base() { return S.text("archive", "https://web.archive.org"); }
    static QUrl copyOf(const QUrl& page, const QString& moment) { return QUrl(base() + "/web/" + moment + "if_/" + page.toString(QUrl::FullyEncoded | QUrl::RemoveFragment)); }
    struct Copy { QString moment; QUrl page; };
    static std::optional<Copy> copyAt(const QUrl& u) {           // is this address a copy, and of what
        const QString s = u.toString(QUrl::FullyEncoded), start = base() + "/web/";
        if (!s.startsWith(start)) return {};
        static const QRegularExpression rest("^(\\d{4,14})(?:[a-z]{2}_)?/(.+)$");
        auto m = rest.match(s.mid(start.size()));
        if (!m.hasMatch()) return {};
        QString of = m.captured(2);
        if (!of.contains("://")) of = "http://" + of;
        return Copy{m.captured(1).leftJustified(14, '0'), QUrl(of)};
    }
    // pages of one's own machine and network are nobody else's business, and the archive has none of them
    static bool may(const QUrl& u) {
        const QString h = u.host().toLower();
        if (u.scheme() != "http" && u.scheme() != "https") return false;
        static const QRegularExpression own("^(127\\.|10\\.|192\\.168\\.|169\\.254\\.|172\\.(1[6-9]|2\\d|3[01])\\.)|:|(^|\\.)(localhost|local|lan|internal|home|corp|arpa|test)$");
        return h.contains('.') && !own.match(h).hasMatch() && u.userInfo().isEmpty();
    }
    void open(const QUrl& u) {
        auto c = copyAt(u);
        const QUrl of = c ? c->page : u;
        if (of != page) copies.clear(), at = -1;
        page = of;
        show(), raise(), setFocus();
        if (!copies.isEmpty()) { mark(c ? c->moment : QString()); return; }
        asks = !page.query().isEmpty();
        if (asks) { words = "press to ask " + QUrl(base()).host() + " about " + page.toString(QUrl::RemoveFragment); update(); }
        else ask();
    }
    void ask() {
        asks = false, words = "asking " + QUrl(base()).host() + " for earlier copies…";
        update();
        QUrl q(base() + "/cdx/search/cdx");
        QUrlQuery of;
        of.addQueryItem("url", QString::fromLatin1(QUrl::toPercentEncoding(page.toString(QUrl::FullyEncoded | QUrl::RemoveFragment))));
        of.addQueryItem("output", "json"), of.addQueryItem("fl", "timestamp"), of.addQueryItem("filter", "statuscode:200"), of.addQueryItem("collapse", "timestamp:6"), of.addQueryItem("limit", "2000");
        q.setQuery(of);
        QNetworkRequest r(q);
        r.setTransferTimeout(30000);
        r.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0");
        QNetworkReply* a = net.get(r);
        connect(a, &QNetworkReply::finished, this, [this, a, asked = page] {
            a->deleteLater();
            if (asked != page) return;
            static const QRegularExpression moment("^\\d{14}$");
            for (auto v : QJsonDocument::fromJson(a->readAll()).array()) if (QString s = v.toArray().at(0).toString(); moment.match(s).hasMatch()) copies << s;
            copies.sort();
            words = !copies.isEmpty() ? QString() : a->error() != QNetworkReply::NoError ? QString("the archive does not answer") : QString("the archive has no copy of this page");
            update();
        });
    }
    void mark(const QString& moment) {                          // the copy that is being looked at
        at = -1;
        if (!moment.isEmpty() && !copies.isEmpty()) at = nearest(xOf(moment));
        words.clear();
        update();
    }
    void pick(int i) {
        if (i < 0 || i >= copies.size()) return;
        at = i;
        update();
        if (go) go(copyOf(page, copies[i]));
    }
    QSize sizeHint() const override { return {600, 104}; }
protected:
    void mousePressEvent(QMouseEvent* e) override { if (e->button() != Qt::LeftButton) return; if (asks) ask(); else if (!copies.isEmpty()) pick(nearest(e->position().x())); }
    void mouseMoveEvent(QMouseEvent* e) override { hover = copies.isEmpty() ? -1 : nearest(e->position().x()); update(); }
    void leaveEvent(QEvent*) override { hover = -1; update(); }
    void keyPressEvent(QKeyEvent* e) override {
        const int k = e->key();
        if (asks && (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space)) ask();
        else if (k == Qt::Key_Left && !copies.isEmpty()) pick(at < 0 ? int(copies.size()) - 1 : std::max(0, at - 1));
        else if (k == Qt::Key_Right && at >= 0 && at + 1 < copies.size()) pick(at + 1);
        else QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(QColor(T.line)), p.setBrush(QColor(T.bg));
        const int r = std::min(8, T.radius);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), r, r);
        const QFontMetrics fm(font());
        const QRect top(22, 10, width() - 44, fm.height());
        const int shown = hover >= 0 ? hover : at;
        p.setPen(QColor(T.fgDim));
        const QString hint = copies.isEmpty() ? QString("Esc closes") : QString("%L1 copies · ← → · Esc: today").arg(copies.size());
        p.drawText(top, Qt::AlignRight, hint);
        p.drawText(top, Qt::AlignLeft, fm.elidedText(shown >= 0 ? QLocale::c().toString(date(copies[shown]), "d MMMM yyyy") : QString("THIS PAGE THROUGH THE YEARS"), Qt::ElideRight, top.width() - fm.horizontalAdvance(hint) - 20));
        if (copies.isEmpty()) {
            p.setPen(QColor(T.fg));
            p.drawText(QRect(22, top.bottom(), width() - 44, height() - top.bottom() - 8), Qt::AlignCenter, fm.elidedText(words, Qt::ElideMiddle, width() - 44));
            return;
        }
        const int foot = height() - 12 - fm.height(), first = from(), last = to();
        QHash<int, int> of;
        for (const QString& c : copies) of[c.left(4).toInt()]++;
        int free = -100;
        for (int y = first; y <= last; y++) {
            const int x = int(xOf(QString::number(y) + "0101000000"));
            const bool five = y % 5 == 0 || y == first;
            p.fillRect(x, foot - 8, 1, five ? 8 : 4, QColor(T.fgFaint));
            const int mid = int((xOf(QString::number(y) + "0101000000") + xOf(QString::number(y + 1) + "0101000000")) / 2);
            for (int k = 0, n = (of.value(y) + 2) / 3; k < n; k++) p.fillRect(mid - 3, foot - 13 - k * 5, 6, 3, QColor(T.fgDim));      // one for every three months with a copy
            if (five && x > free) { p.setPen(QColor(T.fgFaint)); const QString s = QString::number(y); p.drawText(x - 2, height() - 12, s); free = x + fm.horizontalAdvance(s) + 6; }
        }
        for (int i : {hover, at}) if (i >= 0) p.fillRect(int(xOf(copies[i])) - 1, top.bottom() + 6, i == at ? 3 : 1, foot - top.bottom() - 6, QColor(i == at ? T.accent : T.fgDim));
    }
private:
    QNetworkAccessManager net;
    int hover = -1;
    static QDate date(const QString& m) { return QDate(m.left(4).toInt(), std::clamp(m.mid(4, 2).toInt(), 1, 12), std::clamp(m.mid(6, 2).toInt(), 1, 28)); }
    int from() const { return copies.first().left(4).toInt(); }
    int to() const { return std::max(from() + 1, QDate::currentDate().year()); }
    double xOf(const QString& m) const {
        const QDate d = date(m);
        return 24 + (d.year() - from() + (d.dayOfYear() - 1) / 366.0) / (to() + 1 - from()) * (width() - 48);
    }
    int nearest(double x) const {
        int best = 0;
        for (int i = 1; i < copies.size(); i++) if (std::abs(xOf(copies[i]) - x) < std::abs(xOf(copies[best]) - x)) best = i;
        return best;
    }
};
