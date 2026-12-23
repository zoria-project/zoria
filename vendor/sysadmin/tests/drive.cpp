// drive.cpp — SYSADMIN's window used as a hand uses it: keys and mouse, with no screen (QT_QPA_PLATFORM=offscreen).
//   drive [SHOTS]     pictures of the window go into the folder SHOTS
// Nothing on the machine is changed: what is ended are this test's own sleeping children, and of the sections' commands
// only ones that look are run, none as root. The rest is checked as words, never given to a shell.
#define SYSADMIN_DRIVE
#include <QtTest/QTest>

#include "../src/sysadmin.cpp"

using ui::Line, ui::Window;
static int bad = 0;
static QString shots;
static void ok(bool good, const QString& what) { printf("%s %s\n", good ? "ok  " : "FAIL", qPrintable(what)); fflush(stdout); if (!good) ++bad; }
static bool until(std::function<bool()> f, int ms = 8000) { return QTest::qWaitFor(f, ms); }
static void shot(Window& w, const char* name) { if (!shots.isEmpty()) { QTest::qWait(80); w.grab().save(shots + "/" + name + ".png"); } }
static QWidget* front(Window& w) { return QApplication::focusWidget() ? QApplication::focusWidget() : &w; }
static void key(Window& w, int k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(front(w), Qt::Key(k), m); QTest::qWait(20); }
static QString label(const Window& w) { return w.crumb->text(); }
static int buttonsOf(const Window& w, bool row) { int n = 0; for (const auto& s : w.does) n += s.row == row; return n; }
static ui::Btn* button(const Window& w, const QString& s) { static ui::Btn none(""); const int i = w.find(s); return i < 0 ? &none : w.does[i].b; }

