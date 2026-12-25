// core.hpp — what NOX's window knows and does, without a widget in it: the engine's life (engine.hpp, a process of its
// own, one JSON object a line), the conversation, the tasks, files and tokens its events add up to, the model servers it
// may start and let go, the settings, the journal, and the desktop shell when there is one.
#pragma once
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTimer>
#include <QUrl>

#include <sys/prctl.h>

#include <csignal>
#include <functional>
#include <optional>

#include "changes.hpp"
#include "gguf.hpp"

namespace nox {

inline QString envDir(const char* var, const char* otherwise) { const QString d = qEnvironmentVariable(var); return d.isEmpty() ? QDir::homePath() + otherwise : d; }
inline QString configDir() { return envDir("XDG_CONFIG_HOME", "/.config"); }
inline QString stateDir() {
#ifdef NOX_ZORIA
    return envDir("XDG_STATE_HOME", "/.local/state") + "/zoria/nox";
#else
    return envDir("XDG_STATE_HOME", "/.local/state") + "/nox";
#endif
}
inline QString expand(QString p) { if (p == "~" || p.startsWith("~/")) p = QDir::homePath() + p.mid(1); return p; }
inline QString tilde(QString p) { const QString h = QDir::homePath(); if (p == h || p.startsWith(h + "/")) p = "~" + p.mid(h.size()); return p; }
inline QString plainUrl(QString u) { while (u.endsWith('/')) u.chop(1); return u; }
inline QString shortNumber(double n) { return n >= 1e12 ? QString::number(n / 1e12, 'f', 2) + " T" : n >= 1e9 ? QString::number(n / 1e9, 'f', 1) + " G" : n >= 1e6 ? QString::number(n / 1e6, 'f', 1) + " M" : n >= 1000 ? QString::number(n / 1000, 'f', n >= 100000 ? 0 : 1) + "k" : QString::number(qRound64(n)); }

// ZORIA, when NOX is its (NOX_ZORIA): where the shell is and the program that asks it; empty otherwise
inline QString shellRoot() {
#ifdef NOX_ZORIA
    const QString given = qEnvironmentVariable("ZORIA_SHELL_ROOT");
    if (!given.isEmpty()) return given;
    for (const QString& d : {QCoreApplication::applicationDirPath() + "/..", QString("/usr/share/zoria"), QString("/usr/lib/zoria")})
        if (QFile::exists(d + "/shell.qml")) return QDir::cleanPath(d);
#endif
    return {};
}
inline QString shellProgram() { return QStandardPaths::findExecutable("qs"); }

// ---------------------------------------------------------------------------------------------- settings
struct Settings {
    QString server = "http://127.0.0.1:8080", workspace, model, mode = "general", write = "ask", exec = "ask", outside = "ask";
    QString modelDirs, serverArgs, modelFile, voiceModel, serverProgram;
    bool autoStart = false, moving = true, zoriafs = true;
    int unloadAfter = 10;
    int ctx = 0, loops = 0;            // 0: as the llama-server options (or the model file) have it
    bool lastLoop = false;             // a looped model keeps one attention cache, not one per pass

    static QSettings& file() { static QSettings s(configDir() + "/nox/nox.ini", QSettings::IniFormat); return s; }
    void load() {
        QSettings& f = file();
#ifdef NOX_ZORIA
        if (!f.contains("server") && fromShell()) { check(); save(); return; }      // the first start: what the shell had set, kept from now on
#endif
        auto text = [&](const char* k, QString& v) { v = f.value(k, v).toString(); };
        text("server", server), text("workspace", workspace), text("model", model), text("mode", mode), text("write", write), text("exec", exec), text("outside", outside);
        text("modelDirs", modelDirs), text("serverArgs", serverArgs), text("modelFile", modelFile), text("voiceModel", voiceModel), text("serverProgram", serverProgram);
        autoStart = f.value("autoStart", autoStart).toBool(), moving = f.value("moving", moving).toBool(), zoriafs = f.value("zoriafs", zoriafs).toBool();
        unloadAfter = std::clamp(f.value("unloadAfter", unloadAfter).toInt(), 0, 120);
        ctx = std::clamp(f.value("ctx", ctx).toInt(), 0, 1 << 24), loops = std::clamp(f.value("loops", loops).toInt(), 0, 64), lastLoop = f.value("lastLoop", lastLoop).toBool();
        check();
    }
    void check() {
        if (mode != "desktop" && mode != "code") mode = "general";
        for (QString* v : {&write, &exec, &outside}) if (*v != "allow" && *v != "never") *v = "ask";     // a level nobody knows is the careful one
        if (server.trimmed().isEmpty()) server = "http://127.0.0.1:8080";
    }
    // A llama-server of one's own (a build that knows a newer model), set in the window only; '' means the one on PATH
    QString program() const {
        const QString p = serverProgram.startsWith("~/") ? QDir::homePath() + serverProgram.mid(1) : serverProgram;
        const QFileInfo f(p);
        return !p.isEmpty() && f.isFile() && f.isExecutable() ? f.absoluteFilePath() : QString();
    }
    static bool isHere(const QString& url) { const QString h = QUrl(url).host(); return h == "localhost" || h == "127.0.0.1" || h == "::1"; }
    // What the desktop may set for you. What NOX may do is not among it: only its own window sets that. The model's address is,
    // when it is on this computer (a server that runs here, picked in ZORIA's ADMIN); one elsewhere only the window sets.
    void take(const QJsonObject& o) {
        for (const auto& [key, v] : {std::pair<const char*, QString*>{"mode", &mode}, {"workspace", &workspace}, {"serverArgs", &serverArgs}, {"modelFile", &modelFile}})
            if (o.value(key).isString()) *v = o.value(key).toString().trimmed();
        if (const QString at = o.value("server").toString().trimmed(), kind = QUrl(at).scheme(); isHere(at) && (kind == "http" || kind == "https") && at != server) server = at, model.clear();      // it serves its own
        check();
    }
    void save() const {
        QSettings& f = file();
        f.setValue("server", server), f.setValue("workspace", workspace), f.setValue("model", model), f.setValue("mode", mode), f.setValue("write", write), f.setValue("exec", exec);
        f.setValue("outside", outside), f.setValue("modelDirs", modelDirs), f.setValue("serverArgs", serverArgs), f.setValue("modelFile", modelFile), f.setValue("voiceModel", voiceModel), f.setValue("serverProgram", serverProgram);
        f.setValue("autoStart", autoStart), f.setValue("moving", moving), f.setValue("zoriafs", zoriafs), f.setValue("unloadAfter", unloadAfter);
        f.setValue("ctx", ctx), f.setValue("loops", loops), f.setValue("lastLoop", lastLoop);
        f.sync();
    }
private:
    // ZORIA's settings of the agent it had before NOX was a program of its own: asked once, at the first start
    bool fromShell() {
        QProcess p;
        p.start(shellProgram(), {"-p", shellRoot(), "ipc", "call", "nox", "about"});
        if (shellRoot().isEmpty() || !p.waitForFinished(4000)) { p.kill(); p.waitForFinished(500); return false; }
        const QJsonObject o = QJsonDocument::fromJson(p.readAllStandardOutput()).object().value("before").toObject();
        if (o.isEmpty()) return false;
        auto text = [&](const char* k, QString& v) { if (o.value(k).isString()) v = o.value(k).toString(); };
        text("noxServer", server), text("noxWorkspace", workspace), text("noxModel", model), text("noxMode", mode), text("noxWrite", write), text("noxExec", exec), text("noxOutside", outside);
        text("noxModelDirs", modelDirs), text("noxServerArgs", serverArgs), text("noxModelFile", modelFile);
        autoStart = o.value("noxAutoStart").toBool(autoStart), zoriafs = o.value("noxInZoriafs").toBool(zoriafs), unloadAfter = std::clamp(o.value("noxUnloadAfter").toInt(unloadAfter), 0, 120);
        return true;
    }
};

// ---------------------------------------------------------------------------------------------- the desktop shell
// ZORIA, asked over its own door (qs ipc call nox ...): what is on the desktop, and the actions it offers. Which ones are
// allowed is decided there, never here. Without ZORIA there is no desktop mode and nothing here is run.
class Shell : public QObject {
public:
    explicit Shell(QObject* parent = nullptr) : QObject(parent) {
        root = shellRoot();
        if (!root.isEmpty()) qs = shellProgram();
    }
    QString root, qs;
    bool there() const { return !root.isEmpty() && !qs.isEmpty(); }
    // `then` gets what it said, or false when it did not answer
    void call(const QStringList& what, std::function<void(bool, QString)> then) {
        if (!there()) { then(false, {}); return; }
        QStringList args{"-p", root, "ipc", "call", "nox"};
        for (int i = 0; i < what.size(); ++i) args << (i ? QString::fromLatin1(QUrl::toPercentEncoding(what[i])) : what[i]);      // a comma would part an argument
        auto* p = new QProcess(this);
        auto* late = new QTimer(p);
        late->setSingleShot(true);
        connect(late, &QTimer::timeout, p, [p] { p->kill(); });
        connect(p, &QProcess::finished, this, [p, then](int code, QProcess::ExitStatus st) { p->deleteLater(); then(st == QProcess::NormalExit && code == 0, QString::fromUtf8(p->readAllStandardOutput())); });
        connect(p, &QProcess::errorOccurred, this, [p, then](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); then(false, {}); } });
        p->start(qs, args);
        late->start(5000);
    }
};

