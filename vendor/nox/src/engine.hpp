// engine.hpp — NOX's engine, a process of its own without a window (nox --server ...; Native Orchestrator of eXecution):
// Hermeticus's loop in C++. It talks to a local llama-server and to the window (core.hpp), one JSON
// object a line: commands on stdin, events on stdout (the protocol below). The window draws the work four ways from the
// events: a network of tasks (`task`, `tool`), a tree of files (`file`) and a flow of tokens and work (`context`,
// `request`). Everything that changes something waits for the user (`approve`), an action on the desktop too (`action`,
// run by the desktop shell). Files stay inside the workspace; its commands run in bwrap (sandbox.hpp).
//
// What it may do is the user's (ROADMAP 25): --write and --exec are ask (wait for a click), allow, or never (the tool is
// not even offered); a path outside the workspace asks first (--outside ask), is let through (allow) or refused (never),
// and "always" on that question grants the folder for the rest of the conversation. --mode picks what it is for: general,
// desktop (it acts on the desktop through desktop.md's actions) or code (a project: read, change, run its tests).
//
// It runs on local models only (PRESETS D45): a server that is not on this machine or the user's own network is refused,
// nothing is sent to it, until the user overrode that on purpose in the window (--external). Then every request says
// where it goes (`request.to`), and the provider's key comes from the Secret Service (secret-tool: service zoria-nox,
// host <its host>), never from a file or the command line.
//
//   nox --where URL                 "local", or the host a request to that address would leave for
//   nox --models [--server URL]     which llama-servers answer on this machine and which GGUF files it has, as JSON
//   nox --unload [--server URL]     ask that server to let its models go (router-mode llama-server, Ollama), as JSON
//
//   nox --server URL [--workspace DIR] [--model NAME] [--max-tokens N] [--max-steps N]
//              [--mode general|desktop|code] [--write ask|allow|never] [--exec ask|allow|never] [--outside ask|allow|never]
//
// Events (stdout, "ev"): hello {model, n_ctx, workspace, server, ok, mode, write, exec, outside, grants} · state {busy} · text {kind, delta} ·
//   task {id, title, state, deps} ("goal" is the request) · tool {id, name, args, state, task, summary} ·
//   file {path, op, tool, added, removed, was} · context {source, tokens} · request {prompt_n, cache_n, predicted_n,
//   prompt_ms, predicted_ms} · approve {id, name, args, text} · ask {id, question, options} · action {id, action} ·
//   info {text} · error {text} · done {} · shape {layers, width, mats, ...} (gguf.hpp; {} when the server does not tell) ·
//   progress {phase: read | write, n, total, ms}: a few times a second, when the server measures as it goes
// Commands (stdin, "cmd"): send {text, attach: [{name, path} | {name, text}], desktop} · approve {id, answer: once |
//   always | deny, feedback} · answer {id, text} · result {id, ok, text} · stop · reset · workspace {path} ·
//   mode {name} · policy {write, exec, outside} · grant {path, write} · revoke {path}
#pragma once
#include "llm.hpp"
#include "tools.hpp"
#include "desktop.hpp"
#include "project.hpp"
#include "code.hpp"

#include <QCommandLineParser>
#include <QDirIterator>
#include <QProcess>
#include <QCoreApplication>
#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>

namespace engine {
using namespace nox;

inline void out(QJsonObject o, const char* ev) {
    o.insert("ev", ev);
    const QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    fwrite(line.constData(), 1, size_t(line.size()), stdout);
    fflush(stdout);
}
inline int estimate(const QString& s) { return int(s.size() / 3.6 + 0.5); }     // ~3.6 characters a token

static const char* SYSTEM = R"(You are NOX, a local agent on the user's desktop (Linux). Workspace: %1.
Use tools to act; do not guess file contents.
- Explore with ls/grep/read (no approval needed), not bash. Read only the lines you need.
- Change files with edit (copy old text exactly). Use write only for new files; long ones in parts (append=true).
- Never write files through bash (no cat/echo/heredoc).
- For work with 2+ steps, set the tasks first and keep them current: [>] the one you are on, [x] done ones.
  A task that needs others first ends with <- and their numbers.
- The desktop's state comes as desktop.md. To act on the desktop, call the tool made for it (new_theme, theme, preset,
  window, open_app, remember, timer, volume, download) or desktop for the rest; look_up reads more about it. The call is the question: the user answers it on a card.
- If unsure what the user wants, call ask.
- When done, reply with a short summary. Be brief. No filler.)";
static const char* SYSTEM_DESKTOP = R"(You are NOX, the agent of the user's desktop (ZORIA, Linux). You see the desktop as desktop.md, which comes
fresh with every message and again after every action: the windows, the workspaces, the warnings, the notifications,
what is playing, and the list of actions you may ask for.
- To do something, call the tool made for it: new_theme makes new colours, theme wears colours that exist, preset changes
  the whole look; window, open_app, remember, timer, volume and download do what they say; desktop does the rest. One
  call at a time. look_up reads more about the computer (system, sound, timers, today, network...) and needs no yes.
- The call IS the question: the user sees it on a card and says yes or no there. Never ask first whether you may, and do
  not weigh up whether they meant it. Do exactly what was asked, not the nearest thing: someone who wants a new theme does
  not want the next one in the list.
