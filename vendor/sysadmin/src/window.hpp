// window.hpp — SYSADMIN's window: nine sections on the left with what each says right now, the chosen one as a table in the
// middle with everything that can be done to the picked line, and two terminals on the right: LOG, where every action
// runs in sight, and SHELL, which is yours.
#pragma once
#include "desktop.hpp"
#include "diag.hpp"
#include "model.hpp"

#include <csignal>
#include <pwd.h>
#include <sys/syscall.h>

namespace ui {

using cats::Action, cats::Data, cats::q, cats::bytes, cats::span;

class Window : public QWidget {
public:
    procs::Reader reader;
    procs::Snapshot snap;
    vitals::Meter meter;
    vitals::Hour hour;
    cats::Ctx ctx;
    cats::Tables tables{ctx};
    QList<cats::Cat> all;
    int cat = 0;
    QHash<QString, int> viewOf;                                     // the section's key -> its last view

    Table* table = new Table;
    Terminal *page, *log, *shell;                                   // page: views that are text
    Strip* strip;
    Desktop desktop;
    ModelPanel* how;                                                // under the models: how the picked one starts
    QScrollArea* shelf = new QScrollArea;
    Diag* diag;                                                     // the one view that is drawn, not listed
    Side* side;
    QLineEdit *filter = new QLineEdit, *answer = new QLineEdit;
    QList<cats::Row> rows;                                          // what a command's view was read into
    QString info, hint;
    bool loading = false, rootRead = false;
    struct Slot { Action a; bool row = false; Btn* b = nullptr; };
    QList<Slot> does;
    QStringList said;                                               // every command given to the LOG, for the tests and the state
    std::function<void()> onAnswered;

    Window() {
        take(apptheme::load());
        setWindowTitle("SYSADMIN");
        setFocusPolicy(Qt::StrongFocus);
        ctx.user = qEnvironmentVariable("USER");
        if (sys::openrc()) qputenv("PATH", qgetenv("PATH") + ":/usr/sbin:/sbin");      // rc-status and the like may lie there
        for (const char* t : {"podman", "docker", "virsh", "virt-viewer", "virt-manager", "incus", "smartctl", "btrfs", "snapper", "btrfs-assistant", "ufw", "nft", "nmcli", "pacman", "iostat", "partitionmanager", "gparted", "nox", "zoria-nox", "nvidia-smi", "systemctl", "journalctl"})
            if (!cats::findTool(t).isEmpty()) ctx.tools << t;
        const QStringList beside{QCoreApplication::applicationDirPath(), "/usr/lib/zoria"};       // ZORIA's own programs lie in one folder
        auto own = [&](const char* t) { const QString p = QStandardPaths::findExecutable(t, beside); return p.isEmpty() ? QStandardPaths::findExecutable(t) : p; };
        ctx.nox = Desktop::ours ? own("zoria-nox") : QStandardPaths::findExecutable("nox");
        if (ctx.nox.isEmpty()) ctx.nox = Desktop::ours ? QStandardPaths::findExecutable("nox") : own("zoria-nox");
        if (!ctx.nox.isEmpty()) ctx.tools << "nox" << "zoria-nox";
        ctx.zoria = own("zoria-helper");
        ctx.goTo = [this](const QString& k) { goTo(k); };
        ctx.fetch = [this] { return fetched; };
        refit.setSingleShot(true), refit.setInterval(150);             // the overview's frame is chosen by the room there is
        connect(&refit, &QTimer::timeout, this, [this] { fitFetch(); });
        ctx.reload = [this] { reload(true); };
        ctx.set = [this](const QString& k, const QString& v) { if (k == "llamaProgram") { useBuild(v); return; } ctx.opt[k] = v; table->picked.clear(); reload(false); act(); };
        ctx.note = [this](const QString& s) { note(s); };
        ctx.sleepLocked = [this] { return awake.state() != QProcess::NotRunning; };
        ctx.sleepLock = [this] {
            if (ctx.sleepLocked()) awake.kill(), awake.waitForFinished(500); else awake.start(sys::inhibitor(), {"--what=sleep:idle", "--who=SYSADMIN", "--why=sleep lock", "sleep", "infinity"}), awake.waitForStarted(1000);
            reload(false), act();
        };
        ctx.tellNox = [this](const QJsonObject& o) { tellNox(o); };
        ctx.job = [this](const QString& dest) { return jobs.contains(dest) ? QString("downloading") : QString(); };
        ctx.download = [this](const QString& repo, const QString& file, double) { download(repo, file); };
        ctx.model = [this](const QString& what, const QString& path) { model(what, path); };
        ctx.modelCan = [this](const QString& what, const QString& path) { return modelCan(what, path); };
        all = tables.all();
        nativeActions();
        build();
        restyle();
        apptheme::watch(this, [this](const apptheme::Theme& t) {
            take(t), restyle();
            QTimer::singleShot(1500, this, [this] { if (view().key == "overview") reload(false); });      // the preset brings its own fetch, a moment later
        });
        shortcuts();
        beat.setInterval(1000);
        connect(&beat, &QTimer::timeout, this, [this] { tick(); });
        slow.setInterval(60000);                                    // while hidden: once a minute, for the last hour
        connect(&slow, &QTimer::timeout, this, [this] { if (!isVisible()) sample(); });
        slow.start();
        again.setSingleShot(true);
        connect(&again, &QTimer::timeout, this, [this] { if (isVisible() && !loading && answer->isHidden() && !view().rootQuery) reload(false); });
        asks.setSingleShot(true), asks.setInterval(5000);
        connect(&asks, &QTimer::timeout, this, [this] { unask(); });
        meter.read(), sample();
        select(0);
        desktop.call({"action", "get", "config.noxDownloadDir"}, [this](bool ok, const QString& say) {       // where downloaded models go
            QString d = ok ? QJsonDocument::fromJson("[" + say.toUtf8() + "]").array().at(0).toString() : QString();
            if (d.startsWith("~")) d = QDir::homePath() + d.mid(1);
            if (d.startsWith('/') && d != cats::Tables::modelDir()) { cats::Tables::folder = d; if (view().key.startsWith("ai")) reload(false); }
        });
    }
    ~Window() override {
        for (QProcess* p : {&awake, &follow, &smi, &card}) { p->disconnect(); if (p->state() != QProcess::NotRunning) p->kill(), p->waitForFinished(500); }
        for (QProcess* p : findChildren<QProcess*>()) { p->disconnect(); if (p->state() != QProcess::NotRunning) p->kill(), p->waitForFinished(500); }      // an answer on its way has nobody to go to
    }

    const cats::View& view() const { const cats::Cat& c = all[cat]; return c.views[std::clamp(viewOf.value(c.key), 0, int(c.views.size()) - 1)]; }
    bool there(const cats::View& v) const { if (v.needs.isEmpty()) return true; for (const QString& n : v.needs) if (ctx.has(n)) return true; return false; }

    // ---------------------------------------------------------------- moving about
    void select(int c, int v = -1) {
        cat = std::clamp(c, 0, int(all.size()) - 1);
        if (v >= 0) viewOf[all[cat].key] = std::clamp(v, 0, int(all[cat].views.size()) - 1);
        enter();
    }
    bool goTo(const QString& key) {
        for (int c = 0; c < all.size(); ++c) {
            for (int v = 0; v < all[c].views.size(); ++v) if (all[c].views[v].key == key && all[c].views.size() > 1) return select(c, v), true;
            if (all[c].key == key) return select(c), true;
        }
        return false;
    }
    void nextView(int by) { const int n = int(all[cat].views.size()); if (n > 1) select(cat, (std::clamp(viewOf.value(all[cat].key), 0, n - 1) + by + n) % n); }
    void enter() {                                                  // the chosen view, afresh
        const cats::View& v = view();
        unask(), endPrompt();
        seq++, loading = false, rootRead = false;                   // an answer still on its way was asked for another view
        rows.clear(), info.clear(), hint.clear();
        filter->clear();
        table->cols = v.columns, table->nameCol = v.nameCol, table->icons = v.key == "tasks" || v.key == "hour";
        table->histMost = v.key == "hour" ? 60 : 20;
        table->sortCol = v.key == "tasks" || v.key == "every" ? (v.key == "tasks" ? 1 : 2) : v.key == "byuser" ? 2 : v.key == "hour" ? 1 : -1, table->sortDown = true;
        table->sortable = v.key != "tree" && v.key != "devices";
        table->picked.clear(), table->last = 0, table->lines.clear(), table->scrollBack();
        every->setText(v.native == "atlogin" ? "" : !v.native.isEmpty() ? QString(v.native == "diag" ? "every second" : "refreshed every 3 s") : v.autoRefresh ? QString("refreshed every %1 s").arg(v.autoRefresh / 1000) : v.rootQuery ? "read when you ask" : "^R reads it again");
        if (v.key != "overview") page->setLetters(normal);
        page->setVisible(v.text), diag->setVisible(v.key == "diag"), table->setVisible(listed(v)), shelf->setVisible(false), bar1->setVisible(listed(v));
        side->current = cat, side->update();
        crumb->setText("//   " + all[cat].label + (all[cat].views.size() > 1 ? " / " + v.label : ""));
        tabs->clear();
        for (int i = 0; i < all[cat].views.size() && all[cat].views.size() > 1; ++i) {
            const cats::View& x = all[cat].views[i];
            auto* b = new Btn(x.label);
            b->set(&x == &v), b->setEnabled(there(x));
            if (!there(x)) b->setToolTip("needs " + x.needs.join(" or "));
            connect(b, &Btn::clicked, this, [this, i] { select(cat, i); });
            tabs->add(b);
        }
        tabs->setVisible(all[cat].views.size() > 1), tabs->settle();
        if (isVisible() && !inTerminal()) focusMain();
        if (v.native == "tasks" && !snap.tasks.isEmpty()) lay();
        if (v.key == "diag") askCard();
        if (v.key == "aimodels") askCards();
        reload(false);
        act();
    }
    void focusMain() { if (table->isVisible()) table->setFocus(); else if (diag->isVisible()) diag->setFocus(); else setFocus(); }
    static bool listed(const cats::View& v) { return !v.text && v.key != "diag"; }
    bool inTerminal() const { return log->hasFocus() || shell->hasFocus(); }

    // ---------------------------------------------------------------- reading a view
    static QString ownName(QString s) { static const QRegularExpression file("zoria-sysa[a-z]*"); return s.replace(file, "SYSADMIN"); }   // fastfetch says "terminal" by the file's name, cut where the frame ends
    static QString plain(QString s) { static const QRegularExpression esc("\x1b\\[[0-9;?]*[A-Za-z]"); return s.remove(esc); }
    void reload(bool byHand) {
        const cats::View& v = view();
        again.stop();
        if (v.key == "aimodels") { if (byHand) askCards(); askService(); }
        if (!there(v)) { hint = "not here: it needs " + v.needs.join(" or "); lay(); return; }
        if (!v.native.isEmpty()) { if (byHand) sample(); lay(); return; }
        if (v.rootQuery && !byHand) { hint = rootRead ? hint : v.hint; lay(); return; }
        loading = true;
        const int mine = ++seq;
        auto* p = new QProcess(this);
        connect(p, &QProcess::finished, this, [this, p, mine, v](int code) {
            const QString out = QString::fromUtf8(p->readAllStandardOutput()), err = plain(QString::fromUtf8(p->readAllStandardError())).trimmed();
            p->deleteLater();
            if (mine != seq) return;
            loading = false;
            if (v.autoRefresh) again.start(v.autoRefresh);
            if (v.text) { const QByteArray b = (v.key == "overview" ? ownName(out) : out).toUtf8(); if (b != shown) shown = b.isEmpty() ? err.toUtf8() : b, drawPage(); return; }
            if (v.info) info = v.info(plain(out));
            rows = v.parse ? v.parse(plain(out)) : QList<cats::Row>{};
            rootRead = v.rootQuery && code == 0;
            hint = !rows.isEmpty() ? QString() : code ? "it could not be read (" + QString::number(code) + "): " + (err.isEmpty() ? plain(out).trimmed() : err).section('\n', -1) : v.empty;
            lay();
        });
        p->setStandardInputFile(QProcess::nullDevice());
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert("LC_ALL", "C.UTF-8");
        p->setProcessEnvironment(e);
        if (v.key == "overview") fetched = chooseFetch(), ++fetches;
        p->start("sh", {"-c", v.query()});
        if (v.text) shown.clear();
        lay();
    }