// ---------------------------------------------------------------------------------------------- the core
struct Message { QString role, text; QStringList attached; };        // user | assistant | reasoning | info | error
struct Task { QString id, title, state; QStringList deps; };          // todo | doing | done | dropped; "goal" is the request
struct Tool { QString id, name, state, task, summary; QJsonObject args; };   // running | waiting | done | error | denied
struct Touched { QString path, last; QHash<QString, int> ops; int added = 0, removed = 0; QDateTime seen; qint64 size = -1; bool changed() const { return added || removed || ops.contains("edit") || ops.contains("write"); } };
struct Source { QString name; int tokens; };
struct Attached { QString name, path, text; bool dir = false; };
struct Approval { QString id, name, text; QJsonObject args, look; };          // look: the colours it would put on (kind, name, colors, moved)
struct Question { QString id, question; QStringList options; };

class Core : public QObject {
public:
    Settings set;
    Shell shell;

    // told to the window; `changed` comes after every event, `spoke` when only the last message grew
    std::function<void()> changed = [] {}, spoke = [] {}, cleared = [] {}, wanted = [] {};

    explicit Core(QObject* parent = nullptr) : QObject(parent) {
        set.load();
        QFile f(stateDir() + "/external.json");
        if (f.open(QIODevice::ReadOnly)) external = QJsonDocument::fromJson(f.readAll()).object().value("external").toBool();
        if (!shell.there() && set.mode == "desktop") set.mode = "general";
        idle.setSingleShot(true);
        connect(&idle, &QTimer::timeout, this, [this] { letGo(); });
        waitModel.setInterval(1500);
        connect(&waitModel, &QTimer::timeout, this, [this] { stillWaiting(); });
        settle.setSingleShot(true);
        settle.setInterval(600);
        connect(&settle, &QTimer::timeout, this, [this] {
            const QString id = settleId, action = settleAction;
            shell.call({"desktop"}, [this, id, action](bool ok, const QString& page) {
                if (!ok && settleTries-- > 0) { settle.start(1000); return; }       // a new preset: the shell is starting again
                command({{"cmd", "result"}, {"id", id}, {"ok", true}, {"text", "done: " + action + "\n\n[desktop.md]\n" + page.trimmed() + "\n[/desktop.md]"}}); });
        });
    }
    ~Core() override {
        for (QProcess* p : {engine.data(), llama.data(), ollama.data(), finder.data()})
            if (p) { p->disconnect(); p->terminate(); if (!p->waitForFinished(2500)) { p->kill(); p->waitForFinished(500); } }
    }

    // ------------------------------------------------------------------------------------------ what there is to show
    QList<Message> messages;
    QList<Task> tasks;
    QList<Tool> tools;
    QList<Touched> files;
    QHash<QString, QString> before;                                   // the text each of them had when it was first touched
    QString placeOf(const QString& p) const {                         // where a file of the tree is on the disk
        if (p.startsWith("/zoria/") && !mount.isEmpty()) return mount + p.mid(6);
        return p.startsWith('/') ? p : (workspace.isEmpty() ? expand(set.workspace) : workspace) + "/" + p;
    }
    void recount(Touched& f) {                                        // its lines in and out, whoever changed them: a command does it too
        if (!before.contains(f.path)) return;
        const QFileInfo i(placeOf(f.path));
        if (i.lastModified() == f.seen && i.size() == f.size) return;
        f.seen = i.lastModified(), f.size = i.size();
        const Text now = textOf(i.filePath());
        if (!now.trouble.isEmpty()) return;
        f.added = f.removed = 0;
        for (const Line& l : changesBetween(before.value(f.path), now.text)) f.added += l.kind == '+', f.removed += l.kind == '-';
    }
    QList<Source> context;
    QList<Approval> approvals;
    QList<Question> asks;
    QList<Attached> attachments;
    struct { double answer = 0, reasoning = 0, tools = 0; } wrote;    // characters
    struct { double prompt = 0, cache = 0, predicted = 0, promptMs = 0, predictedMs = 0; int n = 0; } totals;
    QJsonObject shape;                                                // the model's matrices (gguf.hpp), empty when not told
    QString modelName, workspace, lastError, destination = "local";
    int nCtx = 0;
    bool connected = false, busy = false, blocked = false;
    QList<QPair<QString, bool>> grants;                               // folders outside its own, and whether it may write there