- When a detail is open (which colours, what name), choose it yourself with taste; they can ask for another.
- If no tool does what was asked, say so in one sentence and name the closest thing you can do. Do not do that instead.
- After an action, read the new desktop.md before the next one.
- A question about the desktop is answered from desktop.md: do not act when only asked.
- Files are in %1: use ls/grep/read only when the request is about files.
- If unsure what the user wants, call ask.
- When done, say in one sentence what you did. No filler.)";
static const char* SYSTEM_CODE = R"(You are NOX, a coding agent working in the project at %1 (Linux). You have a workbench: use it.
- grep, ls and read find the place (no approval needed). Read the lines you need, do not guess what code says.
- edit changes a file (copy the old text exactly); write makes a new one, long ones in parts (append=true).
  Never write files through a shell.
- check looks a file over without running it: call it after every edit, and mend what it finds.
- compile builds C and C++ with gcc or clang and can run the result; try a hard mistake with the other compiler or with
  -fsanitize=address,undefined. bash runs everything else: the project's build and tests, git, gdb, cargo, cmake...
  fish runs fish code, python runs Python. Write each in its own language: fish is not bash.
- Work so: find, change, check, build, test. The smallest change that does the job, in the style of the code around it.
  A failure is yours to fix or to report with its words, never to hide.
- What was changed before you began is the user's: leave it, never undo it. Never commit, push, install packages or
  delete files unless they asked for exactly that.
- For work with 2+ steps, set the tasks first and keep them current: [>] the one you are on, [x] done ones.
  A task that needs others first ends with <- and their numbers.
- A call that runs or changes something is itself the question: the user answers it on a card. Do not ask first.
  If what they want is unclear, call ask, once.
- When done, reply with what changed and where (path:line), and what you ran. Be brief. No filler.)";
static const char* NUDGE = "Your last reply was empty. Either call a tool or answer the user.";

class Agent {
public:
    Sandbox sb;
    Tools tools{sb};
    Llm llm;
    ServerInfo si;
    QString model;
    int maxTokens = 4096, maxSteps = 40;
    bool external = false;                                      // the user overrode "local models only" (PRESETS D45)
    QString away;                                               // the host requests leave for; "" when the server is local
    QString testAway;
    bool blocked() const { return !away.isEmpty() && !external; }
    QString mode = "general";                                   // general | desktop | code
    QString polWrite = "ask", polExec = "ask", polOutside = "ask";   // ask | allow | never
    static QString level(const QString& v, const QString& now) { return v == "ask" || v == "allow" || v == "never" ? v : now; }
    QString systemPrompt() const {
        QString s = QString(mode == "desktop" ? SYSTEM_DESKTOP : mode == "code" ? SYSTEM_CODE : SYSTEM).arg(sb.root());
        if (sb.hasZoriafs() && mode != "code")
            s += "\n- Live desktop files are available read-only at /zoria (win/, panels/, pins/, tasks/, media/, alerts/, sonar/, strata/, events.log); inspect them with ls/read/grep or zoria, and call zoria (user-confirmed) to write safe desktop controls.";
        if (mode == "code" && polExec != "never") s += bench.words();
        return s;
    }
    // the tools it is offered: one the user's settings never allow is not even shown to the model
    Workbench bench;                                            // what a coding job can use here
    Desktop desk;                                               // what the desktop's last page said it can do
    QJsonArray toolSchemas() const {
        QJsonArray out;
        if (mode == "desktop") out = desk.schemas();            // its own first: a small model takes what it reads first
        for (const auto& v : schemas()) {
            const QString n = v.toObject().value("function").toObject().value("name").toString();
            if ((n == "write" || n == "edit") && polWrite == "never") continue;
            if (n == "bash" && polExec == "never") continue;
            if (n == "zoria" && (!sb.hasZoriafs() || mode == "code")) continue;
            out.append(v);
        }
        if (mode == "code") for (const auto& v : bench.schemas(polExec != "never")) out.append(v);
        if (mode == "general") for (const auto& v : desk.schemas()) out.append(v);
        return out;
    }
    QJsonObject helloEvent() const {
        QJsonArray g;
        for (const auto& x : sb.grants) g.append(QJsonObject{{"path", x.dir}, {"write", x.write}});
        return {{"model", model.isEmpty() ? si.model : model}, {"n_ctx", si.nCtx}, {"workspace", sb.root()}, {"server", llm.url}, {"ok", si.ok},
                {"mode", mode}, {"write", polWrite}, {"exec", polExec}, {"outside", polOutside}, {"grants", g},
                {"zoriafs", sb.hasZoriafs()},
                {"to", away.isEmpty() ? QString("local") : away}, {"external", external}, {"blocked", blocked()}};
    }

    Agent(const QString& server, const QString& workspace, const QString& m) : sb(workspace), llm(server), model(m) {
        tools.cancel = &cancel;
        llm.wanted = model;
        reset();
    }

    static const char* refusal() {
        return "this address is not on your computer or your network. NOX runs on local models only; sending anything there has to be allowed on purpose, in its window";
    }
    void hello() {
        away = testAway.isEmpty() ? externalHost(llm.url) : testAway;
        if (blocked()) {                                        // nothing is sent, not even a question about its models
            si = ServerInfo();
            out(helloEvent(), "hello");
            out({{"text", QString(refusal())}}, "error");
            return;
        }
        if (!away.isEmpty()) {
            llm.hosted = true;
            QProcess st;                                        // the key: from the Secret Service only
            st.start("secret-tool", {"lookup", "service", "zoria-nox", "host", away});
            if (st.waitForFinished(8000) && st.exitCode() == 0) llm.key = st.readAllStandardOutput().trimmed();
            if (llm.key.isEmpty()) out({{"text", "no key for " + away + " in the keyring (Provider key, in the model's menu)"}}, "info");
        }
        si = llm.info();
        out(helloEvent(), "hello");
        out(si.shape, "shape");
        if (!si.ok) out({{"text", "no llama-server answers at " + llm.url}}, "error");
    }

