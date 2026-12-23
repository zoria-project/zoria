// SPDX-License-Identifier: MPL-2.0
// term.hpp — a terminal in the window: WELES's own (weles_terminal.hpp), with a font given from outside, text put in
// without a program (feed), and the keys that belong to SYSADMIN let through.
#pragma once
#include <QtWidgets>
#include <fcntl.h>
#include <pty.h>
#include <unistd.h>
#include <csignal>
#include <vterm.h>

// One interactive shell. Hiding the panel leaves both the PTY and emulator alive.
class Terminal final : public QWidget {
    using Cell = VTermScreenCell;
    QProcess shell;
    int master = -1, rows = 10, cols = 80, cw = 9, ch = 19, offset = 0;
    VTerm *vt = vterm_new(rows, cols);
    VTermScreen *screen = vterm_obtain_screen(vt);
    VTermScreenCallbacks callbacks{};
    QList<QList<Cell>> history;
    QSocketNotifier *reader = nullptr, *writer = nullptr;
    QByteArray pending;
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    bool cursorVisible = true;
    QColor alarm;
    int anchor = -1, extent = -1;
    int hit(QPoint pt) const {
        return qBound(0, (pt.y() - 5) / ch, rows - 1) * cols + qBound(0, (pt.x() - 12) / cw, cols - 1);
    }
    bool selected(int x, int y) const {
        auto pos = y * cols + x;
        return pos >= qMin(anchor, extent) && pos <= qMax(anchor, extent);
    }
    void flush() {
        while (!pending.isEmpty()) {
            auto n = ::write(master, pending.constData(), pending.size());
            if (n < 0 && errno == EINTR)
                continue;
            if (n < 0 && errno == EAGAIN)
                break;
            if (n <= 0) {
                pending.clear();
                break;
            }
            pending.remove(0, n);
        }
        writer->setEnabled(!pending.isEmpty());
    }
    void drain() {
        char buf[16384];
        for (int i = 0; i < 8; ++i) {
            auto n = ::read(master, buf, sizeof(buf));
            if (n < 0 && (errno == EAGAIN || errno == EINTR))
                break;
            if (n <= 0) {
                reader->setEnabled(false);
                break;
            }
            if (output) output(QByteArray(buf, int(n)));
            vterm_input_write(vt, buf, n);
        }
        vterm_screen_flush_damage(screen);
        update();
    }
    Cell cell(int y, int x) const {
        Cell c{};
        if (y < offset)
            return history.at(history.size() - offset + y).value(x);
        vterm_screen_get_cell(screen, {y - offset, x}, &c);
        return c;
    }
    static QString glyph(const Cell &c) {
        QString s;
        for (auto u : c.chars) {
            if (!u || u > 0x10ffff)
                break;
            s.append(QChar::fromUcs4(u));
        }
        return s;
    }
    QColor color(VTermColor c) const {
        if (VTERM_COLOR_IS_DEFAULT_FG(&c))
            return palette().text().color();
        if (VTERM_COLOR_IS_DEFAULT_BG(&c))
            return palette().base().color();
        if (alarm.isValid() && VTERM_COLOR_IS_INDEXED(&c) && (c.indexed.idx == 1 || c.indexed.idx == 9)) return alarm;
        if (VTERM_COLOR_IS_INDEXED(&c) && c.indexed.idx < 16) {
            static const QRgb dark[] = {0x363942, 0xf28482, 0x95ce99, 0xe5bd78, 0x84b9ff, 0xd7a2ef, 0x78d8ce, 0xd7d9de,
                                        0x9297a3, 0xff9d99, 0xabedac, 0xffdc99, 0x9dceff, 0xe8c3ff, 0x91f0e2, 0xffffff};
            static const QRgb light[] = {0x242735, 0xb32c36, 0x287940, 0x915900, 0x245db2, 0x85469a,
                                         0x007070, 0xbfc4cf, 0x555869, 0xb3364b, 0x20733f, 0x926117,
                                         0x225ab6, 0x8e459e, 0x097173, 0xffffff};
            return QColor::fromRgb((palette().base().color().lightness() < 128 ? dark : light)[c.indexed.idx]);
        }
        vterm_screen_convert_color_to_rgb(screen, &c);
        return QColor(c.rgb.red, c.rgb.green, c.rgb.blue);
    }
    void paste() {
        auto data = QApplication::clipboard()->text().toUtf8();
        if (data.contains('\033') || data.contains('\n') || data.contains('\r')) {
            if (QMessageBox::question(this, "Paste into shell",
                                      "Paste control characters or multiple lines? Commands may run immediately.",
                                      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
                return;
        }
        vterm_keyboard_start_paste(vt);
        pending += data;
        vterm_keyboard_end_paste(vt);
        flush();
    }

    // Alt+P, Alt+L and Alt+S go to the window, whatever runs in here
    static bool ours(const QKeyEvent *k) {
        return k->modifiers() == Qt::AltModifier && (k->key() == Qt::Key_P || k->key() == Qt::Key_L || k->key() == Qt::Key_S);
    }

protected:
    void resizeEvent(QResizeEvent *) override { fit(); }
    void fit() {
        anchor = extent = -1;
        rows = qMax(2, (height() - 10) / ch);
        cols = qMax(4, (width() - 24) / cw);
        vterm_set_size(vt, rows, cols);
        winsize size{ushort(rows), ushort(cols), 0, 0};
        if (master >= 0)
            ioctl(master, TIOCSWINSZ, &size);
        if (fitted) fitted();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(), palette().base());
        p.setFont(mono);
        VTermPos cur;
        vterm_state_get_cursorpos(vterm_obtain_state(vt), &cur);
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < cols; ++x) {
                const Cell c = cell(y, x);
                if (c.chars[0] == UINT32_MAX)
                    continue;
                QRect box(12 + x * cw, 5 + y * ch, cw * qMax(1, int(c.width)), ch);
                auto ink = color(c.fg), paper = color(c.bg);
                if (c.attrs.reverse)
                    std::swap(ink, paper);
                if (selected(x, y)) {
                    paper = palette().highlight().color();
                    ink = palette().highlightedText().color();
                }
                if (paper != palette().base().color())
                    p.fillRect(box, paper);
                if (c.chars[0]) {
                    QFont f = mono;
                    f.setBold(c.attrs.bold);
                    f.setUnderline(c.attrs.underline);
                    f.setItalic(c.attrs.italic);
                    p.setFont(f);
                    p.setPen(ink);
                    p.drawText(box.left(), box.top() + QFontMetrics(mono).ascent(), glyph(c));
                }
                if (!offset && hasFocus() && cursorVisible && cur.row == y && cur.col == x)
                    p.fillRect(box.left(), box.top(), 2, ch, palette().highlight());
            }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton)
            return;
        anchor = extent = hit(e->pos());
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (anchor < 0)
            return;
        extent = hit(e->pos());
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        if (anchor == extent) {
            anchor = extent = -1;
            update();
        }
    }
    void wheelEvent(QWheelEvent *e) override {
        anchor = extent = -1;
        offset = qBound(0, offset + e->angleDelta().y() / 40, int(history.size()));
        update();
    }
    bool event(QEvent *e) override {
        if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)
            update();
        if (e->type() == QEvent::ShortcutOverride) {
            auto k = static_cast<QKeyEvent *>(e);
            if (ours(k)) return QWidget::event(e);
            e->accept();
            return true;
        }
        if (e->type() == QEvent::KeyPress) {
            if (ours(static_cast<QKeyEvent *>(e))) { e->ignore(); return false; }
            keyPressEvent(static_cast<QKeyEvent *>(e));
            return true;
        }
        return QWidget::event(e);
    }
    void keyPressEvent(QKeyEvent *e) override {
        const auto m = e->modifiers();
        if (m == (Qt::ControlModifier | Qt::ShiftModifier) && e->key() == Qt::Key_C)
            return QApplication::clipboard()->setText(visibleText(anchor >= 0));
        if (!writer)
            return e->ignore();
        anchor = extent = -1;
        offset = 0;
        update();
        if (m == (Qt::ControlModifier | Qt::ShiftModifier) && e->key() == Qt::Key_V)
            return paste();
        static const QHash<int, VTermKey> keys{
            {Qt::Key_Return, VTERM_KEY_ENTER},  {Qt::Key_Enter, VTERM_KEY_ENTER},
            {Qt::Key_Tab, VTERM_KEY_TAB},       {Qt::Key_Backspace, VTERM_KEY_BACKSPACE},
            {Qt::Key_Escape, VTERM_KEY_ESCAPE}, {Qt::Key_Delete, VTERM_KEY_DEL},
            {Qt::Key_Left, VTERM_KEY_LEFT},     {Qt::Key_Right, VTERM_KEY_RIGHT},
            {Qt::Key_Up, VTERM_KEY_UP},         {Qt::Key_Down, VTERM_KEY_DOWN},
            {Qt::Key_Home, VTERM_KEY_HOME},     {Qt::Key_End, VTERM_KEY_END},
            {Qt::Key_PageUp, VTERM_KEY_PAGEUP}, {Qt::Key_PageDown, VTERM_KEY_PAGEDOWN}};
        auto mod = VTermModifier((m & Qt::ControlModifier ? 4 : 0) | (m & Qt::AltModifier ? 2 : 0) |
                                 (m & Qt::ShiftModifier ? 1 : 0));
        if (keys.contains(e->key()))
            vterm_keyboard_key(vt, keys.value(e->key()), mod);
        else if (e->key() >= Qt::Key_F1 && e->key() <= Qt::Key_F12)
            vterm_keyboard_key(vt, VTermKey(VTERM_KEY_FUNCTION_0 + 1 + e->key() - Qt::Key_F1), mod);
        else if (m == Qt::ControlModifier && e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z)
            vterm_keyboard_unichar(vt, e->key() + 32, VTERM_MOD_CTRL);
        else
            for (auto u : e->text().toUcs4())
                vterm_keyboard_unichar(vt, u, m == Qt::AltModifier ? VTERM_MOD_ALT : VTERM_MOD_NONE);
    }

