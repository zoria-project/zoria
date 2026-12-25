// models.cpp — how a model starts, from the numbers in its file to the service that runs it, with a llama-server, cards,
// systemctl and rc-service made for this test. models [SHOTS]
#include <QtTest/QTest>
#include <QTcpServer>
#define SYSADMIN_DRIVE
#include "../src/sysadmin.cpp"

using ui::Window;
static int bad = 0;
static QString shots;
static void ok(bool good, const QString& what) { printf("%s %s\n", good ? "ok  " : "FAIL", qPrintable(what)); fflush(stdout); if (!good) ++bad; }
static bool until(std::function<bool()> f, int ms = 9000) { return QTest::qWaitFor(f, ms); }
static void shot(Window& w, const char* name) { if (!shots.isEmpty()) { QTest::qWait(120); w.grab().save(shots + "/" + name + ".png"); } }
static bool same(double a, double b) { return std::abs(a - b) < 1; }

// a model's file with nothing in it but what is asked: 36 blocks, 32 heads of which 8 keep their keys, 4 KiB a head's pair
static void aModel(const QString& path, int blocks, int ctx, qint64 size) {
    QByteArray b;
    auto num = [&](auto n) { b.append(reinterpret_cast<const char*>(&n), sizeof n); };
    auto word = [&](const QByteArray& s) { num(quint64(s.size())), b += s; };
    auto u32 = [&](const char* k, quint32 v) { word(k), num(quint32(4)), num(v); };
    b += "GGUF", num(quint32(3)), num(quint64(blocks * 3)), num(quint64(7));
    word("general.architecture"), num(quint32(8)), word("llama");
    u32("llama.block_count", quint32(blocks)), u32("llama.context_length", quint32(ctx)), u32("llama.embedding_length", 4096), u32("llama.attention.head_count", 32), u32("llama.attention.head_count_kv", 8), u32("general.file_type", 15);
    for (int i = 0; i < blocks; ++i)
        for (const auto& [n, out] : {std::pair<const char*, quint64>{"attn_q", 4096}, {"attn_k", 1024}, {"attn_v", 1024}}) word("blk." + QByteArray::number(i) + "." + n + ".weight"), num(quint32(2)), num(quint64(4096)), num(out), num(quint32(15)), num(quint64(0));
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(b), f.resize(size);    // the rest is a hole: no room is taken
}