    void reset() {
        messages = QJsonArray{QJsonObject{{"role", "system"}, {"content", systemPrompt()}}};
        told.clear();
        tasks.clear();
        allowed.clear();
        systemSent = false;
    }

    // ------------------------------------------------------------------------------------------- commands
    void command(const QJsonObject& c) {
        const QString cmd = c.value("cmd").toString();
        if (cmd == "send") {
            if (busy) { out({{"text", "busy: wait for the current turn, or stop it"}}, "error"); return; }
            QTimer::singleShot(0, [this, c] { turn(c); });          // out of the stdin handler: the turn waits on stdin
        } else if (cmd == "approve" || cmd == "answer" || cmd == "result") {
            answers.insert(c.value("id").toString(), c);
            if (wait) wait->quit();
        } else if (cmd == "stop") {
            cancel = true;
            if (wait) wait->quit();
        } else if (cmd == "reset") {
            if (!busy) reset(), out({{"text", "a new conversation"}}, "info");
        } else if (cmd == "workspace") {
            if (busy) { out({{"text", "busy"}}, "error"); return; }
            sb.setRoot(c.value("path").toString());
            reset();
            out(helloEvent(), "hello");
        } else if (cmd == "mode") {
            if (busy) { out({{"text", "busy"}}, "error"); return; }
            const QString m = c.value("name").toString();
            mode = m == "desktop" || m == "code" ? m : "general";
            reset();                                            // another job: another system prompt, a new conversation
            if (!c.value("quiet").toBool()) out(helloEvent(), "hello");
        } else if (cmd == "policy") {                           // takes hold at once, in the middle of a turn too
            polWrite = level(c.value("write").toString(), polWrite);
            polExec = level(c.value("exec").toString(), polExec);
            polOutside = level(c.value("outside").toString(), polOutside);
            systemSent = false;                                 // the tools offered may have changed
            if (!c.value("quiet").toBool()) out(helloEvent(), "hello");
        } else if (cmd == "grant" || cmd == "revoke") {
            const QString path = c.value("path").toString();
            if (cmd == "grant") sb.grant(path, c.value("write").toBool()); else sb.revoke(path);
            out(helloEvent(), "hello");
        } else if (cmd == "zoriafs") {
            ++mountGeneration;
            allowed.removeIf([](const QString& key) { return key.startsWith("zoria:"); });
            sb.setZoriafs(c.value("path").toString());
            if (!messages.isEmpty()) messages[0] = QJsonObject{{"role", "system"}, {"content", systemPrompt()}};
            systemSent = false;
            if (!c.value("quiet").toBool()) out(helloEvent(), "hello");
        }
    }

private:
    QJsonArray messages;
    QSet<QString> told;                                               // files whose text before the first change was said
    QSet<QString> allowed;
    std::atomic<bool> cancel{false};
    bool busy = false, systemSent = false;
    QHash<QString, QJsonObject> answers;
    QEventLoop* wait = nullptr;
    friend struct NoxFsTest;
    quint64 mountGeneration = 0;
    int seq = 0;
    QElapsedTimer sinceProgress;
    QString lastPhase;
    struct Task { QString title, state; QStringList deps; };
    QList<Task> tasks;

    QJsonObject waitFor(const QString& id) {
        QEventLoop loop;
        wait = &loop;
        while (!answers.contains(id) && !cancel) loop.exec();
        wait = nullptr;
        return answers.take(id);
    }
    QString currentTask() const {
        for (int i = 0; i < tasks.size(); i++) if (tasks[i].state == "doing") return QString("t%1").arg(i + 1);
        for (int i = 0; i < tasks.size(); i++) if (tasks[i].state == "todo") return QString("t%1").arg(i + 1);
        return "goal";
    }
    void context(const QString& source, const QString& text) {
        if (const int n = estimate(text); n > 0) out({{"source", source}, {"tokens", n}}, "context");
    }

