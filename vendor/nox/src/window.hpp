// window.hpp — NOX's window: the conversation in the middle, its work small at the side. Click a view and it opens large
// beside the conversation; click it again, or press Esc, and the conversation has the room back.
#pragma once
#include "views.hpp"
#include "voice.hpp"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTextBlock>
#include <QTextLayout>
#include <QVBoxLayout>

namespace ui {

inline QLabel* label(const QString& text, const char* name = nullptr, bool wrap = false) {
    auto* l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);                                  // what a model or a file says is text, never markup
    if (name) l->setObjectName(name);
    l->setWordWrap(wrap);
    return l;
}
inline void empty(QLayout* l) { while (QLayoutItem* i = l->takeAt(0)) { if (i->widget()) { i->widget()->hide(); i->widget()->deleteLater(); } if (i->layout()) empty(i->layout()); delete i; } }

// A little window in the colours a look would put on, with the colours themselves beside it: whether the words on it can be
// read is seen before anything changes.
class Dress : public QWidget {
public:
    Dress(const QJsonObject& look, const QFont& f, const QColor& edge, QWidget* p = nullptr) : QWidget(p), m_edge(edge) {
        const QJsonObject c = look.value("colors").toObject();
        for (const char* k : {"bg", "bgAlt", "bgRaised", "fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "onAccent", "critical", "amber"}) m_all << QColor(c.value(k).toString());
        setFont(f);
        const QFontMetrics m(f);
        m_row = m.height() + 3;
        m_width = std::max(330, m.horizontalAdvance("Text you read") + m.horizontalAdvance("Picked  error  warning") + 90);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed), setMinimumWidth(200), setFixedHeight(high());
        setAccessibleName("How it would look: " + look.value("name").toString());
    }
    QSize sizeHint() const override { return {m_width + 14 + 6 * 50, height()}; }
private:
    // its own height for its width: a layout that asks for it keeps room for the narrowest one
    void resizeEvent(QResizeEvent*) override { setFixedHeight(beside(width()) ? high() : high() + 8 + 2 * Chip + 4); }
    static constexpr int Chip = 28;
    bool beside(int w) const { return w >= m_width + 14 + 6 * 34; }
    int high() const { return m_row * 4 + 22; }
    void paintEvent(QPaintEvent*) override {
        enum { Bg, BgAlt, BgRaised, Fg, FgDim, FgFaint, Line, LineDim, Accent, OnAccent, Critical, Amber };
        QPainter p(this);
        const bool side = beside(width());
        const QRect r(0, 0, std::min(width(), m_width) - 1, high() - 1);
        const QFontMetrics m(font());
        auto word = [&](int x, int y, const QString& t, int c, bool bold = false) { QFont f = font(); f.setBold(bold), p.setFont(f), p.setPen(m_all[c]), p.drawText(x, y + m.ascent(), t); };
        p.setPen(m_all[Line]), p.setBrush(m_all[Bg]), p.drawRect(r);
        const int top = m_row + 4;
        p.fillRect(r.adjusted(1, 1, 0, 0).intersected(QRect(0, 0, r.width(), top)), m_all[BgRaised]);
        word(9, 3, "Window", Fg, true);
        p.fillRect(r.right() - 26, top / 2 - 4, 8, 8, m_all[Amber]), p.fillRect(r.right() - 14, top / 2 - 4, 8, 8, m_all[Critical]);
        const int left = 10, col = left + m.horizontalAdvance("Text you read") + 16, y = top + 6;
        word(left, y, "Text you read", Fg), word(left, y + m_row, "dim text", FgDim), word(left, y + 2 * m_row, "faint text", FgFaint);
        const QRect field(col, y - 1, r.right() - col - 9, m_row + 5);
        p.setPen(m_all[LineDim]), p.setBrush(m_all[BgAlt]), p.drawRect(field);
        word(col + 8, y + 1, "a field, a card", FgDim);
        const int by = y + 2 * m_row - 5, picked = m.horizontalAdvance("Picked") + 20;
        p.fillRect(col, by, picked, m_row + 3, m_all[Accent]);
        word(col + 9, by + 1, "Picked", OnAccent, true), word(col + picked + 11, by + 1, "error", Critical), word(col + picked + 11 + m.horizontalAdvance("error  "), by + 1, "warning", Amber);
        const int cx = side ? r.right() + 15 : 0, cy = side ? 0 : high() + 8, each = std::min(58, (width() - cx) / 6);
        for (int i = 0; i < m_all.size(); ++i) p.setPen(m_edge), p.setBrush(m_all[i]), p.drawRect(cx + (i % 6) * each, cy + (i / 6) * (Chip + 4), each - 5, Chip - 1);
    }
    QList<QColor> m_all;
    QColor m_edge;
    int m_row = 16, m_width = 330;
};

// Boxes in a row that go on in the next when it is full.
class Flowing : public QLayout {
public:
    explicit Flowing(QWidget* p = nullptr, int gap = 6) : QLayout(p), m_gap(gap) { setContentsMargins(0, 0, 0, 0); }
    ~Flowing() override { while (QLayoutItem* i = Flowing::takeAt(0)) delete i; }
    void addItem(QLayoutItem* i) override { m_items << i; }
    int count() const override { return int(m_items.size()); }
    QLayoutItem* itemAt(int i) const override { return m_items.value(i); }
    QLayoutItem* takeAt(int i) override { return i >= 0 && i < m_items.size() ? m_items.takeAt(i) : nullptr; }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return place(QRect(0, 0, w, 0), false); }
    void setGeometry(const QRect& r) override { QLayout::setGeometry(r); place(r, true); }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override { QSize s; for (QLayoutItem* i : m_items) if (!i->isEmpty()) s = s.expandedTo(i->minimumSize()); return s; }
private:
    int place(const QRect& r, bool really) const {
        int x = r.x(), y = r.y(), row = 0;
        for (QLayoutItem* i : m_items) {
            if (i->isEmpty()) continue;
            const QSize s(std::min(i->sizeHint().width(), std::max(1, r.width())), i->sizeHint().height());
            if (x > r.x() && x + s.width() > r.x() + r.width()) x = r.x(), y += row + m_gap, row = 0;
            if (really) i->setGeometry(QRect(QPoint(x, y), s));
            x += s.width() + m_gap, row = std::max(row, s.height());
        }
        return y + row - r.y();
    }
    QList<QLayoutItem*> m_items;
    int m_gap;
};

// The mascot: a black cat with a white belly, 32 pixels drawn at a whole multiple so it stays crisp. It rests and blinks now
// and then; its tail swishes while NOX works; when something waits for you it looks down at it. Without motion it only
// rests or looks.
class Cat : public QWidget {
public:
    Cat(const Core& core, int zoom, QWidget* p = nullptr) : QWidget(p), c(core), m_zoom(zoom) {
        setFixedSize(32 * zoom, 32 * zoom);
        setAccessibleName("NOX's cat");
        for (const char* n : {"idle", "blink", "work", "glance"}) m_frames.insert(n, QPixmap(QString(":/cat-%1.png").arg(n)));
        tail.setInterval(420), blink.setSingleShot(true), open.setSingleShot(true);
        connect(&tail, &QTimer::timeout, this, [this] { m_swish = !m_swish; update(); });
        connect(&blink, &QTimer::timeout, this, [this] { m_blink = true; update(); open.start(150); });
        connect(&open, &QTimer::timeout, this, [this] { m_blink = false; update(); refresh(); });
    }
    QString mood() const { return c.waiting() ? "glance" : c.busy ? "work" : "idle"; }
    QString frame() const { const QString m = mood(); return m == "glance" ? "glance" : m == "work" ? (m_swish ? "work" : "idle") : m_blink ? "blink" : "idle"; }
    void refresh() {
        const bool moving = c.set.moving && isVisible();
        if (moving && mood() == "work") { if (!tail.isActive()) tail.start(); } else { tail.stop(); m_swish = false; }
        if (moving && mood() == "idle") { if (!blink.isActive() && !open.isActive()) blink.start(2600 + int(QRandomGenerator::global()->bounded(2400))); } else { blink.stop(), open.stop(); m_blink = false; }
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override { QPainter p(this); p.drawPixmap(rect(), m_frames.value(frame())); }      // never smoothed: whole pixels
    void showEvent(QShowEvent*) override { refresh(); }
    void hideEvent(QHideEvent*) override { refresh(); }
private:
    const Core& c;
    int m_zoom;
    QHash<QString, QPixmap> m_frames;
    bool m_swish = false, m_blink = false;
    QTimer tail, blink, open;
};

// A view, small, with its name over it: a button that opens it large.
class Cell : public QAbstractButton {
public:
    Drawn d;
    Cell(const Core& c, const Look& look, int which, QWidget* p = nullptr) : QAbstractButton(p), d(c, look), k(look), w(which) { setCursor(Qt::PointingHandCursor); setFocusPolicy(Qt::TabFocus); setAccessibleName(title(which)); setToolTip("Open it large"); }
    bool framed = false;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const double h = QFontMetricsF(k.small).height();
        if (underMouse() || hasFocus()) p.fillRect(rect(), k.alt);
        p.setPen(k.lineDim);
        if (framed) p.drawRect(rect().adjusted(0, 0, -1, -1));
        if (hasFocus()) { p.setPen(k.dim); p.drawRect(rect().adjusted(0, 0, -1, -1)); }
        const QRectF in = QRectF(rect()).adjusted(12, 9, -12, -10);
        p.setFont(k.small);
        p.setPen(underMouse() || hasFocus() ? k.fg : k.dim);
        p.drawText(QRectF(in.left(), in.top(), in.width(), h), int(Qt::AlignLeft), title(w));
        p.setPen(k.dim);
        p.drawText(QRectF(in.left(), in.top(), in.width(), h), int(Qt::AlignRight), d.aside(w));
        p.save();
        const QRectF body = in.adjusted(0, h + 7, 0, 0);
        p.setClipRect(body.adjusted(-2, -2, 2, 2));
        d.paint(p, body, w, true);
        p.restore();
    }
    void enterEvent(QEnterEvent* e) override { QAbstractButton::enterEvent(e); update(); }
    void leaveEvent(QEvent* e) override { QAbstractButton::leaveEvent(e); update(); }
private:
    const Look& k;
    int w;
};