    // ---- the overview's frame in the room there is. Chosen from the page's pixels, never from the letters it has at the
    // moment, so that its own smaller letters do not change the choice; nothing happens until the size has stood still.
    cats::Fetch chooseFetch() const { return cats::Tables::fetchFor([this](int h) { return page->room(h); }, normal); }
    void drawPage() {
        page->setLetters(view().key == "overview" ? fetched.letters : normal);
        page->clear(), page->feed(shown);
        drawnOn = QSize(page->columns(), page->lines()), ++drawings;
        if (view().key == "overview") refit.start();               // the window may have changed while fastfetch ran
    }
    void fitFetch() {
        if (view().key != "overview" || loading) return;           // what is being read is drawn first, and looked at again then
        const cats::Fetch use = chooseFetch();
        if (use == fetched && drawnOn == QSize(page->columns(), page->lines())) return;
        const bool same = use.options == fetched.options && use.file == fetched.file && !shown.isEmpty();
        if (!same) { reload(false); return; }
        fetched = use, drawPage();                                 // the same words in other letters: nothing is asked again
    }

    // ---------------------------------------------------------------- the machine, every second; the processes, every three
    void sample() {
        snap = reader.read();
        const qint64 wall = QDateTime::currentSecsSinceEpoch();
        hour.add(snap, wall);
        QSet<QString> alive;
        auto keep = [&](const QString& k, double x) { vitals::Ring& r = hist[k]; r.most = 20; r.add(x); alive << k; };
        for (const auto& t : snap.tasks) keep("t:" + t.key, t.cpu);
        for (const auto& p : snap.procs) keep(pid(p), p.cpu);
        QHash<uint, double> of;
        for (const auto& p : snap.procs) of[p.uid] += p.cpu;
        for (auto it = of.begin(); it != of.end(); ++it) keep("u:" + QString::number(it.key()), it.value());
        for (auto it = hist.begin(); it != hist.end();) if (alive.contains(it.key())) ++it; else it = hist.erase(it);
        side->open = vitals::ports(snap);
        sayLive();
    }
    void tick() {
        if (!isVisible()) return;
        meter.read();
        strip->update(), side->update();
        ++beats;
        if (beats % 3 == 0) {
            if (beats % 6 == 0) { askNvidia(); if (view().key == "diag") askCard(); }
            sample();
            if (!view().native.isEmpty() && answer->isHidden()) lay();
        } else if (view().key == "diag") diag->read();
        if (beats % 30 == 1) lookBroken();
        if (beats % 600 == 1) lookUpdates();
    }

    // ---------------------------------------------------------------- the LOG: one shell that is given one command after another
    static QString forLog(QString cmd) {
        static const QRegularExpression pk("(^|[;&|(]\\s*|\\s)(?:pkexec|sudo)\\s+");
        static const bool doas = QStandardPaths::findExecutable("sudo").isEmpty() && !QStandardPaths::findExecutable("doas").isEmpty();
        return cmd.replace('\n', ' ').replace(pk, doas ? "\\1doas " : "\\1sudo ");
    }      // here a password can be typed
    void runInLog(const QString& cmd, std::function<void(int)> after = {}) {
        const QString line = forLog(cmd);
        said << line;
        if (!startLog()) { note("no terminal could be opened here"); return; }
        waiting << after;
        toTerminal(log, false);
        const QByteArray b = line.toUtf8() + "\n";
        for (qsizetype at = 0; at < b.size();) { const auto n = ::write(logIn, b.constData() + at, size_t(b.size() - at)); if (n <= 0) break; at += n; }
        if (waiting.size() == 1) state(log, "running");
    }
    void note(const QString& s) { log->feed("\033[90m" + s.toUtf8() + "\033[0m\n"); }

    // ---------------------------------------------------------------- doing things
    void press(int i) {
        if (i < 0 || i >= does.size() || !does[i].b->isEnabled()) return;
        const Slot s = does[i];
        Data d;
        QString id;
        if (s.row) { const Line* l = table->now(); if (!l) return; d = l->d, id = l->id; }
        if (!s.a.input.isEmpty()) { unask(); prompt(s.a, d); return; }
        const QString what = s.a.label + "\n" + id;
        if (s.a.confirm && asked != what) { unask(); asked = what, does[i].b->asked = true, does[i].b->updateGeometry(), does[i].b->update(), flows(); asks.start(); return; }
        unask();
        execute(s.a, d, "");
    }
    void execute(const Action& a, const Data& d, const QString& v) {
        if (!a.setOpt.isEmpty()) { ctx.set(a.setOpt, v); return; }
        if (a.js) { a.js(d); if (!asks.isActive()) act(); return; }
        const QString key = view().key;
        runInLog(a.cmd(d, v), [this, a, key](int) { if (!a.ro && view().key == key && (!view().rootQuery || (a.root && rootRead))) reload(a.root); if (key.startsWith("serv") || key == "service") lookBroken(); });
        if (a.terminal) toTerminal(log, true);
    }
    int find(const QString& label) const { for (int i = 0; i < does.size(); ++i) if (does[i].a.label == label) return i; return -1; }

    void toTerminal(Terminal* t, bool focus) {
        stack->setCurrentWidget(t);
        if (t == shell) startShell();
        logTab->set(t == log), shellTab->set(t == shell);
        if (focus) t->setFocus();
        mode();
    }
    void runInShell(const QString& cmd) {                           // typed into your SHELL, as you would (--run; the launcher's commands that need a terminal)
        bring();
        toTerminal(shell, true);
        if (shell->busy()) { toTerminal(log, false); note("your SHELL is busy with another program, so this was not typed there: " + cmd); return; }
        shell->send(cmd.toUtf8() + "\r");
    }
    void bring() {
        if (isMinimized()) showNormal();
        show(), raise(), activateWindow(), focusMain();
        QTimer::singleShot(80, this, [this] {                       // on Wayland a window may not come forward by itself: the compositor is asked
            if (isActiveWindow()) return;
            for (const auto& x : procs::readWindows()) if (x.pid == int(getpid())) { procs::showWindow(x); break; }
        });
    }
    QJsonObject stateNow() const {
        const Line* l = table->now();
        return {{"section", all[cat].key}, {"view", view().key}, {"rows", int(table->lines.size())}, {"selected", l ? l->id : QString()}, {"tasks", int(snap.tasks.size())}, {"processes", int(snap.procs.size())}, {"visible", isVisible()}, {"busy", int(waiting.size())}};
    }

    // the ones the tests reach for
    Btn* noxBtn = new Btn("ASK NOX");
    Flow *tabs = new Flow, *rowFlow = new Flow, *allFlow = new Flow;
    QLabel *crumb = new QLabel, *count = new QLabel, *picked = new QLabel, *meta = new QLabel, *words = new QLabel, *help = new QLabel, *question = new QLabel;
    void lay() {                                                    // the rows in front of you, from what was last read
        const cats::View& v = view();
        if (v.key == "diag") diag->read();
        if (!listed(v)) { tell(); return; }
        const QString f = filter->text().trimmed().toLower();
        QList<Line> l;
        int whole = 0;
        if (v.native.isEmpty()) {
            for (const cats::Row& r : std::as_const(rows)) {
                ++whole;
                if (!f.isEmpty() && !r.cells.join(' ').toLower().contains(f)) continue;
                Line x;
                x.cells = r.cells, x.d = r.d, x.alert = r.alert, x.id = idOf(v, r);
                l << x;
            }
            if (table->sortCol >= 0) sortWords(l);
        } else {
            if (v.native == "tasks") l = taskLines(f);
            else if (v.native == "tree") l = treeLines(f);
            else if (v.native == "every") l = everyLines(f);
            else if (v.native == "byuser") l = userLines(f);
            else if (v.native == "atlogin") l = loginLines(f);
            else if (v.native == "hour") l = hourLines(f);
            else if (v.native == "sockets") l = socketLines(f);
            whole = v.native == "tasks" ? int(snap.tasks.size()) : v.native == "tree" || v.native == "every" ? int(snap.procs.size()) : int(l.size());
            hint = l.isEmpty() ? (f.isEmpty() ? v.empty : QString()) : QString();
        }
        int seen = 0;
        for (const Line& x : l) seen += !x.head && (v.native != "tasks" || x.depth == 0);
        count->setText(loading ? "reading…" : QString("%1 / %2").arg(seen).arg(whole));
        table->empty = loading && l.isEmpty() ? "reading…" : !hint.isEmpty() ? hint : l.isEmpty() && !f.isEmpty() ? "nothing here says “" + filter->text() + "”" : "";
        const QString was = table->picked;
        table->put(l);
        if (!wanted.isEmpty() && !loading) for (int i = 0; i < l.size(); ++i) if (l[i].d.value("unit") == wanted) { wanted.clear(); table->pick(i, false); break; }
        if (was != table->picked) unask();
        showHow();
        tell();
        act();
    }
    void tell() {                                                   // what is picked, in words
        const Line* l = table->isHidden() ? nullptr : table->now();
        const cats::View& v = view();
        picked->setText(l ? "SELECTED: " + l->cells.value(table->nameCol).trimmed().remove("└─") : table->isHidden() ? v.label : "NOTHING SELECTED");
        QString right = info, say;
        if (l && l->d.value("kind") == "task") { if (const auto* t = task(l->d["key"])) right = "open for " + span(age(t->start)) + "  ·  started by " + (t->mine ? "you" : "the system"), say = sentence(*t); }
        else if (l && l->d.value("kind") == "proc") { if (const auto p = snap.procs.constFind(l->d["pid"].toInt()); p != snap.procs.cend()) right = "running for " + span(age(p->start)) + "  ·  " + userName(p->uid), say = p->args.isEmpty() ? "[" + p->comm + "]" : p->args; }
        else if (l && v.native == "hour") say = "In the last hour it worked the processor for " + l->cells.value(1) + ". The desktop is watched for " + span((QDateTime::currentSecsSinceEpoch() / 60 - hour.since + 1) * 60) + " so far.";
        else if (l && v.native == "atlogin") say = l->d["fixed"] == "1" ? "Your compositor starts it itself: it is changed in " + l->d["file"] + "." : l->d["on"] == "1" ? "It starts with your session. Turned off, it still opens from the menu." : "It does not start by itself.";
        else if (l && v.key == "aimodels" && !how->model.isEmpty()) say = how->status();
        else if (l && table->cols.size()) say = l->cells.last();
        else if (v.native == "tasks") say = "Pick a program with the arrows or the mouse.";
        meta->setText(right);
        const QFontMetrics m(words->font());
        words->setText(m.elidedText(say.simplified(), Qt::ElideRight, std::max(100, words->width() - 4)));
        words->setToolTip(m.horizontalAdvance(say) > words->width() ? "<p>" + say.toHtmlEscaped() + "</p>" : QString());
        words->setVisible(!say.isEmpty() || v.native == "tasks");
    }
    void act() {                                                    // what can be done here, as buttons
        const cats::View& v = view();
        QList<Slot> want;
        const bool ok = there(v);
        const Line* l = listed(v) ? table->now() : nullptr;
        if (ok) for (const Action& a : v.native.isEmpty() ? v.row : native(v, l)) if (!a.when || a.when()) want << Slot{a, true, nullptr};
        for (const Action& a : ok ? v.global : QList<Action>{}) if (!a.when || a.when()) want << Slot{a, false, nullptr};
        QStringList sign;
        for (const Slot& s : want) sign << s.a.label;
        const QString signature = v.key + "|" + sign.join('|');
        if (signature != actsAre) {
            actsAre = signature;
            rowFlow->clear(), allFlow->clear();
            int r = 0, g = 0;
            for (int i = 0; i < want.size(); ++i) {
                Slot& s = want[i];
                const int n = s.row ? ++r : ++g;
                s.b = new Btn(s.a.label, s.row ? (n <= 12 ? QString("F%1").arg(n) : n <= 24 ? QString("⇧F%1").arg(n - 12) : QString()) : n <= 9 ? QString("Alt+%1").arg(n) : QString());
                s.b->danger = s.a.danger;
                connect(s.b, &Btn::clicked, this, [this, i] { press(i); });
                (s.row ? rowFlow : allFlow)->add(s.b);
            }
        } else for (int i = 0; i < want.size(); ++i) want[i].b = does[i].b;
        does = want;
        for (const Slot& s : std::as_const(does)) s.b->setEnabled(!s.row || (l && (!s.a.fits || s.a.fits(l->d)))), s.b->set(s.a.active && s.a.active());
        rowFlow->setVisible(!rowFlow->items.isEmpty()), allRow->setVisible(!allFlow->items.isEmpty());
        flows();
        bool f1 = v.native == "tasks";
        help->setText(f1 ? "F1 asks the program to close, so it can save. F2 ends it at once: what is not saved is lost." : v.rootQuery ? "Read only when you ask, with your password." : "Every command is shown and runs in the LOG on the right.");
    }

protected:
    QProcess awake, follow, smi, card;
    QMap<QString, QProcess*> jobs;
    QTimer beat, slow, again, asks;
    QHash<QString, vitals::Ring> hist;
    QSet<QString> open, shut{"p:2"};
    QHash<QString, QIcon> icons;
    QList<std::function<void(int)>> waiting;
    QByteArray shown;
    cats::Fetch fetched;
    QSize drawnOn;                                                  // the page the overview was drawn on, in letters
    QTimer refit;
    QString asked, actsAre;
    int seq = 0, beats = 0, updates = -1, logIn = -1, logOut = -1;
    QStackedWidget* stack = new QStackedWidget;
    QSplitter* split = new QSplitter(Qt::Horizontal);
    QWidget *bar1 = new QWidget, *allRow = new QWidget, *box = new QWidget, *asking = new QWidget;
    QLabel *title = new QLabel("SYSADMIN"), *every = new QLabel, *global = new QLabel("GLOBAL:"), *face1 = new QLabel;
    Keys* foot = new Keys;
    Btn *modeBtn = new Btn("MODE: PANEL", "Alt+P"), *logTab = new Btn("LOG", "Alt+L"), *shellTab = new Btn("SHELL", "Alt+S"), *stopBtn = new Btn("^C"), *clearBtn = new Btn("CLEAR", "^L"), *findBtn = new Btn("FILTER", "^F");
    Action askedFor;
    Data askedOf;
    bool sureOf = false, greeted = false;

