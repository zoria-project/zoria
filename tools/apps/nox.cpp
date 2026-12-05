// nox.cpp — NOX, ReviSH's local agent (PRESETS D40, ROADMAP 19; Native Orchestrator of eXecution): Hermeticus's loop,
// carried over to C++ and changed only here. It talks to a local llama-server and to the shell's NOX panel, one JSON
// object a line: commands on stdin, events on stdout (the protocol below). The panel draws the work three ways from the
// events: a network of tasks (`task`, `tool`), a tree of files (`file`) and a flow of tokens and work (`context`,
// `request`). Everything that changes something waits for the user (`approve`), an action on the desktop too (`action`,
// run by the shell). Files stay inside the workspace; the shell runs in bwrap (nox_sandbox.hpp).
//
//   revish-nox --server URL [--workspace DIR] [--model NAME] [--max-tokens N] [--max-steps N]
//
// Events (stdout, "ev"): hello {model, n_ctx, workspace, server, ok} · state {busy} · text {kind, delta} ·
//   task {id, title, state, deps} ("goal" is the request) · tool {id, name, args, state, task, summary} ·
//   file {path, op, tool, added, removed} · context {source, tokens} · request {prompt_n, cache_n, predicted_n,
//   prompt_ms, predicted_ms} · approve {id, name, args, text} · ask {id, question, options} · action {id, action} ·
//   info {text} · error {text} · done {}
// Commands (stdin, "cmd"): send {text, attach: [{name, path} | {name, text}], desktop} · approve {id, answer: once |
//   always | deny, feedback} · answer {id, text} · result {id, ok, text} · stop · reset · workspace {path}
#include "nox_llm.hpp"
#include "nox_tools.hpp"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>

using namespace nox;

static void out(QJsonObject o, const char* ev) {
    o.insert("ev", ev);
    const QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    fwrite(line.constData(), 1, size_t(line.size()), stdout);
    fflush(stdout);
}
static int estimate(const QString& s) { return int(s.size() / 3.6 + 0.5); }     // ~3.6 characters a token

static const char* SYSTEM = R"(You are NOX, a local agent on the user's desktop (ReviSH, Linux). Workspace: %1.
Use tools to act; do not guess file contents.
- Explore with ls/grep/read (no approval needed), not bash. Read only the lines you need.
- Change files with edit (copy old text exactly). Use write only for new files; long ones in parts (append=true).
- Never write files through bash (no cat/echo/heredoc).
- For work with 2+ steps, set the tasks first and keep them current: [>] the one you are on, [x] done ones.
  A task that needs others first ends with <- and their numbers.
- The desktop's state comes as desktop.md. To act on the desktop, call desktop with one of the actions it lists.
- If unsure what the user wants, call ask.
- When done, reply with a short summary. Be brief. No filler.)";
static const char* NUDGE = "Your last reply was empty. Either call a tool or answer the user.";

class Agent {
public:
    Sandbox sb;
    Tools tools{sb};
    Llm llm;
    ServerInfo si;
    QString model;
    int maxTokens = 4096, maxSteps = 40;

    Agent(const QString& server, const QString& workspace, const QString& m) : sb(workspace), llm(server), model(m) {
        tools.cancel = &cancel;
        reset();
    }

    void hello() {
        si = llm.info();
        out({{"model", model.isEmpty() ? si.model : model}, {"n_ctx", si.nCtx}, {"workspace", sb.root()}, {"server", llm.url}, {"ok", si.ok}}, "hello");
        if (!si.ok) out({{"text", "no llama-server answers at " + llm.url}}, "error");
    }

    void reset() {
        messages = QJsonArray{QJsonObject{{"role", "system"}, {"content", QString(SYSTEM).arg(sb.root())}}};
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
            out({{"model", model.isEmpty() ? si.model : model}, {"n_ctx", si.nCtx}, {"workspace", sb.root()}, {"server", llm.url}, {"ok", si.ok}}, "hello");
        }
    }