// The microphone in the field's corner. Held, it listens until you let go; clicked, until you click again.
class Mic : public QAbstractButton {
public:
    explicit Mic(const Look& look, QWidget* p) : QAbstractButton(p), k(look) { setFixedSize(26, 26); setCursor(Qt::PointingHandCursor); setFocusPolicy(Qt::TabFocus); setAccessibleName("Speak"); setToolTip("Hold and speak (Ctrl+M). Your words come into the field, nothing is sent"); }
    static void draw(QPainter& p, const QRectF& r, const QColor& c) {
        const double u = r.height() / 16;
        p.save();
        p.translate(r.topLeft()), p.scale(u, u), p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c, 1.3, Qt::SolidLine, Qt::RoundCap)), p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(5.8, 1.5, 4.4, 8), 2.2, 2.2);
        p.drawArc(QRectF(3.4, 3.6, 9.2, 8.6), 180 * 16, 180 * 16);
        p.drawLine(QPointF(8, 12.2), QPointF(8, 14.5)), p.drawLine(QPointF(5.6, 14.5), QPointF(10.4, 14.5));
        p.restore();
    }
protected:
    void paintEvent(QPaintEvent*) override { QPainter p(this); if (hasFocus()) { p.setPen(k.dim); p.drawRect(rect().adjusted(1, 1, -2, -2)); } draw(p, QRectF(rect()).adjusted(5, 5, -5, -5), underMouse() || hasFocus() ? k.fg : k.dim); }
    void enterEvent(QEnterEvent* e) override { QAbstractButton::enterEvent(e); update(); }
    void leaveEvent(QEvent* e) override { QAbstractButton::leaveEvent(e); update(); }
private:
    const Look& k;
};

// Over the field while it listens and while the words are written down, or why there are none.
class Heard : public QWidget {
public:
    Heard(const nox::Voice& voice, const Look& look, QWidget* p) : QWidget(p), v(voice), k(look) { hide(); }
    std::function<void()> clicked = [] {};
    bool held = true;                                                 // it ends when you let go, not at the next press
    QString says() const { return v.state == nox::Voice::Listening ? "listening" : v.state == nox::Voice::Writing ? "writing it down" : v.trouble; }
protected:
    void mouseReleaseEvent(QMouseEvent*) override { clicked(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const bool hears = v.state == nox::Voice::Listening;
        p.fillRect(rect(), k.alt);
        p.setPen(hears ? k.critical : v.on() ? k.line : k.amber);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        const double mid = height() / 2.0;
        Mic::draw(p, QRectF(10, mid - 8, 16, 16), hears ? k.critical : v.on() ? k.fg : k.amber);
        double x = 38;
        if (hears) {
            const int none = nox::Voice::Bars - int(v.levels.size());
            for (int i = 0; i < nox::Voice::Bars; ++i, x += 5) { const double h = 2 + 18 * (i < none ? 0 : v.levels[i - none]); p.fillRect(QRectF(x, mid - h / 2, 3, h), k.fg); }
            x += 9;
        }
        p.setFont(k.font);
        const QFontMetricsF f(k.font), s(k.small);
        const QString t = QString("%1:%2").arg(v.seconds() / 60).arg(v.seconds() % 60, 2, 10, QChar('0')), hint = QString(held ? "let go" : "enter") + ": written down    esc: thrown away";
        const double end = width() - 12 - (v.on() ? f.horizontalAdvance(t) + 12 : 0);
        p.setPen(k.fg);
        p.drawText(QRectF(x, 0, end - x, height()), int(Qt::AlignVCenter | Qt::AlignLeft), f.elidedText(says(), Qt::ElideRight, end - x));
        p.setPen(k.dim);
        if (v.on()) p.drawText(QRectF(end, 0, width() - 12 - end, height()), int(Qt::AlignVCenter | Qt::AlignRight), t);
        if (hears && x + f.horizontalAdvance(says()) + 24 + s.horizontalAdvance(hint) < end) { p.setFont(k.small); p.drawText(QRectF(x, 0, end - x - 8, height()), int(Qt::AlignVCenter | Qt::AlignRight), hint); }
    }
private:
    const nox::Voice& v;
    const Look& k;
};

// Where you write. Enter sends, Shift+Enter begins a new line; it grows with what is in it. Ctrl+M held: speak instead.
class Field : public QPlainTextEdit {
public:
    std::function<void()> submit = [] {};
    std::function<void(const QMimeData*)> dropped;
    std::function<void(bool)> speak = [](bool) {};                    // the key went down, or up
    std::function<bool()> deaf = [] { return false; };                // nothing is typed under what covers it
    QWidget *mic = nullptr, *over = nullptr;
    explicit Field(QWidget* p = nullptr) : QPlainTextEdit(p) {
        setViewportMargins(0, 0, 26, 0);
        setObjectName("field"), setAccessibleName("Write to NOX"), setTabChangesFocus(true), setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        connect(this, &QPlainTextEdit::textChanged, this, [this] { fit(); });
    }
    void fit() {
        const int line = fontMetrics().lineSpacing();
        int lines = 0;
        for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) lines += std::max(1, b.layout()->lineCount());
        setFixedHeight(std::clamp(lines, 1, 7) * line + 22);
        if (mic) mic->move(width() - mic->width() - 5, height() - mic->height() - (22 + line - mic->height()) / 2), mic->raise();
        if (over) over->setGeometry(rect()), over->raise();
    }
protected:
    void keyReleaseEvent(QKeyEvent* e) override { if (held && !e->isAutoRepeat() && (e->key() == Qt::Key_M || e->key() == Qt::Key_Control)) { held = false; speak(false); return; } QPlainTextEdit::keyReleaseEvent(e); }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->key() == Qt::Key_M && e->modifiers() == Qt::ControlModifier) { if (!e->isAutoRepeat()) { held = true; speak(true); } return; }
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(e->modifiers() & Qt::ShiftModifier)) { submit(); return; }
        if (!deaf()) QPlainTextEdit::keyPressEvent(e);
    }
    void resizeEvent(QResizeEvent* e) override { QPlainTextEdit::resizeEvent(e); fit(); }
    bool canInsertFromMimeData(const QMimeData* m) const override { return m->hasUrls() || QPlainTextEdit::canInsertFromMimeData(m); }
    void insertFromMimeData(const QMimeData* m) override { bool local = false; for (const QUrl& u : m->urls()) local |= u.isLocalFile(); if (local && dropped) dropped(m); else QPlainTextEdit::insertFromMimeData(m); }
private:
    bool held = false;
};