    // ------------------------------------------------------------------------------------------- a turn
    void turn(const QJsonObject& c) {
        cancel = false;
        busy = true;
        out({{"busy", true}}, "state");
        if (blocked()) {
            out({{"text", QString(refusal())}}, "error");
            busy = false;
            out({{"busy", false}}, "state");
            out({}, "done");
            return;
        }
        if (!si.ok) { si = llm.info(); if (si.ok) { out(helloEvent(), "hello"); out(si.shape, "shape"); } }
        if (mode == "code" && !bench.looked && polExec != "never") {
            bench.look(sb);
            messages[0] = QJsonObject{{"role", "system"}, {"content", systemPrompt()}}, systemSent = false;
        }
        if (const QString d = c.value("desktop").toString(); !d.isEmpty()) {
            const QJsonArray had = desk.schemas();             // (in code the desktop is not there)
            desk.read(d);
            if (desk.schemas() != had) systemSent = false;
        }
        if (!systemSent) { context("system", messages.at(0).toObject().value("content").toString() + QJsonDocument(toolSchemas()).toJson()); systemSent = true; }
        const QString text = c.value("text").toString();
        QString content;
        if (mode == "code" && messages.size() == 1)
            if (const QString p = project::page(sb, polExec != "never"); !p.isEmpty()) {
                content += "[project]\n" + p + "\n[/project]\n\n";
                context("project", p);
            }
        if (const QString d = c.value("desktop").toString(); !d.isEmpty() && mode != "code") {
            content += "[desktop.md]\n" + d.trimmed() + "\n[/desktop.md]\n\n";
            context("desktop", d);
        }
        for (const auto& av : c.value("attach").toArray()) {
            const QJsonObject a = av.toObject();
            QString name = a.value("name").toString(), body = a.value("text").toString();
            if (a.contains("path")) {
                QFile f(a.value("path").toString());
                if (name.isEmpty()) name = QFileInfo(f).fileName();
                if (f.open(QIODevice::ReadOnly)) {
                    const QByteArray data = f.read(64 * 1024);
                    body = data.left(4096).contains('\0') ? QString("(binary file, %1 bytes)").arg(f.size())
                                                          : clip(QString::fromUtf8(data), 20000);
                } else body = "(the file cannot be read)";
                body = "path: " + a.value("path").toString() + "\n" + body;
            }
            content += "[attached: " + name + "]\n" + body.trimmed() + "\n[/attached]\n\n";
            context("attach:" + name, body);
        }
        content += text;
        context("user", text);
        messages.append(QJsonObject{{"role", "user"}, {"content", content}});
        tasks.clear();
        out({{"id", "goal"}, {"title", text.trimmed().section('\n', 0, 0).left(120)}, {"state", "doing"}, {"deps", QJsonArray()}}, "task");
        steps();
        out({{"id", "goal"}, {"title", text.trimmed().section('\n', 0, 0).left(120)}, {"state", cancel ? "dropped" : "done"}, {"deps", QJsonArray()}}, "task");
        // A question that got nothing, no word and no tool call, leaves the conversation. Kept, it would stand beside the next
        // one: many models' templates refuse two of the user's messages in a row, and every request after them; and what the
        // user stopped could still be done along with what they ask next.
        const bool dropped = messages.last().toObject().value("role").toString() == "user";
        if (dropped) messages.removeLast();
        if (cancel) out({{"text", dropped ? "stopped; the model will not remember this message" : "stopped"}}, "info");
        else if (dropped) out({{"text", "the model will not remember this message: send it again, with what was attached"}}, "info");
        busy = false;
        out({{"busy", false}}, "state");
        out({}, "done");
    }

    static bool validArgs(const QString& raw) {
        QJsonParseError err;
        const QJsonDocument d = QJsonDocument::fromJson(raw.isEmpty() ? QByteArray("{}") : raw.toUtf8(), &err);
        return err.error == QJsonParseError::NoError && d.isObject();
    }
    bool prune(int keepLast = 6) {
        bool any = false;
        for (int i = 1; i < messages.size() - keepLast; i++) {
            QJsonObject m = messages[i].toObject();
            if (m.value("role").toString() == "tool" && m.value("content").toString().size() > 200) {
                m["content"] = "[older tool output removed to save context]";
                messages[i] = m, any = true;
            }
        }
        return any;
    }