    // what it is doing right now: "read" the prompt, "write" the answer, or "" (thinking of nothing, a tool, waiting)
    QString phase;
    double phaseDone = 0, phaseTotal = 0, rate = 0;                   // tokens; tokens a second
    double lastRead = 0, lastWrite = 0;                             // the last request's pace, by the server: prompt and answer
    bool rateMeasured = false;                                        // by the server; else counted here from what arrives
    int contextUsed = 0;                                              // tokens in the conversation as the server counted them
    int contextTokens() const { if (contextUsed) return contextUsed; int n = 0; for (const Source& s : context) n += s.tokens; return n; }
    bool waiting() const { return !approvals.isEmpty() || !asks.isEmpty(); }
    bool computing() const { return busy && !phase.isEmpty() && !waiting(); }
    bool holding() const { return pending.has_value(); }              // a message waits for its model
    bool conversation() const { return !messages.isEmpty() || !attachments.isEmpty(); }

    // ------------------------------------------------------------------------------------------ the engine
    void command(const QJsonObject& c) {
        if (ending) { queued << c; return; }
        if (!engine) start();
        if (engine) engine->write(QJsonDocument(c).toJson(QJsonDocument::Compact) + '\n');
    }
    void stopEngine() { if (engine) { ending = true; engine->terminate(); } }
    static QString self() { const QString e = qEnvironmentVariable("NOX_ENGINE"); return e.isEmpty() ? QCoreApplication::applicationFilePath() : e; }

    // ------------------------------------------------------------------------------------------ the conversation
    void send(const QString& words) {
        const QString t = words.trimmed();
        if ((t.isEmpty() && attachments.isEmpty()) || busy || pending) return;
        const QString ws = workspaceFor(attachments);                 // files from another folder, nothing going on: the work moves there
        if (!ws.isEmpty() && !workspace.isEmpty() && ws != workspace && set.workspace.isEmpty()) command({{"cmd", "workspace"}, {"path", ws}});
        back = {};
        pending = say(t);
        dispatch();
    }
    // The message that waits goes to its model, or waits on: for the first look at what models there are, or for one to start.
    void dispatch() {
        if (!pending || !starting.isEmpty()) return;
        if (finder && !looked && !connected) return;                  // that look ends here again
        // Ollama: `ollama ps` says whether it runs (a list of servers can be old); the message waits for that, or for its start
        if (onOllama() && !ollamaProgram.isEmpty() && !ollama && !llama) { idleStopped.clear(); if (startOllama(true)) { resuming = true; return; } }
        // the model left while idle: it comes back for this message, and the conversation goes on
        if (!idleStopped.isEmpty() && idleStopped != "ollama" && !llama && !llamaServer.isEmpty()) { const QString file = idleStopped; idleStopped.clear(); if (startModel(file)) { resuming = true; return; } }
        if (set.autoStart && !set.modelFile.isEmpty() && !connected && !llama && servers.isEmpty() && !llamaServer.isEmpty() && startModel(set.modelFile)) { resuming = true; return; }
        flush();
    }
    // One step back from a look NOX put on: offered under the conversation until the next message. Your own click, so nothing asks again.
    struct { QString words, button, action; } back;
    void goBack() {
        const QString action = back.action;
        back = {};
        shell.call({"act", action}, [this](bool ok, const QString& said) {
            const QString what = said.trimmed();
            if (ok && !what.isEmpty()) note("you took back · " + what);
            messages << Message{"info", ok && !what.isEmpty() ? "desktop: " + what : "there is nothing to go back to any more", {}};
            changed();
        });
        changed();
    }
    void approve(const QString& id, const QString& answer, const QString& feedback = {}) {
        for (const Approval& a : approvals) if (a.id == id && a.name == "desktop") dressing = answer == "deny" ? QJsonObject() : a.look;
        for (const Approval& a : approvals) if (a.id == id) note((answer == "deny" ? "refused" : answer == "always" ? "allowed always here" : "allowed once") + QString(" · ") + describe(a));
        approvals.removeIf([&](const Approval& a) { return a.id == id; });
        command({{"cmd", "approve"}, {"id", id}, {"answer", answer}, {"feedback", feedback}});
        mark(id, answer == "deny" ? "denied" : "running");
        changed();
    }
    void answer(const QString& id, const QString& text) {
        asks.removeIf([&](const Question& a) { return a.id == id; });
        messages << Message{"user", text, {}};
        command({{"cmd", "answer"}, {"id", id}, {"text", text}});
        changed();
    }
    void stop() { if (pending) { pending.reset(); resuming = false; messages << Message{"info", "stopped before it was sent", {}}; changed(); return; } if (engine) command({{"cmd", "stop"}}); }
    void reset() {
        if (busy) return;
        if (engine) command({{"cmd", "reset"}});
        clear();
    }
    void clear() {
        messages.clear(), tasks.clear(), tools.clear(), files.clear(), before.clear(), context.clear(), approvals.clear(), asks.clear();
        wrote = {}, totals = {}, contextUsed = 0, phase.clear(), rate = 0, lastError.clear(), requestEnded = false;
        cleared();
        changed();
    }
    static QString describe(const Approval& a) {
        const QString path = a.args.value("path").toString();
        if (a.name == "desktop" && !a.look.isEmpty() && !a.text.isEmpty()) return a.text;
        if (a.name == "desktop") return "do on the desktop: " + (a.text.isEmpty() ? a.args.value("action").toString() : a.text);
        if (a.name == "zoria") return "write to the desktop: " + (a.text.isEmpty() ? "/zoria/" + path : a.text);
        if (a.name == "bash") return "run " + (a.args.contains("cmd") ? a.args.value("cmd").toString() : a.text);
        if (a.name == "edit" || a.name == "write") return a.name + " " + (path.isEmpty() ? a.text : path);
        if (a.name == "outside") return (a.args.value("write").toBool() ? "change " : "read ") + path + ", outside its folder";
        return a.name + (a.text.isEmpty() ? QString() : ": " + a.text);
    }

    // ------------------------------------------------------------------------------------------ what goes along
    void attachPath(const QString& given) {
        const QString p = QDir::cleanPath(expand(given));
        const QFileInfo fi(p);
        attachments.removeIf([&](const Attached& a) { return a.path == p; });
        attachments << Attached{fi.fileName().isEmpty() ? p : fi.fileName(), p, {}, fi.isDir()};
        changed();
    }
    void attachText(const QString& name, const QString& text) {
        if (text.trimmed().isEmpty()) return;
        attachments.removeIf([&](const Attached& a) { return a.path.isEmpty() && a.name == name; });
        attachments << Attached{name, {}, text, false};
        changed();
    }
    void detach(int i) { if (i >= 0 && i < attachments.size()) { attachments.removeAt(i); changed(); } }