// A file NOX touched, read in its place: the plain text, or what changed in it since NOX first touched it. It follows the
// file while NOX works on it and stays where you read.
class Reader : public QWidget {
public:
    std::function<void()> closed = [] {};
    QString path;
    QPlainTextEdit* page;
    QPushButton *text, *changes;
    Reader(Core& core, const Look& look) : c(core), k(look) {
        auto* v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(8);
        auto* h = new QHBoxLayout;
        h->setSpacing(8);
        auto make = [&](const QString& t, const char* kind) { auto* b = new QPushButton(t); b->setProperty("kind", kind), b->setFocusPolicy(Qt::TabFocus), h->addWidget(b); return b; };
        auto* back = make("‹ ALL FILES", "flat");
        back->setToolTip("Back to the tree (Esc)");
        connect(back, &QPushButton::clicked, this, [this] { closed(); });
        name = new QLabel;
        name->setTextFormat(Qt::PlainText), name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred), h->addWidget(name, 1);
        count = new QLabel;
        count->setTextFormat(Qt::PlainText), count->setObjectName("dim"), h->addWidget(count);
        text = make("TEXT", "small"), changes = make("CHANGES", "small");
        for (QPushButton* b : {text, changes}) b->setCheckable(true), connect(b, &QPushButton::clicked, this, [this, b] { show(path, b == changes); });
        page = new QPlainTextEdit;
        page->setObjectName("page"), page->setAccessibleName("The file"), page->setReadOnly(true), page->setLineWrapMode(QPlainTextEdit::NoWrap), page->setFrameShape(QFrame::NoFrame);
        page->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        v->addLayout(h), v->addWidget(page, 1);
    }
    void open(const QString& p) { path.clear(); show(p, false); if (added + removed > 0) show(p, true); page->setFocus(); }      // what is new comes first
    void show(const QString& p, bool what) {
        const QFileInfo i(c.placeOf(p));
        const bool same = p == path && what == diff;
        if (same && i.lastModified() == seen && i.size() == size) return;
        path = p, diff = what, seen = i.lastModified(), size = i.size();
        const nox::Text now = nox::textOf(i.filePath());
        const bool knows = c.before.contains(p);
        QList<nox::Line> all;
        if (knows && now.trouble.isEmpty()) all = nox::changesBetween(c.before.value(p), now.text);
        added = removed = 0;
        for (const auto& l : all) added += l.kind == '+', removed += l.kind == '-';
        const int y = page->verticalScrollBar()->value(), x = page->horizontalScrollBar()->value();
        QList<QTextEdit::ExtraSelection> marks;
        if (!now.trouble.isEmpty()) page->setPlainText(now.trouble);
        else if (!diff) page->setPlainText(now.text);
        else if (added + removed == 0) page->setPlainText(knows ? "Nothing in it changed since NOX first read it." : "NOX did not read or change its text yet, so there is nothing to compare.");
        else {
            const QList<nox::Line> few = nox::around(all);
            QStringList out;
            for (const auto& l : few) out << (l.kind == '~' ? "   ··· " + l.text : QString(l.kind == '-' ? "− " : l.kind == '+' ? "+ " : "  ") + l.text);
            page->setPlainText(out.join('\n'));
            QTextBlock b = page->document()->begin();
            for (const auto& l : few) {
                if (l.kind != ' ') {
                    QTextEdit::ExtraSelection s;
                    s.cursor = QTextCursor(b), s.cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                    if (l.kind == '~') s.format.setForeground(k.half());
                    else { s.format.setForeground(l.kind == '+' ? k.fg : k.critical); if (l.kind == '+') s.format.setBackground(k.raised); }
                    marks << s;
                }
                b = b.next();
            }
        }
        page->setExtraSelections(marks);
        if (same) page->verticalScrollBar()->setValue(y), page->horizontalScrollBar()->setValue(x);
        text->setChecked(!diff), changes->setChecked(diff);
        count->setText(added + removed ? QString("+%1 −%2").arg(added).arg(removed) : QString());
        fit();
    }
    void follow() { if (isVisible() && !path.isEmpty()) show(path, diff); }
    void dress() { seen = {}; follow(); fit(); }
protected:
    void resizeEvent(QResizeEvent* e) override { QWidget::resizeEvent(e); fit(); }
private:
    void fit() { name->setText(name->fontMetrics().elidedText(path, Qt::ElideLeft, std::max(40, name->width()))), name->setToolTip(path); }
    Core& c;
    const Look& k;
    QLabel *name, *count;
    bool diff = false;
    int added = 0, removed = 0;
    QDateTime seen;
    qint64 size = -1;
};

class SettingsDialog : public QDialog {
public:
    SettingsDialog(const Settings& now, QWidget* p) : QDialog(p), s(now) {
        setWindowTitle("NOX: settings");
        auto* form = new QFormLayout;
        form->setHorizontalSpacing(16), form->setVerticalSpacing(10);
        auto line = [&](const QString& name, const QString& v, const QString& hint = {}, QPushButton* beside = nullptr) {
            auto* e = new QLineEdit(v);
            e->setPlaceholderText(hint), e->setMinimumWidth(340);
            if (!beside) { form->addRow(name, e); return e; }
            auto* row = new QHBoxLayout;
            row->setSpacing(8), row->addWidget(e, 1), row->addWidget(beside), form->addRow(name, row);
            return e;
        };
        auto* add = new QPushButton("Add...");
        add->setAutoDefault(false);
        server = line("Server", s.server), model = line("Model", s.model, "what the server serves");
        workspace = line("Folder it works in", s.workspace, "the folder of what you send"), dirs = line("More folders with models", s.modelDirs, "one:another", add), args = line("llama-server options", s.serverArgs), program = line("llama-server program", s.serverProgram, "the llama-server on PATH"), voice = line("Speech model", s.voiceModel, "the best in ~/.local/share/whisper");
        connect(add, &QPushButton::clicked, this, [this] { if (const QString d = QFileDialog::getExistingDirectory(this, "A folder with models"); !d.isEmpty()) dirs->setText(dirs->text().trimmed().isEmpty() ? d : dirs->text().trimmed() + ":" + d); });
        unload = new QSpinBox;
        unload->setRange(0, 120), unload->setValue(s.unloadAfter), unload->setSpecialValueText("never"), unload->setSuffix(" idle minutes");
        form->addRow("Free the model's memory after", unload);
        start = new QCheckBox("Start the last model when no server answers"), moving = new QCheckBox("Moving pictures"), fs = new QCheckBox("Let it read the desktop's files at /zoria");
        start->setChecked(s.autoStart), moving->setChecked(s.moving), fs->setChecked(s.zoriafs);
        form->addRow(start), form->addRow(moving);
#ifdef NOX_ZORIA
        form->addRow(fs);
#else
        fs->setParent(this), fs->hide();
#endif
        auto* box = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        auto* v = new QVBoxLayout(this);
        v->setContentsMargins(20, 18, 20, 16), v->setSpacing(16);
        v->addLayout(form), v->addWidget(box);
    }
    Settings said() const {
        Settings n = s;
        n.server = server->text().trimmed(), n.model = model->text().trimmed(), n.workspace = workspace->text().trimmed(), n.modelDirs = dirs->text().trimmed(), n.serverArgs = args->text().trimmed(), n.serverProgram = program->text().trimmed(), n.voiceModel = voice->text().trimmed();
        if (n.server.isEmpty()) n.server = Settings().server;
        if (!n.server.contains("://")) n.server.prepend("http://");
        n.unloadAfter = unload->value(), n.autoStart = start->isChecked(), n.moving = moving->isChecked(), n.zoriafs = fs->isChecked();
        return n;
    }
    QLineEdit *server, *model, *workspace, *dirs, *args, *program, *voice;
    QSpinBox* unload;
    QCheckBox *start, *moving, *fs;
private:
    Settings s;
};

class Window : public QWidget {
public:
    Core& c;
    Look k;
    nox::Voice voice;
    int open = -1;                                                    // the view that is large, -1 when none is
    std::function<void()> gone = [] {};

    explicit Window(Core& core) : c(core) {
        setWindowTitle("NOX");
        setObjectName("root");
        setAttribute(Qt::WA_StyledBackground);
        setAcceptDrops(true);
        setMinimumSize(420, 380);
        const QByteArray was = Settings::file().value("window").toByteArray();
        if (was.isEmpty() || !restoreGeometry(was)) resize(1200, 760);

        pages = new QStackedWidget;
        auto* all = new QVBoxLayout(this);
        all->setContentsMargins(0, 0, 0, 0), all->setSpacing(0);
        all->addWidget(pages);
        auto* main = new QWidget;
        auto* v = new QVBoxLayout(main);
        v->setContentsMargins(0, 0, 0, 0), v->setSpacing(0);
        v->addWidget(makeHead());
        auto* body = new QHBoxLayout;
        body->setSpacing(0);
        body->addWidget(makeTalk(), 1), body->addWidget(makeLarge(), 2), body->addWidget(makeSide());
        v->addLayout(body, 1);
        v->addWidget(makeFoot());
        pages->addWidget(main), pages->addWidget(makeOverride());

        ticking.setInterval(125);                                     // eight pictures a second, and only while it computes
        connect(&ticking, &QTimer::timeout, this, [this] { walk += .125 / big->d.layerSeconds(); setWalk(); });
        soon.setSingleShot(true), soon.setInterval(50);
        connect(&soon, &QTimer::timeout, this, [this] { refresh(); });
        c.changed = [this] { if (!soon.isActive()) soon.start(); };
        c.spoke = [this] { if (!soon.isActive()) soon.start(); };
        c.cleared = [this] { shown = 0; empty(list); shut(); };
        c.wanted = [this] { if (c.waiting() && !isActiveWindow()) QApplication::alert(this); };

        auto key = [this](const QKeySequence& s, std::function<void()> f) { connect(new QShortcut(s, this), &QShortcut::activated, this, f); };
        key(Qt::Key_Escape, [this] { if (voice.on()) voice.drop(); else if (pages->currentIndex() == 1) c.cancelOverride(); else if (!reader->path.isEmpty()) shut(); else if (open >= 0) show_(-1); });
        key(QKeySequence("Ctrl+N"), [this] { fresh(); });
        key(QKeySequence("Ctrl+."), [this] { c.stop(); });
        key(QKeySequence("Ctrl+,"), [this] { settings(); });
        for (int i = 0; i < 4; ++i) key(QKeySequence(QString("Ctrl+%1").arg(i + 1)), [this, i] { show_(open == i ? -1 : i); });

        apptheme::watch(this, [this](const apptheme::Theme& t) { dress(t); });
        dress(apptheme::load());
        c.findModels();
        c.meetShell();
        refresh();
        arrange();
        field->setFocus();
    }