    void steps() {
        QStringList recent;
        bool nudged = false, retried = false;
        int cut = 0;
        for (int step = 0; step < maxSteps && !cancel; step++) {
            if (!away.isEmpty()) out({{"text", "this request leaves your computer for " + away}}, "info");     // every time
            QJsonArray sending = messages;
            if (nudged) {                                      // only in this request, never in the conversation
                QJsonObject last = sending.last().toObject();
                if (last.value("role").toString() == "user") {
                    last["content"] = last.value("content").toString() + "\n\n" + NUDGE;
                    sending[sending.size() - 1] = last;
                } else sending.append(QJsonObject{{"role", "user"}, {"content", NUDGE}});
            }
            Completion c = llm.chat(sending, toolSchemas(), model.isEmpty() ? si.model : model, maxTokens,
                [](const QString& kind, const QString& delta) { out({{"kind", kind}, {"delta", delta}}, "text"); },
                [](const QString&) {}, &cancel,
                [this](const QJsonObject& p) {                      // often enough to look alive, seldom enough to cost nothing
                    if (lastPhase == p.value("phase").toString() && sinceProgress.isValid() && sinceProgress.elapsed() < 200) return;
                    lastPhase = p.value("phase").toString();
                    sinceProgress.start();
                    out(p, "progress");
                });
            if (c.t.promptN || c.t.predictedN || c.t.cacheN)
                out({{"prompt_n", c.t.promptN}, {"cache_n", c.t.cacheN}, {"predicted_n", c.t.predictedN},
                     {"prompt_ms", c.t.promptMs}, {"predicted_ms", c.t.predictedMs}, {"to", away.isEmpty() ? QString("local") : away}}, "request");
            if (c.cancelled) {
                const QString said = c.message.value("content").toString();
                if (!said.trimmed().isEmpty()) messages.append(QJsonObject{{"role", "assistant"}, {"content", said + " [interrupted]"}});
                return;
            }
            if (!c.error.isEmpty()) {
                const QString low = c.error.toLower();
                if (!retried && (low.contains("exceed") || low.contains("context size") || low.contains("too long")) && prune()) {
                    retried = true;
                    out({{"text", "the prompt was longer than the context: older tool outputs removed, trying again"}}, "info");
                    step--;
                    continue;
                }
                // what did come stays in the conversation, marked, so "go on" has something to go on from; a tool call in a
                // broken-off answer is never run
                const QString said = c.message.value("content").toString();
                if (!said.trimmed().isEmpty()) messages.append(QJsonObject{{"role", "assistant"}, {"content", said + " [cut off]"}});
                out({{"text", c.cut && !said.trimmed().isEmpty() ? c.error + "; say 'continue' to go on, or ask again" : c.error}}, "error");
                return;
            }
            const bool thought = !c.message.value("reasoning_content").toString().trimmed().isEmpty();
            QJsonObject msg = c.message;
            msg.remove("reasoning_content");                    // the history keeps answers, not the thinking
            if (msg.value("tool_calls").toArray().isEmpty() && msg.value("content").toString().trimmed().isEmpty()) {
                // no answer: asked for once more, then said out loud. The empty message is not kept (some servers refuse a
                // conversation that holds one)
                if (c.finish == "length") {
                    out({{"text", thought ? "the model used up its output limit on thinking and gave no answer; raise the limit or ask for something smaller"
                                          : "the output limit was reached before the answer began"}}, "error");
                    return;
                }
                if (nudged) {
                    out({{"text", thought ? "the model thought about it twice and gave no answer; ask again in other words, or try another model"
                                          : "the model gave no answer, twice; ask again in other words, or try another model"}}, "error");
                    return;
                }
                nudged = true;
                continue;
            }
            nudged = false;
            messages.append(msg);
            context("assistant", msg.value("content").toString() + QJsonDocument(msg.value("tool_calls").toArray()).toJson());
            const QJsonArray calls = msg.value("tool_calls").toArray();
            bool broken = c.finish == "length" && !calls.isEmpty();
            for (const auto& cv : calls) if (!validArgs(cv.toObject().value("function").toObject().value("arguments").toString())) broken = true;
            if (broken) {
                // a cut-off or malformed call is never run, and never stays in the history as broken JSON
                QJsonArray fixed;
                for (const auto& cv : calls) {
                    QJsonObject call = cv.toObject(), f = call.value("function").toObject();
                    if (!validArgs(f.value("arguments").toString())) f["arguments"] = "{}";
                    call["function"] = f;
                    fixed.append(call);
                }
                msg["tool_calls"] = fixed;
                messages[messages.size() - 1] = msg;
                for (const auto& cv : fixed) {
                    const QString name = cv.toObject().value("function").toObject().value("name").toString();
                    messages.append(QJsonObject{{"role", "tool"}, {"tool_call_id", cv.toObject().value("id").toString()}, {"name", name},
                        {"content", c.finish == "length"
                            ? "error: this " + name + " call was cut off at the output limit before its arguments were complete, so it was NOT run. Write long files in parts (append=true)."
                            : "error: the arguments of this " + name + " call were not valid JSON, so it was NOT run. Try again."}});
                }
                if (++cut >= 3) { out({{"text", "gave up on this step after 3 broken tool calls"}}, "info"); return; }
                continue;
            }
            if (calls.isEmpty()) {
                if (c.finish == "length") out({{"text", "the answer hit the output limit; say 'continue' to go on"}}, "info");
                return;
            }
            int done = 0;
            for (const auto& cv : calls) {
                const QJsonObject call = cv.toObject(), f = call.value("function").toObject();
                const QString name = toolAlias(f.value("name").toString());
                const QJsonObject args = normalize(QJsonDocument::fromJson(f.value("arguments").toString().toUtf8()).object());
                const ToolResult r = runTool(name, args, recent);
                messages.append(QJsonObject{{"role", "tool"}, {"tool_call_id", call.value("id").toString()},
                                            {"name", f.value("name").toString()}, {"content", r.text}});
                done++;
                if (cancel) break;
            }
            for (int i = done; i < calls.size(); i++) {            // every call gets an answer, or the next request fails
                const QJsonObject call = calls[i].toObject();
                messages.append(QJsonObject{{"role", "tool"}, {"tool_call_id", call.value("id").toString()},
                    {"name", call.value("function").toObject().value("name").toString()}, {"content", "interrupted by the user before it ran"}});
            }
        }
        if (!cancel) out({{"text", QString("stopped after %1 steps; say 'continue' to go on").arg(maxSteps)}}, "info");
    }

