// openrc.cpp — SYSADMIN on a system started by OpenRC: its services with their runlevels, cron, a plain log, power, and a
// model kept by a user service. With stand-ins for OpenRC's tools that say what 0.64.4 says; REAL=1 uses the ones that are
// there (test_openrc.sh gives it a private view of the system with them). openrc [SHOTS]
#include <QtTest/QTest>
#define SYSADMIN_DRIVE
#include "../src/sysadmin.cpp"

using ui::Window;
static int bad = 0;
static QString shots;
static void ok(bool good, const QString& what) { printf("%s %s\n", good ? "ok  " : "FAIL", qPrintable(what)); fflush(stdout); if (!good) ++bad; }
static bool until(std::function<bool()> f, int ms = 9000) { return QTest::qWaitFor(f, ms); }
static void put(const QString& path, const QString& text, bool runs = false) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); if (!f.open(QIODevice::WriteOnly)) return; f.write(text.toUtf8()); f.close(); if (runs) f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner); }

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    shots = app.arguments().value(1);
    const bool real = qEnvironmentVariableIsSet("REAL");
    const QString home = QDir::homePath(), log = home + "/messages", bin = home + "/bin";
    if (!home.startsWith("/tmp/sa")) return printf("FAIL run it with test_openrc.sh\n"), 1;
    put(log, "Dec 25 20:01:02 host sshd[12]: Accepted key for somebody\nDec 25 20:01:03 host kernel: usb 1-1: device descriptor read error -71\n2026-12-25T20:01:04.120+01:00 host dhcpcd[9]: eth0: warning: no carrier\nnot a line of a log\n");
    qputenv("SYSADMIN_SYSLOG", log.toUtf8());
    put(home + "/.config/rc/init.d/watcher", "#!/sbin/openrc-run\ndescription=\"Watches a folder\"\nsupervisor=supervise-daemon\ncommand=/bin/sleep\ncommand_args=300\n", true);
    if (!real) {
        qputenv("SYSADMIN_INIT", "openrc");
        put(bin + "/rc-status", "#!/bin/sh\ncase \"$*\" in *--crashed*) case \"$*\" in *--user*) exit 1;; *) echo cronie;; esac;; *--user*ini*) printf '[default]\\nwatcher =  %s 00:00:12 (0)\\n[Dynamic manual]\\n' \"$(cat " + home + "/w 2>/dev/null || echo stopped)\";;\n"
            " *ini*) printf '[boot]\\nhostname =  started\\n[default]\\nsshd =  started 01:02:03 (0)\\ncronie =  crashed \\n[Dynamic manual]\\n';; esac\n", true);
        put(bin + "/rc-update", "#!/bin/sh\ncase \"$*\" in *--user*show*) echo '              watcher | default';; *show*) printf '             hostname | boot\\n                 sshd |      default\\n               cronie |      default\\n';; *) echo \"$*\" >> " + home + "/said;; esac\n", true);
        put(bin + "/rc-service", "#!/bin/sh\ncase \"$*\" in *--user*--list*) echo watcher;; *--list*) printf 'hostname\\nsshd\\ncronie\\nnfs\\nfunctions.sh\\n';; *start) echo started > " + home + "/w;; *stop) echo stopped > " + home + "/w;; *) echo \"$*\" >> " + home + "/said;; esac\n", true);
    }
    put(bin + "/crontab", "#!/bin/sh\nprintf '# m h\\n*/5 * * * * backup --all\\n@daily tidy\\nPATH=/bin\\n'\n", true);
    qputenv("PATH", (bin + ":" + qEnvironmentVariable("PATH")).toUtf8());
    ok(sys::openrc(), "the system is known for OpenRC's");
    Window w;
    w.resize(1600, 980), w.show(), w.activateWindow();
    auto rows = [&] { QStringList l; for (const auto& x : w.table->lines) l << x.cells.join(" | "); return l; };
    auto press = [&](const char* label) { const int i = w.find(label); if (i < 0 || !w.does[i].b->isEnabled()) return false; w.does[i].b->click(); if (w.does[i].a.confirm) w.does[i].b->click(); return true; };
    auto pick = [&](const QString& unit) { return until([&] { for (int i = 0; i < w.table->lines.size(); ++i) if (w.table->lines[i].d["unit"] == unit) { w.table->pick(i); return true; } return false; }); };

    ok(w.all[1].views.size() == 4 && w.all[1].views[0].label == "SERVICES" && w.all[1].views[1].label == "CRON", "SYSTEM shows services and cron, no unit kinds of systemd");
    w.goTo("service");
    ok(until([&] { return !w.loading && w.table->lines.size() > 1; }), "the system's services are listed");
    if (!real) {
        ok(rows()[0].startsWith("crashed | default | cronie") && rows().contains("started | default | sshd | ") && rows().contains("stopped | - | nfs | ") && rows().size() == 4, "crashed first, then what runs, then the rest: " + rows().join(" ; "));
        ok(until([&] { return w.side->broken.size() == 1 && w.side->broken[0].unit == "cronie"; }), "and the left column names the crashed one");
    }
    if (!shots.isEmpty()) QTest::qWait(100), QDir().mkpath(shots), w.grab().save(shots + "/openrc.png");
    w.ctx.set("scope", "user");
    ok(pick("watcher") && until([&] { return rows().filter("Watches a folder").size() == 1; }), "your own services, with what their scripts say of themselves");
    ok(press("START") && until([&] { pick("watcher"); return rows().filter("started").filter("watcher").size() == 1; }), "START starts one");
    if (real) ok(press("ENABLE") && until([&] { return rows().filter(QRegularExpression("default \\| watcher")).size() == 1; }), "ENABLE puts it into the default runlevel");
    ok(press("SCRIPT") && until([&] { return w.log->visibleText().contains("command_args=300"); }), "SCRIPT shows it");
    ok(pick("watcher") && press("STOP") && until([&] { pick("watcher"); return rows().filter("stopped").filter("watcher").size() == 1; }), "STOP stops it");
    if (real) {
        ok(press("DISABLE") && until([&] { return rows().filter(QRegularExpression("- \\| watcher")).size() == 1; }), "DISABLE takes it out again");
        press("DEPENDENCIES");
        ok(until([&] { return w.log->visibleText().contains("needsme:"); }), "DEPENDENCIES asks OpenRC");
    }
    w.goTo("timers");
    ok(until([&] { return rows().filter("*/5 * * * * | yours | backup --all").size() == 1 && rows().filter("@daily | yours | tidy").size() == 1; }) && !rows().join('\n').contains("PATH"), "CRON lists what cron starts");
    w.ctx.set("prio", "6"), w.goTo("logs");
    ok(until([&] { return w.table->lines.size() == 3; }) && rows()[0] == "20:01:04 | dhcpcd | eth0: warning: no carrier", "LOGS reads the logger's file, the newest first");
    w.ctx.set("prio", "3");
    ok(until([&] { return w.table->lines.size() == 1; }) && rows()[0].contains("kernel"), "and only errors when asked");
    ok(until([&] { return w.side->journal.size() == 3; }), "the left column follows it");
    // power, as words only
    QString all;
    for (const auto& c : w.all) for (const auto& v : c.views) for (const auto& a : v.row + v.global) if (a.cmd) all += v.key + "/" + a.label + ": " + a.cmd({{"unit", "x"}, {"name", "x"}, {"pid", "1"}}, "x") + "\n";
    QStringList left;
    for (const QString& l : all.split('\n')) if (l.contains(QRegularExpression("systemctl|journalctl|systemd-"))) left << l.left(120);
    ok(left.isEmpty(), "no action speaks to systemd " + left.join(" ; "));
    ok(all.contains("loginctl suspend") && all.contains("loginctl poweroff"), "sleep and shutting down go through elogind's loginctl");
    printf(bad ? "%d failed\n" : "all right\n", bad);
    return bad ? 1 : 0;
}