    void show_(int w) {                                               // a view large, or none
        open = w;
        reader->path.clear();
        if (w >= 0) big->which = w, big->d.under.clear(), big->d.places.clear(), big->update();
        arrange();
        if (w < 0) field->setFocus();
    }
    void shut() { reader->path.clear(); arrange(); }                  // the file is put away, the tree is there again
    void bring() { c.meetShell(); if (isMinimized()) showNormal(); show(); raise(); activateWindow(); field->setFocus(); if (!c.busy) c.findModels(); }
    static bool quiet(const QJsonObject& o) { return !o.contains("attach") && !o.contains("send") && !o.contains("start"); }      // nothing for you to look at
    void take(const QJsonObject& o) {                                 // from the desktop: things to send along, and maybe words
        c.told(o);
        for (const auto& v : o.value("attach").toArray()) { const QJsonObject a = v.toObject(); if (a.contains("path")) c.attachPath(a.value("path").toString()); else c.attachText(a.value("name").toString("text"), a.value("text").toString()); }
        const QString words = o.value("send").toString();
        if (words.trimmed().isEmpty()) return;
        if (c.busy || c.holding()) field->setPlainText(field->toPlainText().trimmed().isEmpty() ? words : field->toPlainText() + "\n" + words);      // it is at work: the words wait in the field
        else c.send(words);
    }

    // the parts the tests look at
    Field* field = nullptr;
    Large* big = nullptr;
    Reader* reader = nullptr;                                         // over the tree of files while one of them is read
    QWidget *side = nullptr, *largePane = nullptr, *talkPane = nullptr;
    QStackedWidget* pages = nullptr;
    QList<Cell*> cells, minis;
    QTimer ticking;

protected:
    void resizeEvent(QResizeEvent* e) override { QWidget::resizeEvent(e); arrange(); }
    void closeEvent(QCloseEvent* e) override { Settings::file().setValue("window", saveGeometry()); Settings::file().sync(); e->accept(); QTimer::singleShot(0, this, [this] { gone(); }); }
    void showEvent(QShowEvent* e) override { QWidget::showEvent(e); beat(); }
    void hideEvent(QHideEvent* e) override { QWidget::hideEvent(e); voice.drop(); beat(); }
    void changeEvent(QEvent* e) override { QWidget::changeEvent(e); if (e->type() == QEvent::WindowStateChange) beat(); }
    void dragEnterEvent(QDragEnterEvent* e) override { if (e->mimeData()->hasUrls() || e->mimeData()->hasText()) e->acceptProposedAction(); }
    void dropEvent(QDropEvent* e) override { along(e->mimeData()); e->acceptProposedAction(); }

private:
    QLabel *foot1 = nullptr, *foot2 = nullptr, *foot3 = nullptr, *foot4 = nullptr, *overTitle = nullptr, *overText = nullptr, *overStep = nullptr, *overFoot = nullptr;
    QPushButton *folder = nullptr, *stopB = nullptr, *newB = nullptr, *workB = nullptr, *files = nullptr, *commands = nullptr, *outside = nullptr, *modelB = nullptr, *overGo = nullptr, *backB = nullptr;
    QList<QPushButton*> modes, tabs;
    QWidget *headBox = nullptr, *footBox = nullptr, *welcome = nullptr, *cardBox = nullptr, *chipBox = nullptr, *grantBox = nullptr;
    QVBoxLayout* list = nullptr;
    QHBoxLayout* cards = nullptr;
    Flowing *chips = nullptr, *grants = nullptr;
    QScrollArea* scroll = nullptr;
    Cat *cat = nullptr, *bigCat = nullptr;
    QTimer soon;
    qsizetype shown = 0;
    QLabel* lastLabel = nullptr;
    QString cardIs, chipsAre, grantsAre;
    double walk = 0;

    static QPushButton* button(const QString& t, const char* kind = nullptr) { auto* b = new QPushButton(t); if (kind) b->setProperty("kind", kind); b->setFocusPolicy(Qt::TabFocus); return b; }