    // ------------------------------------------------------------------------------------------- one tool call
    ToolResult runTool(QString name, QJsonObject args, QStringList& recent) {
        QString wrong, part, check;                                      // the desktop's tools are one from here on: its action
        if (Desktop::has(name)) {
            const Desktop::Call d = desk.action(name, args);
            wrong = d.wrong;
            if (mode == "code") wrong = "the desktop is not part of a coding job; the user can switch to DESKTOP";
            if (wrong.isEmpty() && d.action.startsWith("tell:")) name = "look_up", part = d.action.mid(5), args = QJsonObject{{"part", part}};
            else if (wrong.isEmpty()) name = "desktop", args = QJsonObject{{"action", d.action}};
        }
        bool reads = false;
        if (Workbench::has(name)) {                                 // the workbench's tools are bash from here on
            const Workbench::Call b = mode != "code" ? Workbench::Call{{}, "this is a tool of the CODE mode"} : bench.command(name, args, sb);
            wrong = b.wrong, reads = b.reads;
            if (wrong.isEmpty() && !reads) name = "bash", args = QJsonObject{{"cmd", b.cmd}};
            else if (wrong.isEmpty()) check = b.cmd;
        }
        const QString id = QString("c%1").arg(++seq);
        const QString task = currentTask();
        out({{"id", id}, {"name", name}, {"args", args}, {"state", "running"}, {"task", task}}, "tool");
        auto finish = [&](ToolResult r, const char* state = nullptr) {
            if (!r.file.isEmpty()) {
                QJsonObject f{{"path", r.file}, {"op", r.op}, {"tool", id}, {"added", r.added}, {"removed", r.removed}};
                if ((r.op == "edit" || r.op == "write") && r.was.size() < 2'000'000 && !told.contains(r.file)) f["was"] = r.was, told.insert(r.file);      // the text before the first change, once
                out(f, "file");
            }
            out({{"id", id}, {"name", name}, {"args", args}, {"state", state ? state : (r.ok ? "done" : "error")}, {"task", task},
                 {"summary", r.text.section('\n', 0, 0).left(160)}}, "tool");
            context(r.op == "read" ? "file:" + r.file : "tool:" + name, r.text);
            return r;
        };
        const QString sig = name + QJsonDocument(args).toJson(QJsonDocument::Compact);
        recent << sig;
        if (recent.size() >= 3 && recent.mid(recent.size() - 3) == QStringList{sig, sig, sig})
            return finish({"error: you already made this exact call 3 times with the same result. Try something different or answer the user.", false});
        if (!wrong.isEmpty()) return finish({"error: " + wrong, false});
        if (args.contains("_invalid")) return finish({"error: the arguments were not a JSON object", false});
        if (name == "ask") {
            QJsonArray opts;
            for (const auto& o : args.value("options").toArray()) if (opts.size() < 9) opts.append(o.toVariant().toString());
            out({{"id", id}, {"question", args.value("question").toString().trimmed()}, {"options", opts}}, "ask");
            const QString a = waitFor(id).value("text").toString();
            return finish({a.isEmpty() ? "user gave no answer" : "user answered: " + a});
        }
        if (!part.isEmpty()) {                                      // read by the shell, which decides what may be read
            out({{"id", id}, {"part", part}}, "tell");
            const QJsonObject r = waitFor(id);
            return finish({r.value("text").toString("the desktop did not answer"), r.value("ok").toBool()});
        }
        if (!check.isEmpty()) {
            if (polExec == "never") return finish({"error: the user's settings do not let you run commands. Use ls/grep/read.", false}, "denied");
            ToolResult r = tools.run("bash", QJsonObject{{"cmd", check}, {"timeout", 60}});
            if (r.ok && r.text.startsWith("[exit 0")) r.text = "no mistakes found in " + args.value("path").toString();
            return finish(r);
        }
        if (name == "tasks") return finish(setTasks(args.value("items").toString()));
        if (name == "zoria") {
            if (!sb.hasZoriafs())
                return finish({"error: ZORIAFS is not mounted or is switched off in NOX settings.", false}, "denied");
            if (zoriaMutates(args)) {
                if (const QString why = validateZoriaControl(args); !why.isEmpty())
                    return finish({"error: " + why, false}, "denied");
            }
        }
        const bool writes = name == "write" || name == "edit";
        // what the user's settings never allow (the model was not offered it, but a small one may call it anyway)
        if (writes && polWrite == "never") return finish({"error: the user's settings do not let you change files. Say what you would change instead.", false}, "denied");
        if (name == "bash" && polExec == "never") return finish({"error: the user's settings do not let you run commands. Use ls/grep/read.", false}, "denied");
        // a path outside the workspace: refused, let through, or the user's to decide (the folder is then granted)
        QString once;
        bool asked = false;
        if (writes || name == "read" || name == "ls" || name == "grep") {
            const QString given = args.value("path").toString(".");
            const bool globbed = given.contains('*') || given.contains('?');
            if (!globbed && !sb.reaches(given, writes)) {
                if ((given == "/zoria" || given.startsWith("/zoria/")) && !sb.hasZoriafs())
                    return finish({"error: /zoria is not mounted or is switched off in NOX settings.", false}, "denied");
                const QString full = sb.resolve(given);
                if (sb.inZoriaMount(full)) {
                    if (writes)
                        return finish({"error: /zoria is read-only through file tools; call zoria to ask the user for a desktop control change.", false}, "denied");
                    return finish({"error: " + given + " is a private ZORIAFS path and is not accessible to NOX.", false}, "denied");
                }
                const QString dir = QFileInfo(full).isDir() ? full : QFileInfo(full).absolutePath();
                if (polOutside == "never" || dir == "/")
                    return finish({"error: " + given + " is outside the workspace (" + sb.root() + ") and the user's settings keep you inside it.", false}, "denied");
                QString answer = "always";
                if (polOutside != "allow") {
                    out({{"id", id}, {"name", "outside"}, {"args", QJsonObject{{"path", full}, {"folder", dir}, {"write", writes}, {"tool", name}}},
                         {"text", QString(writes ? "change " : "read ") + full + "  (outside the workspace)"}}, "approve");
                    const QJsonObject a = waitFor(id);
                    answer = cancel ? "deny" : a.value("answer").toString();
                    if (answer != "once" && answer != "always") {
                        const QString fb = a.value("feedback").toString().trimmed();
                        return finish({"user did not let you " + QString(writes ? "change" : "read") + " " + given + " (outside the workspace)." + (fb.isEmpty() ? " Do not ask again." : " They said: " + fb), false}, "denied");
                    }
                    asked = true;
                }
                if (answer == "once" && !sb.granted(dir)) once = dir;
                sb.grant(dir, writes);
                if (answer == "always") out(helloEvent(), "hello");
            }
        }
        struct Revoke { Sandbox& sb; QString dir; ~Revoke() { if (!dir.isEmpty()) sb.revoke(dir); } } revoke{sb, once};
        bool need = needsApproval(name, args, allowed);
        if (writes && (polWrite == "allow" || asked)) need = false;          // one click for one call
        if (name == "bash" && polExec == "allow") need = false;              // still in the sandbox
        if (need) {
            QString what = name == "bash" ? args.value("cmd").toString()
                         : name == "desktop" ? args.value("action").toString()
                         : name == "zoria" ? (zoriaOp(args) + " /zoria/" + cleanZoriaRel(args.value("path").toString())
                                              + (zoriaOp(args) == "write"
                                                  ? " ← " + (args.contains("value") ? args.value("value").toString() : args.value("content").toString()).trimmed()
                                                  : QString()))
                         : args.value("path").toString();
            const auto generation = mountGeneration;
            out({{"id", id}, {"name", name}, {"args", args}, {"text", what}}, "approve");
            const QJsonObject a = waitFor(id);
            const QString answer = cancel ? "deny" : a.value("answer").toString();
            if (name == "zoria" && generation != mountGeneration)
                return finish({"ZORIAFS changed while awaiting approval. Request the action again.", false}, "denied");
            if (answer == "always") allowed.insert(approvalKey(name, args));
            else if (answer != "once") {
                const QString fb = a.value("feedback").toString().trimmed();
                return finish({fb.isEmpty() ? "user denied this " + name + " call. Do not repeat it." + (name == "bash" ? " Use ls/grep/read to explore instead." : "")
                                            : "user denied this " + name + " call and said: " + fb, false}, "denied");
            }
        }
        if (name == "desktop") {
            out({{"id", id}, {"action", args.value("action").toString()}}, "action");
            const QJsonObject r = waitFor(id);
            if (const QString page = r.value("text").toString(); page.contains("[desktop.md]")) desk.read(page);
            return finish({r.value("text").toString(r.value("ok").toBool() ? "done" : "the desktop could not do it"), r.value("ok").toBool()});
        }
        return finish(tools.run(name, args));
    }