static void grouping() {                                            // the same told as tasks, from a made-up machine
    using namespace procs;
    Snapshot s;
    auto add = [&](int pid, int ppid, uint uid, const char* comm, const QString& cg, char state = 'S') { Proc p; p.pid = pid, p.ppid = ppid, p.uid = uid, p.comm = comm, p.cg = cg, p.state = state, p.start = pid, p.mem = 1000 * pid; s.procs[pid] = p; };
    const QString sess = "/user.slice/user-1000.slice/session-2.scope", user = "/user.slice/user-1000.slice/user@1000.service", ed = user + "/app.slice/app-org.x.Editor-300.scope";
    add(1, 0, 0, "systemd", "/init.scope"), add(2, 0, 0, "kthreadd", ""), add(3, 2, 0, "kworker/0:1", ""), add(50, 1, 0, "sshd", "/system.slice/sshd.service"), add(60, 1, 0, "mydaemon", "/system.slice/mydaemon.service");
    add(100, 1, 1000, "systemd", user), add(110, 1, 0, "sddm-helper", sess), add(111, 110, 1000, "wayfire", sess), add(112, 111, 1000, "qs", sess);
    add(200, 112, 1000, "browser", sess), add(201, 200, 1000, "browser", sess), add(202, 201, 1000, "page", sess);      // started by the shell
    add(300, 1, 1000, "editor", ed), add(301, 1, 1000, "lsp", ed);                                                      // re-parented, same scope
    add(400, 100, 1000, "watcher", user + "/app.slice/my-watch.service", 'T');
    add(500, 300, 1000, "wayfire", ed), add(501, 500, 1000, "tested", ed);                                              // a compositor tested inside a program
    s.windows = {{"1", "org.browser", "News", 200}, {"2", "org.x.Editor", "a.txt", 300}, {"3", "org.x.Editor", "b.txt", 300}};
    const QList<Task> t = group(s, 1000);
    auto of = [&](int pid) -> const Task& { for (const Task& x : t) if (x.pids.contains(pid)) return x; static Task none; return none; };
    int all = 0;
    for (const Task& x : t) all += int(x.pids.size());
    ok(all == s.procs.size(), QString("every process is in one task and only one (%1 of %2)").arg(all).arg(s.procs.size()));
    ok(of(200).key == of(202).key && of(200).section == 0 && of(200).pids.size() == 3 && !of(200).guarded, "a program started by the shell is its own task with all it started, not the shell's");
    ok(of(301).key == of(300).key && of(300).windows.size() == 2, "a helper given away to the first process stays with its program");
    ok(of(501).key == of(300).key && !of(300).guarded, "a compositor tested inside a program is that program's, and does not guard it");
    ok(of(111).guarded && of(112).guarded && of(100).guarded && of(1).guarded && of(3).guarded, "the compositor, the shell, systemd and the kernel are guarded");
    ok(of(400).section == 1 && of(400).state == 'T' && of(400).unit == "my-watch.service", "your own service is in the background, and paused");
    ok(of(60).section == 2 && !of(60).mine && of(60).name == "mydaemon", "a system service is the system's");
}
static void readers() {
    using namespace procs;
    ok(addrOf("0100007F") == "127.0.0.1" && addrOf("00000000000000000000000001000000") == "::1" && addrOf("0000000000000000FFFF00000100007F") == "127.0.0.1", "addresses of /proc/net are read the right way round");
    Proc p;
    ok(parseStat("42 (a) b (c) S 7 42 42 0 -1 0 0 0 0 0 30 12 0 0 20 0 1 0 999 0 0", p) && p.comm == "a) b (c" && p.ppid == 7 && p.ticks == 42 && p.start == 999, "a process name with brackets in it is read whole");
    ok(cats::bytes(1023) == "1023B" && cats::bytes(1536) == "1.5K" && cats::bytes(1023.9 * 1048576) == "1.0G", "sizes never take four digits");
    ok(cats::splitNm("My\\:Wifi:802-11-wireless:wlan0:activated") == QStringList({"My:Wifi", "802-11-wireless", "wlan0", "activated"}), "a colon in a network's name is not a separator");
    ok(cats::q("a'b; ls") == "'a'\\''b; ls'", "a quote in a name cannot end the quoting");
    ok(Window::forLog("pkexec a; true && pkexec b | cat; echo xpkexec") == "sudo a; true && sudo b | cat; echo xpkexec", "pkexec becomes sudo where a password can be typed");
    // turning a login entry off writes a copy of yours; the system's file stays as it was
    QTemporaryDir d;
    QDir().mkpath(d.path() + "/etc/autostart");
    const QString sys = d.path() + "/etc/autostart/x.desktop";
    { QFile f(sys); if (f.open(QIODevice::WriteOnly)) f.write("[Desktop Entry]\nName=X\nExec=/usr/bin/x --bg\n\n[Desktop Action a]\nName=A\n"); }
    qputenv("XDG_CONFIG_DIRS", (d.path() + "/etc").toUtf8());
    const QByteArray was = slurp(sys);
    auto one = [&] { for (const auto& s : vitals::autostart()) if (s.name == "X") return s; return vitals::Start{}; };
    ok(one().on && !one().mine, "a login entry of the system starts");
    ok(vitals::setAutostart(one(), false) && !one().on && one().mine && slurp(sys) == was, "turned off: in a copy of yours, the system's file as it was");
    ok(slurp(one().file).contains("Hidden=true\n[Desktop Action a]"), "the key stands in the entry's own part");
    ok(vitals::setAutostart(one(), true) && one().on && slurp(one().file).count("Hidden=") == 1, "and on again, with one key and not two");
    qunsetenv("XDG_CONFIG_DIRS");
}
static void commands(Window& w) {                                   // as words only: read by sh -n, which runs nothing
    int n = 0, all = 0, odd = 0;
    QStringList unsafe;
    static const QRegularExpression ruin("\\b(rm -f|rmi|delete|undefine|mkfs|userdel|groupdel|umount|poweroff|reboot|prune|destroy|modprobe -r|kill|mask|disable|volume rm|network rm|snapshot-revert|rollback)\\b");
    QString script;
    for (const auto& c : w.all) for (const auto& v : c.views) for (const auto& a : v.row + v.global) {
        ++all;
        if (!a.cmd) continue;
        const QString s = a.cmd({{"unit", "x'; oops; '"}, {"name", "x'; oops; '"}, {"id", "7"}, {"num", "7"}, {"path", "/dev/x"}, {"target", "/x"}, {"disk", "/dev/x"}, {"pid", "7"}}, "v'; oops; '");
        ++n;
        script += "if false; then\n" + s + "\nfi\n";
        if (QString(s).replace("'\\''", "").contains("; oops; ") && !s.contains("'\\''; oops; '\\''")) ++odd;
        if (ruin.match(s).hasMatch() && !a.confirm && !a.danger && a.input.isEmpty() && a.label != "UNMASK" && !s.contains("--disable")) unsafe << v.key + "/" + a.label;
    }
    QProcess sh;
    sh.start("sh", {"-n"});
    sh.write(script.toUtf8()), sh.closeWriteChannel(), sh.waitForFinished();
    if (sh.exitCode()) printf("     %s\n", sh.readAllStandardError().constData());
    ok(n > 200 && !odd && sh.exitCode() == 0, QString("all %1 commands of %2 actions are good shell, with a quote in every name").arg(n).arg(all));
    ok(unsafe.isEmpty(), "whatever takes something away asks first " + unsafe.join(", "));
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    shots = app.arguments().value(1);
    if (!shots.isEmpty()) QDir().mkpath(shots);
    readers(), grouping();

    // three sleeping children of this test, under a name nobody else has
    QTemporaryDir bin;
    const QString name = QString("sa%1").arg(QCoreApplication::applicationPid()), prog = bin.path() + "/" + name;        // two of these tests may run at once
    QFile::copy(QStandardPaths::findExecutable("sleep"), prog);
    QList<QProcess*> kids;
    for (int i = 0; i < 3; ++i) { auto* p = new QProcess(&app); p->start(prog, {QString::number(900 + i)}); p->waitForStarted(); kids << p; }

#ifdef SYSADMIN_ZORIA                                               // a desktop that answers from a file, and a NOX that keeps what it is given
    auto script = [&](const QString& n, const QString& text) { QFile f(bin.path() + "/" + n); f.open(QIODevice::WriteOnly); f.write(text.toUtf8()); f.close(); f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); };
    script("qs", "#!/bin/sh\ncase \"$*\" in *offered*) cat '" + bin.path() + "/say' ;; *noxDownloadDir*) echo '\"~/elsewhere\"' ;; esac\n");
    script("fakenox", "#!/bin/sh\ncat > '" + bin.path() + "/given'\n");
    qputenv("PATH", (bin.path() + ":" + qEnvironmentVariable("PATH")).toUtf8()), qputenv("ZORIA_SHELL_ROOT", bin.path().toUtf8()), qunsetenv("SYSADMIN_MODELS");