public:
    std::function<void(const QByteArray &)> output;   // everything the program prints, as it comes
    int exitCode() const { return shell.exitCode(); }  // the signal's number when it crashed
    bool crashed() const { return shell.exitStatus() == QProcess::CrashExit; }
    // The program and all it started: asked to end, and made to a second later.
    void endProgram() {
        const auto group = pid_t(shell.processId());
        if (group <= 0) return;
        ::kill(-group, SIGTERM);
        QTimer::singleShot(1000, this, [this, group] { if (shell.processId() == group) ::kill(-group, SIGKILL); });
    }
    QString visibleText(bool selectionOnly = false) const {
        QStringList lines;
        for (int y = 0; y < rows; ++y) {
            if (selectionOnly && (y < qMin(anchor, extent) / cols || y > qMax(anchor, extent) / cols))
                continue;
            QString line;
            for (int x = 0; x < cols; ++x) {
                if (selectionOnly && !selected(x, y))
                    continue;
                auto c = cell(y, x);
                if (c.chars[0] != UINT32_MAX)
                    line += c.chars[0] ? glyph(c) : QString(" ");
            }
            while (line.endsWith(' '))
                line.chop(1);
            lines << line;
        }
        return selectionOnly ? lines.join('\n') : lines.join('\n').trimmed();
    }
    explicit Terminal(QWidget *parent) : QWidget(parent) {
        setObjectName("embeddedTerminal");
        setFocusPolicy(Qt::StrongFocus);
        mono.setPixelSize(15);
        cw = qMax(1, QFontMetrics(mono).horizontalAdvance('M'));
        ch = QFontMetrics(mono).height() + 1;
        vterm_set_utf8(vt, 1);
        callbacks.sb_pushline = [](int n, const Cell *cells, void *user) {
            auto t = static_cast<Terminal *>(user);
            t->history.append(QList<Cell>(cells, cells + n));
            if (t->history.size() > 1500)
                t->history.removeFirst();
            return 1;
        };
        callbacks.movecursor = [](VTermPos, VTermPos, int visible, void *user) {
            static_cast<Terminal *>(user)->cursorVisible = visible;
            return 1;
        };
        vterm_screen_set_callbacks(screen, &callbacks, this);
        vterm_screen_enable_altscreen(screen, 1);
        vterm_screen_reset(screen, 1);
        vterm_output_set_callback(
            vt,
            [](const char *bytes, size_t n, void *user) {
                auto t = static_cast<Terminal *>(user);
                t->pending.append(bytes, n);
                if (t->writer)
                    t->flush();
            },
            this);
    }
    // The same terminal in the look of the window around it.
    void setFace(const QFont &f, const QColor &red) {
        mono = f, alarm = red;
        cw = qMax(1, QFontMetrics(mono).horizontalAdvance('M'));
        ch = QFontMetrics(mono).height() + 1;
        fit();
        update();
    }
    QSize room(int letters) const {                                    // the columns and lines there would be with letters this high
        QFont f = mono;
        f.setPixelSize(letters);
        const QFontMetrics m(f);
        return {(width() - 24) / qMax(1, m.horizontalAdvance('M')), (height() - 10) / (m.height() + 1)};
    }
    int letters() const { return mono.pixelSize(); }
    void setLetters(int h) { if (h == letters()) return; QFont f = mono; f.setPixelSize(h); setFace(f, alarm); }
    void feed(QByteArray text) {                                       // printed as if a program had said it
        text.replace("\n", "\r\n");
        vterm_input_write(vt, text.constData(), size_t(text.size()));
        vterm_screen_flush_damage(screen);
        update();
    }
    void clear() { history.clear(); offset = 0; feed("\033[2J\033[H"); }
    void send(const QByteArray &keys) { if (writer) pending += keys, flush(); }
    bool running() const { return shell.state() != QProcess::NotRunning; }
    int columns() const { return cols; }
    int lines() const { return rows; }
    std::function<void()> fitted;                                      // told of its new size
    bool busy() const { const pid_t front = master < 0 ? -1 : tcgetpgrp(master); return running() && front > 0 && front != pid_t(shell.processId()); }   // something else than the shell itself has it
    std::function<void()> inChild;                                     // runs in the program's process before it starts
    bool start(const QString &dir, std::function<void()> done,
               const QString &program = qEnvironmentVariable("SHELL", "/bin/sh"),
               const QStringList &arguments = {"-i"}) {
        int slave;
        winsize size{ushort(rows), ushort(cols), 0, 0};
        if (openpty(&master, &slave, nullptr, nullptr, &size) < 0)
            return false;
        fcntl(master, F_SETFD, FD_CLOEXEC);
        fcntl(master, F_SETFL, O_NONBLOCK);
        shell.setWorkingDirectory(dir);
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("TERM", "xterm-256color");
        shell.setProcessEnvironment(env);
        shell.setProcessChannelMode(QProcess::ForwardedChannels);
        shell.setInputChannelMode(QProcess::ForwardedInputChannel);
        shell.setChildProcessModifier([slave, more = inChild] {
            if (setsid() < 0 || ioctl(slave, TIOCSCTTY, 0) < 0)
                _exit(126);
            for (int i = 0; i < 3; i++)
                if (dup2(slave, i) < 0)
                    _exit(126);
            if (slave > 2)
                ::close(slave);
            for (int sig : {SIGINT, SIGQUIT, SIGTSTP, SIGPIPE, SIGHUP, SIGTERM}) ::signal(sig, SIG_DFL);      // started in the background, this program would hand on that ^C is ignored
            sigset_t none;
            sigemptyset(&none), sigprocmask(SIG_SETMASK, &none, nullptr);
            if (more) more();
        });
        shell.start(program, arguments);
        bool started = shell.waitForStarted(2000);
        ::close(slave);
        if (!started)
            return false;
        reader = new QSocketNotifier(master, QSocketNotifier::Read, this);
        writer = new QSocketNotifier(master, QSocketNotifier::Write, this);
        writer->setEnabled(false);
        connect(reader, &QSocketNotifier::activated, this, [this] { drain(); });
        connect(writer, &QSocketNotifier::activated, this, [this] { flush(); });
        connect(&shell, &QProcess::finished, this, [this, done] {
            drain();
            done();
        });
        return true;
    }
    ~Terminal() override {
        shell.disconnect(this);
        if (reader)
            reader->setEnabled(false);
        if (writer)
            writer->setEnabled(false);
        if (master >= 0)
            ::close(master);
        if (shell.state() != QProcess::NotRunning && !shell.waitForFinished(150)) {
            shell.kill();
            shell.waitForFinished(500);
        }
        vterm_free(vt);
    }
};