    // the task list: "[ ] title", "[>] title <- 1, 2"; each task's id is tN, its number in the list
    ToolResult setTasks(const QString& items) {
        QList<Task> now;
        for (QString line : items.split('\n')) {
            line = line.trimmed();
            while (line.startsWith('-') || line.startsWith('*')) line = line.mid(1).trimmed();
            if (line.isEmpty()) continue;
            QString state = "todo";
            static const QList<QPair<QString, QString>> marks{{"[x]", "done"}, {"[X]", "done"}, {"[>]", "doing"}, {"[~]", "doing"},
                                                              {"[-]", "dropped"}, {"[ ]", "todo"}, {"[]", "todo"}};
            for (const auto& [m, st] : marks) if (line.startsWith(m)) { state = st, line = line.mid(m.size()).trimmed(); break; }
            QStringList deps;
            if (const int at = line.lastIndexOf("<-"); at >= 0) {
                for (const QString& n : line.mid(at + 2).split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts)) {
                    bool ok = false;
                    const int k = QString(n).remove('#').toInt(&ok);
                    if (ok && k >= 1) deps << QString("t%1").arg(k);
                }
                line = line.left(at).trimmed();
            }
            now << Task{line, state, deps};
        }
        for (int i = 0; i < now.size(); i++) {
            QJsonArray deps;
            for (const QString& d : now[i].deps) if (d != QString("t%1").arg(i + 1) && d.mid(1).toInt() <= now.size()) deps.append(d);
            out({{"id", QString("t%1").arg(i + 1)}, {"title", now[i].title}, {"state", now[i].state}, {"deps", deps}}, "task");
        }
        for (int i = now.size(); i < tasks.size(); i++)
            out({{"id", QString("t%1").arg(i + 1)}, {"title", tasks[i].title}, {"state", "dropped"}, {"deps", QJsonArray()}}, "task");
        tasks = now;
        int done = 0;
        for (const auto& t : tasks) done += t.state == "done";
        return {QString("tasks saved (%1/%2 done)").arg(done).arg(tasks.size())};
    }
};

