// SPDX-License-Identifier: MPL-2.0
// Terminal frontend. Keep the Qt document, undo stack, Vi and LSP in one place.
#pragma once
#define NCURSES_NOMACROS 1
#include <curses.h>
#include <unistd.h>

class WelesTui {
    Weles &win;
    Buffer *b = nullptr;
    Vi *vi = nullptr;
    int top = 0, left = 0;
    bool done = false, confirm = false;
    QString msg, query;
    quint64 paintedTheme = 0;
    static short color(QColor c) {
        int best = INT_MAX, index = 0;
        for (int i = COLORS >= 256 ? 16 : 0; i < (COLORS >= 256 ? 256 : 8); ++i) {
            auto channel = [i](int bit, int divisor) {
                if (i < 8)
                    return i & bit ? 255 : 0;
                if (i >= 232)
                    return 8 + 10 * (i - 232);
                int n = (i - 16) / divisor % 6;
                return n ? 55 + n * 40 : 0;
            };
            int r = c.red() - channel(1, 36), g = c.green() - channel(2, 6), blue = c.blue() - channel(4, 1);
            int dist = r * r + g * g + blue * blue;
            if (dist < best)
                best = dist, index = i;
        }
        return index;
    }
    QHash<QRgb, int> inks;
    int syntaxPair(const QBrush &brush) {
        if (!has_colors() || brush.style() == Qt::NoBrush)
            return 1;
        const auto rgb = brush.color().rgb();
        if (inks.contains(rgb))
            return inks.value(rgb);
        const int next = 5 + inks.size();
        if (next >= qMin(256, COLOR_PAIRS))
            return 1;
        auto ink = color(brush.color()), paper = color(QColor(win.theme.bg));
        int pair = ink != paper && init_pair(next, ink, paper) != ERR ? next : 1;
        inks.insert(rgb, pair);
        return pair;
    }
    void colors() {
        auto &t = win.theme;
        if (paintedTheme == win.themeRevision) return;
        paintedTheme = win.themeRevision;
        if (!has_colors()) return;
        inks.clear();
        short bg = color(QColor(t.bg)), fg = color(QColor(t.fg)), a = color(QColor(t.accent));
        init_pair(1, fg, bg);
        init_pair(2, a == bg ? fg : a, bg);
        init_pair(3, bg == a ? bg : color(QColor(t.onAccent)), a == bg ? fg : a);
        auto d = color(QColor(t.fgDim));
        init_pair(4, d == bg ? fg : d, bg);
        wbkgd(stdscr, ' ' | COLOR_PAIR(1));
    }
    void put(int y, int x, QString s, int pair = 1) {
        if (x >= COLS - 1 || y < 0 || y >= LINES)
            return;
        s.replace(QRegularExpression("[\\x00-\\x1f\\x7f-\\x9f]"), " ");
        auto w = s.left(COLS - x - 1).toStdWString();
        int cells = 0, n = 0;
        for (auto ch : w) {
            cells += std::max(0, wcwidth(ch));
            if (cells >= COLS - x)
                break;
            ++n;
        }
        wattrset(stdscr, has_colors() ? COLOR_PAIR(pair) : (pair == 3 ? A_REVERSE : A_NORMAL));
        mvwaddnwstr(stdscr, y, x, w.c_str(), n);
    }
    int key() {
        wint_t k = 0;
        int ret = wget_wch(stdscr, &k);
        if (ret == ERR)
            return -1;
        return ret == KEY_CODE_YES ? int(k) + 0x110000 : int(k);
    }
    QString ask(QString prefix) {
        QString s;
        while (true) {
            wmove(stdscr, LINES - 1, 0);
            wclrtoeol(stdscr);
            put(LINES - 1, 0, prefix + s.right(qMax(0, COLS - 2 - int(prefix.size()))));
            int k = key();
            if (k == 27 || k == 3)
                return {};
            if (k == 10 || k == 13)
                return s;
            if (k == 127 || k == 8 || k == 0x110000 + KEY_BACKSPACE) {
                if (!s.isEmpty())
                    s.chop(s.back().isLowSurrogate() ? 2 : 1);
            } else if (k >= 32 && k < 0x110000)
                s += QChar::fromUcs4(k);
            else
                QCoreApplication::processEvents();
        }
    }
    bool save() {
        QFile f(b->path);
        QFileInfo info(f);
        if (info.isSymLink() ||
            (b->newPath ? info.exists()
                        : (!info.isFile() || info.size() != b->original.size() || !f.open(QIODevice::ReadOnly) ||
                           f.readAll() != b->original || f.error() != QFile::NoError))) {
            msg = "Disk changed · save refused";
            return false;
        }
        const auto project = weles::projectOf(b->path);
        if (project != b->project) win.applyConvention(b);
        const auto said = win.tidy(b, project, project.trim.value_or(false));
        QSaveFile out(b->path);
        auto data = b->bytes();
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            msg = out.errorString();
            return false;
        }
        b->original = data;
        b->newPath = false;
        b->document()->setModified(false);
        win.remember(b->path);
        msg = said.isEmpty() ? "Written" : "Written · " + said;
        return true;
    }
    void quit() {
        if (!b->document()->isModified() || confirm)
            done = true;
        else {
            confirm = true;
            msg = "Unsaved edits · press ^Q again to discard";
        }
    }
    void find(bool back) {
        if (query.isEmpty())
            return;
        auto flags = back ? QTextDocument::FindBackward : QTextDocument::FindFlags();
        if (!b->find(query, flags)) {
            auto old = b->textCursor();
            b->moveCursor(back ? QTextCursor::End : QTextCursor::Start);
            if (!b->find(query, flags)) {
                b->setTextCursor(old);
                msg = "No matches";
            }
        }
    }
    void search(bool back) {
        auto s = ask(back ? "?" : "/");
        if (!s.isEmpty()) {
            query = s;
            find(back);
        }
    }
    void command() {
        auto cmd = ask(":").trimmed();
        if (cmd == "w")
            save();
        else if (cmd == "q")
            quit();
        else if (cmd == "q!")
            done = true;
        else if (cmd == "wq")
            done = save();
        else if (cmd.toInt() > 0)
            b->goToLine(cmd.toInt() - 1);
        else if (!cmd.isEmpty())
            msg = "Use :w  :q  :q!  :wq  :line";
    }
    bool modal = false;
    bool home = false;
    static constexpr int fn = 0x110000;
    void cycleTheme() {
        auto &list = win.looks();
        int i = 0;
        while (i < list.size() && list[i].key != win.look)
            ++i;
        win.setLook(list[i == list.size() ? 0 : (i + 1) % list.size()].key);
    }
    // Read the same calculated dates and intensities as Welcome, including its offline Git fallback.
    void drawHome(const QList<Welcome::Recent> &recent) {
        colors();
        werase(stdscr);
        auto &page = *win.welcome;
        int x = qMax(1, (COLS - 88) / 2);
        int y = qMax(0, (LINES - 25) / 2);
        put(y++, x, " WELES ", 3);
        put(y - 1, x + 9, page.greetingText(), 2);
        if (LINES >= 15) {
            QString handle = page.currentLogin();
            put(y++, x,
                (handle.isEmpty() ? QString() : "@" + handle + "   ") +
                    (page.contributions() < 0
                         ? "Loading contributions…"
                         : QString("%1 contributions   %2").arg(page.contributions()).arg(page.gridSource())),
                4);
        }
        if (LINES >= 21 && COLS >= 34) {
            const auto &grid = page.calendar();
            const auto first = grid.first();
            int weeks = qMin(53, COLS - 2 * x - 5);
            int step = (COLS - 2 * x >= 112) ? 2 : 1;
            for (int d = 0; d < 7; ++d) {
                if (d % 2)
                    put(y, x, QLocale(QLocale::English).dayName(d, QLocale::ShortFormat), 4);
                for (int w = 0; w < weeks; ++w) {
                    auto date = first.addDays((53 - weeks + w) * 7 + d);
                    if (date > QDate::currentDate())
                        break;
                    const int level = qBound(0, grid.levels.value(date), 4);
                    put(y, x + 5 + w * step, QString("·░▒▓█").mid(level, 1), level ? 2 : 4);
                }
                ++y;
            }
            put(y++, x, page.streakText(), 4);
        }
        if (LINES >= 23)
            ++y;
        int right = x + qMin(34, COLS / 2);
        put(y, x, "Start", 2);
        put(y++, right, "Recent", 2);
        QStringList actions{"n   New file",
                            "d   Open folder",
                            "o   Open file",
                            "p   Go to file",
                            "t   Theme · " + win.lookName(),
                            QString("v   Vi mode · ") + (modal ? "on" : "off")};
        for (int i = 0; i < actions.size() && y + i < LINES - 2; ++i)
            put(y + i, x, actions[i].left(right - x - 1));
        if (recent.isEmpty())
            put(y, right, "No recent files", 4);
        for (int i = 0; i < recent.size() && y + i < LINES - 2; ++i) {
            const auto &r = recent[i];
            put(y + i, right, QString::number(i + 1) + "   " + r.name + (r.folder ? "/" : ""), r.folder ? 2 : 1);
        }
        put(LINES - 2, x, msg, 2);
        put(LINES - 1, 0, b ? " F1 / Esc resume    1–9 recent    q quit " : " 1–9 recent    Enter open    q quit ", 3);
        wrefresh(stdscr);
    }
    QString projectPath() const {
        if (!win.root.isEmpty())
            return win.root;
        return b ? QFileInfo(b->path).absolutePath() : QDir::currentPath();
    }
    QString browse(QString path, bool project = false) {
        QDir dir(path);
        QString filter;
        int selected = 0;
        if (project && win.root.isEmpty())
            win.setRoot(path, false);
        // The window's index runs on a thread and hands its list back through the event queue, which the terminal's
        // loop did not always deliver: the palette then said "Indexing…" for good (tests/test_weles_tui.py, 2026-12-16).
        // Here the list is made at once when it is not there yet; scanFolder stops at 60000 files.
        if (project && win.files.isEmpty() && !win.root.isEmpty()) {
            static const std::atomic_bool never{false};
            win.files = scanFolder(win.root, never);
        }
        bool waiting = project && win.files.isEmpty() && win.indexing;
        for (;;) {
            QStringList entries;
            if (project) {
                QList<QPair<int, QString>> ranked;
                for (const auto &rel : win.files) {
                    if (filter.isEmpty()) {
                        entries << rel;
                        if (entries.size() == 100)
                            break;
                        continue;
                    }
                    int score = weles::fuzzyScore(filter, rel);
                    if (score < 0)
                        continue;
                    auto filename = QStringView(rel).mid(rel.lastIndexOf('/') + 1);
                    int own = weles::fuzzyScore(filter, filename);
                    if (own >= 0)
                        score = qMax(score, own + 400);
                    ranked.append({-score, rel});
                }
                std::sort(ranked.begin(), ranked.end());
                for (int i = 0; i < qMin(100, int(ranked.size())); ++i)
                    entries << ranked[i].second;
            } else {
                if (!dir.isRoot() && filter.isEmpty())
                    entries << "../";
                for (const auto &item : dir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                                                          QDir::DirsFirst | QDir::Name | QDir::IgnoreCase))
                    if (item.fileName().contains(filter, Qt::CaseInsensitive))
                        entries << item.fileName() + (item.isDir() ? "/" : "");
            }
            selected = qBound(0, selected, qMax(0, int(entries.size()) - 1));
            werase(stdscr);
            put(0, 0, " WELES   " + dir.absolutePath(), 2);
            put(1, 0, "> " + filter);
            if (entries.isEmpty())
                put(2, 0, waiting ? "Indexing…" : "No files found", 4);
            int rows = qMax(1, LINES - 4);
            int first = qMax(0, selected - rows + 1);
            for (int i = first; i < entries.size() && i < first + rows; ++i)
                put(2 + i - first, 0, (i == selected ? " › " : "   ") + entries[i], i == selected ? 3 : 1);
            put(LINES - 1, 0, " ↑↓ select   Enter open   type to filter   Esc back ", 3);
            int k;
            do {
                QCoreApplication::processEvents();
                if (waiting && !win.indexing) {
                    waiting = false;
                    k = -1;
                    break;
                }
                k = key();
            } while (k < 0);
            if (k < 0)
                continue;
            if (k == 27 || k == 17)
                return {};
            if (k == fn + KEY_UP)
                --selected;
            else if (k == fn + KEY_DOWN)
                ++selected;
            else if (k == 13 || k == 10 || k == fn + KEY_ENTER) {
                if (entries.isEmpty())
                    continue;
                auto entry = entries[selected];
                if (!entry.endsWith('/')) {
                    if (!project)
                        win.setRoot(dir.absolutePath(), false);
                    return dir.absoluteFilePath(entry);
                }
                if (dir.cd(entry)) {
                    selected = 0;
                    filter.clear();
                }
            } else if (k == 127 || k == 8 || k == fn + KEY_BACKSPACE) {
                if (filter.isEmpty()) {
                    if (!project)
                        dir.cdUp();
                } else
                    filter.chop(filter.back().isLowSurrogate() ? 2 : 1);
                selected = 0;
            } else if (k >= 32 && k < fn) {
                filter += QChar::fromUcs4(k);
                selected = 0;
            }
        }
    }
    QString dashboard() {
        auto &page = *win.welcome;
        page.refresh();
        auto recent = page.recent().mid(0, 9);
        bool dirty = true;
        int count = -2;
        for (;;) {
            QCoreApplication::processEvents();
            if (dirty || count != page.contributions() ||
                paintedTheme != win.themeRevision) {
                count = page.contributions();
                curs_set(0);
                drawHome(recent);
            }
            int k = key();
            dirty = k >= 0;
            if (!dirty)
                continue;
            msg.clear();
            if (k == 17 || k == 'q') {
                if (b && b->document()->isModified()) {
                    quit();
                    return {};
                }
                done = true;
                return {};
            }
            if (k == 27 || k == fn + KEY_F(1)) {
                if (!b)
                    done = true;
                return {};
            }
            if (k == 't' || k == fn + KEY_F(3)) {
                cycleTheme();
                continue;
            }
            if (k == 'v' || k == fn + KEY_F(2)) {
                modal = !modal;
                win.viAction->setChecked(modal);
                if (vi)
                    vi->setEnabled(modal);
                continue;
            }
            if (b && b->document()->isModified()) {
                msg = "Save changes before switching files · Esc resumes";
                continue;
            }
            QString path;
            curs_set(1);
            if (k == 'n' || k == 'o' || k == 10 || k == 13)
                path = ask(k == 'n' ? "New file: " : "File: ");
            else if (k == 'p' || k == 'd' || k == 16)
                path = browse(projectPath(), k != 'd');
            else if (k > '0' && k <= '0' + recent.size())
                path = recent[k - '1'].path;
            if (path.isEmpty())
                continue;
            if (QDir::isRelativePath(path) && !path.startsWith("~/") && !win.root.isEmpty())
                path = QDir(win.root).absoluteFilePath(path);
            if (path.startsWith("~/"))
                path = QDir::homePath() + path.mid(1);
            if (QFileInfo(path).isDir())
                path = browse(path);
            if (!path.isEmpty())
                return path;
        }
    }
    bool openDocument(QString path) {
        win.keepsFolds = false;   // every line is drawn here
        auto next = win.openFile(path, true);
        if (!next) {
            msg = "Cannot open file · expected UTF-8 up to 16 MiB";
            return false;
        }
        if (next == b)
            return true;
        if (b)
            win.closeTab(win.tabs->indexOf(b));
        b = next;
        left = top = 0;
        query.clear();
        b->completionRequested = {};
        b->setWrap(false);
        vi = win.viOf(b);
        vi->setEnabled(modal);
        vi->ex = [this] { command(); };
        vi->search = [this](bool back) { search(back); };
        vi->searchNext = [this](bool back) { find(back); };
        vi->searchWord = [this](QString s, bool back) {
            query = s;
            find(back);
        };
        return true;
    }
    void draw() {
        colors();
        werase(stdscr);
        if (LINES < 5 || COLS < 20) {
            put(0, 0, "Resize terminal");
            return;
        }
        auto cur = b->textCursor();
        int row = cur.blockNumber(), col = cur.positionInBlock(), height = LINES - 3;
        int margin = QString::number(b->blockCount()).size() + 2;
        top = qBound(qMax(0, row - height + 1), top, row);
        auto width = [this](wchar_t ch, int x) {
            return ch == '\t' ? b->tab() - x % b->tab() : std::max(0, wcwidth(ch));
        };
        int cx = 0;
        for (auto ch : cur.block().text().left(col).toStdWString())
            cx += width(ch, cx);
        left = qBound(qMax(0, cx - COLS + margin + 2), left, cx);
        put(0, 0,
            " WELES  " + QFileInfo(b->path).fileName() + (b->document()->isModified() ? " [+]" : "") + "    " +
                win.lookName(),
            2);
        auto block = b->document()->findBlockByNumber(top);
        for (int i = 0; i < height && block.isValid(); ++i, block = block.next()) {
            int severity = b->lineSeverity(top + i);
            int ink = severity ? syntaxPair(QBrush(b->diagnosticColor(severity))) : (row == top + i ? 2 : 4);
            put(i + 1, 0, QString::number(top + i + 1).rightJustified(margin - 1), ink);
            int x = 0, pos = block.position(), start = 0, style = 0;
            const auto ranges = block.layout()->formats();
            int range = 0;
            QString span;
            for (auto ch : block.text().toStdWString()) {
                if (x - left + margin >= COLS - 1)
                    break;
                int w = width(ch, x);
                int offset = pos - block.position();
                while (range < ranges.size() && ranges[range].start + ranges[range].length <= offset)
                    ++range;
                int pair = 1;
                if (pos >= cur.selectionStart() && pos < cur.selectionEnd())
                    pair = 3;
                else if (range < ranges.size() && offset >= ranges[range].start)
                    pair = syntaxPair(ranges[range].format.foreground());
                if (x >= left && x - left + margin + w < COLS) {
                    if (style != pair) {
                        if (!span.isEmpty())
                            put(i + 1, start, span, style);
                        span.clear();
                        start = x - left + margin;
                        style = pair;
                    }
                    if (ch == '\t')
                        span += QString(w, ' ');
                    else
                        span += QChar::fromUcs4(wcwidth(ch) < 0 ? '?' : ch);
                }
                x += w;
                pos += ch > 65535 ? 2 : 1;
            }
            if (!span.isEmpty())
                put(i + 1, start, span, style);
        }
        put(LINES - 2, 0,
            QString(" %1   %2:%3   %4 diagnostics  F1 home  ^S save  ^F find  F2 Vi  ^Q quit ")
                .arg(vi->enabled() ? vi->label() : "EDIT")
                .arg(row + 1)
                .arg(col + 1)
                .arg(b->errors.size())
                .leftJustified(COLS, ' '),
            3);
        const int severity = b->lineSeverity(row);
        if (!msg.isEmpty()) put(LINES - 1, 0, msg, 2);
        else if (!win.themeWarning.isEmpty()) put(LINES - 1, 0, win.themeWarning, 2);
        else put(LINES - 1, 0, b->diagnosticAt(row, col), severity ? syntaxPair(QBrush(b->diagnosticColor(severity))) : 2);
        wmove(stdscr, row - top + 1, margin + cx - left);
    }
    void input(int k) {
        msg.clear();
        if (k == 17)
            return quit();
        confirm = false;
        if (k == 19) {
            save();
            return;
        }
        if (k == 6)
            return search(false);
        constexpr int special = 0x110000;
        if (k == 16) {
            if (b->document()->isModified()) {
                msg = "Save changes before switching files";
                return;
            }
            auto chosen = browse(projectPath(), true);
            if (!chosen.isEmpty())
                openDocument(chosen);
            return;
        }
        if (k == special + KEY_F(1)) {
            home = true;
            return;
        }
        if (k == special + KEY_F(2)) {
            modal = !vi->enabled();
            vi->setEnabled(modal);
            return;
        }
        if (k == special + KEY_F(3))
            return cycleTheme();
        static const QHash<int, int> keys{{special + KEY_LEFT, Qt::Key_Left},
                                          {special + KEY_RIGHT, Qt::Key_Right},
                                          {special + KEY_UP, Qt::Key_Up},
                                          {special + KEY_DOWN, Qt::Key_Down},
                                          {special + KEY_HOME, Qt::Key_Home},
                                          {special + KEY_END, Qt::Key_End},
                                          {special + KEY_PPAGE, Qt::Key_PageUp},
                                          {special + KEY_NPAGE, Qt::Key_PageDown},
                                          {special + KEY_DC, Qt::Key_Delete},
                                          {special + KEY_BACKSPACE, Qt::Key_Backspace},
                                          {8, Qt::Key_Backspace},
                                          {127, Qt::Key_Backspace},
                                          {27, Qt::Key_Escape},
                                          {13, Qt::Key_Return},
                                          {10, Qt::Key_Return},
                                          {9, Qt::Key_Tab}};
        if (k >= special && !keys.contains(k))
            return;
        auto mods = Qt::NoModifier;
        int code = keys.value(k);
        QString text;
        if (k == 9 || k == 10 || k == 13)
            text = k == 9 ? "\t" : "\r";
        if (!code && k > 0 && k < 27) {
            mods = Qt::ControlModifier;
            code = 64 + k;
        } else if (!code && k >= 32) {
            text += QChar::fromUcs4(k);
            code = text[0].toUpper().unicode();
            if (text[0].isUpper())
                mods = Qt::ShiftModifier;
        }
        if (!code)
            return;
        QKeyEvent event(QEvent::KeyPress, code, mods, text);
        QApplication::sendEvent(b, &event);
    }

  public:
    explicit WelesTui(Weles &w) : win(w) {}
    int run(QString path, bool enableVi) {
        modal = enableVi || win.viAction->isChecked();
        QObject::disconnect(&win.watcher, nullptr, &win, nullptr);
        initscr();
        raw();
        noecho();
        keypad(stdscr, true);
        set_escdelay(30);
        wtimeout(stdscr, 120);
        if (has_colors())
            start_color();
        colors();
        if (!path.isEmpty() && QFileInfo(path).isDir()) {
            win.setRoot(path, false);
            path.clear();
        }
        home = path.isEmpty();
        if (!home && !openDocument(path)) {
            endwin();
            fprintf(stderr, "Cannot open %s as text\n", qPrintable(path));
            return 1;
        }
        if (const auto left = win.recovery.left().size())
            msg = QString("%1 unsaved from last time · run weles without --tui to restore").arg(left);
        win.recovery.release();
        bool dirty = true;
        QJsonArray diagnostics;

        while (!done) {
            QCoreApplication::processEvents();
            if (home) {
                auto selected = dashboard();
                curs_set(1);
                if (done)
                    break;
                if (!selected.isEmpty() && !openDocument(selected))
                    continue;
                home = false;
                dirty = true;
            }
            if (dirty || diagnostics != b->errors || paintedTheme != win.themeRevision) {
                diagnostics = b->errors;
                draw();
            }
            int k = key();
            dirty = k >= 0;
            if (dirty)
                input(k);
        }
        endwin();
        if (b)
            win.settings.setValue("cursor/" + b->path, b->textCursor().position());
        win.recovery.stop();   // leaving with unsaved edits was confirmed
        return 0;
    }
};