    // ------------------------------------------------------------------------------------------ the parts
    QWidget* makeHead() {
        headBox = new QWidget;
        headBox->setObjectName("head");
        auto* h = new QHBoxLayout(headBox);
        h->setContentsMargins(14, 8, 14, 8), h->setSpacing(7);
        h->addWidget(label("NOX", "name")), h->addSpacing(8);
        const char* names[][3] = {{"general", "CHAT", "Talk, and small jobs with files"}, {"desktop", "DESKTOP", "It sees the desktop and acts on it, each time after your click"}, {"code", "CODE", "A project: it reads, changes and runs its tests"}};
        for (const auto& n : names) {
            auto* b = button(n[1]);
            b->setCheckable(true), b->setToolTip(n[2]), b->setProperty("mode", n[0]);
            connect(b, &QPushButton::clicked, this, [this, m = QString(n[0])] { c.setMode(m); refresh(); });
            modes << b, h->addWidget(b);
        }
        folder = button("", "flat"), folder->setToolTip("The folder it works in: click to choose another");
        connect(folder, &QPushButton::clicked, this, [this] { const QString d = QFileDialog::getExistingDirectory(this, "A folder for NOX", c.workspace.isEmpty() ? QDir::homePath() : c.workspace); if (!d.isEmpty()) c.setWorkspace(d); });
        h->addWidget(folder), h->addStretch(1);
        stopB = button("STOP"), stopB->setToolTip("Stop what it is doing (Ctrl+.)");
        connect(stopB, &QPushButton::clicked, this, [this] { c.stop(); });
        workB = button("WORK", "flat"), workB->setToolTip("Its tasks, files, tokens and matrices");
        connect(workB, &QPushButton::clicked, this, [this] { show_(open < 0 ? big->which : -1); });
        auto* journal = button("JOURNAL", "flat");
        journal->setToolTip("What you let it do, line by line");
        connect(journal, &QPushButton::clicked, this, [this] { if (!QFile::exists(Core::journal())) c.note("the journal begins"); QDesktopServices::openUrl(QUrl::fromLocalFile(Core::journal())); });
        newB = button("NEW", "flat"), newB->setToolTip("A new conversation (Ctrl+N)");
        connect(newB, &QPushButton::clicked, this, [this] { fresh(); });
        for (QPushButton* b : {stopB, workB, journal, newB}) h->addWidget(b);
        return headBox;
    }
    QWidget* makeTalk() {
        talkPane = new QWidget;
        auto* outer = new QHBoxLayout(talkPane);
        outer->setContentsMargins(16, 0, 16, 0), outer->setSpacing(0);
        auto* column = new QWidget;
        column->setMaximumWidth(720);
        outer->addWidget(column);
        auto* v = new QVBoxLayout(column);
        v->setContentsMargins(0, 0, 0, 12), v->setSpacing(10);
        scroll = new QScrollArea;
        scroll->setWidgetResizable(true), scroll->setFrameShape(QFrame::NoFrame), scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto* inside = new QWidget;
        inside->setObjectName("clear");
        auto* iv = new QVBoxLayout(inside);
        iv->setContentsMargins(0, 18, 6, 8);
        list = new QVBoxLayout;
        list->setSpacing(12);
        iv->addLayout(list), iv->addStretch(1);
        scroll->setWidget(inside);
        // while you read the end, the end stays in sight; when you went up to read, it leaves you there
        // Any step up lets go of the end, however small (a touchpad moves a few pixels at a time, and with a quick model
        // the next words came before 24 of them were gone, pulling you back down); only the very end takes hold again.
        connect(scroll->verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int max) {
            if (!atEnd) return;
            pinning = true, scroll->verticalScrollBar()->setValue(max), pinning = false;
        });
        connect(scroll->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int y) {
            const int before = lastY;
            lastY = y;
            if (pinning) return;
            if (y >= scroll->verticalScrollBar()->maximum() - 2) atEnd = true;
            else if (y < before) atEnd = false;
        });
        welcome = new QWidget;
        auto* w = new QVBoxLayout(welcome);
        w->addStretch(1);
        bigCat = new Cat(c, 4);
        w->addWidget(bigCat, 0, Qt::AlignHCenter), w->addSpacing(14);
        auto* hint = label("Ask NOX for something. It works in a folder of its own, or the folder of what you send it, and asks before it changes anything.", "dim", true);
        hint->setAlignment(Qt::AlignHCenter), hint->setMaximumWidth(460);
        auto* hh = new QHBoxLayout;
        hh->addStretch(1), hh->addWidget(hint, 6), hh->addStretch(1);
        w->addLayout(hh), w->addStretch(1);
        v->addWidget(scroll, 1), v->addWidget(welcome, 1);
        cardBox = new QWidget;
        cards = new QHBoxLayout(cardBox);
        cards->setContentsMargins(0, 0, 0, 0);
        v->addWidget(cardBox);
        chipBox = new QWidget, chips = new Flowing(chipBox, 6);
        v->addWidget(chipBox);
        auto* write = new QHBoxLayout;
        write->setSpacing(10);
        field = new Field;
        field->submit = [this] { submit(); };
        field->dropped = [this](const QMimeData* m) { along(m); };
        makeVoice();
        cat = new Cat(c, 2);
        write->addWidget(field, 1, Qt::AlignBottom), write->addWidget(cat, 0, Qt::AlignBottom);
        v->addLayout(write);
        auto* may = new QWidget;
        auto* f = new Flowing(may, 6);
        auto level = [&](QPushButton*& b, QString Settings::* what, const char* tip) { b = button("", "small"); b->setToolTip(tip); connect(b, &QPushButton::clicked, this, [this, what] { c.cycle(what); refresh(); }); f->addWidget(b); };
        level(files, &Settings::write, "Changing files: ask each time, allow, or never"), level(commands, &Settings::exec, "Running commands, always in its sandbox: ask each time, allow, or never"), level(outside, &Settings::outside, "Files outside its folder: ask, allow, or never");
        backB = button("EXTERNAL ALLOWED: BACK TO LOCAL", "small"), backB->setProperty("warn", true);
        connect(backB, &QPushButton::clicked, this, [this] { c.backToLocal(); });
        modelB = button("", "small"), modelB->setToolTip("The model: which one answers, starting and stopping one, settings");
        connect(modelB, &QPushButton::clicked, this, [this] { c.findModels(); modelMenu()->popup(modelB->mapToGlobal(QPoint(0, 0)) - QPoint(0, menuHeight)); });
        f->addWidget(modelB), f->addWidget(backB);
        v->addWidget(may);
        grantBox = new QWidget, grants = new Flowing(grantBox, 6);
        v->addWidget(grantBox);
        return talkPane;
    }
    QWidget* makeSide() {
        side = new QWidget;
        side->setObjectName("side"), side->setFixedWidth(332);
        auto* v = new QVBoxLayout(side);
        v->setContentsMargins(1, 0, 0, 0), v->setSpacing(0);
        for (int i = 0; i < 4; ++i) {
            auto* cell = new Cell(c, k, i);
            cell->setMinimumHeight(i == Files ? 110 : i == Matrices ? 150 : 116), cell->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
            connect(cell, &QAbstractButton::clicked, this, [this, i] { show_(i); });
            cells << cell;
            if (i) { auto* line = new QWidget; line->setObjectName("rule"), line->setFixedHeight(1), v->addWidget(line); }
            v->addWidget(cell, i == Files ? 5 : i == Tasks ? 3 : 4);
        }
        return side;
    }
    QWidget* makeLarge() {
        largePane = new QWidget;
        largePane->setObjectName("side");
        auto* v = new QVBoxLayout(largePane);
        v->setContentsMargins(19, 12, 18, 14), v->setSpacing(14);
        auto* h = new QHBoxLayout;
        h->setSpacing(20);
        for (int i = 0; i < 4; ++i) {
            auto* b = button(title(i), "tab");
            b->setCheckable(true), b->setToolTip(QString("Ctrl+%1; click the open one to close it").arg(i + 1));
            connect(b, &QPushButton::clicked, this, [this, i] { show_(open == i ? -1 : i); });
            tabs << b, h->addWidget(b);
        }
        h->addStretch(1);
        auto* back = button("CLOSE", "flat");
        back->setToolTip("Back to the conversation (Esc)");
        connect(back, &QPushButton::clicked, this, [this] { show_(-1); });
        h->addWidget(back), v->addLayout(h);
        big = new Large(c, k);
        v->addWidget(big, 1);
        reader = new Reader(c, k);
        reader->hide(), v->addWidget(reader, 1);
        big->opened = [this](const QString& f) { reader->open(f); arrange(); };
        reader->closed = [this] { shut(); };
        auto* m = new QHBoxLayout;
        m->setSpacing(12);
        for (int i = 0; i < 4; ++i) {
            auto* cell = new Cell(c, k, i);
            cell->framed = true, cell->setFixedHeight(108), cell->setMinimumWidth(60);
            connect(cell, &QAbstractButton::clicked, this, [this, i] { show_(i); });
            minis << cell, m->addWidget(cell, 1);
        }
        v->addLayout(m);
        return largePane;
    }
    QWidget* makeFoot() {
        footBox = new QWidget;
        footBox->setObjectName("foot");
        auto* h = new QHBoxLayout(footBox);
        h->setContentsMargins(14, 5, 14, 5), h->setSpacing(18);
        foot1 = label("", "dim"), foot2 = label("", "dim"), foot3 = label("", "dim"), foot4 = label("", "dim");
        foot2->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        h->addWidget(foot1), h->addWidget(foot2, 1), h->addWidget(foot3), h->addWidget(foot4);
        return footBox;
    }
    // The three confirmations before anything may leave this computer, in the words they were written in: each its own
    // screen with its own button.
    struct Screen { const char *title, *button; QStringList lines; };
    static const QList<Screen>& screens() {
        static const QList<Screen> s{
            {"There is no cloud.", "I understand. Continue", {"Are you sure you want to do this?", "Cloud models do not exist in an imaginary cloud. They run on computers owned and controlled by private companies.", "By enabling external inference, you are choosing to send information from your computer to someone else's infrastructure."}},
            {"Your data leaves your machine.", "I accept that my data leaves this computer", {"Depending on which integrations you enable, NOX may transmit files, system logs, personal journal entries, prompts and other contextual information to an external provider.", "Their privacy policies, retention rules and terms of service apply. ZORIA cannot guarantee what happens to your data once it leaves your computer."}},
            {"Your machine. Your decision.", "Override NOX's privacy policy", {"ZORIA believes that intelligence running on your computer should serve you, not its provider.", "External inference is supported because your freedom to choose matters more than our preference for local computing.", "You are deliberately overriding NOX's default privacy policy.", "L opsec."}}};
        return s;
    }
    QWidget* makeOverride() {
        auto* w = new QWidget;
        auto* o = new QHBoxLayout(w);
        auto* in = new QWidget;
        in->setMaximumWidth(640);
        o->addStretch(1), o->addWidget(in, 8), o->addStretch(1);
        auto* v = new QVBoxLayout(in);
        v->setSpacing(16);
        overStep = label("", "dim"), overTitle = label("", "big", true), overText = label("", nullptr, true), overFoot = label("", "dim", true);
        auto* row = new QWidget;
        auto* h = new Flowing(row, 10);
        auto* stay = button("STAY LOCAL");
        stay->setProperty("kind", "main");
        connect(stay, &QPushButton::clicked, this, [this] { c.cancelOverride(); });
        overGo = button("");
        connect(overGo, &QPushButton::clicked, this, [this] { c.confirmOverride(overGo->property("step").toInt()); });
        h->addWidget(stay), h->addWidget(overGo);
        v->addStretch(1), v->addWidget(overStep), v->addWidget(overTitle), v->addWidget(overText), v->addSpacing(8), v->addWidget(row), v->addWidget(overFoot), v->addStretch(1);
        return w;
    }

    // ------------------------------------------------------------------------------------------ what you do
    // Speaking: a short press leaves it listening until the next one, a long one until you let go. The words go into the field
    // where the cursor is, for you to read; what NOX may do is never answered by voice, only by a click.
    void makeVoice() {
        auto* mic = new Mic(k, field);
        heard = new Heard(voice, k, field);
        field->mic = mic, field->over = heard;
        field->deaf = [this] { return voice.on(); };
        field->speak = [this](bool down) { speak(down); };
        heard->clicked = [this] { if (voice.state == nox::Voice::Listening) voice.done(); else if (!voice.on()) { voice.trouble.clear(); heard->hide(); } };
        connect(mic, &QAbstractButton::pressed, this, [this] { speak(true); });
        connect(mic, &QAbstractButton::released, this, [this] { speak(false); });
        voice.wantedModel = [this] { return c.set.voiceModel; }, voice.moreFolders = [this] { return c.set.modelDirs; };
        voice.changed = [this] {
            heard->setVisible(voice.on() || !voice.trouble.isEmpty());
            heard->setAccessibleName(heard->says());
            heard->update();
            if (!voice.on() && !voice.trouble.isEmpty()) QTimer::singleShot(7000, heard, [this, was = voice.trouble] { if (!voice.on() && voice.trouble == was) voice.trouble.clear(), heard->hide(); });
        };
        voice.said = [this](const QString& words) {
            QTextCursor t = field->textCursor();
            const QString before = t.block().text().left(t.positionInBlock() - (t.hasSelection() ? int(t.selectedText().size()) : 0));
            t.insertText((before.isEmpty() || before.back().isSpace() ? "" : " ") + words);
            field->setTextCursor(t), field->setFocus();
        };
    }
    void speak(bool down) {
        if (down && voice.state == nox::Voice::Listening) { voice.done(); since.invalidate(); }      // the second press
        else if (down) { heard->held = true; voice.start(); field->setFocus(); since.start(); }
        else if (since.isValid()) { if (since.elapsed() > 350) voice.done(); else heard->held = false; }
    }
    Heard* heard = nullptr;
    QElapsedTimer since;

    void submit() {
        if (voice.on()) { voice.done(); return; }                     // Enter ends it, and sends nothing
        const QString t = field->toPlainText().trimmed();
        if (!c.asks.isEmpty()) { if (t.isEmpty()) return; field->clear(); atEnd = true; c.answer(c.asks[0].id, t); return; }
        if (c.busy || c.holding() || (t.isEmpty() && c.attachments.isEmpty())) return;      // your words stay where they are
        field->clear();
        atEnd = true;
        c.send(t);
    }
    void fresh() { if (!c.busy && !c.holding()) { c.reset(); field->setFocus(); } }
    void along(const QMimeData* m) {
        bool any = false;
        for (const QUrl& u : m->urls()) if (u.isLocalFile()) { c.attachPath(u.toLocalFile()); any = true; }
        if (!any && m->hasText()) c.attachText("dropped text", m->text());
    }
    void settings() { SettingsDialog d(c.set, this); if (d.exec() == QDialog::Accepted) c.apply(d.said()); }
    int menuHeight = 0;