private:
    QJsonArray messages;
    QSet<QString> allowed;
    std::atomic<bool> cancel{false};
    bool busy = false, systemSent = false;
    QHash<QString, QJsonObject> answers;
    QEventLoop* wait = nullptr;
    int seq = 0;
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
        if (!si.ok) si = llm.info();
        if (!systemSent) { context("system", messages.at(0).toObject().value("content").toString() + QJsonDocument(schemas()).toJson()); systemSent = true; }
        const QString text = c.value("text").toString();
        QString content;
        if (const QString d = c.value("desktop").toString(); !d.isEmpty()) {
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
        if (cancel) out({{"text", "stopped"}}, "info");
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
            Completion c = llm.chat(messages, schemas(), model.isEmpty() ? si.model : model, maxTokens,
                [](const QString& kind, const QString& delta) { out({{"kind", kind}, {"delta", delta}}, "text"); },
                [](const QString&) {}, &cancel);
            if (c.t.promptN || c.t.predictedN || c.t.cacheN)
                out({{"prompt_n", c.t.promptN}, {"cache_n", c.t.cacheN}, {"predicted_n", c.t.predictedN},
                     {"prompt_ms", c.t.promptMs}, {"predicted_ms", c.t.predictedMs}}, "request");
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
                out({{"text", c.error}}, "error");
                return;
            }
            QJsonObject msg = c.message;
            msg.remove("reasoning_content");                    // the history keeps answers, not the thinking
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
                if (msg.value("content").toString().trimmed().isEmpty() && !nudged) {
                    nudged = true;
                    messages.append(QJsonObject{{"role", "user"}, {"content", NUDGE}});
                    continue;
                }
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
    ToolResult runTool(const QString& name, const QJsonObject& args, QStringList& recent) {
        const QString id = QString("c%1").arg(++seq);
        const QString task = currentTask();
        out({{"id", id}, {"name", name}, {"args", args}, {"state", "running"}, {"task", task}}, "tool");
        auto finish = [&](ToolResult r, const char* state = nullptr) {
            if (!r.file.isEmpty()) out({{"path", r.file}, {"op", r.op}, {"tool", id}, {"added", r.added}, {"removed", r.removed}}, "file");
            out({{"id", id}, {"name", name}, {"args", args}, {"state", state ? state : (r.ok ? "done" : "error")}, {"task", task},
                 {"summary", r.text.section('\n', 0, 0).left(160)}}, "tool");
            context(r.op == "read" ? "file:" + r.file : "tool:" + name, r.text);
            return r;
        };
        const QString sig = name + QJsonDocument(args).toJson(QJsonDocument::Compact);
        recent << sig;
        if (recent.size() >= 3 && recent.mid(recent.size() - 3) == QStringList{sig, sig, sig})
            return finish({"error: you already made this exact call 3 times with the same result. Try something different or answer the user.", false});
        if (args.contains("_invalid")) return finish({"error: the arguments were not a JSON object", false});
        if (name == "ask") {
            QJsonArray opts;
            for (const auto& o : args.value("options").toArray()) if (opts.size() < 9) opts.append(o.toVariant().toString());
            out({{"id", id}, {"question", args.value("question").toString().trimmed()}, {"options", opts}}, "ask");
            const QString a = waitFor(id).value("text").toString();
            return finish({a.isEmpty() ? "user gave no answer" : "user answered: " + a});
        }
        if (name == "tasks") return finish(setTasks(args.value("items").toString()));
        if (needsApproval(name, args, allowed)) {
            QString what = name == "bash" ? args.value("cmd").toString() : name == "desktop" ? args.value("action").toString()
                                                                         : args.value("path").toString();
            out({{"id", id}, {"name", name}, {"args", args}, {"text", what}}, "approve");
            const QJsonObject a = waitFor(id);
            const QString answer = cancel ? "deny" : a.value("answer").toString();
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

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("revish-nox");
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({"server", "the llama-server", "URL", qEnvironmentVariable("REVISH_NOX_SERVER", "http://127.0.0.1:8080")});
    p.addOption({"workspace", "where its files are", "DIR", QDir::currentPath()});
    p.addOption({"model", "the model's name for requests", "NAME"});
    p.addOption({"max-tokens", "the longest answer", "N", "4096"});
    p.addOption({"max-steps", "model calls in one turn", "N", "40"});
    p.process(app);
    Agent agent(p.value("server"), p.value("workspace"), p.value("model"));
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