    // ---------------------------------------------------------------- the window's parts
    void build() {
        page = new Terminal(this), log = new Terminal(this), shell = new Terminal(this);
        page->setFocusPolicy(Qt::NoFocus);
        page->fitted = [this] { refit.start(); };
        how = new ModelPanel, strip = new Strip(meter), diag = new Diag(meter), side = new Side(meter);
        for (const cats::Cat& c : std::as_const(all)) side->names << c.label;
        side->onCat = [this](int i) { if (i == cat) reload(false); else select(i); focusMain(); };
        side->onBroken = [this](const Broken& b) { ctx.opt["scope"] = b.user ? "user" : "system"; const QString type = b.unit.section('.', -1); if (!goTo(type)) goTo("service"); wanted = b.unit; };
        side->onPort = [this](const vitals::Port& p) { goTo("sockets"); filter->setText(":" + QString::number(p.port) + " "); focusMain(); };
        side->onNews = [this](const News& n) { runInLog(sys::systemd() ? "journalctl -b -t " + q(n.who) + " -n 30 --no-pager" : sys::readLog() + " " + q(sys::logFile()) + " | grep -F -- " + q(n.who) + " | tail -n 30"); };
        auto row = [](QLayout* l, int gap) { l->setContentsMargins(0, 0, 0, 0); l->setSpacing(px(gap)); return l; };
        auto* top = new QHBoxLayout;
        row(top, 5);
        top->addWidget(title), top->addSpacing(px(26)), top->addWidget(crumb, 1);
        auto* refresh = new Btn("REFRESH", "^R");
        auto* close_ = new Btn("CLOSE", "ESC");
        for (Btn* b : {modeBtn, noxBtn, refresh, close_}) top->addWidget(b);
        noxBtn->setToolTip("what is in front of you goes to NOX, your local model, as a question to finish");
        connect(modeBtn, &Btn::clicked, this, [this] { swapMode(); });
        connect(noxBtn, &Btn::clicked, this, [this] { askNox(); });
        connect(refresh, &Btn::clicked, this, [this] { reload(true); });
        connect(close_, &Btn::clicked, this, [this] { close(); });

        auto* middle = new QWidget;
        auto* m = new QVBoxLayout(middle);
        row(m, 6);
        auto* tabRow = new QHBoxLayout;
        row(tabRow, 6);
        tabRow->addWidget(tabs, 1), tabRow->addWidget(every, 0, Qt::AlignTop);
        m->addLayout(tabRow);
        auto* b = new QHBoxLayout(bar1);
        row(b, 6);
        filter->setPlaceholderText("/  filter…"), filter->setFrame(false), filter->installEventFilter(this);
        b->addWidget(filter, 1), b->addWidget(findBtn), b->addWidget(count);
        connect(findBtn, &Btn::clicked, this, [this] { filter->setFocus(); filter->selectAll(); });
        connect(filter, &QLineEdit::textChanged, this, [this] { lay(); });
        m->addWidget(bar1), m->addWidget(table, 1), m->addWidget(shelf, 6), m->addWidget(page, 1), m->addWidget(diag, 1), diag->hide();
        shelf->setWidget(how), shelf->setWidgetResizable(true), shelf->setFrameShape(QFrame::NoFrame), shelf->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff), shelf->setFocusPolicy(Qt::NoFocus), shelf->hide();
        how->onChange = [this] { if (!how->model.isEmpty()) edits[how->model] = how->c; showHow(); tell(); act(); };
        how->onLeave = [this] { table->setFocus(); };
        how->onRow = [this](int y, int h) { shelf->ensureVisible(0, y + h / 2, 0, h / 2 + px(6)); };
        how->onSetup = [this](const QString& backend) { for (const llama::Part& p : llama::parts()) if (backend == p.backend) wanted = p.package; goTo("aisetup"); };
        how->onLogin = [this](bool on) { model(on ? "enable" : "disable", how->model); };
        table->onRight = [this] { if (view().key != "aimodels" || how->model.isEmpty()) return false; how->setFocus(); return true; };
        auto* x = new QVBoxLayout(box);
        x->setContentsMargins(px(10), px(6), px(10), px(6)), x->setSpacing(px(6));
        auto* say = new QHBoxLayout;
        row(say, 10);
        picked->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed), words->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed), help->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed), crumb->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        say->addWidget(picked, 1), say->addWidget(meta);
        x->addLayout(say), x->addWidget(words), x->addWidget(rowFlow);
        auto* g = new QHBoxLayout(allRow);
        row(g, 10);
        g->addWidget(global, 0, Qt::AlignTop), g->addWidget(allFlow, 1);
        x->addWidget(allRow);
        auto* k = new QHBoxLayout(asking);
        row(k, 8);
        k->addWidget(question), k->addWidget(answer, 1);
        answer->setFrame(false), answer->installEventFilter(this), asking->hide(), answer->hide();
        connect(answer, &QLineEdit::returnPressed, this, [this] { answered(); });
        connect(answer, &QLineEdit::textEdited, this, [this] { if (sureOf) sureOf = false, prompting(); });
        x->addWidget(asking), x->addWidget(help);
        m->addWidget(box);

        auto* right = new QWidget;
        auto* r = new QVBoxLayout(right);
        row(r, 6);
        auto* t = new QHBoxLayout;
        row(t, 6);
        stopBtn->bare = clearBtn->bare = true;
        face1->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        t->addWidget(logTab), t->addWidget(shellTab), t->addWidget(face1, 1), t->addWidget(stopBtn), t->addWidget(clearBtn);
        r->addLayout(t);
        stack->addWidget(log), stack->addWidget(shell);
        r->addWidget(stack, 1);
        connect(logTab, &Btn::clicked, this, [this] { toTerminal(log, true); });
        connect(shellTab, &Btn::clicked, this, [this] { toTerminal(shell, true); });
        connect(stopBtn, &Btn::clicked, this, [this] { static_cast<Terminal*>(stack->currentWidget())->send("\x03"); });
        connect(clearBtn, &Btn::clicked, this, [this] { clearTerminal(); });
        split->addWidget(middle), split->addWidget(right);
        split->setStretchFactor(0, 60), split->setStretchFactor(1, 40), split->setChildrenCollapsible(false), split->setHandleWidth(px(9));
        middle->setMinimumWidth(px(430)), right->setMinimumWidth(px(220));
        auto* body = new QHBoxLayout;
        row(body, 9);
        body->addWidget(side), body->addWidget(split, 1);
        auto* main = new QVBoxLayout(this);
        main->setContentsMargins(px(13), px(10), px(13), px(8)), main->setSpacing(px(7));
        main->addLayout(top), main->addWidget(strip), main->addLayout(body, 1), main->addWidget(foot);
        table->onPick = [this] { unask(); showHow(); tell(); act(); };
        table->onSort = [this] { lay(); };
        table->onOpen = [this](const QString& id, bool o) { QSet<QString>& s = view().native == "tree" ? shut : open; if (o != (view().native == "tree")) s << id; else s.remove(id); lay(); };
        table->onEnter = [this] { for (int i = 0; i < does.size(); ++i) if (does[i].row && does[i].a.ro && does[i].b->isEnabled()) return press(i); };       // Enter only looks, it never changes a thing
        logTab->set(true);
        setMinimumSize(px(1000), px(600));
        QSettings s("sysadmin", "sysadmin");
        if (!restoreGeometry(s.value("window").toByteArray())) resize(px(1600), px(980));
        if (!split->restoreState(s.value("divider").toByteArray())) split->setSizes({px(768), px(522)});
    }
    void restyle() {
        icons.clear();
        QPalette pal;
        pal.setColor(QPalette::Window, ink.bg), pal.setColor(QPalette::Base, ink.bg), pal.setColor(QPalette::AlternateBase, ink.alt), pal.setColor(QPalette::WindowText, ink.fg), pal.setColor(QPalette::Text, ink.fg), pal.setColor(QPalette::ButtonText, ink.fg),
            pal.setColor(QPalette::Button, ink.raised), pal.setColor(QPalette::Highlight, ink.accent), pal.setColor(QPalette::HighlightedText, ink.onAccent), pal.setColor(QPalette::PlaceholderText, ink.dim), pal.setColor(QPalette::ToolTipBase, ink.raised), pal.setColor(QPalette::ToolTipText, ink.fg);
        qApp->setPalette(pal), setPalette(pal);
        QToolTip::setPalette(pal), QToolTip::setFont(face(12));
        qApp->setStyleSheet(QString("QToolTip{background:%1;color:%2;border:1px solid %3;padding:3px}"
            "QScrollBar:vertical{background:transparent;width:%4px;margin:0}QScrollBar::handle:vertical{background:%3;min-height:%5px}QScrollBar::add-line,QScrollBar::sub-line{height:0}QScrollBar::add-page,QScrollBar::sub-page{background:transparent}"
            "QSplitter::handle{background:transparent}QSplitter::handle:hover{background:%3}").arg(ink.raised.name(), ink.fg.name(), ink.lineDim.name()).arg(px(8)).arg(px(30)));
        auto look = [](QWidget* w, int size, bool bold, const QColor& c) { QFont f = face(size, bold); w->setFont(f); QPalette p = w->palette(); p.setColor(QPalette::WindowText, c), p.setColor(QPalette::Text, c); w->setPalette(p); };
        look(title, 20, true, ink.fg), look(crumb, 14, false, ink.dim), look(every, 12, false, ink.faint), look(count, 12, false, ink.dim), look(picked, 13, true, ink.fg), look(meta, 12, false, ink.dim), look(words, 12, false, ink.dim), look(help, 12, false, ink.faint),
            look(global, 12, false, ink.dim), look(face1, 12, false, ink.faint), look(question, 12, true, ink.amber);
        if (QFontDatabase::hasFamily(ink.display)) { QFont f(ink.display); f.setPixelSize(px(20)); f.setBold(true); title->setFont(f); }
        for (QLineEdit* e : {filter, answer}) { look(e, 13, false, ink.fg); e->setFixedHeight(px(24)); e->setAutoFillBackground(true); QPalette p = e->palette(); p.setColor(QPalette::Base, ink.alt); e->setPalette(p); e->setTextMargins(px(6), 0, px(6), 0); }
        every->setFixedHeight(px(23)), global->setFixedHeight(px(23));      // in line with the buttons beside them
        for (QLabel* l : {crumb, count, picked, meta, words, help, face1, question, every}) l->setTextFormat(Qt::PlainText);
        foot->setFixedHeight(px(24));
        how->restyle(), fitShelf();
        { QPalette clear = shelf->palette(); clear.setColor(QPalette::Window, ink.bg); shelf->setPalette(clear), shelf->viewport()->setPalette(clear); }
        foot->say = {{"Alt+P", "panel / shell"}, {"1-9", "section"}, {"Tab", "view"}, {"↑↓", "select"}, {"→", "open a group"}, {"F1-F12", "action"}, {"Alt+1-9", "global"}, {"Alt+L", "log"}, {"Alt+S", "shell"}, {"^F", "filter"}, {"^R", "refresh"}, {"ESC", "close"}};
        side->setFixedWidth(px(262));
        QFont f(ink.mono);
        f.setPixelSize(std::max(8, px(13)));
        normal = f.pixelSize();
        for (Terminal* t : {page, log, shell}) t->setPalette(pal), t->setFace(f, ink.critical);
        if (drawings && !all.isEmpty()) fitFetch();
        for (QAbstractButton* b : findChildren<QAbstractButton*>()) b->updateGeometry(), b->update();
        flows();
        update();
    }
    void flows() { for (Flow* f : {tabs, rowFlow, allFlow}) f->settle(); }
    void shortcuts() {
        auto key = [this](const QKeySequence& k, std::function<void()> f) { auto* s = new QShortcut(k, this); s->setAutoRepeat(false); connect(s, &QShortcut::activated, this, std::move(f)); };
        for (int i = 1; i <= 12; ++i) {
            key(QKeySequence(Qt::Key_F1 + i - 1), [this, i] { nth(true, i); });
            key(QKeySequence(int(Qt::SHIFT) | int(Qt::Key_F1 + i - 1)), [this, i] { nth(true, i + 12); });
            if (i <= 9) key(QKeySequence(int(Qt::ALT) | int(Qt::Key_0 + i)), [this, i] { nth(false, i); });
        }
        key(QKeySequence(Qt::ALT | Qt::Key_P), [this] { swapMode(); });
        key(QKeySequence(Qt::ALT | Qt::Key_L), [this] { toTerminal(log, true); });
        key(QKeySequence(Qt::ALT | Qt::Key_S), [this] { toTerminal(shell, true); });
        key(QKeySequence(Qt::CTRL | Qt::Key_F), [this] { filter->setFocus(); filter->selectAll(); });
        key(QKeySequence(Qt::CTRL | Qt::Key_R), [this] { reload(true); });
        key(QKeySequence(Qt::CTRL | Qt::Key_L), [this] { clearTerminal(); });
    }
    void nth(bool row, int n) { for (int i = 0; i < does.size(); ++i) if (does[i].row == row && --n == 0) return press(i); }
    void swapMode() { if (inTerminal()) focusMain(); else toTerminal(static_cast<Terminal*>(stack->currentWidget()), true); mode(); }
    void mode() { const bool t = inTerminal(); modeBtn->setText(t ? "MODE: SHELL" : "MODE: PANEL"), modeBtn->set(true), modeBtn->updateGeometry(); }
    void clearTerminal() { auto* t = static_cast<Terminal*>(stack->currentWidget()); if (t == shell && t->running()) t->send("\x0c"); else t->clear(); }

    // Qt moves the focus this way by itself too, when what had it is hidden: so Tab is told apart as a key, below
    bool focusNextPrevChild(bool) override { return false; }
    void keyPressEvent(QKeyEvent* e) override {
        if ((e->key() == Qt::Key_Tab || e->key() == Qt::Key_Backtab) && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) { if (answer->isHidden()) nextView(e->key() == Qt::Key_Tab ? 1 : -1); return; }
        if (e->key() == Qt::Key_Escape) {
            if (!answer->isHidden()) endPrompt(), focusMain();
            else if (!asked.isEmpty()) unask();
            else if (!filter->text().isEmpty()) filter->clear(), focusMain();
            else close();
            return;
        }
        if (!(e->modifiers() & ~Qt::KeypadModifier) && !filter->hasFocus() && !answer->hasFocus()) {
            if (e->key() >= Qt::Key_1 && e->key() < Qt::Key_1 + int(all.size())) return select(e->key() - Qt::Key_1);
            if (e->key() == Qt::Key_Slash) { filter->setFocus(); return; }
            if (!table->hasFocus() && table->isVisible() && (e->key() == Qt::Key_Down || e->key() == Qt::Key_Up)) { table->setFocus(); table->move(e->key() == Qt::Key_Down ? 1 : -1); return; }
        }
        QWidget::keyPressEvent(e);
    }
    bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::KeyPress) {
            auto* k = static_cast<QKeyEvent*>(e);
            if (o == filter && k->key() == Qt::Key_Escape) { filter->clear(); focusMain(); return true; }
            if (o == filter && (k->key() == Qt::Key_Down || k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter)) { focusMain(); if (!table->now()) table->move(1); return true; }
            if (o == answer && k->key() == Qt::Key_Escape) { endPrompt(); focusMain(); return true; }
        }
        return QWidget::eventFilter(o, e);
    }
    void resizeEvent(QResizeEvent*) override { flows(); tell(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), ink.bg);
        panel(p, QRect(box->mapTo(this, QPoint()), box->size()), ink.alt);
        const QRect r = stack->geometry().translated(stack->parentWidget()->mapTo(this, QPoint()));
        panel(p, r, Qt::transparent, inTerminal() ? ink.dim : ink.lineDim);
    }
    void showEvent(QShowEvent*) override {
        disconnect(qApp, &QApplication::focusChanged, this, nullptr);
        connect(qApp, &QApplication::focusChanged, this, [this] { mode(); update(); });
        beats = 0;
        beat.start();
        listen();
        QTimer::singleShot(0, this, [this] {
            if (!std::exchange(greeted, true)) note("Every action runs here, in sight: the command, its answer,\nhow it ended. sudo asks for the password here too.\n");
            flows(), focusMain(), mode(), tick();
        });
    }
    void hideEvent(QHideEvent*) override {
        disconnect(qApp, &QApplication::focusChanged, this, nullptr);
        beat.stop(), again.stop();
        follow.disconnect();
        if (follow.state() != QProcess::NotRunning) follow.kill(), follow.waitForFinished(300);
        unask();
    }
    void closeEvent(QCloseEvent* e) override {                      // out of sight: what runs in the LOG or the SHELL goes on
        QSettings s("sysadmin", "sysadmin");
        s.setValue("window", saveGeometry()), s.setValue("divider", split->saveState());
        hide();
        e->ignore();
    }

    // ---------------------------------------------------------------- asking once more, asking for words
    void unask() { asks.stop(); if (asked.isEmpty()) return; asked.clear(); for (const Slot& s : std::as_const(does)) if (s.b->asked) s.b->asked = false, s.b->updateGeometry(), s.b->update(); flows(); }
    void prompt(const Action& a, const Data& d) { askedFor = a, askedOf = d, sureOf = false; answer->clear(); answer->setPlaceholderText(a.input); asking->show(), answer->show(); prompting(); answer->setFocus(); }
    void prompting() { question->setText(sureOf ? "ENTER AGAIN:" : askedFor.label + " "); }
    void endPrompt() { if (answer->isHidden()) return; asking->hide(), answer->hide(); askedFor = {}, askedOf.clear(); }
    void answered() {
        const QString v = answer->text().trimmed();
        if (v.isEmpty()) return;
        if ((askedFor.confirm || askedFor.danger) && !sureOf) { sureOf = true; prompting(); return; }
        const Action a = askedFor;
        const Data d = askedOf;
        endPrompt(), focusMain();
        execute(a, d, v);
    }

    // ---------------------------------------------------------------- terminals
    void state(Terminal*, const QString&) { face1->setText(stack->currentWidget() == shell ? "native PTY · " + qEnvironmentVariable("SHELL", "/bin/sh").section('/', -1) + " · yours" : waiting.isEmpty() ? "every action runs here, in sight" : QString("running · %1 waiting").arg(waiting.size() - 1)); }
    bool startLog() {
        if (log->running() && logIn >= 0) return true;
        for (int* fd : {&logIn, &logOut}) if (*fd >= 0) ::close(*fd), *fd = -1;
        delete bell; bell = nullptr;
        waiting.clear();
        int in[2], out[2];
        if (pipe2(in, O_CLOEXEC) || pipe2(out, O_CLOEXEC | O_NONBLOCK)) return false;
        const int a = fcntl(in[0], F_DUPFD_CLOEXEC, 30), b = fcntl(out[1], F_DUPFD_CLOEXEC, 30);
        ::close(in[0]), ::close(out[1]);
        logIn = in[1], logOut = out[0];
        log->inChild = [a, b] { dup2(a, 8), dup2(b, 9); fcntl(9, F_SETFL, fcntl(9, F_GETFL) & ~O_NONBLOCK); };
        // one shell that lives on, so a password given to sudo once is remembered; each command in a shell of its own
        static const char* loop = R"(stty susp undef 2>/dev/null
trap : INT QUIT
n=0
while [ $n -lt 40 ]; do
  if ! IFS= read -r line <&8; then n=$((n+1)); sleep 0.05; continue; fi
  n=0
  printf '\033[1m❯ %s\033[0m\n' "$line"
  sh -c "$line" 8<&- 9>&-
  e=$?
  if [ $e = 0 ]; then printf '\033[90m[exit 0]\033[0m\n\n'; else printf '\033[31m[exit %s]\033[0m\n\n' "$e"; fi
  echo "$e" >&9
done)";
        const bool ok = log->start(QDir::homePath(), [this] { waiting.clear(); state(log, ""); note("the LOG's shell ended; the next action starts another"); }, "sh", {"-c", loop});
        ::close(a), ::close(b);
        if (!ok) return false;
        bell = new QSocketNotifier(logOut, QSocketNotifier::Read, this);
        connect(bell, &QSocketNotifier::activated, this, [this] {
            char buf[256];
            const ssize_t n = ::read(logOut, buf, sizeof buf);
            if (n <= 0) { if (n == 0) bell->setEnabled(false); return; }
            for (const QByteArray& l : QByteArray(buf, int(n)).split('\n')) {
                if (l.isEmpty() || waiting.isEmpty()) continue;
                const auto f = waiting.takeFirst();
                lastExit = l.toInt();
                if (f) f(lastExit);
            }
            state(log, "");
        });
        return true;
    }
    void startShell() {
        if (shell->running()) return;
        shell->start(QDir::homePath(), [this] { shell->feed("\n\033[90m[your shell ended: Alt+S starts another]\033[0m\n"); if (stack->currentWidget() == shell && isVisible()) toTerminal(log, false), focusMain(); });
    }