// ---------------------------------------------------------------------------------------------- what models there are
// The models a folder holds, or the one a file is, at most so many. A projector (mmproj) or a later part of a split file
// is not a model to start.
inline QList<QFileInfo> modelsAt(const QString& path, qsizetype most) {
    static const QRegularExpression part(R"(-(\d{5})-of-\d{5}\.gguf$)");
    auto model = [](const QFileInfo& fi) {
        const auto m = part.match(fi.fileName());
        return fi.isFile() && fi.suffix() == "gguf" && !fi.fileName().contains("mmproj", Qt::CaseInsensitive) && !(m.hasMatch() && m.captured(1).toInt() != 1);
    };
    QList<QFileInfo> found;
    if (const QFileInfo fi(path); !fi.isDir()) { if (most > 0 && model(fi)) found << fi; return found; }
    QDirIterator it(path, {"*.gguf"}, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
    while (it.hasNext() && found.size() < most) if (const QFileInfo fi(it.next()); model(fi)) found << fi;
    return found;
}
// The llama-servers that answer on this machine (the one in the settings first, then the usual ports of llama.cpp, LM
// Studio and Ollama's OpenAI side) and the GGUF files in the folders people keep them in (ZORIA_NOX_MODEL_DIRS, a
// colon-separated list, replaces those: tests; ZORIA_NOX_MORE_DIRS adds to them: the settings; a file may stand among the folders). The shell shows this and starts llama-server for a file you pick.
inline QJsonObject findModels(const QString& configured) {
    QStringList urls{configured.endsWith('/') ? configured.chopped(1) : configured};
    for (const char* u : {"http://127.0.0.1:8080", "http://127.0.0.1:8081", "http://127.0.0.1:8082", "http://127.0.0.1:1234", "http://127.0.0.1:11434"})
        if (!urls.contains(u)) urls << u;
    if (qEnvironmentVariableIsSet("ZORIA_NOX_ONLY_SERVER")) urls = urls.mid(0, 1);       // tests: never knock on the user's own
    QJsonArray servers;
    for (const QString& u : urls) {
        Llm llm(u);
        const ServerInfo si = llm.info();
        if (si.ok) servers.append(QJsonObject{{"url", u}, {"model", si.model}, {"n_ctx", si.nCtx}});
    }
    const QString home = QDir::homePath();
    QStringList dirs = qEnvironmentVariableIsSet("ZORIA_NOX_MODEL_DIRS")
        ? qEnvironmentVariable("ZORIA_NOX_MODEL_DIRS").split(':', Qt::SkipEmptyParts)
        : QStringList{home + "/models", home + "/Models", home + "/llama/models", home + "/.cache/llama.cpp", home + "/.local/share/models",
                      home + "/.cache/huggingface/hub", home + "/.lmstudio/models", home + "/.cache/lm-studio/models", "/usr/share/models"};
    if (!qEnvironmentVariableIsSet("ZORIA_NOX_MODEL_DIRS"))            // the user's own folders, on top of the usual ones
        for (const QString& d : qEnvironmentVariable("ZORIA_NOX_MORE_DIRS").split(':', Qt::SkipEmptyParts))
            dirs << (d.startsWith("~/") ? home + d.mid(1) : d);
    QJsonArray files;
    QSet<QString> seen;
    for (const QString& d : dirs)
        for (const QFileInfo& fi : modelsAt(d, 200 - files.size())) {
            const QString real = fi.canonicalFilePath();
            if (seen.contains(real)) continue;
            seen.insert(real);
            files.append(QJsonObject{{"path", fi.absoluteFilePath()}, {"name", fi.completeBaseName()}, {"size", double(fi.size())}});
        }
    return {{"servers", servers}, {"files", files}, {"llama_server", QStandardPaths::findExecutable("llama-server")},
            {"ollama", QStandardPaths::findExecutable("ollama")}};
}

inline int run(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("nox");
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({"server", "the llama-server", "URL", qEnvironmentVariable("ZORIA_NOX_SERVER", "http://127.0.0.1:8080")});
    p.addOption({"workspace", "where its files are", "DIR", QDir::currentPath()});
    p.addOption({"model", "the model's name for requests", "NAME"});
    p.addOption({"max-tokens", "the longest answer", "N", "4096"});
    p.addOption({"max-steps", "model calls in one turn", "N", "40"});
    p.addOption({"mode", "what it is for: general, desktop or code", "MODE", "general"});
    p.addOption({"write", "changing files: ask, allow or never", "LEVEL", "ask"});
    p.addOption({"exec", "running commands: ask, allow or never", "LEVEL", "ask"});
    p.addOption({"outside", "paths outside the workspace: ask, allow or never", "LEVEL", "ask"});
    p.addOption({"zoriafs", "mounted ZORIAFS directory exposed safely at /zoria", "DIR"});
    p.addOption({"models", "list the llama-servers that answer and the GGUF files found, then exit"});
    p.addOption({"unload", "ask the server to let its models go, then exit"});
    p.addOption({"external", "the user overrode \"local models only\": a server that is not local may be used"});
    p.addOption({"where", "say whether an address is local, then exit", "URL"});
    p.process(app);
    if (p.isSet("where")) {
        const QString h = externalHost(p.value("where"));
        printf("%s\n", h.isEmpty() ? "local" : qPrintable(h));
        return 0;
    }
    if (p.isSet("models")) {
        printf("%s\n", QJsonDocument(findModels(p.value("server"))).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (p.isSet("unload")) {               // never a server elsewhere: it is not ours to empty
        const QString h = externalHost(p.value("server"));
        QJsonObject o{{"server", p.value("server")}};
        if (!h.isEmpty()) o.insert("refused", h);
        else o.insert("unloaded", Llm(p.value("server")).unload());
        printf("%s\n", QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    Agent agent(p.value("server"), p.value("workspace"), p.value("model"));
    if (p.isSet("zoriafs")) agent.command({{"cmd", "zoriafs"}, {"path", p.value("zoriafs")}, {"quiet", true}});
    agent.external = p.isSet("external");
    // a test's stand-in runs on this machine: only inside a test may it be told to count as somewhere else
    if (qEnvironmentVariable("ZORIA_TEST") == "1" && qEnvironmentVariableIsSet("ZORIA_NOX_TEST_AWAY")) agent.testAway = qEnvironmentVariable("ZORIA_NOX_TEST_AWAY");
    agent.command({{"cmd", "policy"}, {"write", p.value("write")}, {"exec", p.value("exec")}, {"outside", p.value("outside")}, {"quiet", true}});
    if (p.value("mode") != "general") agent.command({{"cmd", "mode"}, {"name", p.value("mode")}, {"quiet", true}});
    agent.maxTokens = p.value("max-tokens").toInt();
    agent.maxSteps = p.value("max-steps").toInt();
    agent.hello();
    QByteArray buf;
    QSocketNotifier stdinReady(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&stdinReady, &QSocketNotifier::activated, [&] {
        char chunk[65536];
        const ssize_t n = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (n <= 0) { stdinReady.setEnabled(false); agent.command({{"cmd", "stop"}}); app.quit(); return; }   // the shell went away
        buf.append(chunk, int(n));
        int nl;
        while ((nl = buf.indexOf('\n')) >= 0) {
            const QByteArray line = buf.left(nl).trimmed();
            buf.remove(0, nl + 1);
            if (line.isEmpty()) continue;
            QJsonParseError err;
            const QJsonDocument d = QJsonDocument::fromJson(line, &err);
            if (err.error != QJsonParseError::NoError || !d.isObject()) { out({{"text", "not a JSON command: " + QString::fromUtf8(line.left(120))}}, "error"); continue; }
            agent.command(d.object());
        }
    });
    return app.exec();
}

}  // namespace engine