public:
    QMenu* modelMenu() {
        auto* m = new QMenu(this);
        m->setAttribute(Qt::WA_DeleteOnClose);
        auto plain = [&](const QString& t) { QAction* a = m->addAction(t); a->setEnabled(false); };
        const QString here = plainUrl(c.set.server);
        plain(c.servers.isEmpty() ? (c.looked ? "No model server answers" : "Looking for models...") : "Answering now");
        for (const auto& s : c.servers) {
            QAction* a = m->addAction(s.model + "  ·  " + s.url + (s.nCtx ? "  ·  " + shortNumber(s.nCtx) + " context" : ""));
            a->setCheckable(true), a->setChecked(s.url == here), a->setEnabled(!c.busy);
            connect(a, &QAction::triggered, this, [this, u = s.url] { c.useServer(u); });
        }
        if (c.serving()) connect(m->addAction("Stop the model NOX started"), &QAction::triggered, this, [this] { c.stopModel(); });
        if (!c.ollamaProgram.isEmpty() && !c.answers(Core::ollamaUrl())) { QAction* a = m->addAction("Start Ollama"); a->setEnabled(c.starting.isEmpty() && !c.serving() && !c.busy); connect(a, &QAction::triggered, this, [this] { c.startOllama(); }); }
        if (!c.modelFiles.isEmpty()) {
            m->addSeparator();
            const bool may = !c.llamaServer.isEmpty() && c.starting.isEmpty() && !c.serving() && !c.busy && nox::Settings::isHere(c.set.server);
            plain(c.llamaServer.isEmpty() ? "On this computer (llama-server is not installed)" : "Start one on this computer");
            QMenu* more = nullptr;
            for (qsizetype i = 0; i < c.modelFiles.size(); ++i) {
                const auto& f = c.modelFiles[i];
                if (i == 8) more = m->addMenu("More...");
                QAction* a = (more ? more : m)->addAction(f.name + QString("  ·  %1 GB").arg(f.size / 1073741824.0, 0, 'f', 1));
                a->setEnabled(may);
                connect(a, &QAction::triggered, this, [this, p = f.path] { c.startModel(p); });
            }
        }
        if (!c.llamaServer.isEmpty()) {                             // what the model NOX starts is started with
            const gguf::Facts f = c.set.modelFile.isEmpty() ? gguf::Facts{} : gguf::facts(c.set.modelFile);
            const QString again = c.serving() ? "  (starts it again)" : QString();
            auto tokens = [](int n) { return n % 1024 == 0 ? QString::number(n / 1024) + "k" : QString::number(n); };
            auto pick = [&](QMenu* in, const QString& t, bool on, std::function<void()> act) {
                QAction* a = in->addAction(t);
                a->setCheckable(true), a->setChecked(on), a->setEnabled(!c.busy);
                connect(a, &QAction::triggered, this, act);
            };
            m->addSeparator();
            QMenu* ctx = m->addMenu("Context  ·  " + (c.set.ctx ? tokens(c.set.ctx) : QString("as in the options")));
            pick(ctx, "As in the llama-server options" + again, c.set.ctx == 0, [this] { c.pickCtx(0); });
            for (int n : {4096, 8192, 16384, 32768, 51200, 65536, 131072, 262144})
                if (!f.ctx || n <= f.ctx) pick(ctx, tokens(n) + again, c.set.ctx == n, [this, n] { c.pickCtx(n); });
            if (f.ctx) { QAction* t = ctx->addAction("the model was trained for " + tokens(f.ctx)); t->setEnabled(false); }
            if (f.loops > 0) {
                const QString now = c.set.loops ? QString::number(std::min(c.set.loops, f.maxLoops)) + (c.set.lastLoop ? ", one cache" : "") : "as in the file (" + QString::number(f.loops) + ")";
                QMenu* loops = m->addMenu("Passes per token  ·  " + now);
                pick(loops, "As in the file (" + QString::number(f.loops) + ")" + again, c.set.loops == 0, [this] { c.pickLoops(0, false); });
                for (int n = 1; n <= f.maxLoops; ++n) {
                    pick(loops, QString::number(n) + (n == 1 ? "  ·  fastest" : "") + again, c.set.loops == n && !c.set.lastLoop, [this, n] { c.pickLoops(n, false); });
                    if (n > 1) pick(loops, QString::number(n) + ", one attention cache  ·  less memory" + again, c.set.loops == n && c.set.lastLoop, [this, n] { c.pickLoops(n, true); });
                }
            }
        }
        m->addSeparator();
        connect(m->addAction("Add a folder with models..."), &QAction::triggered, this, [this] { c.pointAt(QFileDialog::getExistingDirectory(this, "A folder with models")); });
        connect(m->addAction("Add a model file..."), &QAction::triggered, this, [this] { c.pointAt(QFileDialog::getOpenFileName(this, "A model file", QDir::homePath(), "Models (*.gguf)")); });
        m->addSeparator();
        if (c.external && c.destination != "local") connect(m->addAction("Provider key..."), &QAction::triggered, this, [this] { const QString key = QInputDialog::getText(this, "NOX", "The key for " + c.destination + ". It is kept in your keyring.", QLineEdit::Password); if (!key.trimmed().isEmpty()) c.providerKey(key.trimmed()); });
        if (c.external) connect(m->addAction("Back to local models only"), &QAction::triggered, this, [this] { c.backToLocal(); });
        else if (c.blocked) connect(m->addAction("Not a local model: allow external inference..."), &QAction::triggered, this, [this] { c.beginOverride(); });
        connect(m->addAction("Settings..."), &QAction::triggered, this, [this] { settings(); });
        menuHeight = m->sizeHint().height();
        return m;
    }