public:
    int lastExit = -1;
    int normal = 13, fetches = 0, drawings = 0;                     // the height of the terminals' letters; how often fastfetch was asked, and a text drawn
    QString wanted;                                                 // a line to pick as soon as it is read
protected:
    QSocketNotifier* bell = nullptr;

    // ---------------------------------------------------------------- what the left column says
    void sayLive() {
        int up = 0, conn = 0;
        for (const auto& p : snap.procs) up += p.comm == "conmon" || p.comm.startsWith("containerd-shim") || p.comm.startsWith("qemu-system");
        for (const auto& s : snap.sockets) conn += !s.listening && s.proto == "tcp" && !s.remote.startsWith("127.") && s.remote != "::1";
        int in = 0;
        QSet<QString> who;
        for (const QString& f : QDir("/run/systemd/sessions").entryList(QDir::Files)) { const QByteArray t = procs::slurp("/run/systemd/sessions/" + f); if (t.contains("CLASS=user\n")) { const int i = int(t.indexOf("USER=")); who << QString::fromUtf8(t.mid(i, t.indexOf('\n', i) - i)); } }
        in = int(who.size());
        const vitals::Now& n = meter.now;
        const int full = n.diskTotal > 0 ? qRound(n.diskUsed / n.diskTotal * 100) : 0, bad = int(side->broken.size());
        QHash<QString, Side::Say> s{{"overview", {span(qint64(n.uptime)), 0}}, {"system", {!side->looked ? QString("…") : bad ? QString("%1 FAILED").arg(bad) : QString("ALL WELL"), bad ? 2 : 0}}, {"processes", {QString::number(snap.procs.size()), 0}}, {"storage", {QString("%1%").arg(full), full >= 95 ? 2 : full >= 85 ? 1 : 0}},
            {"compute", {up ? QString("%1 UP").arg(up) : QString("–"), 0}}, {"network", {QString("%1 CONN").arg(conn), 0}}, {"users", {QString("%1 IN").arg(in), 0}}, {"packages", {updates < 0 ? QString("–") : updates ? QString("%1 NEW").arg(updates) : QString("UP TO DATE"), updates > 0 ? 1 : 0}},
            {"hardware", {n.temp() > 0 ? QString("%1°C").arg(qRound(n.temp())) : QString("–"), n.temp() >= 90 ? 2 : n.temp() >= 80 ? 1 : 0}}};
        side->live.clear();
        for (const cats::Cat& c : std::as_const(all)) side->live << s.value(c.key);
        side->update();
    }
    void aside(const QString& cmd, std::function<void(const QString&)> f) {      // a quiet question in the background
        auto* p = new QProcess(this);
        connect(p, &QProcess::finished, this, [p, f] { f(QString::fromUtf8(p->readAllStandardOutput())); p->deleteLater(); });
        p->setStandardInputFile(QProcess::nullDevice());
        p->start("sh", {"-c", cmd});
    }
    void lookBroken() {
        if (sys::openrc()) {                                        // it does not say since when
            aside("rc-status --crashed 2>/dev/null; echo '#'; rc-status --user --crashed 2>/dev/null", [this](const QString& out) {
                QList<Broken> l;
                bool user = false;
                for (const QString& x : cats::linesOf(out)) if (x == "#") user = true; else if (!x.trimmed().isEmpty() && !x.contains('*')) l << Broken{x.trimmed(), user, 0};
                side->broken = l, side->looked = true;
                sayLive();
            });
            return;
        }
        if (!sys::systemd() || !ctx.has("systemctl")) return;
        aside("for s in --system --user; do echo \"#$s\"; u=$(systemctl $s list-units --failed --no-legend --plain --no-pager 2>/dev/null | awk '{print $1}'); [ -z \"$u\" ] || systemctl $s show --timestamp=unix -p Id -p InactiveEnterTimestamp $u 2>/dev/null; done", [this](const QString& out) {
            QList<Broken> l;
            bool user = false;
            for (const QString& x : cats::linesOf(out)) {
                if (x.startsWith("#--")) user = x == "#--user";
                else if (x.startsWith("Id=")) l << Broken{x.mid(3), user, 0};
                else if (x.startsWith("InactiveEnterTimestamp=@") && !l.isEmpty()) l.last().since = x.mid(24).toLongLong();
            }
            for (Broken& b : l) if (!b.since) b.since = 0;
            side->broken = l, side->looked = true;
            sayLive();
        });
    }
    void lookUpdates() {                                            // what the last check found; it asks the network for nothing
        if (!ctx.has("pacman")) return;
        aside("d=${CHECKUPDATES_DB:-${TMPDIR:-/tmp}/checkup-db-$(id -u)}; [ -d \"$d/sync\" ] || d=/tmp/checkup-db-$(id -u); [ -d \"$d/sync\" ] || { echo none; exit; }; pacman -Qu --dbpath \"$d\" 2>/dev/null | grep -vc ignored", [this](const QString& out) { bool ok = false; const int n = out.trimmed().toInt(&ok); if (ok) updates = n, sayLive(); });
    }
    void listen() {                                                 // the journal as it is written
        if (follow.state() != QProcess::NotRunning) return;
        side->journal.clear();
        if (!sys::systemd()) {
            if (sys::logFile().isEmpty() || !sys::logReadable()) return;
            connect(&follow, &QProcess::readyReadStandardOutput, this, [this] {
                while (follow.canReadLine()) if (const sys::LogLine x = sys::logLine(plain(QString::fromUtf8(follow.readLine())).trimmed()); x.good) { side->journal << News{x.time, x.who, x.text.simplified().left(300), sys::logWeight(x.text)}; if (side->journal.size() > 60) side->journal.removeFirst(); }
                side->update();
            });
            follow.start("tail", {"-n", "40", "-F", sys::logFile()});
            follow.closeWriteChannel();
            return;
        }
        if (!ctx.has("journalctl")) return;
        connect(&follow, &QProcess::readyReadStandardOutput, this, [this] {
            while (follow.canReadLine()) {
                const QJsonObject o = QJsonDocument::fromJson(follow.readLine()).object();
                if (!o["MESSAGE"].isString()) continue;
                QString who = o["SYSLOG_IDENTIFIER"].toString(o["_COMM"].toString());
                side->journal << News{QDateTime::fromMSecsSinceEpoch(o["__REALTIME_TIMESTAMP"].toString().toLongLong() / 1000).toString("HH:mm:ss"), who.isEmpty() ? "?" : who, plain(o["MESSAGE"].toString()).simplified().left(300), o["PRIORITY"].toString("6").toInt()};
                if (side->journal.size() > 60) side->journal.removeFirst();
            }
            side->update();
        });
        follow.start("journalctl", {"-f", "-n", "40", "-o", "json", "--output-fields=MESSAGE,PRIORITY,SYSLOG_IDENTIFIER,_COMM", "--no-pager"});
        follow.closeWriteChannel();
    }
    void askCard() {
        if (!ctx.has("nvidia-smi") || card.state() != QProcess::NotRunning) return;
        bool awake_ = false;                                        // a sleeping card is not woken to be asked how it is
        for (const QString& c : QDir("/sys/class/drm").entryList({"card?"})) { const QString dev = "/sys/class/drm/" + c + "/device/"; awake_ = awake_ || (procs::slurp(dev + "vendor").trimmed() == "0x10de" && procs::slurp(dev + "power/runtime_status").trimmed() != "suspended"); }
        if (!awake_) { diag->asked.clear(); return; }
        card.disconnect();
        connect(&card, &QProcess::finished, this, [this] {
            QList<vitals::Gpu> all_;
            for (const QString& l : cats::linesOf(QString::fromUtf8(card.readAllStandardOutput()))) {
                const QStringList f = l.split(',');
                if (f.size() < 8) continue;
                auto n = [&](int i, double none) { bool ok = false; const double x = f[i].trimmed().toDouble(&ok); return ok ? x : none; };
                all_ << vitals::Gpu{f[0].trimmed(), f[7].trimmed(), n(2, -100) / 100, n(1, 0), n(3, 0) * 1048576, n(4, 0) * 1048576, n(5, 0), n(6, -1)};
            }
            diag->asked = all_;
            if (view().key == "diag") diag->read();
        });
        card.start("nvidia-smi", {"--query-gpu=name,temperature.gpu,utilization.gpu,memory.used,memory.total,power.draw,fan.speed,pstate", "--format=csv,noheader,nounits"});
    }
    void askNvidia() {                                              // only while one of your programs holds the card: asking wakes a sleeping one
        bool held = false;
        for (const auto& p : snap.procs) held = held || p.nvidia;
        if (!held || !ctx.has("nvidia-smi")) { reader.nvidia.clear(); return; }
        if (smi.state() != QProcess::NotRunning) return;
        smi.disconnect();
        connect(&smi, &QProcess::finished, this, [this] {
            reader.nvidia.clear();
            for (const QString& l : cats::linesOf(QString::fromUtf8(smi.readAllStandardOutput()))) { const QStringList f = cats::wordsOf(l); bool ok = false; const int id = f.value(1).toInt(&ok); if (ok) reader.nvidia[id] = f.value(3).toDouble() / 100; }
        });
        smi.start("nvidia-smi", {"pmon", "-c", "1", "-s", "u"});
    }

    // ---------------------------------------------------------------- processes as lines
    static QString pid(const procs::Proc& p) { return QString("p:%1%2").arg(p.pid).arg(p.pid == 2 ? QString() : ":" + QString::number(p.start)); }
    static QString pc(double x) { return QString("%1%").arg(qRound(x * 100)); }
    static QString rate(double x) { return x < 512 ? QString("–") : bytes(x); }
    static QString size(qint64 x) { return x < 1024 ? QString("–") : bytes(double(x)); }
    qint64 age(qint64 start) const { return snap.btime ? QDateTime::currentSecsSinceEpoch() - snap.btime - start / sysconf(_SC_CLK_TCK) : 0; }
    static QString userName(uint u) { static QHash<uint, QString> n; if (!n.contains(u)) { const passwd* p = getpwuid(u); n[u] = p ? QString::fromLocal8Bit(p->pw_name) : QString::number(u); } return n[u]; }
    const procs::Task* task(const QString& key) const { for (const auto& t : snap.tasks) if (t.key == key) return &t; return nullptr; }
    double calm(const QString& k, double now) const { const auto it = hist.constFind(k); if (it == hist.cend() || it->v.isEmpty()) return now; double s = 0; for (float x : it->v) s += double(x); return s / double(it->v.size()); }      // so the order does not jump every three seconds
    static Data dataOf(const procs::Proc& p) { return {{"kind", "proc"}, {"pid", QString::number(p.pid)}, {"start", QString::number(p.start)}, {"user", userName(p.uid)}, {"comm", p.comm}, {"mine", p.uid == getuid() ? "1" : ""}, {"state", QString(p.state)}, {"unit", procs::unitOf(p.cg)}}; }
    void order(QList<Line>& l) const {
        const int c = table->sortCol;
        if (c < 0) return;
        const bool down = table->sortDown;
        std::stable_sort(l.begin(), l.end(), [&](const Line& a, const Line& b) {
            if (a.by.value(c) != b.by.value(c)) return down ? a.by.value(c) > b.by.value(c) : a.by.value(c) < b.by.value(c);
            const int x = a.cells.value(c).compare(b.cells.value(c), Qt::CaseInsensitive);
            return down ? x > 0 : x < 0;
        });
    }
    void sortWords(QList<Line>& l) const {
        static const QRegularExpression num("^([\\d.]+)\\s*([KMGTP]?)i?B?%?$");
        const int c = table->sortCol;
        for (Line& x : l) { x.by.fill(0, table->cols.size()); if (const auto m = num.match(x.cells.value(c)); m.hasMatch()) x.by[c] = m.captured(1).toDouble() * std::pow(1024.0, m.captured(2).isEmpty() ? 0 : QString("KMGTP").indexOf(m.captured(2)) + 1); }
        order(l);
    }
    QIcon iconOf(const QString& app, const QString& comm = {}) {
        const QString k = app + "/" + comm;
        if (!icons.contains(k)) {
            procs::Entry e = procs::entryFor(app);
            if (e.icon.isEmpty() && !comm.isEmpty()) e = procs::entryFor(comm);
            QIcon i = e.icon.startsWith('/') ? QIcon(e.icon) : QIcon::fromTheme(e.icon.isEmpty() ? app.toLower() : e.icon);
            icons[k] = i.availableSizes().isEmpty() && i.pixmap(16, 16).isNull() ? QIcon() : i;
        }
        return icons[k];
    }
    static QString noteOf(const procs::Task& t) {
        if (t.state == 'T') return "paused";
        if (t.state == 'D') return "waiting for a disk";
        if (t.state == 'Z') return "ended, its parent has not noticed";
        if (t.key == "kernel") return QString("%1 threads").arg(t.pids.size());
        if (t.windows.size() == 1) return t.windows[0].title;
        if (t.windows.size() > 1) return QString("%1 windows").arg(t.windows.size());
        if (!t.what.isEmpty()) return t.what;
        return t.pids.size() > 1 ? QString("%1 processes").arg(t.pids.size()) : QString();
    }
    Line procLine(const procs::Proc& p, int depth) {
        Line l;
        l.id = pid(p), l.depth = depth, l.d = dataOf(p), l.heat = p.cpu, l.hist = hist.value(l.id).v, l.warn = p.state == 'T' || p.state == 'Z', l.dim = depth > 0;
        return l;
    }
    static bool has(const procs::Proc& p, const QString& f) { return p.comm.toLower().contains(f) || p.args.toLower().contains(f) || QString::number(p.pid) == f; }
    QList<Line> taskLines(const QString& f) {
        QList<Line> out;
        static const char* names[] = {"PROGRAMS", "IN THE BACKGROUND", "THE SYSTEM ITSELF"};
        for (int s = 0; s < 3; ++s) {
            QList<Line> group;
            double cpu = 0;
            qint64 mem = 0;
            for (const procs::Task& t : std::as_const(snap.tasks)) {
                if (t.section != s) continue;
                const QString note = noteOf(t), id = "t:" + t.key;
                if (!f.isEmpty() && !(t.name + " " + note + " " + t.app).toLower().contains(f)) { bool in = false; for (int x : t.pids) in = in || has(snap.procs[x], f); if (!in) continue; }
                cpu += t.cpu, mem += t.mem;
                Line l;
                l.id = id, l.note = note, l.can = true, l.open = open.contains(id), l.heat = t.cpu, l.warn = t.state != 'S', l.hist = hist.value(id).v;
                l.icon = iconOf(t.app, t.pids.isEmpty() ? QString() : snap.procs[t.pids.first()].comm);
                l.cells = {t.name, pc(t.cpu), size(t.mem), t.mine ? rate(t.rd + t.wr) : "–", t.conns ? QString::number(t.conns) : "–", pc(t.gpu), ""};
                l.by = {0, calm(id, t.cpu), double(t.mem), t.rd + t.wr, double(t.conns), t.gpu, calm(id, t.cpu)};
                l.d = {{"kind", "task"}, {"key", t.key}, {"mine", t.mine ? "1" : ""}, {"guarded", t.guarded ? "1" : ""}, {"windows", QString::number(t.windows.size())}, {"unit", t.unit}, {"state", QString(t.state)}};
                group << l;
            }
            if (group.isEmpty()) continue;
            order(group);
            Line h;
            h.head = true, h.cells = {QString("%1  ·  %2").arg(names[s]).arg(group.size()), pc(cpu), size(mem), "", "", "", ""};
            out << h;
            for (const Line& l : std::as_const(group)) {
                out << l;
                if (!l.open) continue;
                const procs::Task* t = task(l.d["key"]);
                QList<procs::Proc> ps;
                for (int x : t->pids) ps << snap.procs[x];
                std::stable_sort(ps.begin(), ps.end(), [](const auto& a, const auto& b) { return a.mem > b.mem; });
                for (int i = 0; i < ps.size() && i < 60; ++i) {
                    Line c = procLine(ps[i], 1);
                    c.note = QString::number(ps[i].pid);
                    c.cells = {role(ps[i]), pc(ps[i].cpu), size(ps[i].mem), rate(ps[i].rdRate + ps[i].wrRate), ps[i].conns ? QString::number(ps[i].conns) : "–", pc(ps[i].gpu), ""};
                    out << c;
                }
            }
        }
        return out;
    }
    static QString role(const procs::Proc& p) {                     // what one process of a big program is for, when it says so itself
        static const QRegularExpression type("--type=([a-z-]+)"), sub("--utility-sub-type=([a-zA-Z_.]+)");
        if (const auto m = type.match(p.args); m.hasMatch()) {
            const QString t = m.captured(1), u = sub.match(p.args).captured(1).section('.', -1);
            const QString w = t == "renderer" ? "page" : t == "gpu-process" ? "graphics" : t == "zygote" ? "starter" : t == "crashpad-handler" ? "crash reporter" : t == "utility" ? (u.isEmpty() ? QString("helper") : u.contains("Audio") ? "sound" : u.contains("Network") ? "network" : u.contains("Storage") ? "storage" : u.contains("Video") ? "video" : "helper") : t;
            return p.comm + ", " + w;
        }
        if (p.args.contains(" -contentproc ")) { const QString l = p.args.section(' ', -1); return p.comm + ", " + (l == "tab" ? "page" : l); }
        return p.comm;
    }
    QList<Line> treeLines(const QString& f) {
        QMultiMap<int, int> kids;
        for (const auto& p : std::as_const(snap.procs)) kids.insert(snap.procs.contains(p.ppid) ? p.ppid : 0, p.pid);
        QList<Line> out;
        QSet<int> show;                                             // the ones that match and the way to them
        if (!f.isEmpty()) for (const auto& p : std::as_const(snap.procs)) if (has(p, f)) for (int x = p.pid, n = 0; x > 0 && n < 64; x = snap.procs.value(x).ppid, ++n) show << x;
        std::function<void(int, int)> walk = [&](int at, int depth) {
            QList<int> l = kids.values(at);
            std::sort(l.begin(), l.end());
            for (int x : l) {
                if (!f.isEmpty() && !show.contains(x)) continue;
                const procs::Proc& p = snap.procs[x];
                Line n = procLine(p, depth);
                n.dim = false, n.can = kids.contains(x), n.open = n.can && !shut.contains(n.id), n.note = p.args.section(' ', 1).left(200);
                n.cells = {p.comm, QString::number(p.pid), pc(p.cpu), size(p.mem), rate(p.rdRate + p.wrRate), pc(p.gpu), ""};
                out << n;
                if (n.open || !f.isEmpty()) walk(x, depth + 1);
            }
        };
        walk(0, 0);
        return out;
    }
    QList<Line> everyLines(const QString& f) {
        QList<Line> out;
        for (const auto& p : std::as_const(snap.procs)) {
            const QString user = userName(p.uid);
            if (!f.isEmpty() && !has(p, f) && !user.toLower().contains(f)) continue;
            Line l = procLine(p, 0);
            l.cells = {QString::number(p.pid), user, pc(p.cpu), size(p.mem), rate(p.rdRate + p.wrRate), pc(p.gpu), p.args.isEmpty() ? "[" + p.comm + "]" : p.args};
            l.by = {double(p.pid), 0, calm(l.id, p.cpu), double(p.mem), p.rdRate + p.wrRate, p.gpu, 0};
            out << l;
        }
        order(out);
        return out;
    }
    QList<Line> userLines(const QString& f) {
        struct U { int n = 0; double cpu = 0; qint64 mem = 0; };
        QMap<uint, U> at;
        for (const auto& p : std::as_const(snap.procs)) { U& u = at[p.uid]; ++u.n, u.cpu += p.cpu, u.mem += p.mem; }
        QList<Line> out;
        for (auto it = at.begin(); it != at.end(); ++it) {
            const QString name = userName(it.key());
            if (!f.isEmpty() && !name.toLower().contains(f)) continue;
            Line l;
            l.id = "u:" + QString::number(it.key()), l.heat = it->cpu, l.hist = hist.value(l.id).v, l.d = {{"user", name}};
            l.note = it.key() == 0 ? "the system itself" : it.key() == getuid() ? "you" : it.key() < 1000 || it.key() > 60000 ? "a service" : "";
            l.cells = {name, QString::number(it->n), pc(it->cpu), size(it->mem), ""}, l.by = {0, double(it->n), calm(l.id, it->cpu), double(it->mem), 0};
            out << l;
        }
        order(out);
        return out;
    }
    QList<Line> loginLines(const QString& f) {
        QList<Line> out;
        for (const auto& s : vitals::autostart()) {
            if (!f.isEmpty() && !(s.name + " " + s.exec).toLower().contains(f)) continue;
            Line l;
            l.id = "l:" + QFileInfo(s.file).fileName() + ":" + (s.from == "Wayfire" ? s.name : QString()), l.dim = !s.on || !s.here;
            l.cells = {s.name, !s.here ? "not here" : s.on ? "starts" : "off", s.from, s.exec};
            l.d = {{"file", s.file}, {"on", s.on ? "1" : ""}, {"here", s.here ? "1" : ""}, {"fixed", s.from == "Wayfire" ? "1" : ""}, {"exec", s.exec}, {"name", s.name}};
            out << l;
        }
        if (table->sortCol >= 0) sortWords(out);
        return out;
    }
    QList<Line> hourLines(const QString& f) {
        const qint64 m = QDateTime::currentSecsSinceEpoch() / 60;
        QList<Line> out;
        for (auto it = hour.tasks.begin(); it != hour.tasks.end(); ++it) {
            if (!f.isEmpty() && !it->name.toLower().contains(f)) continue;
            double cpu = 0, mem = 0, rd = 0, wr = 0;
            Line l;
            for (qint64 x = std::max(hour.since, m - 59); x <= m; ++x) { const auto v = it->at.value(x); cpu += v.cpu, mem = std::max(mem, v.mem), rd += v.rd, wr += v.wr, l.hist << float(v.cpu); }
            if (cpu < 0.5 && mem < 64e6) continue;
            l.id = "t:" + it.key(), l.d = {{"kind", "hour"}, {"key", it.key()}}, l.icon = iconOf(it.key().section(':', 1));
            l.note = task(it.key()) ? "" : "not running any more", l.dim = !task(it.key());
            l.cells = {it->name, QString("%1:%2").arg(int(cpu) / 60).arg(int(cpu) % 60, 2, 10, QChar('0')), size(qint64(mem)), size(qint64(rd)), size(qint64(wr)), ""}, l.by = {0, cpu, mem, rd, wr, cpu};
            out << l;
        }
        order(out);
        return out;
    }
    QList<Line> socketLines(const QString& f) {
        QList<Line> out;
        QSet<QString> once;
        for (const auto& s : std::as_const(snap.sockets)) {
            const auto p = snap.procs.constFind(s.pid);
            const QString here = s.local + ":" + QString::number(s.lport), there = s.listening ? (s.everyone ? QString("anyone") : s.local.startsWith("127.") || s.local == "::1" ? QString("this computer only") : QString("this network")) : s.remote + ":" + QString::number(s.rport);
            Line l;
            l.id = "s:" + s.proto + here + there + QString::number(s.pid);
            if (once.contains(l.id)) continue;
            once << l.id;
            QString who = p == snap.procs.cend() ? QString() : p->comm;
            if (who.isEmpty()) if (const QString n = vitals::portName(s.lport, s.proto); !n.isEmpty() && s.listening) who = QString("(%1)").arg(n);
            if (who.isEmpty()) who = "(a system service)";
            l.cells = {s.listening ? "waits" : "talks", who, s.proto, here, there};
            if (!f.isEmpty() && !(l.cells.join(' ') + " ").toLower().contains(filter->text().toLower())) continue;
            l.warn = s.listening && s.everyone, l.d = {{"pid", QString::number(s.pid)}, {"remote", s.listening ? "" : s.remote}};
            out << l;
        }
        if (table->sortCol >= 0) sortWords(out); else std::stable_sort(out.begin(), out.end(), [](const Line& a, const Line& b) { return a.cells[0] != b.cells[0] ? a.cells[0] > b.cells[0] : a.cells[1].startsWith('(') != b.cells[1].startsWith('(') ? b.cells[1].startsWith('(') : a.cells[1].compare(b.cells[1], Qt::CaseInsensitive) < 0; });
        return out;
    }
    QString sentence(const procs::Task& t) const {
        QStringList s;
        int bigger = 0;
        for (const auto& x : snap.tasks) bigger += x.mem > t.mem;
        if (t.state == 'T') s << "It is paused and does nothing until you resume it.";
        if (t.state == 'D') s << "It waits for a disk or the network and answers nothing until that ends.";
        if (t.guarded) s << (t.pids.contains(int(getpid())) ? "This window is one of its processes: it is not ended from here." : "Your session stands on it: it is not ended from here.");
        if (bigger == 0) s << "The biggest thing in memory."; else if (bigger < 3) s << QString("Number %1 in memory.").arg(bigger + 1);
        if (const double c = calm("t:" + t.key, t.cpu); c >= 0.1) s << QString("It has kept %1 of the processor busy this minute.").arg(pc(c));
        if (t.conns) s << QString("%1 open connection%2.").arg(t.conns).arg(t.conns == 1 ? "" : "s");
        if (!t.guarded && t.mine) s << "Closing it gives back " + size(t.mem) + ".";
        if (!t.unit.isEmpty() && !t.unit.startsWith("app-")) s << "It runs as " + t.unit + (t.mine ? ", which may start it again." : ".");
        return s.join(' ');
    }
    static QString idOf(const cats::View& v, const cats::Row& r) {  // what a row is, whatever its place and its changing figures
        for (const char* k : {"unit", "pid", "path", "target", "disk", "id", "num", "url", "file", "repo", "pkg", "addr", "name", "key"})
            if (const QString x = r.d.value(k); !x.isEmpty()) return v.key + ":" + QLatin1String(k) + ":" + x + (QLatin1String(k) == QLatin1String("id") ? r.d.value("tag") : "") + (QLatin1String(k) == QLatin1String("addr") ? r.d.value("bus") : "");
        return v.key + ":" + r.cells.join('|');
    }

    // ---------------------------------------------------------------- what can be done to a process or a task
    QList<Action> forTask, forProc;
    QHash<QString, QList<Action>> forLine;
    QList<Action> native(const cats::View& v, const Line* l) const {
        if (v.native == "tasks" || v.native == "tree" || v.native == "every") {
            QList<Action> a = v.native == "tasks" && (!l || l->depth == 0) ? forTask : forProc;
            const bool paused = l && l->d.value("state") == "T";
            for (int i = int(a.size()) - 1; i >= 0; --i) if (a[i].label == (paused ? "PAUSE" : "RESUME")) a.removeAt(i);
            return a;
        }
        return forLine.value(v.native);
    }
    struct Who { int pid; qint64 start; };
    QList<Who> whoOf(const Data& d) const {
        QList<Who> w;
        if (d["kind"] == "proc") return {{d["pid"].toInt(), d["start"].toLongLong()}};
        if (const auto* t = task(d["key"])) for (int p : t->pids) w << Who{p, snap.procs[p].start};
        return w;
    }
    QString pids(const Data& d, const QString& between = " ") const { QStringList s; for (const Who& w : whoOf(d)) s << QString::number(w.pid); return s.join(between); }
    // Only a process that is still the one that was seen: a number is given to another soon after its owner ends.
    int signal(const QList<Who>& to, int sig) {
        int n = 0;
        QStringList s;
        for (const Who& w : to) {
            if (w.pid <= 1 || w.pid == int(getpid())) continue;
            const int fd = int(syscall(SYS_pidfd_open, w.pid, 0));
            procs::Proc p;
            if (fd >= 0 && procs::parseStat(procs::slurp(QString("/proc/%1/stat").arg(w.pid)), p) && p.start == w.start && syscall(SYS_pidfd_send_signal, fd, sig, nullptr, 0) == 0) ++n, s << QString::number(w.pid);
            if (fd >= 0) ::close(fd);
        }
        if (n) log->feed("\033[1m❯ kill -" + QByteArray(sig == SIGKILL ? "KILL" : sig == SIGTERM ? "TERM" : sig == SIGSTOP ? "STOP" : "CONT") + " " + s.join(' ').toUtf8() + "\033[0m\n"); else note("it is gone already, or not yours to touch");
        QTimer::singleShot(400, this, [this] { sample(); if (!view().native.isEmpty()) lay(); });
        return n;
    }
    QList<Who> tops(const procs::Task& t) const { QList<Who> w; for (int p : t.pids) if (!t.pids.contains(snap.procs[p].ppid)) w << Who{p, snap.procs[p].start}; return w; }
    void closeTask(const Data& d) {
        const procs::Task* t = task(d["key"]);
        if (!t || t->guarded) return;
        if (!t->mine) { if (!t->unit.isEmpty()) runInLog(sys::openrc() ? "pkexec rc-service " + q(QString(t->unit).remove(".service")) + " stop" : "pkexec systemctl stop " + q(t->unit)); return; }
        int asked_ = 0;
        for (const auto& w : t->windows) asked_ += procs::closeWindow(w);
        if (asked_) { note(QString("asked %1 window%2 of %3 to close").arg(asked_).arg(asked_ == 1 ? "" : "s").arg(t->name)); QTimer::singleShot(900, this, [this] { sample(); lay(); }); return; }
        if (!t->unit.isEmpty() && !t->unit.startsWith("app-")) { runInLog(sys::openrc() ? "rc-service --user " + q(QString(t->unit).remove(".service")) + " stop" : "systemctl --user stop " + q(t->unit)); return; }
        signal(tops(*t), SIGTERM);
    }
    void nativeActions() {
        using namespace cats;
        auto mine = [](const Data& d) { return !d["mine"].isEmpty() && d["guarded"].isEmpty() && d["pid"].toInt() != int(getpid()); };
        auto fits = [](Action a, std::function<bool(const Data&)> f) { a.fits = std::move(f); return a; };
        auto pick = [this](const Data& d) { return d["kind"] == "proc" ? d["pid"].toInt() : [&] { const auto* t = task(d["key"]); return t && !t->pids.isEmpty() ? t->pids.first() : 0; }(); };
        Action pause = fits(own("PAUSE", [this](const Data& d) { signal(whoOf(d), SIGSTOP); }), mine), resume = fits(own("RESUME", [this](const Data& d) { signal(whoOf(d), SIGCONT); }), mine);
        const Action less = fits(cats::act("LESS CPU", [this](const Data& d, const QString&) { return "renice -n 10 -p " + pids(d); }), mine);
        const Action what = ro(cats::act("WHAT IS IT?", [this, pick](const Data& d, const QString&) {
            const auto p = snap.procs.value(pick(d));
            if (p.exe.isEmpty()) return "echo " + q(p.comm + ": its program file is not shown to you") + "; cat /proc/" + QString::number(p.pid) + "/cgroup";
            return "f=" + q(p.exe) + "; echo \"$f\"; if command -v pacman >/dev/null && o=$(pacman -Qqo \"$f\" 2>/dev/null); then pacman -Qi \"$o\" | grep -E '^(Name|Version|Description|URL|Installed Size|Install Date)'; else echo 'no package owns this file'; file -b \"$f\" | cut -c1-200; fi";
        }));
        const Action files = ro(cats::act("OPEN FILES", [this](const Data& d, const QString&) { return "for p in " + pids(d) + "; do ls -l /proc/$p/fd 2>/dev/null | sed -n 's/.* -> //p'; done | grep '^/' | grep -vE '^/(dev|proc|memfd)' | sort | uniq -c | sort -rn | head -n 60"; }));
        const Action conns = ro(cats::act("CONNECTIONS", [this](const Data& d, const QString&) { return "ss -tunp 2>/dev/null | grep -E 'pid=(" + pids(d, "|") + "),' || echo 'no open connection'"; }));
        const Action itsLog = ro(cats::act("ITS LOG", [this, pick](const Data& d, const QString&) {
            const QString unit = d["unit"];
            if (!sys::systemd()) return sys::logFile().isEmpty() ? QString("echo 'no system log file here'") : sys::readLog() + " " + q(sys::logFile()) + " | grep -F -- " + q(snap.procs.value(pick(d)).comm.left(15)) + " | tail -n 60";
            if (unit.endsWith(".service") && !unit.startsWith("app-")) return QString("journalctl") + (d["mine"].isEmpty() ? "" : " --user") + " -u " + q(unit) + " -n 60 --no-pager";
            return "journalctl -b --no-pager -n 60 _COMM=" + q(snap.procs.value(pick(d)).comm.left(15));
        }));
        const Action where = ro(cats::act("WHERE IT LIVES", [this, pick](const Data& d, const QString&) {
            const QString p = QString::number(pick(d));
            return "for f in exe cwd; do printf '%s  ' $f; readlink /proc/" + p + "/$f || echo '(not shown to you)'; done; printf 'parents  '; p=" + p + "; while [ \"${p:-0}\" -gt 0 ]; do printf '%s(%s) ' \"$(cat /proc/$p/comm)\" $p; p=$(awk '/^PPid/{print $2}' /proc/$p/status); done; echo; cut -d: -f3 /proc/" + p + "/cgroup";
        }));
        auto starts = [this](const Data& d) -> vitals::Start {
            const auto* t = task(d["key"]);
            if (t && t->mine) for (const auto& s : vitals::autostart()) {
                const QString prog = s.exec.section(' ', 0, 0).section('/', -1);
                if (s.on && s.from != "Wayfire" && !prog.isEmpty()) for (int p : t->pids) if (snap.procs[p].exe.section('/', -1) == prog || QFileInfo(s.file).fileName().chopped(8).compare(t->app, Qt::CaseInsensitive) == 0) return s;
            }
            return {};
        };
        Action notAt = own("NOT AT LOGIN", [this, starts](const Data& d) { const auto s = starts(d); note(vitals::setAutostart(s, false) ? s.name + " will not start at login (AT LOGIN turns it back on)" : "it could not be written"); });
        notAt.fits = [starts](const Data& d) { return !starts(d).file.isEmpty(); };
        Action shut1 = fits(own("CLOSE", [this](const Data& d) { closeTask(d); }), [](const Data& d) { return d["guarded"].isEmpty() && (!d["mine"].isEmpty() || !d["unit"].isEmpty()); });
        shut1.confirm = false;
        Action end = fits(bad(own("END NOW", [this](const Data& d) { signal(whoOf(d), SIGKILL); })), mine);
        Action show = fits(own("SHOW WINDOW", [this](const Data& d) { const auto* t = task(d["key"]); if (t && !t->windows.isEmpty() && !procs::showWindow(t->windows.first())) note("this desktop does not let one program show another's window"); }), [](const Data& d) { return d["windows"].toInt() > 0; });
        forTask = {shut1, end, pause, resume, less, show, what, files, conns, own("PROCESSES", [this](const Data& d) { const QString id = "t:" + d["key"]; if (open.contains(id)) open.remove(id); else open << id; lay(); }), itsLog, where, notAt};
        auto other = [](const Data& d) { return d["pid"].toInt() > 2 && d["pid"].toInt() != int(getpid()); };
        Action term = fits(sure(own("END", [this](const Data& d) { if (d["mine"].isEmpty()) runInLog("pkexec kill " + d["pid"]); else signal(whoOf(d), SIGTERM); })), other), kill9 = fits(bad(own("END NOW", [this](const Data& d) { if (d["mine"].isEmpty()) runInLog("pkexec kill -9 " + d["pid"]); else signal(whoOf(d), SIGKILL); })), other);
        const Action details = ro(cats::act("DETAILS", [](const Data& d, const QString&) { return "ps -ww -o pid,ppid,user,etime,nlwp,ni,args -p " + d["pid"] + "; grep -E '^(VmRSS|VmSwap|RssAnon|RssFile|Threads|voluntary)' /proc/" + d["pid"] + "/status"; }));
        forProc = {term, kill9, pause, resume, less, details, what, files, conns, itsLog, where};
        forLine["byuser"] = {own("THEIR PROCESSES", [this](const Data& d) { goTo("every"); filter->setText(d["user"]); })};
        auto flip = [this](const Data& d, bool on) { for (const auto& s : vitals::autostart()) if (s.file == d["file"]) note(vitals::setAutostart(s, on) ? s.name + (on ? " starts at login again" : " will not start at login") : "it could not be written"); lay(); };
        forLine["atlogin"] = {fits(own("TURN OFF", [flip](const Data& d) { flip(d, false); }), [](const Data& d) { return !d["on"].isEmpty() && d["fixed"].isEmpty(); }), fits(own("TURN ON", [flip](const Data& d) { flip(d, true); }), [](const Data& d) { return d["on"].isEmpty(); }),
                              ro(cats::act("SHOW FILE", [](const Data& d, const QString&) { return "cat " + q(d["file"]); }))};
        forLine["hour"] = {fits(own("SHOW IN TASKS", [this](const Data& d) { showTask(d["key"]); }), [this](const Data& d) { return task(d["key"]) != nullptr; })};
        forLine["sockets"] = {fits(own("SHOW ITS PROGRAM", [this](const Data& d) { for (const auto& t : snap.tasks) if (t.pids.contains(d["pid"].toInt())) return showTask(t.key); }), [](const Data& d) { return d["pid"].toInt() > 0; }),
                              fits(ro(cats::act("WHO IS THERE?", [](const Data& d, const QString&) { return "getent hosts " + q(d["remote"]) + " || echo 'that address has no name'"; })), [](const Data& d) { return !d["remote"].isEmpty(); })};
        QList<Action> everywhere{own("WHAT HANGS?", [this](const Data&) { whatHangs(); }), ro(one("TOP MEMORY", "ps -eo pid,user,pmem,rss,comm --sort=-rss | head -n 15")),
                                 sure(ask("the program's exact name", cats::act("KILL BY NAME…", [](const Data&, const QString& v) { return "pkill -x " + q(v) + " && echo killed || echo 'no such process'"; }))), own("WHAT WOKE THE FAN?", [this](const Data&) { whatWoke(); })};
        for (cats::Cat& c : all) if (c.key == "processes") for (cats::View& v : c.views) v.global = everywhere;
    }
    void showTask(const QString& key) { goTo("tasks"); table->pick(table->at("t:" + key)); focusMain(); }
    void whatHangs() {                                              // what can be known from outside: paused, stuck on a disk, ended and not collected
        QStringList s;
        QString first;
        for (const auto& t : std::as_const(snap.tasks)) {
            if (t.key == "kernel") continue;
            for (int p : t.pids) {
                const char c = snap.procs[p].state;
                if (c != 'T' && c != 'D' && c != 'Z') continue;
                s << QString("%1 (%2, %3): %4").arg(t.name, snap.procs[p].comm).arg(p).arg(c == 'T' ? "paused" : c == 'D' ? "waits for a disk or the network" : "ended, its parent has not noticed");
                if (first.isEmpty()) first = t.key;
            }
        }
        if (s.isEmpty()) return note("nothing is paused, stuck on a disk or left behind. A window that does not answer still counts as working here: pick it and END NOW.");
        note("these do not go on:");
        for (const QString& x : s.mid(0, 20)) note("  " + x);
        showTask(first);
    }
    void whatWoke() {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const int minutes = int(std::min<qint64>(5, now / 60 - hour.since + 1));
        QList<QPair<double, QString>> l;
        double all_ = 0;
        for (auto it = hour.tasks.begin(); it != hour.tasks.end(); ++it) { const double c = hour.cpuOver(it.key(), now, minutes); l << qMakePair(c, it.key()); all_ += c; }
        std::sort(l.begin(), l.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        QStringList f;
        for (const auto& x : meter.now.fans) f << (x.now > 0 ? QString("%1 rpm").arg(qRound(x.now)) : QString("off"));
        note(QString("%1°C, fans: %2. The most work in the last %3 min:").arg(qRound(meter.now.temp())).arg(f.isEmpty() ? QString("not shown by this machine") : f.join(", ")).arg(minutes));
        for (int i = 0; i < l.size() && i < 5 && l[i].first > 0.2; ++i) note(QString("  %1  %2% of it, %3 s of processor time").arg(hour.tasks[l[i].second].name, -20).arg(qRound(all_ > 0 ? l[i].first / all_ * 100 : 0), 3).arg(qRound(l[i].first)));
        QString gpu;
        double g = 0.15;
        for (const auto& t : snap.tasks) if (t.gpu > g) g = t.gpu, gpu = t.name;
        if (!gpu.isEmpty()) note(QString("  the graphics card: %1 keeps %2 of it busy now").arg(gpu, pc(g)));
        if (!l.isEmpty() && task(l[0].second)) showTask(l[0].second);
    }

    // ---------------------------------------------------------------- NOX and the local models
    void tellNox(const QJsonObject& o) {
        if (ctx.nox.isEmpty()) { note("NOX is not installed"); return; }
        QTemporaryFile f(QDir(qEnvironmentVariable("XDG_RUNTIME_DIR", QDir::tempPath())).filePath("sysadmin-nox-XXXXXX"));
        f.setAutoRemove(false);
        if (!f.open()) return;
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact)), f.close();
        QProcess::startDetached("sh", {"-c", "\"$1\" --take <\"$2\" >/dev/null 2>&1 & sleep 3; rm -f \"$2\"", "sh", ctx.nox, f.fileName()});
        note("told NOX");
    }
    void askNox() {
        if (!Desktop::ours) return handView();
        desktop.call({"nox", "offered", "sysadmin"}, [this](bool ok, const QString& say) {        // Settings → NOX: "in SYSADMIN"
            if (ok && say == "true") handView(); else note(ok ? "asking NOX from here is switched off in the settings (Apps, NOX): nothing was sent" : "the desktop did not answer whether NOX may be asked from here: nothing was sent");
        });
    }
    void handView() {
        QStringList s{"SYSADMIN, " + all[cat].label + " / " + view().label};
        if (const Line* l = table->now()) s << "Selected: " + l->cells.join("  |  ") << words->text();
        if (view().key == "overview") s << page->visibleText();       // drawn with moves of the cursor: as it stands on the screen
        else if (view().text) s << plain(QString::fromUtf8(shown));
        else if (view().key == "diag") s << diag->words();
        else { QStringList h; for (const auto& c : table->cols) h << c.t; s << h.join("  |  "); for (int i = 0; i < table->lines.size() && i < 40; ++i) s << table->lines[i].cells.join("  |  "); }
        s << "" << "The terminal says:" << log->visibleText();
        tellNox({{"attach", QJsonArray{QJsonObject{{"name", "SYSADMIN " + view().label.toLower()}, {"text", s.join('\n')}}}}});
    }
    void download(const QString& repo, const QString& file) {       // into a .part file, whole only when it is; asked again, it goes on from there
        static const QRegularExpression okRepo("^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$"), okName("^[A-Za-z0-9._-]+\\.gguf$");
        if (repo.isEmpty()) { if (QProcess* p = jobs.take(file)) p->disconnect(), p->terminate(), p->waitForFinished(1500), p->deleteLater(), note("stopped; DOWNLOAD goes on from there"); reload(false); return; }
        const QString name = file.section('/', -1), dir = qEnvironmentVariable("SYSADMIN_MODELS", QDir::homePath() + "/models"), dest = dir + "/" + name;
        if (!okRepo.match(repo).hasMatch() || !okName.match(name).hasMatch() || file.contains("..") || jobs.contains(dest)) return;
        QDir().mkpath(dir);
        auto* p = jobs[dest] = new QProcess(this);
        connect(p, &QProcess::finished, this, [this, p, dest, name](int code) { if (code == 0) ::rename(QFile::encodeName(dest + ".part").constData(), QFile::encodeName(dest).constData()); note(name + (code ? ": the download stopped, DOWNLOAD goes on from there" : ": downloaded")); jobs.remove(dest); p->deleteLater(); reload(false); });
        QStringList path;
        for (const QString& s : file.split('/')) path << QString::fromLatin1(QUrl::toPercentEncoding(s));
        p->start("curl", {"-fsSL", "--retry", "3", "--retry-delay", "2", "-C", "-", "-o", dest + ".part", qEnvironmentVariable("ZORIA_HF_BASE", "https://huggingface.co") + "/" + repo + "/resolve/main/" + path.join('/') + "?download=true"});
        note("downloading " + name + " into " + QString(dir).replace(QDir::homePath(), "~"));
        goTo("aimodels");
    }