    // ------------------------------------------------------------------------------------------ what it may do, and where
    void setMode(const QString& m) {
        if (busy || m == set.mode) return;
        set.mode = m;
        set.save();
        if (engine) command({{"cmd", "mode"}, {"name", m}});
        clear();                                                      // another job is a new conversation
    }
    void cycle(QString Settings::* level) {                           // ask -> allow -> never -> ask
        QString& v = set.*level;
        v = v == "ask" ? "allow" : v == "allow" ? "never" : "ask";
        set.save();
        if (engine) command({{"cmd", "policy"}, {"write", set.write}, {"exec", set.exec}, {"outside", set.outside}});
        changed();
    }
    void revoke(const QString& path) { command({{"cmd", "revoke"}, {"path", path}}); }
    void setWorkspace(const QString& p) {
        if (busy) return;
        set.workspace = p.trimmed();
        set.save();
        if (!set.workspace.isEmpty() && engine) { command({{"cmd", "workspace"}, {"path", expand(set.workspace)}}); clear(); }
        changed();
    }
    void apply(const Settings& s) {                                   // from the settings' window
        const bool server = s.server != set.server || s.model != set.model, folder = s.workspace != set.workspace;
        set = s;
        set.save();
        if (server && engine && !busy) stopEngine();
        else if (folder) setWorkspace(s.workspace);
        armIdle();
        findModels();
        changed();
    }