private:

    // ------------------------------------------------------------------------------------------ keeping up
    bool atEnd = true, pinning = false;
    int lastY = 0;
    void arrange() {
        if (!largePane || !side || !talkPane) return;
        const bool narrow = width() < 860;
        side->setVisible(open < 0 && !narrow);
        largePane->setVisible(open >= 0);
        const bool reads = open == Files && !reader->path.isEmpty();
        big->setVisible(!reads), reader->setVisible(reads);
        talkPane->setVisible(open < 0 || !narrow);
        workB->setVisible(narrow);
        workB->setText(open >= 0 ? "TALK" : "WORK");
        if (open >= 0 && !narrow) talkPane->setFixedWidth(std::clamp(width() / 3, 300, 420)); else { talkPane->setMinimumWidth(0); talkPane->setMaximumWidth(QWIDGETSIZE_MAX); }
        for (int i = 0; i < 4; ++i) { tabs[i]->setChecked(open == i); minis[i]->setVisible(open != i && height() > 520); }
        for (QPushButton* b : modes) b->setVisible(b->property("mode") != "desktop" || c.shell.there());
        folder->setVisible(width() > 560);
        foot2->setVisible(width() > 620);
        beat();
    }
    bool moving() const { return c.set.moving && c.computing() && !c.shape.isEmpty() && isVisible() && !isMinimized(); }
    void beat() { if (moving()) { if (!ticking.isActive()) ticking.start(); } else ticking.stop(); }
    void setWalk() {
        big->d.walk = walk;
        if (big->isVisible() && big->which == Matrices) big->update();
        for (Cell* x : {cells[Matrices], minis[Matrices]}) { x->d.walk = walk; if (x->isVisible()) x->update(); }
    }
    void refresh() {
        // the conversation: what is there keeps its place, only the last one grows
        while (shown < c.messages.size()) {
            if (shown > 0 && lastLabel) lastLabel->setText(words(c.messages[shown - 1]));
            list->addWidget(bubble(c.messages[shown])), ++shown;
        }
        if (shown > 0 && lastLabel) if (const QString t = words(c.messages.last()); lastLabel->text() != t) lastLabel->setText(t);
        const bool some = !c.messages.isEmpty();
        scroll->setVisible(some), welcome->setVisible(!some), cat->setVisible(some);
        cat->refresh(), bigCat->refresh();
        card(), chipRow(), grantRow();

        for (QPushButton* b : modes) b->setChecked(b->property("mode").toString() == c.set.mode), b->setEnabled(!c.busy);
        const QString ws = c.workspace.isEmpty() ? expand(c.set.workspace) : c.workspace;
        folder->setText(ws.isEmpty() ? "IN the folder of what you send" : "IN " + folder->fontMetrics().elidedText(tilde(ws), Qt::ElideMiddle, 260));
        folder->setEnabled(!c.busy);
        stopB->setVisible(c.busy || c.holding()), newB->setEnabled(!c.busy && some);
        files->setText("FILES: " + c.set.write), commands->setText("COMMANDS: " + c.set.exec), outside->setText("OUTSIDE: " + c.set.outside);
        for (const auto& [b, v] : {qMakePair(files, c.set.write), qMakePair(commands, c.set.exec), qMakePair(outside, c.set.outside)}) if (b->property("level") != v) { b->setProperty("level", v); again(b); }
        QString m = !c.starting.isEmpty() ? "starting " + c.starting : c.connected ? c.modelName : c.servers.isEmpty() ? QString("model") : QString("model");
        if (!c.connected && c.starting.isEmpty()) for (const auto& s : c.servers) if (s.url == plainUrl(c.set.server)) m = c.set.model.isEmpty() ? s.model : c.set.model;
        modelB->setText(modelB->fontMetrics().elidedText(m, Qt::ElideMiddle, 220) + " ▾");
        backB->setVisible(c.external);
        field->setPlaceholderText(!c.asks.isEmpty() ? "Your answer..." : c.busy ? "Your next message can wait here" : "Write to NOX...");

        foot1->setText(c.destination == "local" ? "→ local" : "→ " + c.destination + (c.blocked ? ", nothing is sent" : ", leaves this computer"));
        foot1->setProperty("warn", c.destination != "local"), again(foot1);
        const QString quant = c.shape.value("quant").toString();
        foot2->setText(c.connected ? c.modelName + (quant.isEmpty() || c.modelName.contains(quant, Qt::CaseInsensitive) ? QString() : " · " + quant) : QString());
        auto ts = [](double r) { return QString::number(r, 'f', r < 10 ? 1 : 0); };
        const QString last = c.lastWrite > 0 ? " · last answer " + ts(c.lastWrite) + " t/s" + (c.lastRead > 0 ? ", prompt " + ts(c.lastRead) + " t/s" : QString()) : QString();
        const QString pace = c.rate > 0 ? " · " + QString(c.rateMeasured ? "" : "about ") + QString::number(c.rate, 'f', c.rate < 10 ? 1 : 0) + " tokens/s" : QString();
        foot3->setText(!c.starting.isEmpty() ? "the model is starting" : c.waiting() ? "waiting for you" : c.phase == "write" ? "writing" + pace : c.phase == "read" ? "reading" + (c.phaseTotal > 0 ? QString(" %1%").arg(qRound(100 * c.phaseDone / c.phaseTotal)) : QString()) + pace : c.busy ? "working" : c.connected ? "idle" + last : "asleep until your first message");
        foot4->setText(c.contextTokens() ? "context " + shortNumber(c.contextTokens()) + (c.nCtx ? " / " + shortNumber(c.nCtx) : "") : QString());

        if (const int step = c.overrideStep; step >= 1 && step <= 3) {
            const Screen& s = screens()[step - 1];
            overStep->setText(QString("%1 / 3").arg(step)), overTitle->setText(s.title), overText->setText(s.lines.join("\n\n")), overGo->setText(s.button), overGo->setProperty("step", step);
            overFoot->setText("Address: " + c.set.server + ". Cancelling here leaves everything local.");
            pages->setCurrentIndex(1);
        } else pages->setCurrentIndex(0);
        for (Cell* x : cells + minis) if (x->isVisible()) x->update();
        if (big->isVisible()) big->update();
        reader->follow();
        beat();
    }
    static void again(QWidget* w) { w->style()->unpolish(w), w->style()->polish(w); }
    static QString words(const Message& m) {
        if (m.role != "reasoning") return m.text.trimmed();
        QStringList l = m.text.split('\n', Qt::SkipEmptyParts);       // its reasoning is kept short: the last lines of it
        l.removeIf([](const QString& s) { return s.trimmed().isEmpty(); });
        return l.mid(std::max<qsizetype>(0, l.size() - 3)).join('\n');
    }
    QWidget* bubble(const Message& m) {
        auto* w = new QWidget;
        w->setObjectName(m.role == "user" ? "you" : "clear"), w->setAttribute(Qt::WA_StyledBackground);
        auto* v = new QVBoxLayout(w);
        v->setContentsMargins(m.role == "user" ? 12 : 0, m.role == "user" ? 9 : 0, m.role == "user" ? 12 : 0, m.role == "user" ? 9 : 0), v->setSpacing(3);
        lastLabel = label(words(m), m.role == "user" || m.role == "assistant" ? "said" : m.role == "error" ? "error" : m.role == "reasoning" ? "thought" : "dim", true);
        lastLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        lastLabel->setFocusPolicy(Qt::ClickFocus);
        QSizePolicy fits(QSizePolicy::Ignored, QSizePolicy::Preferred);      // a long word wraps the column, never widens it; and the
        fits.setHeightForWidth(true);                                 // height is that of the width it has, or an empty screen grows under it
        lastLabel->setSizePolicy(fits);
        v->addWidget(lastLabel);
        if (m.text.trimmed().isEmpty() && !m.attached.isEmpty()) lastLabel->hide();
        if (!m.attached.isEmpty()) v->addWidget(label("with " + m.attached.join(", "), "dim", true));
        return w;
    }
    // what waits for you, right over the field: a call it wants to make, or a question
    void card() {
        const QString is = !c.approvals.isEmpty() ? "a" + c.approvals[0].id + c.approvals[0].text + (c.approvals[0].look.isEmpty() ? "" : "+") : !c.asks.isEmpty() ? "q" + c.asks[0].id : c.back.action.isEmpty() || c.busy ? QString() : "b" + c.back.words;
        if (is == cardIs) return;
        cardIs = is;
        empty(cards);
        cardBox->setVisible(!is.isEmpty());
        if (is.isEmpty()) return;
        auto* box = new QWidget;
        box->setObjectName("card"), box->setAttribute(Qt::WA_StyledBackground);
        cards->addWidget(box);
        auto* v = new QVBoxLayout(box);
        v->setContentsMargins(13, 10, 13, 12), v->setSpacing(7);
        auto* row = new QWidget;
        auto* h = new Flowing(row, 7);
        if (c.approvals.isEmpty() && c.asks.isEmpty()) {              // a look it put on: one step back
            v->addWidget(label(c.back.words, "said", true));
            auto* b = button(c.back.button);
            connect(b, &QPushButton::clicked, this, [this] { c.goBack(); });
            h->addWidget(b), v->addWidget(row);
            return;
        }
        if (c.approvals.isEmpty()) {
            const Question q = c.asks[0];
            v->addWidget(label(q.question, "said", true));
            for (const QString& o : q.options) { auto* b = button(o); b->setText(b->fontMetrics().elidedText(o, Qt::ElideRight, 420)); connect(b, &QPushButton::clicked, this, [this, id = q.id, o] { c.answer(id, o); }); h->addWidget(b); }
            if (q.options.isEmpty()) { row->hide(); v->addWidget(label("Write your answer below.", "dim")); } else v->addWidget(row);
            return;
        }
        const Approval a = c.approvals[0];
        v->addWidget(label(c.approvals.size() > 1 ? QString("NOX wants to (1 of %1)").arg(c.approvals.size()) : QString("NOX wants to"), "dim"));
        if (a.look.contains("kind")) {                                // new clothes for the desktop: seen before they are worn
            v->addWidget(label(Core::describe(a), "said", true));
            if (!a.look.value("colors").toObject().isEmpty()) v->addWidget(new Dress(a.look, k.font, k.lineDim));
            QStringList moved;
            for (const auto& x : a.look.value("moved").toArray()) moved << x.toString();
            if (!moved.isEmpty()) v->addWidget(label("Moved a little, so it can be read: " + moved.join(", ") + ".", "dim", true));
            auto say = [&](const QString& name, const char* kind, std::function<void()> then) { auto* b = button(name, kind); connect(b, &QPushButton::clicked, this, then); h->addWidget(b); };
            say("DENY", nullptr, [this, id = a.id] { c.approve(id, "deny"); });
            if (a.look.value("kind").toString() == "palette") say("ANOTHER ONE", nullptr, [this, id = a.id] { c.approve(id, "deny", "make another one: the same wish, clearly different colours and another name"); });
            say(a.look.value("undo").toBool() ? "GO BACK" : "WEAR IT", "main", [this, id = a.id] { c.approve(id, "once"); });
            v->addWidget(row);
            return;
        }
        auto* what = label(Core::describe(a), "said", true);
        what->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::MinimumExpanding), what->setTextInteractionFlags(Qt::TextSelectableByMouse);
        auto* room = new QScrollArea;                                 // all of a long command can be read before it is allowed
        room->setWidgetResizable(true), room->setFrameShape(QFrame::NoFrame), room->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto* in = new QWidget;
        in->setObjectName("clear");
        auto* iv = new QVBoxLayout(in);
        iv->setContentsMargins(0, 0, 0, 0), iv->setSpacing(6), iv->addWidget(what);
        QString change;
        if (a.name == "edit") { for (const QString& l : a.args.value("old").toString().split('\n')) change += "− " + l + "\n"; for (const QString& l : a.args.value("new").toString().split('\n')) change += "+ " + l + "\n"; }
        else if (a.name == "write") change = a.args.value("content").toString();
        if (!change.trimmed().isEmpty()) { auto* d = label(change.trimmed(), "change", true); d->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::MinimumExpanding), d->setTextInteractionFlags(Qt::TextSelectableByMouse), iv->addWidget(d); }
        iv->addStretch(1);
        room->setWidget(in);
        v->addWidget(room);
        room->setFixedHeight(60);
        QTimer::singleShot(0, room, [this, room, in] {                // once it is dressed and has its width: as high as its words, up to a third of the window
            room->setFixedHeight(std::clamp(std::max(in->layout()->totalHeightForWidth(std::max({120, room->width(), field->width() - 26})), in->minimumSizeHint().height()) + 4, 24, std::max(80, height() / 3)));
        });
        if (a.name == "outside") v->addWidget(label("ALWAYS HERE lets it into all of " + tilde(a.args.value("folder").toString()) + " for this conversation.", "dim", true));
        const char* names[][3] = {{"DENY", "deny", ""}, {"ONCE", "once", "main"}, {"ALWAYS HERE", "always", ""}};
        for (const auto& n : names) { auto* b = button(n[0], *n[2] ? n[2] : nullptr); connect(b, &QPushButton::clicked, this, [this, id = a.id, w = QString(n[1])] { c.approve(id, w); }); h->addWidget(b); }
        v->addWidget(row);
    }
    void chipRow() {
        QString are;
        for (const Attached& a : c.attachments) are += a.name + '\n' + a.path + '\n';
        chipBox->setVisible(!are.isEmpty());
        if (are == chipsAre) return;
        chipsAre = are;
        empty(chips);
        for (int i = 0; i < c.attachments.size(); ++i) {
            const Attached& a = c.attachments[i];
            auto* b = button("", "chip");
            b->setText(b->fontMetrics().elidedText(a.path.isEmpty() ? "“" + a.name + "”" : a.name, Qt::ElideMiddle, 240) + "  ×"), b->setToolTip((a.path.isEmpty() ? "goes along as text" : tilde(a.path)) + "\nClick to leave it out");
            connect(b, &QPushButton::clicked, this, [this, i] { c.detach(i); });
            chips->addWidget(b);
        }
        chipBox->updateGeometry();
    }
    void grantRow() {
        QString are;
        for (const auto& g : c.grants) are += g.first + (g.second ? "w\n" : "r\n");
        grantBox->setVisible(!are.isEmpty());
        if (are == grantsAre) return;
        grantsAre = are;
        empty(grants);
        for (const auto& g : c.grants) { auto* b = button((g.second ? "MAY CHANGE " : "MAY READ ") + tilde(g.first) + "  ×", "chip"); b->setToolTip("Click to take it back"); connect(b, &QPushButton::clicked, this, [this, p = g.first] { c.revoke(p); }); grants->addWidget(b); }
        grantBox->updateGeometry();
    }

    // ------------------------------------------------------------------------------------------ the look
    void dress(const apptheme::Theme& t) {
        k.from(t);
        const double u = t.uiScale / 100.0;
        const int n = k.font.pixelSize(), sm = k.small.pixelSize();
        QString s = R"(
            QWidget { color: @fg; font-family: "@font"; font-size: @npx; }
            #root, QStackedWidget, QStackedWidget > QWidget, QDialog { background: @bg; }
            #clear, QScrollArea, QScrollArea > QWidget { background: transparent; }
            #head { border-bottom: 1px solid @lineDim; } #foot { border-top: 1px solid @lineDim; } #side { border-left: 1px solid @lineDim; }
            #rule { background: @lineDim; }
            #name { font-size: @bpx; font-weight: 700; letter-spacing: 1px; } #big { font-size: @hpx; font-weight: 700; }
            #dim { color: @dim; font-size: @spx; } #dim[warn="true"] { color: @amber; } #error { color: @critical; }
            #thought { color: @half; font-size: @spx; font-style: italic; } #change { color: @dim; font-size: @spx; }
            #you { background: @raised; border-radius: @rpx; } #card QScrollBar:vertical { background: @raised; } #card { background: @raised; border: 1px solid @line; border-radius: @rpx; }
            #field { background: @alt; border: 1px solid @faint; border-radius: @rpx; padding: 5px 7px; selection-background-color: @accent; selection-color: @onAccent; } #field:focus { border-color: @line; }
            #page { background: transparent; border: none; font-size: @spx; selection-background-color: @accent; selection-color: @onAccent; }
            QLabel { selection-background-color: @accent; selection-color: @onAccent; }
            QPushButton { outline: none; background: transparent; border: 1px solid @faint; border-radius: @rpx; padding: 4px 11px; }
            QPushButton:hover { border-color: @line; background: @alt; } QPushButton:focus { border-color: @line; } QPushButton:pressed { background: @raised; }
            QPushButton:checked, QPushButton[kind="main"], QPushButton[level="allow"] { background: @accent; color: @onAccent; border-color: @accent; }
            QPushButton:disabled { color: @half; border-color: @lineDim; } QPushButton:checked:disabled { background: @dim; color: @bg; border-color: @dim; }
            QPushButton[kind="flat"] { border-color: transparent; color: @dim; padding: 4px 6px; } QPushButton[kind="flat"]:hover, QPushButton[kind="flat"]:focus { color: @fg; border-color: @faint; }
            QPushButton[kind="small"] { font-size: @spx; padding: 2px 8px; } QPushButton[level="never"] { color: @half; }
            QPushButton[warn="true"] { color: @amber; border-color: @amber; }
            QPushButton[kind="chip"] { font-size: @spx; padding: 2px 8px; border-color: @dim; }
            QPushButton[kind="tab"] { border: none; border-bottom: 2px solid transparent; border-radius: 0; padding: 3px 2px 6px 2px; color: @dim; background: transparent; }
            QPushButton[kind="tab"]:hover, QPushButton[kind="tab"]:focus { color: @fg; border-bottom-color: @faint; } QPushButton[kind="tab"]:checked { color: @fg; border-bottom-color: @accent; }
            QMenu { background: @bg; border: 1px solid @line; padding: 5px; } QMenu::item { padding: 5px 16px 5px 24px; } QMenu::item:selected { background: @accent; color: @onAccent; } QMenu::item:disabled { color: @dim; background: transparent; } QMenu::separator { height: 1px; background: @lineDim; margin: 5px 6px; }
            QToolTip { background: @raised; color: @fg; border: 1px solid @line; padding: 4px 7px; }
            QLineEdit, QSpinBox { background: @alt; border: 1px solid @faint; border-radius: @rpx; padding: 4px 7px; selection-background-color: @accent; selection-color: @onAccent; } QLineEdit:focus, QSpinBox:focus { border-color: @line; }
            QCheckBox { spacing: 8px; }
            QScrollBar:vertical { background: transparent; width: 8px; margin: 0; } QScrollBar::handle:vertical { background: @faint; min-height: 28px; } QScrollBar::handle:vertical:hover { background: @dim; } QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; height: 0; }
            QScrollBar:horizontal { background: transparent; height: 8px; margin: 0; } QScrollBar::handle:horizontal { background: @faint; min-width: 28px; } QScrollBar::handle:horizontal:hover { background: @dim; } QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
        )";
        const QList<QPair<QString, QString>> put{{"@onAccent", t.onAccent}, {"@accent", t.accent}, {"@lineDim", t.lineDim}, {"@line", t.line}, {"@raised", t.bgRaised}, {"@alt", t.bgAlt}, {"@bg", t.bg}, {"@fg", t.fg}, {"@half", k.half().name()}, {"@dim", t.fgDim}, {"@faint", t.fgFaint},
            {"@critical", t.critical}, {"@amber", t.amber}, {"@font", QString(t.font).remove('"')}, {"@npx", QString("%1px").arg(n)}, {"@spx", QString("%1px").arg(sm)}, {"@bpx", QString("%1px").arg(qRound(17 * u))}, {"@hpx", QString("%1px").arg(qRound(24 * u))}, {"@rpx", QString("%1px").arg(k.radius)}};
        for (const auto& [a, b] : put) s.replace(a, b);
        qApp->setStyleSheet(s);
        for (Cell* x : cells + minis) x->update();
        big->update(), field->fit(), reader->dress();
    }
};

}  // namespace ui