public:
    // ---- how the picked model starts. What is set is the service's (llama.hpp), so every program that speaks to its
    // address gets it; NOX is only told where that is.
    llama::Now service;
    QList<llama::Card> cards;                                       // with what our own service holds counted as free: it gives that back
    QHash<QString, llama::Choice> edits;                            // set and not kept, by the file
    QHash<QString, llama::Need> needs;
    bool cardsAsked = false;

    llama::Init init() const { return llama::init(); }
    QMap<QString, QString> written() const { return llama::readVars(llama::readAll(llama::envPath())); }
    bool serves(const QString& path) const { return service.runs() && written().value("LLAMA_ARG_MODEL") == path; }
    const llama::Need& needOf(const QString& path) { auto it = needs.find(path); if (it == needs.end()) it = needs.insert(path, llama::need(path)); return *it; }
    llama::Choice choiceFor(const QString& path) {
        llama::Choice c;
        if (edits.contains(path)) return edits[path];
        if (llama::keptFor(path, c)) return c;
        if (written().value("LLAMA_ARG_MODEL") == path) return llama::choiceOf(written(), llama::idleWritten(init()));
        return llama::proposal(needOf(path), cards);
    }
    void askService() { aside(llama::asking(init()), [this](const QString& s) { const llama::Now n = llama::now(s); const bool other = n.state != service.state || n.pid != service.pid || n.atLogin != service.atLogin; service = n; if (other && view().key == "aimodels") showHow(), tell(), act(); }); }
    void askCards() {                                               // asking wakes a sleeping card, so only when the view opens, by hand, and when the service changed
        const QString program = llama::program();
        if (program.isEmpty()) { cards.clear(), cardsAsked = true, showHow(); return; }
        aside(q(program) + " --list-devices 2>&1; echo '#HELD'; " + llama::asksHeld() + "; echo '#NOW'; " + llama::asking(init()), [this](const QString& s) {
            service = llama::now(s.section("#NOW\n", 1));
            cards = llama::cards(s.section("#HELD", 0, 0));
            const double nv = llama::heldNvidia(s.section("#HELD\n", 1).section("#NOW", 0, 0), service.pid), drm = service.pid > 0 ? llama::heldDrm(service.pid) : 0;
            for (llama::Card& d : cards) d.free = std::min(d.total, d.free + (d.nvidia ? nv : drm));
            cardsAsked = true, showHow(), tell(), act();
        });
    }
    void fitShelf() { shelf->setMaximumHeight(how->height()), shelf->setMinimumHeight(std::min(how->height(), px(80))); }
    int freePort(int from) const { const auto open_ = vitals::ports(snap); for (int p = from; p < from + 100; ++p) if (std::none_of(open_.begin(), open_.end(), [p](const vitals::Port& x) { return x.port == p; })) return p; return from; }
    QString taken(int port) const {                                 // who else holds the address
        for (const vitals::Port& p : vitals::ports(snap)) if (p.port == port && p.proto.startsWith("tcp") && (service.pid <= 0 || p.pid != service.pid)) return p.who.isEmpty() ? QString("another program") : p.who + (p.pid > 0 ? QString(" (%1)").arg(p.pid) : QString());
        return {};
    }
    void showHow() {
        const Line* l = view().key == "aimodels" ? table->now() : nullptr;
        const QString path = l && l->d["partial"].isEmpty() ? l->d["path"] : QString();
        if (path.isEmpty()) { how->model.clear(), shelf->hide(); return; }
        how->model = path, how->program = llama::program(), how->need = needOf(path), how->cards = cards, how->asked = cardsAsked, how->now = service, how->served = serves(path);
        how->was = llama::choiceOf(written(), llama::idleWritten(init()));
        const llama::Choice c = choiceFor(path);
        const QString who = taken(c.port);
        how->warn = how->program.isEmpty() ? "No llama-server is here yet: LLAMA SETUP installs one." : !who.isEmpty() ? QString("Port %1 is held by %2. Stop it in AI SERVERS, or take another: %3 is free.").arg(c.port).arg(who).arg(freePort(c.port + 1)) : QString();
        how->show(c), fitShelf(), shelf->show();
    }
    bool modelCan(const QString& what, const QString& path) {
        const bool on = serves(path);
        if (what == "start") return !on && !llama::program().isEmpty();
        if (what == "restart") return on;
        if (what == "stop") return service.runs();
        if (what == "partial" || what == "whole") { const Line* l = table->now(); return (l && !l->d["partial"].isEmpty()) == (what == "partial"); }
        if (what == "back") return edits.contains(path);
        return true;
    }
    bool writeModel(const QString& path) {                          // the service's files; what somebody wrote there by hand is kept beside them once
        if (how->model != path || how->program.isEmpty()) return false;
        const QString env = llama::envPath(), was = llama::readAll(env);
        if (!was.isEmpty() && !was.contains("SYSADMIN") && !QFileInfo::exists(env + ".before")) QFile::copy(env, env + ".before");
        const QString wrong = llama::write(init(), how->program, path, how->c, llama::vars(path, how->c, how->need, how->chosen()));
        if (!wrong.isEmpty()) note(wrong);
        return wrong.isEmpty();
    }
    void model(const QString& what, const QString& path) {
        auto then = [this](int) { askCards(); if (view().key == "aimodels") reload(false); };
        if (what == "keep") { llama::keep(path, how->c); edits.remove(path); note(QFileInfo(path).completeBaseName() + " starts like this from now on"); showHow(), act(); return; }
        if (what == "back") { edits.remove(path), showHow(), act(); return; }
        if (what == "stop") { runInLog(llama::stopCommand(init()), then); return; }
        if (what == "disable") { runInLog(llama::atLoginCommand(init(), false), then); return; }
        if (what == "start" || what == "restart") if (const QString who = taken(how->c.port); !who.isEmpty()) { note(QString("not started: port %1 is held by %2").arg(how->c.port).arg(who)); return; }
        if (!writeModel(path)) return;
        note("written to " + llama::envPath().replace(QDir::homePath(), "~"));
        if (what == "enable") { runInLog(llama::atLoginCommand(init(), true), then); return; }
        runInLog(llama::startCommand(init(), how->program, how->c), then);
        if (!ctx.nox.isEmpty()) tellNox({{"set", QJsonObject{{"server", "http://127.0.0.1:" + QString::number(how->c.port)}, {"serverArgs", how->args()}, {"modelFile", path}}}});
    }
    void useBuild(QString path) {
        if (path.startsWith("~/")) path = QDir::homePath() + path.mid(1);
        if (!path.isEmpty() && (!QFileInfo(path).isFile() || !QFileInfo(path).isExecutable())) { note(path + " is not a program that can be run"); return; }
        llama::kept().setValue("program", path.isEmpty() ? path : QFileInfo(path).absoluteFilePath()), llama::kept().sync();
        note(path.isEmpty() ? QString("the system's llama-server is used") : path + " is used from the next start");
        cards.clear(), cardsAsked = false, reload(false), act();
    }
};

}  // namespace ui