    // ------------------------------------------------------------------------------------------ local models only
    // Nothing is sent to a model that is not on this machine or your own network. Using one that is elsewhere is an override
    // made on purpose: three screens in a row, each with its own button, any of which cancels. It is no setting, and one
    // click takes it back.
    bool external = false;
    int overrideStep = 0;                                             // 1..3: which of the three screens shows
    void beginOverride() { if (!external) { overrideStep = 1; changed(); } }
    void confirmOverride(int step) {
        if (step != overrideStep || step < 1) return;                 // each screen answers only for itself, in order
        if (step < 3) { overrideStep = step + 1; changed(); return; }
        overrideStep = 0;
        external = true;
        keepExternal();
        note("external inference allowed (the three confirmations) · " + set.server);
        stopEngine();
        if (!engine) blocked = false;
        changed();
    }
    void cancelOverride() { overrideStep = 0; changed(); }
    void backToLocal() {
        overrideStep = 0;
        if (external) { external = false; keepExternal(); note("back to local models only"); stopEngine(); }
        changed();
    }
    void providerKey(const QString& key) {                            // into the keyring, through a pipe, never a command line
        if (destination == "local" || key.isEmpty()) return;
        QProcess p;
        p.start("secret-tool", {"store", "--label=NOX: key for " + destination, "service", "zoria-nox", "host", destination});
        p.write(key.toUtf8());
        p.closeWriteChannel();
        const bool ok = p.waitForFinished(20000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
        messages << Message{ok ? "info" : "error", ok ? "the key for " + destination + " is in the keyring" : "the key was not kept: no keyring answers (secret-tool)", {}};
        if (ok) stopEngine();                                         // it reads the key as it starts
        changed();
    }

    // ------------------------------------------------------------------------------------------ models
    struct Server { QString url, model; int nCtx; };
    struct ModelFile { QString path, name; double size; };
    QList<Server> servers;
    QList<ModelFile> modelFiles;
    QString llamaServer, ollamaProgram, starting, idleStopped, llamaAt, relaunch;
    bool looking = false, looked = false;
    bool serving() const { return llama || ollama; }
    static QString ollamaUrl() {
        QString h = qEnvironmentVariable("OLLAMA_HOST", "127.0.0.1:11434");
        h.remove(QRegularExpression("^https?://"));
        h = plainUrl(h);
        if (h.startsWith(':')) h.prepend("127.0.0.1");
        static const QRegularExpression port(":\\d+$");
        if (!h.contains(port)) h += ":11434";
        if (h.startsWith("0.0.0.0:")) h.replace(0, 7, "127.0.0.1");
        return "http://" + h;
    }
    bool onOllama() const { return plainUrl(set.server) == ollamaUrl(); }
    bool answers(const QString& url) const { for (const Server& s : servers) if (s.url == url) return true; return false; }
    void findModels() {
        if (finder) return;
        looking = true;
        finder = new QProcess(this);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("ZORIA_NOX_MORE_DIRS", QDir::homePath() + "/models" + (set.modelDirs.isEmpty() ? QString() : ":" + set.modelDirs) + (shellModels.isEmpty() ? QString() : ":" + shellModels));
        finder->setProcessEnvironment(env);
        connect(finder, &QProcess::finished, this, [this] {
            const QJsonObject o = QJsonDocument::fromJson(finder->readAllStandardOutput()).object();
            finder->deleteLater(), finder = nullptr;
            looking = false;
            if (std::exchange(again, false)) { findModels(); return; }      // there was one more folder to look in
            looked = true;
            if (o.isEmpty()) { dispatch(); changed(); return; }
            servers.clear(), modelFiles.clear();
            for (const auto& v : o.value("servers").toArray()) { const auto s = v.toObject(); servers << Server{plainUrl(s.value("url").toString()), s.value("model").toString(), s.value("n_ctx").toInt()}; }
            for (const auto& v : o.value("files").toArray()) { const auto s = v.toObject(); modelFiles << ModelFile{s.value("path").toString(), s.value("name").toString(), s.value("size").toDouble()}; }
            std::sort(modelFiles.begin(), modelFiles.end(), [](const ModelFile& a, const ModelFile& b) { return a.name.localeAwareCompare(b.name) < 0; });
            llamaServer = set.program().isEmpty() ? o.value("llama_server").toString() : set.program(), ollamaProgram = o.value("ollama").toString();
            if (!pointedAt.isEmpty()) whatWasThere(std::exchange(pointedAt, {}));
            if (!starting.isEmpty() && answers(plainUrl(set.server))) modelIsUp(); else { startWanted(); dispatch(); }
            changed();
        });
        connect(finder, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { finder->deleteLater(), finder = nullptr, looking = false, looked = true; dispatch(); changed(); } });
        finder->start(self(), {"--models", "--server", set.server});
    }
    // A folder with models, or one model's file, the user pointed at: it is looked in from now on, unless none is there
    void pointAt(const QString& path) {
        const QString p = QDir::cleanPath(path), home = QDir::homePath() + "/", kept = p.startsWith(home) ? "~/" + p.mid(home.size()) : p;
        if (path.isEmpty()) return;
        if (kept.contains(':')) { messages << Message{"error", kept + " can not be kept: a colon stands between two folders in the settings", {}}; changed(); return; }
        QStringList all = set.modelDirs.split(':', Qt::SkipEmptyParts);
        if (!all.contains(kept) && !all.contains(p)) { all << kept; set.modelDirs = all.join(':'); set.save(); }
        pointedAt = kept;
        if (finder) again = true; else findModels();
        changed();
    }
    void whatWasThere(const QString& kept) {
        const QString p = kept.startsWith("~/") ? QDir::homePath() + kept.mid(1) : kept, under = p.endsWith('/') ? p : p + "/";
        QStringList there;
        for (const ModelFile& f : modelFiles) if (f.path == p || f.path.startsWith(under)) there << f.name;
        if (there.isEmpty()) {
            QStringList all = set.modelDirs.split(':', Qt::SkipEmptyParts);
            all.removeAll(kept), set.modelDirs = all.join(':'), set.save();
        }
        messages << Message{there.isEmpty() ? "error" : "info", there.isEmpty() ? "no model (a .gguf file) that is not listed already in " + kept : "in the list of models now: " + there.mid(0, 6).join(", ") + (there.size() > 6 ? QString(" and %1 more").arg(there.size() - 6) : QString()), {}};
    }
    QString pointedAt;
    QString nextServer;                                               // the desktop's choice, once the answer being written is there
    void moveOn() {
        if (busy || nextServer.isEmpty()) return;
        set.model.clear();
        useServer(std::exchange(nextServer, {}));
        note("the model is at " + set.server + " now");
    }
    // From the desktop, besides words and files: {"set": {...}, "do": "stop" | "reset" | "stopModel", "start": a model's file}
    void told(const QJsonObject& o) {
        const QJsonObject s = o.value("set").toObject();
        Settings then = set;
        then.take(s);
        if (then.mode != set.mode && (then.mode != "desktop" || shell.there())) setMode(then.mode);
        if (then.workspace != set.workspace) setWorkspace(then.workspace);
        set.serverArgs = then.serverArgs, set.modelFile = then.modelFile;
        if (!s.isEmpty()) set.save();
        if (then.server != set.server) { nextServer = then.server; moveOn(); }
        else if (s.contains("server")) nextServer.clear();                // back to the one in use before the answer ended
        const QString what = o.value("do").toString();
        if (what == "stop") stop();
        else if (what == "reset") reset();
        else if (what == "stopModel") stopModel();
        if (const QString file = o.value("start").toString(); !file.isEmpty()) { wantStart = file; if (looked && !finder) startWanted(); }
        changed();
    }
    // what the desktop shows of NOX, kept in a file it can watch (now.json); no word of the conversation is in it
    static QJsonObject now(const Settings& s, const Core* c = nullptr) {
        QJsonObject o{{"pid", c ? int(QCoreApplication::applicationPid()) : 0}, {"connected", c && c->connected}, {"busy", c && c->busy}, {"waiting", c && c->waiting()}, {"serving", c && c->serving()},
                      {"starting", c ? c->starting : QString()}, {"model", c ? c->modelName : QString()}, {"to", c ? c->destination : QString("local")},
                      {"mode", s.mode}, {"workspace", c && !c->workspace.isEmpty() ? c->workspace : s.workspace}, {"server", s.server}, {"modelFile", s.modelFile}, {"modelDirs", s.modelDirs}};
        return o;
    }
    static bool keepNow(const QJsonObject& o) {
        static QJsonObject last;
        if (o == last) return false;
        last = o;
        QDir().mkpath(stateDir());
        QSaveFile f(stateDir() + "/now.json");
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n'); f.commit(); }
        return true;
    }
    // Where a model from a file can answer: the address in the settings, or, when that is Ollama's or another model
    // answers there, the first free one from 8080 on
    QString freeAddress() const {
        if (!onOllama() && !answers(plainUrl(set.server))) return set.server;
        for (quint16 port = 8080; port < 8100; ++port) {
            const QString url = "http://127.0.0.1:" + QString::number(port);
            if (QTcpServer probe; url != ollamaUrl() && !answers(url) && probe.listen(QHostAddress::LocalHost, port)) return url;
        }
        return {};
    }
    // llama-server for a file, on this computer; it is NOX's child and ends with it
    bool startModel(const QString& path) {
        if (llama || busy || llamaServer.isEmpty() || !isHere(set.server)) return false;
        const QString at = freeAddress();
        if (at.isEmpty()) return false;
        if (at != set.server) { set.server = at, set.model.clear(); stopEngine(); }
        llamaAt = plainUrl(at);
        idleStopped.clear();
        set.modelFile = path;
        set.save();
        starting = QFileInfo(path).fileName(), lastError.clear();
        static const QRegularExpression port(":(\\d+)/?$");
        const auto m = port.match(set.server);
        llama = child([this](int code) {
            if (!relaunch.isEmpty()) { QTimer::singleShot(0, this, [this] { startModel(std::exchange(relaunch, {})); }); return; }
            startFailed("llama-server stopped (" + QString::number(code) + ")");
        });
        llama->start(llamaServer, QStringList{"-m", path, "--host", "127.0.0.1", "--port", m.hasMatch() ? m.captured(1) : "8080"} + serverArgsFor(path));
        tries = 0, waitModel.start();
        note("started the model " + starting);
        changed();
        return true;
    }
    // `ollama serve` at Ollama's own address, only when nothing answers there; one that runs already is used, never stopped
    bool startOllama(bool evenIfListed = false) {
        if (ollama || llama || ollamaProgram.isEmpty() || !starting.isEmpty() || (!evenIfListed && answers(ollamaUrl()))) return false;
        idleStopped.clear();
        if (!onOllama()) { set.server = ollamaUrl(); set.save(); stopEngine(); }
        starting = "Ollama", lastError.clear();
        ollama = child([this](int code) {
            if (!starting.isEmpty() && code == 0) { starting.clear(); waitModel.stop(); flush(); }        // it ran already
            else startFailed("ollama stopped (" + QString::number(code) + ")");
        });
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("OLLAMA_HOST", ollamaUrl().mid(7));
        ollama->setProcessEnvironment(env);
        ollama->start("sh", {"-c", "\"$1\" ps >/dev/null 2>&1 && exit 0; exec \"$1\" serve", "sh", ollamaProgram});
        tries = 0, waitModel.start();
        changed();
        return true;
    }
    // the llama-server options for a file: the settings' own, then the context and loop count picked in the model menu
    QStringList serverArgsFor(const QString& path) const {
        static const QRegularExpression space("\\s+");
        QStringList args = set.serverArgs.split(space, Qt::SkipEmptyParts);
        if (set.ctx > 0) args << "-c" << QString::number(set.ctx);                     // the last -c is the one that counts
        const gguf::Facts f = set.loops > 0 ? gguf::facts(path) : gguf::Facts{};
        if (f.loops > 0) {
            const QStringList mine{f.arch + ".num_loops", f.arch + ".recurrent_kv_cache_mode"};
            for (qsizetype i = 0; i < args.size(); ++i) {                                // an older loop count in the options goes
                const bool joined = args[i].startsWith("--override-kv="), apart = args[i] == "--override-kv" && i + 1 < args.size();
                if (!joined && !apart) continue;
                QStringList keep;
                for (const QString& part : (joined ? args[i].mid(14) : args[i + 1]).split(',')) if (!mine.contains(part.section('=', 0, 0).trimmed())) keep << part;
                if (keep.isEmpty()) { args.remove(i, apart ? 2 : 1); --i; }
                else if (joined) args[i] = "--override-kv=" + keep.join(',');
                else args[i + 1] = keep.join(',');
            }
            args << "--override-kv" << f.arch + ".num_loops=int:" + QString::number(std::min(set.loops, f.maxLoops))
                                       + (set.lastLoop ? "," + f.arch + ".recurrent_kv_cache_mode=str:last_loop" : QString());
        }
        return args;
    }
    // A context size or loop count picked in the model menu: kept, and the model NOX runs starts again with it
    void pickCtx(int n) { set.ctx = std::max(0, n); set.save(); restartModel(); changed(); }
    void pickLoops(int n, bool last) { set.loops = std::max(0, n), set.lastLoop = n > 0 && last; set.save(); restartModel(); changed(); }
    void restartModel() {
        if (!llama || busy || set.modelFile.isEmpty()) return;
        relaunch = set.modelFile;
        idleStopped.clear();
        llama->terminate();
        note("started the model again with other options");
    }
    void stopModel() {
        idleStopped.clear();
        if (llama) { llama->terminate(); note("stopped the model"); }
        if (ollama) { ollama->terminate(); note("stopped Ollama"); }
    }
    void useServer(const QString& url) { if (busy) return; set.server = url; set.save(); stopEngine(); findModels(); changed(); }