static void numbers(const QString& file) {
    using namespace llama;
    const Need n = need(file);
    ok(n.layers == 37 && n.ctxMax == 40960, "the file says its layers and the context it was made for");
    ok(same(n.perToken, 36 * 2 * 1024 * 2), QString("and what a token in the context costs: %1 bytes").arg(n.perToken));
    ok(contexts(40960) == QList<int>({4096, 8192, 16384, 32768, 40960}) && k(40960) == "40K" && contexts(1 << 20).size() == 6, "contexts to choose from end with its own");
    const QList<Card> all = cards("Available devices:\n  CUDA0: NVIDIA GeForce RTX 4050 Laptop GPU (6141 MiB, 5600 MiB free)\n  Vulkan0: NVIDIA GeForce RTX 4050 Laptop GPU (6141 MiB, 5600 MiB free)\n  Vulkan1: AMD Radeon 780M Graphics (RADV PHOENIX) (16189 MiB, 15962 MiB free)\n");
    ok(all.size() == 3 && all[2].name == "Radeon 780M" && all[0].name == all[1].name && all[1].nvidia && !all[2].nvidia, "the cards llama-server lists, by plain names");
    QStringList ids;
    for (const Card& d : through(all, "CUDA")) ids << d.id;
    ok(ids == QStringList({"CUDA0", "Vulkan1"}), "with CUDA chosen the other maker's card is there through Vulkan, and no card twice");
    Choice c;
    c.ctx = 16384, c.cards = {"Vulkan0"};
    const QList<Card> one{all[1]}, both{all[1], all[2]};
    Plan p = plan(n, c, one);
    ok(p.most > 0 && p.most < 37 && p.on[0].layers == p.most && p.cpu.layers == 37 - p.most, QString("one card: %1 of 37 layers have room, the rest stay on the processor").arg(p.most));
    ok(p.on[0].weights + p.on[0].context <= all[1].free - GiB, "and a gigabyte of the card stays free");
    p = plan(n, c, both);
    ok(p.most == 37 && p.on[0].layers + p.on[1].layers == 37 && p.on[0].layers > 0 && p.on[1].layers > 0 && !p.cpu.layers, "both cards: all of it fits, the first takes what it can");
    c.split = 25, p = plan(n, c, both);
    ok(p.on[0].layers == 9 && p.on[1].layers == 28 && p.fits, "shared by hand, 25 : 75");
    c.split = 100, p = plan(n, c, both);
    ok(!p.fits, "and told when a card has no room for its part");
    auto of = [](const Vars& v, const char* key) { for (const auto& [a, b] : v) if (a == key) return b; return QString("-"); };
    c = {}, c.cards = {"Vulkan0"};
    ok(of(vars(file, c, n, one), "LLAMA_ARG_DEVICE") == "Vulkan0" && of(vars(file, c, n, one), "LLAMA_ARG_N_GPU_LAYERS") == "-", "left to AUTO, llama-server counts the layers itself");
    c.split = 25;
    ok(of(vars(file, c, n, both), "LLAMA_ARG_TENSOR_SPLIT") == "9,28" && of(vars(file, c, n, both), "LLAMA_ARG_N_GPU_LAYERS") == "37" && of(vars(file, c, n, both), "LLAMA_ARG_DEVICE") == "Vulkan0,Vulkan1", "shared: both cards, and each one's layers");
    ok(of(vars(file, {}, n, {}), "LLAMA_ARG_DEVICE") == "none", "the processor alone: no card");
    // the file a shell and systemd both read
    const QString odd = "/x/a \"b\" $HOME `id` \\ 'c'.gguf", text = withVars("# mine\nLLAMA_ARG_JINJA=1\nLLAMA_ARG_CTX_SIZE=7\n", {{"LLAMA_ARG_MODEL", odd}, {"LLAMA_ARG_CTX_SIZE", "4096"}});
    ok(text.startsWith("# mine\nLLAMA_ARG_JINJA=1\n") && text.count("CTX_SIZE") == 1 && readVars(text)["LLAMA_ARG_MODEL"] == odd, "lines that are not ours stay, ours are replaced, an odd name comes back as it was");
    QProcess sh;
    sh.start("sh", {"-c", text + "printf %s \"$LLAMA_ARG_MODEL\""}), sh.waitForFinished();
    ok(QString::fromUtf8(sh.readAllStandardOutput()) == odd, "and a shell reads the same");
    const QMap<QString, QString> back = readVars(withVars("", vars(file, c, n, both)));
    ok(choiceOf(back, 10).split == 24 && choiceOf(back, 10).layers == 37 && choiceOf(back, 10).cards.size() == 2, "what was written is read back");
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    shots = app.arguments().value(1);
    if (!shots.isEmpty()) QDir().mkpath(shots);
    const QString home = QDir::homePath(), bin = home + "/bin", st = home + "/st", dir = qEnvironmentVariable("SYSADMIN_MODELS");
    if (!home.startsWith("/tmp/sa") || dir.isEmpty()) return printf("FAIL run it with test_models.sh\n"), 1;
    for (const QString& d : {bin, st, dir}) QDir().mkpath(d);
    const QString file = dir + "/Test 8B.gguf", small = dir + "/Small.gguf";
    aModel(file, 36, 40960, qint64(5.0 * llama::GiB)), aModel(small, 12, 8192, qint64(0.6 * llama::GiB));
    numbers(file);

    auto script = [&](const QString& n, const QString& text) { QFile f(bin + "/" + n); if (!f.open(QIODevice::WriteOnly)) return; f.write(("#!/bin/sh\nst='" + st + "'\n" + text).toUtf8()); f.close(); f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); };
    auto said = [&](const char* n) { QFile f(st + "/" + n); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); };
    script("llama-server", "case \"$*\" in *--list-devices*) echo 'Available devices:'; echo '  Vulkan0: NVIDIA GeForce RTX 4050 Laptop GPU (6141 MiB, 5600 MiB free)'; echo '  Vulkan1: AMD Radeon 780M Graphics (RADV PHOENIX) (16189 MiB, 15962 MiB free)'; exit;; *--version*) echo 'version: 1.2.0 (test)'; exit;; esac\n"
                           "env | grep LLAMA_ARG_ | sort > $st/ran; echo \"$*\" > $st/ranargs; touch $st/up; trap 'rm -f $st/up; exit 0' TERM; while :; do sleep 0.1; done\n");
    script("systemctl", "echo \"$*\" >> $st/systemctl\ncase \"$*\" in *'restart llama-server'*) echo active > $st/state;; *'stop llama-server'*) rm -f $st/state;; *'user enable llama'*) echo enabled > $st/login;; *'user disable llama'*) rm -f $st/login;; esac\n"
                        "case \"$*\" in *'-p ActiveState'*) cat $st/state 2>/dev/null || echo inactive;; *'-p MainPID'*) echo 0;; *is-enabled*) cat $st/login 2>/dev/null || echo disabled;; *is-active*) [ -e $st/state ];; esac\n");
    script("rc-service", "echo \"$*\" >> $st/rc\ncase \"$*\" in *restart*) echo active > $st/state;; *stop*) rm -f $st/state;; *status*) [ -e $st/state ];; esac\n");
    script("rc-update", "echo \"$*\" >> $st/rc\ncase \"$*\" in *add*) echo 'llama-server | default' > $st/login;; *del*) rm -f $st/login;; *show*) cat $st/login 2>/dev/null;; esac; true\n");
    script("curl", "case \"$*\" in */health*) [ -e $st/state ] || [ -e $st/up ];; esac\n");
    script("nvidia-smi", "exit 1\n");
    script("pgrep", "exit 1\n");
    script("pacman", "case \"$1\" in -Q) printf 'llama-cpp 1.2.0-1\\nggml-vulkan 1.3.0-1\\n';; -S) case \"$*\" in *hip*) exit 1;; *cuda*) printf '255825161\\n195956628\\n';; *) echo 1000;; esac;; esac\n");
    script("sudo", "echo \"$*\" >> $st/sudo\n");
    script("fakenox", "case \"$*\" in *--models*) printf '{\"llama_server\":\"x\",\"servers\":[],\"files\":[{\"path\":\"" + file + "\",\"name\":\"Test 8B\",\"size\":5368709120},{\"path\":\"" + small + "\",\"name\":\"Small\",\"size\":644245094}]}';; *--take*) cat > $st/given;; esac\n");
    qputenv("PATH", (bin + ":" + qEnvironmentVariable("PATH")).toUtf8()), qputenv("SYSADMIN_INIT", "systemd"), qputenv("SYSADMIN_LLAMA_UNIT", "/nowhere");
    // ports of the machine this runs on may be held: a free one is taken for the whole test
    Window w;
    w.ctx.nox = bin + "/fakenox";
    for (const char* t : {"nox", "zoria-nox"}) w.ctx.tools << t;
    w.resize(1600, 980), w.show(), w.activateWindow();
    const int port = w.freePort(18080);
    llama::Choice first;
    first.ctx = 16384, first.cards = {"Vulkan0"}, first.port = port;
    llama::keep(file, first);
    auto pick = [&](const QString& name) { return until([&] { for (int i = 0; i < w.table->lines.size(); ++i) if (w.table->lines[i].cells.value(2) == name) { w.table->pick(i); return true; } return false; }); };
    auto press = [&](const char* label) { const int i = w.find(label); if (i < 0 || !w.does[i].b->isEnabled()) return false; w.does[i].b->click(); return true; };
    auto on = [&](const char* label) { const int i = w.find(label); return i >= 0 && w.does[i].b->isEnabled(); };

    w.goTo("aimodels");
    ok(pick("Test 8B") && until([&] { return w.shelf->isVisible() && w.how->cards.size() == 2; }), "under the models: how the picked one starts, with this computer's cards");
    ok(w.how->c.ctx == 16384 && on("START") && !on("RESTART WITH THIS") && !on("STOP") && !on("AS IT WAS"), "nothing runs: it can only be started");
    shot(w, "one-card");
    // the keys
    w.table->setFocus();
    QTest::keyClick(w.table, Qt::Key_Right);
    ok(w.how->hasFocus(), "→ goes to the settings");
    QTest::keyClick(w.how, Qt::Key_Right);
    ok(w.how->c.ctx == 32768 && on("AS IT WAS"), "→ there takes the next context");
    QTest::keyClick(w.how, Qt::Key_Left);
    QTest::keyClick(w.how, Qt::Key_Down), QTest::keyClick(w.how, Qt::Key_Down), QTest::keyClick(w.how, Qt::Key_Right), w.how->grab(), QTest::keyClick(w.how, Qt::Key_Space);
    ok(w.how->c.cards == QStringList({"Vulkan0", "Vulkan1"}), "Space on the second card shares the model between both");
    QTest::keyClick(w.how, Qt::Key_Down);
    const int was = w.how->splitNow();
    QTest::keyClick(w.how, Qt::Key_Left, Qt::ShiftModifier);
    ok(w.how->c.split == was - 5, QString("and the arrows move the share: %1 : %2").arg(w.how->c.split).arg(100 - w.how->c.split));
    QTest::qWait(4500);                                             // the list is read again meanwhile
    ok(w.how->c.split == was - 5 && w.how->hasFocus(), "what is set stays while the list is read again");
    shot(w, "both-cards");
    QTest::keyClick(w.how, Qt::Key_Escape);
    ok(w.table->hasFocus() && w.isVisible(), "Esc goes back to the models, not out");

    // systemd
    ok(press("START") && until([&] { return w.service.runs() && on("STOP"); }), "START starts the service");
    const QString env = llama::readAll(llama::envPath()), add = llama::readAll(llama::addPath());
    ok(said("systemctl").contains("--user daemon-reload") && said("systemctl").contains("--user restart llama-server"), "through systemctl, in the LOG");
    ok(env.contains("LLAMA_ARG_MODEL=\"" + file + "\"") && env.contains("LLAMA_ARG_DEVICE=\"Vulkan0,Vulkan1\"") && env.contains("LLAMA_ARG_TENSOR_SPLIT=") && env.contains(QString("LLAMA_ARG_PORT=\"%1\"").arg(port)), "the server's own variables are written, for any program that speaks to it");
    ok(add.contains("BindReadOnlyPaths=\"" + dir + "\"") && add.contains("--sleep-idle-seconds 600") && QFileInfo::exists(llama::unitPath()), "the unit lets the models' folder in; where the package has none, one is made");
    ok(until([&] { return said("given").contains(QString("127.0.0.1:%1").arg(port)); }) && said("given").contains("Vulkan0,Vulkan1") && !said("given").contains("start"), "NOX is told where, and nothing of it comes up");
    ok(!on("START") && on("RESTART WITH THIS") && on("STOP"), "now it can be started again or stopped");
    if (!QStandardPaths::findExecutable("systemd-analyze").isEmpty()) {
        QProcess v;
        v.start("systemd-analyze", {"verify", "--user", "--recursive-errors=no", llama::unitPath()}), v.waitForFinished(20000);
        const QString e = QString::fromUtf8(v.readAllStandardError());
        ok(!e.contains("llama-server.service") && !e.contains("50-sysadmin"), "systemd finds nothing wrong with them " + e.left(200));
    }
    ok(press("KEEP FOR THIS MODEL") && [&] { llama::Choice k; return llama::keptFor(file, k) && k.split == was - 5 && k.cards.size() == 2; }(), "KEEP keeps it for this model");
    w.how->setLayers(12);
    ok(!w.how->now.atLogin && on("AS IT WAS") && press("AS IT WAS") && w.how->c.split == was - 5 && w.how->c.layers == -1, "AS IT WAS takes it back");
    w.how->onLogin(true);
    ok(until([&] { return w.service.atLogin; }), "it can start with the session");
    ok(pick("Small") && until([&] { return on("START") && !on("RESTART WITH THIS") && on("STOP"); }) && w.how->c.ctx == 8192, "another model can replace it, with a proposal of its own");
    shot(w, "another");
    ok(press("STOP") && until([&] { return !w.service.runs(); }), "STOP stops it");

    // a held port
    QTcpServer held;
    if (held.listen(QHostAddress::LocalHost, quint16(port))) {
        w.reader.read(), w.sample();
        pick("Test 8B");
        w.showHow();
        ok(w.how->warn.contains(QString("Port %1 is held").arg(port)), "a port held by another program is told, with a free one: " + w.how->warn);
        QFile::remove(st + "/systemctl");
        press("START"), QTest::qWait(300);
        ok(!said("systemctl").contains("restart"), "and nothing is started or ended for it");
        shot(w, "held");
        held.close(), w.sample();
    } else ok(false, "a port could not be held for the test");

    // OpenRC
    qputenv("SYSADMIN_INIT", "openrc");
    w.goTo("aiservers"), w.goTo("aimodels"), pick("Test 8B");
    ok(until([&] { return on("START"); }) && press("START") && until([&] { return w.service.runs(); }), "with OpenRC: a user service");
    ok(said("rc").contains("--user llama-server restart") && QFileInfo(llama::scriptPath()).isExecutable(), "through rc-service --user, from a script of ours");
    {   // the script says what OpenRC would run: its variables read by a shell, as openrc-run does
        QProcess sh;
        sh.start("sh", {"-c", ". \"$1\"; printf '%s|%s|%s' \"$command\" \"$command_args\" \"$(env | grep -c '^LLAMA_ARG_')\"", "sh", llama::scriptPath()}), sh.waitForFinished();
        const QStringList x = QString::fromUtf8(sh.readAllStandardOutput()).split('|');
        ok(x.value(0) == bin + "/llama-server" && x.value(1) == "--sleep-idle-seconds 600" && x.value(2).toInt() >= 7, "and the script gives the server its variables: " + x.join("  "));
    }
    w.how->onLogin(true);
    ok(until([&] { return said("rc").contains("--user add llama-server default"); }) && until([&] { return w.service.atLogin; }), "starting with the session through rc-update --user");
    ok(until([&] { return on("STOP"); }) && press("STOP") && until([&] { return !w.service.runs(); }), "and stopped");

    // neither: a program of its own in the background
    qputenv("SYSADMIN_INIT", "none"), QFile::remove(st + "/login");
    w.goTo("aiservers"), w.goTo("aimodels"), pick("Test 8B");
    ok(until([&] { return on("START"); }) && press("START") && until([&] { return w.service.runs(); }), "with neither of them it still starts");
    ok(said("ran").contains("LLAMA_ARG_MODEL=" + file) && said("ranargs").contains("600"), "with the same variables");
    const int pid = w.service.pid;
    ok(pid > 0 && press("RESTART WITH THIS") && until([&] { return w.service.pid > 0 && w.service.pid != pid; }) && ::kill(pid, 0) != 0, "starting again ends the one before");
    ok(until([&] { return on("STOP"); }) && press("STOP") && until([&] { return !w.service.runs() && said("up").isNull() && !QFileInfo::exists(st + "/up"); }), "and STOP ends it");

    // the processor alone, a small window
    w.how->alone();
    ok(w.how->args(true).contains("--device none") && !w.how->args().contains("-ts"), "the processor alone: " + w.how->line());
    w.resize(1000, 620), QTest::qWait(150);
    ok(w.shelf->height() >= ui::px(80) && w.table->height() > 40 && w.does.last().b->mapTo(&w, QPoint()).y() > w.does.first().b->mapTo(&w, QPoint()).y() + w.does.first().b->height(), "in a small window the settings scroll and the list stays");
    shot(w, "small");
    w.resize(1600, 980);

    // the parts
    w.how->onSetup("CUDA");
    ok(w.view().key == "aisetup" && until([&] { const auto* l = w.table->now(); return l && l->d["unit"] == "ggml-cuda"; }), "+ CUDA opens LLAMA SETUP on that part");
    ok(w.table->lines.size() == 5 && w.table->now()->cells.value(1).startsWith("431") && on("INSTALL") && !on("REMOVE"), "with what there is to fetch: " + w.table->now()->cells.join("  "));
    shot(w, "setup");
    ok(press("INSTALL") && until([&] { return said("sudo").contains("pacman -S --needed llama-cpp 'ggml-cuda'") || said("sudo").contains("pacman -S --needed llama-cpp ggml-cuda"); }), "INSTALL runs it in the LOG, where sudo asks");
    w.ctx.set("llamaProgram", bin + "/nothing");
    ok(llama::program() == bin + "/llama-server", "a build that is not there is not taken");
    QFile::copy(bin + "/llama-server", home + "/mine"), w.ctx.set("llamaProgram", "~/mine");
    ok(llama::program() == home + "/mine" && until([&] { return w.table->lines.size() == 6; }), "a build of one's own is used and listed");
    w.ctx.set("llamaProgram", "");
    ok(llama::program() == bin + "/llama-server", "and THE SYSTEM'S ONE goes back");
    printf(bad ? "%d failed\n" : "all right\n", bad);
    return bad ? 1 : 0;
}