#endif
    // the desktop's framed fetch, with made-up facts, only ever in a home made for this test
    const QString cache = QDir::homePath() + "/.cache/zoria";
    const bool framed = QDir::homePath().startsWith("/tmp/sa") && !QStandardPaths::findExecutable("fastfetch").isEmpty() && !QFile::exists(cache + "/fetch-frame.jsonc");
    if (framed) {
        QDir().mkpath(cache);
        auto put = [&](const QString& n, const QString& t) { QFile f(cache + "/" + n); f.open(QIODevice::WriteOnly); f.write(t.toUtf8()); };
        put("logo.txt", "OOOOOOOOOOOOOLOGO\nOOOOOOOOOOOOOLOGO\nOOOOOOOOOOOOOLOGO\nOOOOOOOOOOOOOLOGO\n");
        const QString text = R"({"type":"custom","format":"%1"},)", fact = R"({"type":"custom","format":"\u001b8\u001b[%1A\u001b[9C%2\u001b8"},)";
        QString all = QString(R"({"logo":{"type":"command-raw","source":"cat '%1/logo.txt'","padding":{"top":0,"right":3}},"display":{"separator":"","disableLinewrap":true},"modules":[)").arg(cache);
        for (const char* l : {"+----------------------------+", "| Host                       |", "| Shell                      |", "+----------------------------+", " ", "\\u001b[2A\\u001b7"}) all += text.arg(l);
        put("fetch-frame.jsonc", "// 50 30\n" + all + fact.arg(2).arg("hare") + fact.arg(1).arg("gate") + R"({"type":"custom","format":"\u001b8"}]})");
        put("fetch.jsonc", R"({"logo":null,"modules":[{"type":"custom","format":"the plain one"}]})");
    }
    Window w;
    w.resize(1600, 980);
    w.show();
    w.activateWindow();
    ok(until([&] { return w.table->hasFocus() || w.hasFocus(); }, 3000), "the keys work as soon as the window opens");
    ok(until([&] { return w.log->visibleText().startsWith("Every action runs here"); }, 3000), "the LOG says what it is for");
    ok(w.all.size() == 9 && label(w).contains("OVERVIEW"), "nine sections, and it opens on the first");
    commands(w);
    ok(Window::ownName("Term zoria-sysad |") == "Term SYSADMIN |", "as a terminal it is called by its name");
    if (framed) {
        auto has = [&](const QString& t) { return until([&] { return w.page->visibleText().contains(t); }); };
        ok(has("LOGO   | Host   hare                |") && has("LOGO   | Shell  gate                |"), "OVERVIEW draws the desktop's framed fetch, each fact in its place");
        shot(w, "framed");
        // the steps down, each at the smallest width or height it takes
        const int full = w.normal, less = (full * 8 + 9) / 10, least = std::max(8, (full * 7 + 9) / 10);
        auto cell = [&](int h) { QFont f(ui::ink.mono); f.setPixelSize(h); const QFontMetrics m(f); return QSize(m.horizontalAdvance('M'), m.height() + 1); };
        auto high = [&](int h) { const int w0 = cell(h).width(); while (h < full && cell(h + 1).width() == w0) ++h; return h; };      // letters a pixel higher may be just as wide: then those
        auto size = [&](int cols, int h, int tall) { w.page->setFixedSize(cols * cell(h).width() + 24, tall); };
        auto is = [&](bool logo, int h) { return until([&] { const QString t = w.page->visibleText(); return t.contains("| Host   hare                |") && t.contains("| Shell  gate                |") && t.contains("LOGO") == logo && w.page->letters() == h; }); };
        const bool steps = 50 * cell(full).width() > 50 * cell(less).width() && 50 * cell(less).width() > 30 * cell(full).width() && cell(full).width() > cell(least).width();
        ok(steps && full == w.log->letters(), QString("the letters can shrink: %1, %2, %3").arg(full).arg(less).arg(least));
        size(50, full, 400);
        ok(is(true, full), "just wide enough: with the logo, in letters as everywhere");
        size(50, less, 400);
        ok(is(true, high(less)) && high(less) < full, "narrower: the same in smaller letters");
        ok(w.log->letters() == full && w.shell->letters() == full, "the LOG and the SHELL keep theirs");
        w.goTo("map");
        ok(w.page->letters() == full, "and so does another view of text");
        w.goTo("overview");
        ok(is(true, high(less)), "back in the overview they are small again");
        size(30, full, 400);
        ok(is(false, full), "narrower yet: without the logo, in letters as everywhere");
        size(30, least, 400);
        ok(is(false, high(least)) && high(least) < full, QString("then that in smaller letters, %1").arg(high(least)));
        w.page->setFixedSize(30 * cell(least).width() + 23, 400);
        ok(has("the plain one") && w.page->letters() == full, "one pixel less: the plain one, in letters as everywhere");
        size(60, full, 7 * cell(less).height() + 10);
        ok(is(true, less), "wide but low: smaller letters too");
        size(60, full, 7 * cell(least).height() + 9);
        ok(has("the plain one"), "too low for the smallest: the plain one");

        // a logo higher than the frame: without it the frame has a file of its own, no higher than itself
        const QString fw = cache + "/fetch-frame.jsonc", fb = cache + "/fetch-bare.jsonc";
        auto get = [](const QString& n) { QFile f(n); f.open(QIODevice::ReadOnly); return f.readAll(); };
        auto set = [](const QString& n, const QByteArray& b) { QFile f(n); f.open(QIODevice::WriteOnly); f.write(b); };
        const QByteArray usual = get(fw), blank = R"({"type":"custom","format":" "},)";
        set(fw, QByteArray(usual).replace("\"modules\":[", "\"modules\":[" + blank + blank));
        size(30, full, 7 * cell(least).height() + 10);
        ok(has("the plain one"), "a frame made as high as its logo is too high for a low window");
        QByteArray own = QByteArray(usual).replace("// 50 30", "// 30 30");
        own.replace(own.indexOf("{\"logo\":"), own.indexOf("\"display\"") - own.indexOf("{\"logo\":"), "{\"logo\":null,");
        set(fb, own);
        size(30, full, 7 * cell(full).height() + 10);
        ok(is(false, full), "with a file of its own it fits there, in letters as everywhere");
        size(50, full, 400);
        ok(is(true, full), "and where there is room the logo is there");
        QFile::remove(fb), set(fw, usual);
        size(20, full, 400), has("the plain one");                      // so that the next one is asked for anew

        // dragged slowly there and back, with rests in between
        size(60, full, 400);
        ok(is(true, full), "with room again, the whole one");
        const QString was = w.page->visibleText();
        const int far = 60 * cell(full).width() + 24, near = 28 * cell(least).width() + 24, asked = w.fetches;
        for (int by : {-9, 9})
            for (int n = 0, x = by < 0 ? far : near; by < 0 ? x > near : x < far; x += by, ++n) w.page->setFixedSize(x, 400), QTest::qWait(n % 8 ? 12 : 200);
        size(60, full, 400);
        ok(is(true, full) && until([&] { return w.page->visibleText() == was; }), "dragged to nothing and back, it is as it was");
        QTest::qWait(700);
        const int rest = w.fetches, drawn = w.drawings;
        QTest::qWait(1000);
        ok(w.fetches == rest && w.drawings == drawn && rest - asked <= 12, QString("it settles: fastfetch was asked %1 times on the way, and no more").arg(rest - asked));

        // another preset while the window is open: its look, and its own frame
        size(50, less, 400), is(true, high(less));
        const QString look = QDir::homePath() + "/.local/state/zoria/app-theme.json";
        QFile lookFile(look);
        const QByteArray before = lookFile.open(QIODevice::ReadOnly) ? lookFile.readAll() : QByteArray();
        lookFile.close();
        QFile frame(cache + "/fetch-frame.jsonc");
        frame.open(QIODevice::ReadOnly);
        const QByteArray other = frame.readAll().replace("hare", "crow");
        frame.close(), frame.open(QIODevice::WriteOnly), frame.write(other), frame.close();
        QJsonObject o = QJsonDocument::fromJson(before).object();
        const QString ground = ui::ink.bg.name() == "#102030" ? "#203040" : "#102030";
        o["bg"] = ground;
        auto wear = [&](const QByteArray& b) { QFile f(look); f.open(QIODevice::WriteOnly); f.write(b); };
        wear(QJsonDocument(o).toJson());
        ok(until([&] { return ui::ink.bg.name() == ground; }), "a preset picked while the window is open is worn at once");
        ok(has("| Host   crow                |") && w.page->visibleText().contains("LOGO") && w.page->letters() == high(less), "and its own frame comes with it, in the letters that fit");
        if (before.isEmpty()) QFile::remove(look); else wear(before);
        until([&] { return ui::ink.bg.name() != ground; });
        QFile::remove(cache + "/fetch-frame.jsonc"), QFile::remove(cache + "/fetch.jsonc");
        w.page->setMinimumSize(0, 0), w.page->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        w.reload(true);
        ok(until([&] { return !w.page->visibleText().contains("crow"); }) && w.page->letters() == w.normal, "without the desktop's files, fastfetch's own");
    }
    ok(until([&] { return w.page->visibleText().size() > 40; }), "the overview has something to say");
    QTest::qWait(1200);
    shot(w, "overview");
    if (const QString bash = QStandardPaths::findExecutable("bash"); !bash.isEmpty() && !QStandardPaths::findExecutable("fastfetch").isEmpty()) {
        QProcess p;                                                 // started as the window starts it: from this program, through sh
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        e.insert("SHELL", bash), p.setProcessEnvironment(e);
        p.start("sh", {"-c", w.all[0].views[0].query()}), p.waitForFinished(9000);
        const QString said = QString::fromUtf8(p.readAllStandardOutput()).remove(QRegularExpression("\x1b\\[[0-9;?]*[A-Za-z]"));
        ok(said.contains(QRegularExpression("[Ss]hell.*bash")) && !said.contains(QRegularExpression("[Ss]hell.*(drive|sysadmin)")), "OVERVIEW names your shell, not this program");
    }

    // ---- tasks
    key(w, Qt::Key_3);
    ok(label(w).contains("PROCESSES / TASKS") && w.table->lines.size() > 5, "3 goes to the tasks, and they are there at once");
    QTest::qWait(shots.isEmpty() ? 3300 : 9000);
    ok(!w.table->now() && !button(w, "END NOW")->isEnabled(), "nothing is picked, so nothing can be ended");
    key(w, Qt::Key_Down);
    ok(w.table->now(), "the arrow picks the first task");
    const QString first = w.table->picked;
    key(w, Qt::Key_Down), key(w, Qt::Key_Up);
    ok(w.table->picked == first, "down and up come back to it");
    key(w, Qt::Key_Right);
    ok(w.table->now() && w.table->now()->open && w.table->lines[w.table->at(first) + 1].depth == 1, "right opens it to its processes");
    shot(w, "tasks");
    key(w, Qt::Key_Left);
    ok(w.table->now() && !w.table->now()->open, "left folds it");
    int guarded = 0;
    for (const Line& l : QList<Line>(w.table->lines)) if (l.d.value("guarded") == "1") { ++guarded; w.table->pick(w.table->at(l.id)); if (button(w, "END NOW")->isEnabled() || button(w, "CLOSE")->isEnabled() || button(w, "PAUSE")->isEnabled()) guarded = -99; }
    ok(guarded > 0, QString("nothing your session stands on can be ended or paused (%1 tasks)").arg(guarded));

    // ---- every process: this test's own three children
    w.goTo("every");
    key(w, Qt::Key_F, Qt::ControlModifier);
    ok(w.filter->hasFocus(), "^F goes to the filter");
    QTest::keyClicks(w.filter, name);
    until([&] { return w.table->lines.size() == 3; });
    ok(w.table->lines.size() == 3, QString("the filter leaves the three (%1)").arg(w.table->lines.size()));
    key(w, Qt::Key_Return);
    ok(w.table->hasFocus() && w.table->now(), "Enter goes back to the list");
    const auto pid = [&] { return w.table->now() ? w.table->now()->d["pid"].toInt() : 0; };
    const auto runs = [&](int p) { for (auto* k : kids) if (k->processId() == p) return k->state() == QProcess::Running; return false; };
    const int one = pid();
    ok(runs(one), "and the picked one is the test's own");
    if (w.table->lines.size() != 3 || !runs(one)) { printf("stopping here: what is picked is not this test's\n"); return 1; }
    key(w, Qt::Key_F2);
    ok(button(w, "END NOW")->asked && runs(one), "F2 asks first");
    key(w, Qt::Key_Down);
    const int two = pid();
    key(w, Qt::Key_F2);
    QTest::qWait(300);
    ok(two != one && runs(one) && runs(two), "asked about one, answered on another: neither is ended");
    w.table->sortCol = 0, w.table->sortDown = !w.table->sortDown, w.lay();      // turned upside down between the question and the answer
    ok(pid() == two, "sorted anew, the same process is picked");
    key(w, Qt::Key_F2);
    ok(until([&] { return !runs(two); }, 3000) && runs(one), "answered on the same one: it is ended, and no other");
    until([&] { return w.table->lines.size() == 2; }, 5000);
    ok(w.table->picked.isEmpty(), "it has left the list, and nothing else is picked in its place");
    key(w, Qt::Key_Down);
    const int three = pid();
    ok(runs(three), "the arrow goes on from there");
    const auto stat = [&] { return procs::slurp(QString("/proc/%1/stat").arg(three)); };
    w.press(w.find("PAUSE"));
    ok(until([&] { return stat().contains(") T "); }, 2000), "PAUSE stops it");
    until([&] { return w.find("RESUME") >= 0; }, 5000);
    ok(w.find("RESUME") >= 0 && w.find("PAUSE") < 0, "and the button says RESUME");
    shot(w, "every");
    w.press(w.find("RESUME"));
    ok(until([&] { return stat().contains(") S "); }, 2000), "RESUME lets it go on");

    // ---- the LOG
    until([&] { return w.find("PAUSE") >= 0; }, 5000);
    w.press(w.find("DETAILS"));
    ok(until([&] { return w.log->visibleText().contains("[exit 0]"); }), "an action's command and its answer are seen in the LOG");
    ok(w.log->visibleText().contains("❯ ps -ww -o pid") && w.log->visibleText().remove(QChar(10)).contains(name), "the command as given, and what it said");
    w.runInLog("exit 3");
    ok(until([&] { return w.lastExit == 3; }) && w.log->visibleText().contains("[exit 3]"), "a failure says its number, and the LOG lives on");
    w.runInLog("sleep 30"), w.runInLog("echo after");
    until([&] { return w.log->visibleText().contains("❯ sleep 30"); });
    QTest::qWait(500);
    w.log->send("\x03");
    ok(until([&] { return w.log->visibleText().contains("\nafter"); }, 6000), "^C ends the command that runs, and the next one goes on");
    if (bad) printf("%s\n", qPrintable(w.log->visibleText()));
    until([&] { return w.stateNow()["busy"].toInt() == 0; }, 5000);
    w.log->send("\x03");
    QTest::qWait(400);
    w.runInLog("echo still");
    ok(until([&] { return w.log->visibleText().contains("\nstill"); }, 4000), "^C with nothing running does no harm");
    until([&] { return w.stateNow()["busy"].toInt() == 0; }, 5000);

    // ---- a row's words, asked and called off
    key(w, Qt::Key_Escape);
    key(w, Qt::Key_9);
    ok(label(w).contains("HARDWARE"), "9 goes to the hardware");
    w.goTo("filesystems");
    until([&] { return w.table->lines.size() > 0; });
    ok(w.table->lines.size() > 0, QString("the file systems are read (%1)").arg(w.table->lines.size()));
    const int before = int(w.said.size());
    w.table->pick(0);
    w.press(w.find("UNMOUNT"));
    ok(button(w, "UNMOUNT")->asked && w.said.size() == before, "UNMOUNT only asks");
    key(w, Qt::Key_Escape);
    ok(!button(w, "UNMOUNT")->asked && w.isVisible(), "Esc takes the question back, the window stays");
    w.goTo("devices");
    until([&] { return w.table->lines.size() > 0; });
    w.table->pick(0);
    w.press(w.find("FORMAT…"));
    ok(w.answer->hasFocus(), "FORMAT… asks for words");
    QTest::keyClicks(w.answer, "ext4"), key(w, Qt::Key_Return);
    ok(w.question->text().startsWith("ENTER AGAIN") && w.said.size() == before, "and once more after them");
    shot(w, "asking");
    key(w, Qt::Key_Escape);
    ok(!w.answer->isVisible() && w.said.size() == before && w.table->hasFocus(), "Esc: nothing was given to the shell");

    // ---- all the views, one after another
    int read = 0;
    QStringList none;
    for (int c = 0; c < w.all.size(); ++c) for (int v = 0; v < w.all[c].views.size(); ++v) {
        const cats::View& x = w.all[c].views[v];
        if (!w.there(x) || QStringList{"aiget", "aifiles", "packages", "trace"}.contains(x.key)) continue;      // these ask the network
        w.select(c, v);
        until([&] { return !w.loading; }, 9000);
        QTest::qWait(30);
        ++read;
        if (&w.view() != &x || (w.all[c].views.size() > 1 && !label(w).endsWith(x.label))) none << x.key + " (another view came up)";
        if (x.key == "diag" ? !w.diag->isVisible() || w.diag->shown.size() < 3 || !w.diag->words().contains("memory: ") || !w.table->isHidden() : x.text ? w.page->visibleText().size() < 10 : w.table->lines.isEmpty() && w.table->empty.isEmpty()) none << x.key;
        if (x.rootQuery && (w.table->lines.size() || !w.table->empty.contains("^R"))) none << x.key + " (read without being asked)";
        if (QStringList{"service", "tree", "byuser", "atlogin", "hour", "sockets", "diag", "power", "map", "containers"}.contains(x.key)) { if (x.key == "diag" && !shots.isEmpty()) QTest::qWait(2500); if (!w.table->lines.isEmpty()) w.table->pick(w.table->lines[0].head ? 1 : 0); shot(w, x.key.toUtf8()); }
    }
    ok(read > 30 && none.isEmpty(), QString("%1 views: each shows its rows or says why there are none %2").arg(read).arg(none.join(", ")));
    w.goTo("service");
    until([&] { return w.table->lines.size() > 20; });
    ok(w.table->lines.size() > 20 && buttonsOf(w, true) == 14, "the services with their fourteen actions");
    QTest::keyClick(w.table, Qt::Key_Tab);
    ok(label(w).contains("SOCKETS"), "Tab goes to the next view");
    QTest::keyClick(w.table, Qt::Key_Backtab);
    ok(label(w).contains("SERVICES"), "Shift+Tab back");

    // ---- the terminals and the keys
    key(w, Qt::Key_S, Qt::AltModifier);
    ok(w.shell->hasFocus() && w.shell->running(), "Alt+S goes to your shell");
    QTest::qWait(400);
    QTest::keyClicks(w.shell, "echo $((40+2))x"), QTest::keyClick(w.shell, Qt::Key_Return);
    ok(until([&] { return w.shell->visibleText().contains("42x"); }), "what is typed there runs there");
    key(w, Qt::Key_P, Qt::AltModifier);
    w.runInShell("echo $((40+3))y");
    ok(w.shell->hasFocus() && until([&] { return w.shell->visibleText().contains("43y"); }), "a command handed over is typed into your shell");
    w.runInShell("sleep 20");
    ok(until([&] { return w.shell->busy(); }), "the shell knows when it is busy");
    w.runInShell("echo $((40+4))z");
    ok(until([&] { return w.log->visibleText().contains("not typed there"); }) && !w.shell->visibleText().contains("+4"), "nothing is typed into a program that runs there");
    w.shell->send("\x03");
    ok(until([&] { return !w.shell->busy(); }), "and ^C gives the shell back");
    key(w, Qt::Key_S, Qt::AltModifier);
    const QString here = label(w);
    QTest::keyClicks(w.shell, "3");
    ok(label(w) == here, "and a digit typed there is not a section");
    key(w, Qt::Key_P, Qt::AltModifier);
    ok(w.table->hasFocus(), "Alt+P comes back to the panel");
#ifdef SYSADMIN_ZORIA
    w.ctx.nox = bin.path() + "/fakenox";
    script("say", "false\n");
    w.noxBtn->click();
    ok(until([&] { return w.log->visibleText().contains("switched off"); }) && !QFile::exists(bin.path() + "/given"), "switched off in the desktop's settings: nothing goes to NOX");
    script("say", "true\n");
    w.noxBtn->click();
    ok(until([&] { return QFileInfo(bin.path() + "/given").size() > 0; }), "allowed there: the view goes to NOX");
    ok(cats::Tables::modelDir() == QDir::homePath() + "/elsewhere", "the models' folder is the one of the desktop's settings");
#endif
    w.goTo("tasks"), w.goTo("map");
    until([&] { return !w.loading; }, 9000);
    ok(label(w).endsWith("NET MAP") && !w.page->visibleText().contains("TRACE //"), "a view of text comes up by itself, not the one after it");
    // ---- a small window keeps its columns apart
    w.goTo("tasks");
    w.resize(1000, 620);
    QTest::qWait(200);
    int sum = 0;
    for (int x : w.table->widths()) sum += x;
    ok(sum <= w.table->viewport()->width(), QString("in a small window the columns still fit (%1 of %2)").arg(sum).arg(w.table->viewport()->width()));
    shot(w, "small");
    key(w, Qt::Key_Escape);
    ok(!w.isVisible() && w.shell->running(), "Esc puts the window away, the shell goes on");
    for (auto* k : kids) if (k->state() != QProcess::NotRunning) k->kill(), k->waitForFinished(1000);
    printf(bad ? "%d failed\n" : "all right\n", bad);
    return bad ? 1 : 0;
}