    // ------------------------------------------------------------------------------------------ the journal
    static QString journal() { return stateDir() + "/journal.md"; }
    void note(const QString& text) {                                  // one line for each thing you let it do
        QDir().mkpath(stateDir());
        QFile f(journal());
        if (!f.open(QIODevice::Append)) return;
        if (f.size() == 0) f.write("# NOX: what you let it do\n\n");
        QString line = text;
        static const QRegularExpression breaks("\\s*\\n\\s*");
        line.replace(breaks, " ");
        f.write(("- " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") + " · " + line + (workspace.isEmpty() ? QString() : " · in " + tilde(workspace)) + "\n").toUtf8());
    }

    // ------------------------------------------------------------------------------------------ events
    bool handle(const QByteArray& line) {
        const QJsonObject e = QJsonDocument::fromJson(line).object();
        const QString ev = e.value("ev").toString();
        auto text = [&](const char* k) { return e.value(k).toString(); };
        if (ev == "hello") {
            modelName = text("model"), nCtx = e.value("n_ctx").toInt(), workspace = text("workspace");
            connected = e.value("ok").toBool(true), blocked = e.value("blocked").toBool(), destination = text("to").isEmpty() ? "local" : text("to");
            grants.clear();
            for (const auto& g : e.value("grants").toArray()) grants << qMakePair(g.toObject().value("path").toString(), g.toObject().value("write").toBool());
        } else if (ev == "shape") {
            shape = e;
            shape.remove("ev");
            // a looped model NOX started with a pass count of its own runs that many, not what its file says
            if (const int file = shape.value("loops").toInt(); llama && set.loops > 0 && file > 1) {
                const int now = set.loops;
                shape["mults"] = shape.value("mults").toDouble() + (now - file) * shape.value("loopMults").toDouble();
                shape["loops"] = now;
            }
        } else if (ev == "state") {
            busy = e.value("busy").toBool();
            if (busy) { used = true; idle.stop(); phase = "read", phaseDone = phaseTotal = rate = 0, chunks = 0; }
            else { phase.clear(); armIdle(); if (!nextServer.isEmpty()) QTimer::singleShot(0, this, [this] { moveOn(); }); }
        } else if (ev == "progress") {
            const double n = e.value("n").toDouble(), total = e.value("total").toDouble(), ms = e.value("ms").toDouble(), cache = e.value("cache").toDouble();
            phase = text("phase"), phaseDone = n, phaseTotal = total, rateMeasured = true;
            const double fresh = phase == "read" ? n - cache : n;
            rate = ms > 0 && fresh > 0 ? fresh * 1000 / ms : 0;
            if (phase == "write") contextUsed = int(total + n);
        } else if (ev == "text") {
            const QString kind = text("kind") == "reasoning" ? "reasoning" : "assistant", d = text("delta");
            if (d.isEmpty()) return true;
            const bool more = !messages.isEmpty() && messages.last().role == kind && !requestEnded;
            if (more) messages.last().text += d; else messages << Message{kind, d, {}};
            requestEnded = false;
            (kind == "reasoning" ? wrote.reasoning : wrote.answer) += double(d.size());
            if (phase != "write") { phase = "write", chunks = 0, rateMeasured = false, rate = 0; }
            if (chunks++ == 0) since.start();
            if (!rateMeasured && chunks > 4 && since.elapsed() > 400) rate = (chunks - 1) * 1000.0 / double(since.elapsed());     // a piece is a token, near enough
            if (more) { spoke(); return true; }
        } else if (ev == "task") {
            Task t{text("id"), text("title"), text("state"), {}};
            if (t.title.isEmpty()) t.title = t.id;
            for (const auto& d : e.value("deps").toArray()) t.deps << d.toVariant().toString();
            for (Task& x : tasks) if (x.id == t.id) { x = t; changed(); return true; }
            tasks << t;
        } else if (ev == "tool") {
            const Tool t{text("id"), text("name"), text("state"), e.value("task").toVariant().toString(), text("summary"), e.value("args").toObject()};
            phase.clear();                                            // the model is still while a tool works
            if (t.state != "running") for (Touched& f : files) recount(f);
            for (Tool& x : tools) if (x.id == t.id) { x = t; if (t.state != "running") phase = busy ? "read" : ""; changed(); return true; }
            tools << t;
            wrote.tools += double(QJsonDocument(t.args).toJson(QJsonDocument::Compact).size());
        } else if (ev == "file") {
            const QString p = text("path"), op = text("op").isEmpty() ? "read" : text("op");
            if (p.isEmpty()) return true;
            Touched f;
            f.path = p;
            if (!before.contains(p)) { if (e.contains("was")) before[p] = text("was").remove('\r'); else if (op == "read") if (const Text t = textOf(placeOf(p)); t.trouble.isEmpty()) before[p] = t.text; }
            for (int i = 0; i < files.size(); ++i) if (files[i].path == p) { f = files.takeAt(i); break; }
            ++f.ops[op], f.added += e.value("added").toInt(), f.removed += e.value("removed").toInt(), f.last = op;
            recount(f);
            files << f;                                               // the last touched is the last of the list
        } else if (ev == "context") {
            context.removeIf([&](const Source& s) { return s.name == text("source"); });
            context << Source{text("source"), e.value("tokens").toInt()};
        } else if (ev == "request") {
            requestEnded = true;                                      // what the next request writes is a new message
            const double p = e.value("prompt_n").toDouble(), c = e.value("cache_n").toDouble(), g = e.value("predicted_n").toDouble();
            totals.prompt += p, totals.cache += c, totals.predicted += g, totals.promptMs += e.value("prompt_ms").toDouble(), totals.predictedMs += e.value("predicted_ms").toDouble(), ++totals.n;
            contextUsed = int(p + c + g);
            if (const double ms = e.value("predicted_ms").toDouble(); ms > 0) rate = lastWrite = g * 1000 / ms, rateMeasured = true;
            if (const double ms = e.value("prompt_ms").toDouble(); ms > 0 && p > 0) lastRead = p * 1000 / ms;
            phase = busy ? "read" : "", phaseDone = phaseTotal = 0, chunks = 0;
        } else if (ev == "approve") {
            approvals << Approval{text("id"), text("name"), text("text"), e.value("args").toObject(), {}};
            mark(text("id"), "waiting");
            if (text("name") == "desktop")                            // in the desktop's own words
                shell.call({"label", e.value("args").toObject().value("action").toString()}, [this, id = text("id")](bool ok, const QString& said) {
                    if (ok && !said.trimmed().isEmpty()) for (Approval& a : approvals) if (a.id == id) { a.text = said.trimmed(); changed(); }
                });
            if (static const QRegularExpression dress("^(theme|preset|palette):"); text("name") == "desktop" && dress.match(approvals.last().args.value("action").toString()).hasMatch())
                shell.call({"look", approvals.last().args.value("action").toString()}, [this, id = text("id")](bool ok, const QString& said) {
                    const QJsonObject look = ok ? QJsonDocument::fromJson(said.toUtf8()).object() : QJsonObject();
                    if (!look.isEmpty()) for (Approval& a : approvals) if (a.id == id) { a.look = look; changed(); }
                });
            wanted();
        } else if (ev == "ask") {
            Question q{text("id"), text("question"), {}};
            for (const auto& o : e.value("options").toArray()) q.options << o.toVariant().toString();
            asks << q;
            wanted();
        } else if (ev == "tell") {                                    // more about one part of the desktop: read, never done
            shell.call({"tell", text("part")}, [this, id = text("id"), part = text("part")](bool ok, const QString& said) {
                const bool there = ok && !said.trimmed().isEmpty();
                command({{"cmd", "result"}, {"id", id}, {"ok", there}, {"text", there ? said.trimmed() : "the desktop tells nothing about " + part}});
            });
        } else if (ev == "action") {
            act(text("id"), text("action"));
        } else if (ev == "info" || ev == "error") {
            if (ev == "info" && text("text") == "a new conversation") return true;      // the empty window says it
            if (ev == "error") lastError = text("text");
            messages << Message{ev, text("text"), {}};
        } else if (ev == "done") {
            busy = false, phase.clear(), approvals.clear(), asks.clear();       // stopped while one waited: it waits no more
            if (!nextServer.isEmpty()) QTimer::singleShot(0, this, [this] { moveOn(); });
            wanted();
        } else return false;
        changed();
        return true;
    }
    QJsonObject state() const {                                       // for the desktop, and the tests
        QJsonArray m, a, q, t;
        for (const Message& x : messages) m.append(QJsonObject{{"role", x.role}, {"text", x.text}, {"attached", QJsonArray::fromStringList(x.attached)}});
        for (const Approval& x : approvals) a.append(QJsonObject{{"id", x.id}, {"name", x.name}, {"args", x.args}, {"text", x.text}});
        for (const Question& x : asks) q.append(QJsonObject{{"id", x.id}, {"question", x.question}, {"options", QJsonArray::fromStringList(x.options)}});
        for (const Attached& x : attachments) t.append(x.name);
        return {{"connected", connected}, {"busy", busy}, {"mode", set.mode}, {"model", modelName}, {"workspace", workspace}, {"server", set.server}, {"to", destination}, {"blocked", blocked}, {"external", external},
                {"overrideStep", overrideStep}, {"error", lastError}, {"messages", m}, {"approvals", a}, {"asks", q}, {"attachments", t}, {"starting", starting}, {"serving", serving()}, {"idleStopped", idleStopped}, {"phase", phase}};
    }

private:
    QPointer<QProcess> engine, llama, ollama, finder;
    bool again = false, ending = false, requestEnded = false, used = false, resuming = false, flushAfterExit = false;
    QList<QJsonObject> queued;
    std::optional<QJsonObject> pending;
    QString wantStart;                                                // a file the desktop asked to start, until what there is has been looked at
    void startWanted() {
        if (wantStart.isEmpty()) return;
        const QString file = std::exchange(wantStart, {});
        if (!startModel(file))
            messages << Message{"info", QFileInfo(file).fileName() + " was not started: " + (llamaServer.isEmpty() ? "llama-server is not installed" : !isHere(set.server) ? "the address in the settings is not this computer" : busy ? "an answer is being written" : llama ? "NOX runs another model" : "no address here is free"), {}};
    }
    QTimer idle, waitModel, settle;
    QJsonObject dressing;                                             // the look just allowed, until the shell says it is on
    QString settleId, settleAction;
    int settleTries = 0;
    int tries = 0, chunks = 0;
    QElapsedTimer since;
    QByteArray buffer;

    static bool isHere(const QString& url) { return Settings::isHere(url); }
    QString workspaceFor(const QList<Attached>& list) const {
        if (!set.workspace.isEmpty()) return expand(set.workspace);
        for (const Attached& a : list) if (!a.path.isEmpty()) return a.dir ? a.path : QFileInfo(a.path).path();
        return {};
    }
    void start() {
        QStringList args{"--server", set.server, "--mode", set.mode, "--write", set.write, "--exec", set.exec, "--outside", set.outside};
        QString ws = workspaceFor(attachments);
        if (ws.isEmpty()) ws = workspace;                             // the engine that was here before
        if (ws.isEmpty()) { ws = envDir("XDG_DATA_HOME", "/.local/share") + "/nox/work"; QDir().mkpath(ws); }      // a folder of its own
        args << "--workspace" << ws;
        if (!set.model.isEmpty()) args << "--model" << set.model;
        if (external) args << "--external";
        if (set.zoriafs && !mount.isEmpty()) args << "--zoriafs" << mount;
        engine = new QProcess(this);
        engine->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        connect(engine, &QProcess::readyReadStandardOutput, this, [this] {
            buffer += engine->readAllStandardOutput();
            for (qsizetype nl; (nl = buffer.indexOf('\n')) >= 0;) { const QByteArray l = buffer.left(nl); buffer.remove(0, nl + 1); handle(l); }
        });
        connect(engine, &QProcess::finished, this, [this](int code, QProcess::ExitStatus st) {
            engine->deleteLater(), engine = nullptr;
            buffer.clear();
            const bool asked = ending;
            connected = busy = ending = false, phase.clear(), approvals.clear(), asks.clear();
            if (!asked && (st != QProcess::NormalExit || code != 0)) { lastError = "the engine stopped"; messages << Message{"error", lastError + " (" + QString::number(code) + "); the next message starts a new one, which does not remember this conversation", {}}; }
            if (flushAfterExit) { flushAfterExit = false; flush(); }
            const auto q = queued;
            queued.clear();
            for (const QJsonObject& c : q) command(c);
            wanted();
            changed();
        });
        connect(engine, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { engine->deleteLater(), engine = nullptr; busy = false; messages << Message{"error", "the engine does not start", {}}; changed(); } });
        engine->start(self(), args);
    }
    QJsonObject say(const QString& t) {                               // the words join the conversation; the command that sends them
        QStringList names;
        QJsonArray along;
        for (const Attached& a : attachments) { names << a.name; along.append(a.path.isEmpty() ? QJsonObject{{"name", a.name}, {"text", a.text}} : QJsonObject{{"name", a.name}, {"path", a.path}}); }
        messages << Message{"user", t, names};
        const QJsonObject c{{"cmd", "send"}, {"text", t}, {"attach", along}};
        if (!engine && set.workspace.isEmpty() && workspace.isEmpty()) workspace = workspaceFor(attachments);
        attachments.clear();
        changed();
        return c;
    }
    void go(QJsonObject c) {                                          // the desktop as it is now goes along, when there is one
        busy = true, idle.stop(), changed();                          // until the engine says so itself
        if (!shell.there() || set.mode == "code") { command(c); return; }           // a coding job starts from the project instead (project.hpp)
        shell.call({"desktop"}, [this, c](bool ok, const QString& page) mutable { if (ok && !page.trimmed().isEmpty()) c["desktop"] = page; command(c); });
    }
    void flush() {
        if (ending) { flushAfterExit = true; return; }
        const auto p = pending;
        pending.reset();
        resuming = false;
        if (p) go(*p);
    }
    QProcess* child(std::function<void(int)> ended) {
        auto* p = new QProcess(this);
        p->setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });      // whatever ends NOX, no model stays behind in memory
        p->setStandardOutputFile(QProcess::nullDevice());
        p->setStandardErrorFile(QProcess::nullDevice());
        connect(p, &QProcess::finished, this, [this, p, ended](int code) { p->deleteLater(); if (llama == p) llama = nullptr; if (ollama == p) ollama = nullptr; ended(code); findModels(); changed(); });
        connect(p, &QProcess::errorOccurred, this, [this, p, ended](QProcess::ProcessError e) { if (e != QProcess::FailedToStart) return; p->deleteLater(); if (llama == p) llama = nullptr; if (ollama == p) ollama = nullptr; ended(-1); changed(); });
        return p;
    }
    void startFailed(const QString& why) {
        if (starting.isEmpty()) return;
        lastError = why, starting.clear(), waitModel.stop();
        const bool lost = pending.has_value();
        pending.reset(), resuming = false;
        messages << Message{"error", why + (lost ? "; the message was not sent" : ""), {}};
    }
    void modelIsUp() {
        starting.clear(), waitModel.stop();
        if (resuming || pending) {
            if (connected || !engine) flush(); else { flushAfterExit = true; stopEngine(); }      // an engine that never met a model meets this one afresh
            return;
        }
        stopEngine();
        messages << Message{"info", "the model is up", {}};
    }
    void stillWaiting() {
        if ((!llama && !ollama) || ++tries > 120) { waitModel.stop(); startFailed("the model did not come up"); changed(); return; }
        findModels();
    }
    // Done with, the models leave memory: a server NOX started is stopped and comes back with the next request; one it did
    // not start is asked to let its models go where it can. One that is elsewhere is never touched.
    void armIdle() {
        const int test = qEnvironmentVariable("ZORIA_TEST") == "1" ? qEnvironmentVariableIntValue("ZORIA_NOX_IDLE_MS") : 0;
        if (used && !busy && set.unloadAfter > 0) idle.start(test > 0 ? test : set.unloadAfter * 60000); else idle.stop();
    }
    void letGo() {
        if (busy || waiting() || !starting.isEmpty()) { armIdle(); return; }
        used = false;
        const QString after = QString::number(set.unloadAfter) + (set.unloadAfter == 1 ? " idle minute" : " idle minutes");
        if (ollama || llama) {
            const bool o = ollama;
            const QString here = o ? ollamaUrl() : llamaAt;
            idleStopped = o ? QString("ollama") : set.modelFile;
            servers.removeIf([&](const Server& s) { return s.url == here; });
            (o ? ollama : llama)->terminate();
            note((o ? "stopped Ollama after " : "let the model go after ") + after);
            messages << Message{"info", (o ? "Ollama and its models left memory after " : "the model left memory after ") + after + "; the next request starts it again", {}};
            changed();
        } else if (!external) {
            auto* p = new QProcess(this);
            connect(p, &QProcess::finished, this, [this, p, after] {
                QStringList gone;
                for (const auto& v : QJsonDocument::fromJson(p->readAllStandardOutput()).object().value("unloaded").toArray()) gone << v.toString();
                p->deleteLater();
                if (gone.isEmpty()) return;
                note("let " + gone.join(", ") + " go after " + after);
                messages << Message{"info", gone.join(", ") + " left memory after " + after, {}};
                changed();
            });
            p->start(self(), {"--unload", "--server", set.server});
        }
    }
    void mark(const QString& id, const QString& state) { for (Tool& t : tools) if (t.id == id) t.state = state; }
    void act(const QString& id, const QString& action) {              // approved; the shell runs it, if it is one it offers
        shell.call({"act", action}, [this, id, action](bool ok, const QString& said) {
            const QString what = said.trimmed();
            if (!ok || what.isEmpty()) { command({{"cmd", "result"}, {"id", id}, {"ok", false}, {"text", "not an action this desktop offers: " + action}}); return; }
            note("did on the desktop · " + what + " (" + action + ")");
            messages << Message{"info", "desktop: " + what, {}};
            if (const QJsonObject d = std::exchange(dressing, {}); !d.isEmpty() && !d.value("undo").toBool()) {
                const QString kind = d.value("kind").toString();
                back = {d.value("name").toString() + (kind == "palette" ? " is on, and kept among your palettes." : " is on."),
                        kind == "preset" ? "BACK TO THE LOOK BEFORE" : "BACK TO THE COLOURS BEFORE", kind == "preset" ? "preset:undo" : "theme:undo"};
            }
            changed();
            if (set.mode == "desktop") { settleId = id, settleAction = action, settleTries = 8; settle.start(600); }      // it reads the desktop again once the windows have settled
            else command({{"cmd", "result"}, {"id", id}, {"ok", true}, {"text", "done: " + action}});
        });
    }
    void keepExternal() {
        QDir().mkpath(stateDir());
        QSaveFile f(stateDir() + "/external.json");
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject{{"external", external}, {"since", QDateTime::currentDateTime().toString(Qt::ISODate)}}).toJson()); f.commit(); }
    }

public:
    QString mount, shellModels;                                       // ZORIAFS, when it is mounted, and the folder the shell downloads models to
    void meetShell() {
        shell.call({"about"}, [this](bool ok, const QString& said) {
            const QJsonObject o = ok ? QJsonDocument::fromJson(said.toUtf8()).object() : QJsonObject();
            const QString now = o.value("mount").toString(), models = expand(o.value("models").toString());
            if (models != shellModels) { shellModels = models; if (finder) again = true; else findModels(); }
            if (now == mount) return;
            mount = now;
            if (engine) command({{"cmd", "zoriafs"}, {"path", set.zoriafs ? mount : QString()}});
        });
    }
};

}  // namespace nox
