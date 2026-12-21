// SPDX-License-Identifier: MPL-2.0
// weles_ai.hpp — Weles's assistant: a chat beside the code, with a local model or a remote API.
//
// Ai talks to one provider at a time and streams the answer as it comes:
//   ollama     POST <address>/api/chat, a JSON object a line ("message":{"content"}, "done")
//   anthropic  POST https://api.anthropic.com/v1/messages with "stream": true, Server-Sent Events
// Remote API key: the one saved in Weles (a 0600 file beside Weles's settings), else $ANTHROPIC_API_KEY, else the sign-in of
// the `ant` command line (`ant auth login`), whose short-lived token goes as a Bearer header. Nothing leaves the
// computer until a question is sent; the open file or the selection goes along only when "Include file" is on.
// AiPanel is the page in the sidebar: the conversation, the question box and the provider button.
#pragma once
#include "weles_home.hpp"
#include "apptheme.hpp"
#include "weles_secrets.hpp"
#include <QtNetwork>
#include <QtWidgets>
#include <functional>

class Ai : public QObject {
#ifdef WELES_TEST
    friend struct IntegrationTest;
#endif
public:
    struct Model {
        QString provider, name;
        QString label() const {
            if (provider == "codex") return "Codex CLI";
            if (provider == "openai") return "OpenAI · " + name;
            if (provider == "google-free") return "Gemini · Free · " + name;
            if (provider == "google-paid") return "Gemini · Paid · " + name;
            return (provider == "anthropic" ? "Claude · " : "Local · ") + name;
        }
    };
    std::function<void(const QString &delta)> text;        // the answer as it grows
    std::function<void(const QString &whole)> finished;    // the whole answer, once
    std::function<void(const QString &why)> failed;
    std::function<void()> busyChanged;
    bool kept = false;      // after failed or stop: what had arrived stays in the conversation, as does the question
    int patience = 0;       // ms without a byte before giving up; 0: ten minutes, half an hour for a local model
    Model model{"anthropic", "claude-opus-5-5"};
    QString ollama = "http://127.0.0.1:11434";
    QString effort = "medium";

    static QStringList claudeModels() { return {"claude-opus-5-5", "claude-sonnet-5-5", "claude-haiku-5-5"}; }
    static QString keyFile() {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/" WELES_HOME "/";
        // a key saved before the rename (as MIN) moves to its new name once, keeping its 0600 mode
        if (!QFile::exists(dir + "weles-ai-key") && QFile::exists(dir + "min-ai-key"))
            QFile::rename(dir + "min-ai-key", dir + "weles-ai-key");
        return dir + "weles-ai-key";
    }
    static void saveKey(const QString &key) {
        QDir().mkpath(QFileInfo(keyFile()).path());
        if (key.trimmed().isEmpty()) { QFile::remove(keyFile()); return; }
        QSaveFile f(keyFile());
        if (!f.open(QIODevice::WriteOnly)) return;
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(key.trimmed().toUtf8());
        f.commit();
        QFile::setPermissions(keyFile(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    static bool hasSavedKey() { return QFileInfo(keyFile()).size() > 0; }

    bool busy() const { return reply || cli; }
    ~Ai() override {
        if (cli) { cli->disconnect(this); cli->kill(); cli->waitForFinished(1000); }
        if (reply) { reply->disconnect(this); reply->abort(); }
    }
    int turns() const { return int(history.size()); }

    // one question in the running conversation
    void ask(const QString &question, const QString &system) {
        QJsonObject user{{"role", "user"}, {"content", question}};
        history.append(user);
        send(history, system, true);
    }
    // a question on its own, outside the conversation (Edit Selection)
    void once(const QString &question, const QString &system) {
        send(QJsonArray{QJsonObject{{"role", "user"}, {"content", question}}}, system, false);
    }
    void stop() {
        if (!busy()) return;
        if (cli) {
            auto child = cli.data();
            cli = nullptr;
            child->disconnect(this);
            child->kill();
            child->deleteLater();
        }
        if (reply) {
            auto r = reply;
            reply = nullptr;
            r->abort();
            r->deleteLater();
        }
        settle(true);
        if (busyChanged) busyChanged();
    }
    void reset() {
        stop();
        history = QJsonArray();
    }
    // the models Ollama has, or why there are none
    void localModels(std::function<void(QStringList, QString)> done) {
        auto r = net.get(QNetworkRequest(QUrl(ollama + "/api/tags")));
        r->setProperty("weles-timeout", true);
        QTimer::singleShot(4000, r, [r] { if (r->isRunning()) r->abort(); });
        connect(r, &QNetworkReply::finished, this, [r, done, this] {
            r->deleteLater();
            if (r->error() != QNetworkReply::NoError)
                return done({}, "Ollama is not answering at " + ollama + " · start it with `ollama serve`");
            QStringList names;
            for (auto m : QJsonDocument::fromJson(r->readAll()).object()["models"].toArray())
                names << m.toObject()["name"].toString();
            done(names, names.isEmpty() ? "Ollama has no models yet · `ollama pull qwen2.5-coder`" : QString());
        });
    }

private:
    QNetworkAccessManager net;
    QPointer<QNetworkReply> reply;
    QPointer<QProcess> cli;
    void codex(const QJsonArray &messages,const QString &system) {
        auto exe = QStandardPaths::findExecutable("codex");
        if (exe.isEmpty()) return fail("Codex CLI missing · install codex and run codex login");
        auto child = new QProcess(this);
        cli = child;
        auto dir = std::make_shared<QTemporaryDir>();
        if (!dir->isValid()) { cli = nullptr; child->deleteLater(); return fail("Cannot create Codex working folder"); }
        child->setWorkingDirectory(dir->path());
        child->setStandardErrorFile(QProcess::nullDevice());
        connect(child,&QProcess::errorOccurred,this,[this,child](QProcess::ProcessError e) {
            if (child!=cli || e!=QProcess::FailedToStart) return;
            cli=nullptr;
            child->deleteLater();
            if (busyChanged) busyChanged();
            fail("Cannot start Codex CLI");
        });
        connect(child,&QProcess::finished,this,[this,child,dir](int exit,QProcess::ExitStatus status) {
            if (child!=cli) return;
            cli=nullptr;
            const auto response=QString::fromUtf8(child->readAllStandardOutput()).trimmed();
            child->deleteLater();
            if (busyChanged) busyChanged();
            if (status!=QProcess::NormalExit || exit)
                return fail("Codex failed · check codex login status and CLI version");
            if (response.isEmpty()) return fail(model.label() + " gave no answer");
            if (keep) history.append(QJsonObject{{"role","assistant"},{"content",response}});
            if (finished) finished(response);
        });
        child->start(exe,{"exec","--ephemeral","--skip-git-repo-check","--sandbox","read-only","--color","never","-"});
        child->write(system.toUtf8()+"\nAnswer from the supplied conversation only. Do not use tools.\n"+
                     QJsonDocument(messages).toJson(QJsonDocument::Compact));
        child->closeWriteChannel();
        if (busyChanged) busyChanged();
    }
    QJsonArray history;
    bool keep = false;          // the answer joins the conversation
    QByteArray pending;         // a stream line not yet complete
    QString answer;             // the text of the answer so far
    QJsonArray blocks;          // Claude's content blocks as they arrive, sent back unchanged in the next turn
    QString stopReason, errorText;
    QString declined;           // why, when the model or its provider says so
    bool ended = false;         // the stream said it was over; without that it broke off

    // Claude's credentials: a header name and its value, or an empty name
    QPair<QByteArray, QByteArray> credentials() const {
        QFile f(keyFile());
        if (f.open(QIODevice::ReadOnly)) {
            auto key = f.readAll().trimmed();
            if (!key.isEmpty()) return {"x-api-key", key};
        }
        if (auto key = qgetenv("ANTHROPIC_API_KEY"); !key.isEmpty()) return {"x-api-key", key};
        if (!QStandardPaths::findExecutable("ant").isEmpty()) {
            QProcess p;
            p.start("ant", {"auth", "print-credentials", "--access-token"});
            if (p.waitForFinished(5000) && p.exitCode() == 0) {
                auto token = p.readAllStandardOutput().trimmed();
                if (!token.isEmpty() && !token.contains('{')) return {"Authorization", "Bearer " + token};
            }
        }
        return {};
    }
    // A turn without a whole answer. What did arrive stays as plain text, so the next question can build on it.
    // With nothing to keep the question leaves too: two questions in a row, or an empty answer, and the provider
    // refuses every request after this one.
    void settle(bool partial) {
        kept = false;
        if (!keep || history.isEmpty() || history.last().toObject()["role"] != "user") return;
        kept = partial && !answer.trimmed().isEmpty();
        if (kept) history.append(QJsonObject{{"role", "assistant"}, {"content", answer.trimmed()}});
        else history.removeLast();
    }
    void fail(const QString &why, bool partial = false) {
        settle(partial);
        if (failed) failed(why);
    }
    // Claude's answer in the form the next request may carry: no empty text, no thinking at the very end, and before
    // the point where a fallback model took over only the text (the API refuses the rest)
    static QJsonArray replay(const QJsonArray &content) {
        int taken = -1;
        for (int i = 0; i < content.size(); ++i)
            if (content[i].toObject()["type"] == "fallback") taken = i;
        QJsonArray out;
        for (int i = 0; i < content.size(); ++i) {
            const auto block = content[i].toObject();
            const auto type = block["type"].toString();
            if (type == "text" ? block["text"].toString().trimmed().isEmpty() : i < taken && type != "fallback") continue;
            out.append(block);
        }
        while (!out.isEmpty() && out.last().toObject()["type"].toString().endsWith("thinking")) out.removeLast();
        return out;
    }
    // the conversation as plain text, for a provider that does not know Claude's blocks
    static QJsonArray plain(const QJsonArray &messages) {
        QJsonArray out;
        for (auto m : messages) {
            auto o = m.toObject();
            if (o["content"].isArray()) o["content"] = textOf(o["content"].toArray());
            out.append(o);
        }
        return out;
    }
    void send(const QJsonArray &messages, const QString &system, bool conversation) {
        stop();
        keep = conversation;
        pending.clear();
        answer.clear();
        blocks = QJsonArray();
        stopReason.clear();
        errorText.clear();
        declined.clear();
        ended = false;
        QNetworkRequest req;
        QJsonObject body;
        if (model.provider == "codex") return codex(plain(messages),system);
        if (model.provider=="google-free" || model.provider=="google-paid" || model.provider=="openai") {
            if (!QRegularExpression("^[a-zA-Z0-9._-]{1,120}$").match(model.name).hasMatch())
                return fail("Invalid model ID");
            const auto key = welessecrets::apiKey(model.provider);
            if (key.isEmpty()) return fail("Missing key for " + model.label() + " · Settings → Assistant");
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
            if (model.provider=="openai") {
                req.setUrl(QUrl("https://api.openai.com/v1/responses"));
                req.setRawHeader("Authorization","Bearer "+key);
                body={{"model",model.name},{"instructions",system},{"input",plain(messages)},{"stream",true},{"store",false}};
            } else {
                req.setUrl(QUrl("https://generativelanguage.googleapis.com/v1beta/models/"+model.name+":streamGenerateContent?alt=sse"));
                req.setRawHeader("x-goog-api-key",key);
                QJsonArray contents;
                for (auto v:plain(messages)) {
                    auto m=v.toObject();
                    contents.append(QJsonObject{{"role",m["role"]=="assistant"?"model":"user"},
                        {"parts",QJsonArray{QJsonObject{{"text",m["content"].toString()}}}}});
                }
                body={{"systemInstruction",QJsonObject{{"parts",QJsonArray{QJsonObject{{"text",system}}}}}},{"contents",contents}};
            }
        } else if (model.provider == "ollama") {
            req.setUrl(QUrl(ollama + "/api/chat"));
            req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
            QJsonArray list{QJsonObject{{"role", "system"}, {"content", system}}};
            for (auto m : plain(messages)) list.append(m);
            body = {{"model", model.name}, {"messages", list}, {"stream", true}};
        } else {
            if (model.provider != "anthropic") return fail("Unknown MI provider · choose a model");
            const auto [header, value] = credentials();
            if (header.isEmpty())
                return fail("No API credentials · run `ant auth login`, set ANTHROPIC_API_KEY, or Settings → Assistant");
            // ANTHROPIC_BASE_URL, as the SDKs read it: a proxy or a gateway in front of the API
            QString base = qEnvironmentVariable("ANTHROPIC_BASE_URL", "https://api.anthropic.com");
            while (base.endsWith('/')) base.chop(1);
            req.setUrl(QUrl(base + "/v1/messages"));
            req.setRawHeader(header, value);
            req.setRawHeader("anthropic-version", "2026-10-21");
            body = {{"model", model.name}, {"max_tokens", 64000}, {"stream", true}, {"system", system},
                    {"messages", messages}, {"output_config", QJsonObject{{"effort", effort}}}};
            // on a policy decline the API re-runs the request on a fallback model it picks (Haiku has none)
            if (!model.name.startsWith("claude-haiku")) {
                req.setRawHeader("anthropic-beta", "server-side-fallback-2026-07-01");
                body["fallbacks"] = "default";
            } else {   // and without that header its marks in earlier answers mean nothing: those go as text
                QJsonArray list;
                for (auto m : messages) {
                    bool marked = false;
                    for (auto b : m.toObject()["content"].toArray()) marked |= b.toObject()["type"] == "fallback";
                    list.append(marked ? plain({m}).first() : m);
                }
                body["messages"] = list;
            }
        }
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        const int wait = patience ? patience : (model.provider == "ollama" ? 30 : 10) * 60 * 1000;
        req.setTransferTimeout(wait);
        reply = net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        auto r = reply;
        connect(r, &QNetworkReply::readyRead, this, [this, r] { if (r == reply) read(r->readAll()); });
        connect(r, &QNetworkReply::finished, this, [this, r, wait] {
            if (r != reply) return;
            if (r->isOpen()) read(r->readAll());
            if (pending.startsWith("data:")) read("\n");
            reply = nullptr;
            r->deleteLater();
            const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (busyChanged) busyChanged();
            if (status >= 300 && status < 400) return fail("Model endpoint redirected the request");
            if (r->error() != QNetworkReply::NoError || status >= 400) {
                QString why = errorText;
                if (why.isEmpty()) {
                    const QJsonValue err = QJsonDocument::fromJson(pending).object()["error"];   // auto would be a reference into the gone object
                    why = err.isObject() ? err.toObject()["message"].toString() : err.toString();
                }
                if (why.isEmpty()) why = r->errorString();
                if (model.provider == "ollama" && r->error() == QNetworkReply::ConnectionRefusedError)
                    why = "Ollama is not running at " + ollama + " · start it with `ollama serve`";
                if (status == 401) why = model.label() + " refused the credentials (401)";
                // the timeout, by its older and its newer name; Stop never gets here
                if (r->error() == QNetworkReply::OperationCanceledError || r->error() == QNetworkReply::TimeoutError)
                    why = model.label() + " sent nothing for " +
                          (wait < 60000 ? QString::number(wait / 1000.0) + " s" : QString::number(wait / 60000) + " minutes");
                return fail(why, true);
            }
            if (!errorText.isEmpty()) return fail(errorText, true);
            if (stopReason == "refusal")   // what was written before it is to be thrown away, not built on
                return fail(model.label() + " declined to answer" + (declined.isEmpty() ? QString() : " (" + declined + ")"));
            if (!ended && !stopReason.isEmpty()) ended = true;
            const bool empty = answer.trimmed().isEmpty(), full = stopReason == "max_tokens";
            if (!ended && (!empty || model.provider == "anthropic")) return fail("The answer broke off", true);
            if (empty) return fail(model.label() + (full ? " reached its length limit before answering" : " gave no answer"));
            if (full && !keep) return fail("The answer reached its length limit");   // half of an edit is no edit
            if (keep) {
                const auto content = replay(blocks);
                history.append(QJsonObject{{"role", "assistant"},
                    {"content", content.isEmpty() ? QJsonValue(answer.trimmed()) : QJsonValue(content)}});
            }
            if (full) answer += "\n\n*The answer reached its length limit.*";
            if (finished) finished(answer);
        });
        if (busyChanged) busyChanged();
    }
    static QString textOf(const QJsonArray &content) {
        QString out;
        for (auto b : content)
            if (b.toObject()["type"] == "text") out += b.toObject()["text"].toString();
        return out;
    }
    void grow(const QString &delta) {
        if (delta.isEmpty()) return;
        answer += delta;
        if (text) text(delta);
    }
    void read(const QByteArray &bytes) {
        pending += bytes;
        int nl;
        while ((nl = pending.indexOf('\n')) >= 0) {
            const QByteArray line = pending.left(nl).trimmed();
            pending.remove(0, nl + 1);
            if (line.isEmpty()) continue;
            if (model.provider == "ollama") ollamaLine(line);
            else if (model.provider == "anthropic") claudeLine(line);
            else if (line.startsWith("data:")) {
                auto obj = QJsonDocument::fromJson(line.mid(5).trimmed()).object();
                if (obj.contains("error")) errorText=obj["error"].toObject()["message"].toString("API error");
                if (model.provider=="openai") {
                    const auto type=obj["type"].toString();
                    const auto response=obj["response"].toObject();
                    if (type=="response.output_text.delta" || type=="response.refusal.delta") grow(obj["delta"].toString());
                    if (type=="response.completed") ended=true;
                    if (type=="response.incomplete") {
                        const auto why=response["incomplete_details"].toObject()["reason"].toString();
                        if (why=="max_output_tokens") stopReason="max_tokens";
                        else if (why=="content_filter") { stopReason="refusal"; declined="content filter"; }
                        else errorText="OpenAI response incomplete";
                    }
                    if (type=="response.failed") errorText=response["error"].toObject()["message"].toString("OpenAI response failed");
                    if (type=="error" && errorText.isEmpty()) errorText=obj["message"].toString("OpenAI response failed");
                } else {
                    if (auto why=obj["promptFeedback"].toObject()["blockReason"].toString(); !why.isEmpty()) {
                        stopReason="refusal";
                        declined=why;
                    }
                    const auto candidates = obj["candidates"].toArray();
                    if (candidates.isEmpty()) continue;
                    auto candidate = candidates.first().toObject();
                    for (auto part:candidate["content"].toObject()["parts"].toArray())
                        if (!part.toObject()["thought"].toBool()) grow(part.toObject()["text"].toString());
                    auto reason=candidate["finishReason"].toString();
                    static const QStringList blocked{"SAFETY","RECITATION","BLOCKLIST","PROHIBITED_CONTENT","SPII"};
                    if (reason=="STOP") ended=true;
                    else if (reason=="MAX_TOKENS") stopReason="max_tokens";
                    else if (blocked.contains(reason)) { stopReason="refusal"; declined=reason; }
                    else if (!reason.isEmpty()) errorText="Gemini stopped · "+reason;
                }
            }
        }
    }
    void ollamaLine(const QByteArray &line) {
        const auto o = QJsonDocument::fromJson(line).object();
        if (o.contains("error")) errorText = o["error"].toString();
        grow(o["message"].toObject()["content"].toString());
        if (o["done"].toBool()) {
            ended = true;
            if (o["done_reason"] == "length") stopReason = "max_tokens";
        }
    }
    // one line of the event stream: only the data lines carry anything
    void claudeLine(const QByteArray &line) {
        if (!line.startsWith("data:")) return;
        const auto o = QJsonDocument::fromJson(line.mid(5).trimmed()).object();
        const auto type = o["type"].toString();
        if (type == "content_block_start") {
            blocks.append(o["content_block"].toObject());
        } else if (type == "content_block_delta") {
            const int i = o["index"].toInt();
            const auto d = o["delta"].toObject();
            const auto kind = d["type"].toString();
            if (i < 0 || i >= blocks.size()) return;
            auto block = blocks[i].toObject();
            if (kind == "text_delta") {
                block["text"] = block["text"].toString() + d["text"].toString();
                grow(d["text"].toString());
            } else if (kind == "thinking_delta")
                block["thinking"] = block["thinking"].toString() + d["thinking"].toString();
            else if (kind == "signature_delta")
                block["signature"] = block["signature"].toString() + d["signature"].toString();
            blocks[i] = block;
        } else if (type == "message_delta") {
            stopReason = o["delta"].toObject()["stop_reason"].toString(stopReason);
            declined = o["delta"].toObject()["stop_details"].toObject()["category"].toString();
        } else if (type == "message_stop") {
            ended = true;
        } else if (type == "error") {
            errorText = o["error"].toObject()["message"].toString("The stream failed");
        }
    }
};

// the assistant's page in the sidebar
class AiPanel : public QWidget {
    friend struct IntegrationTest;
public:
    Ai *ai = new Ai;
    std::function<QString()> context;       // the open file or the selection, as the question's attachment
    std::function<void()> pickModel;
    std::function<void(const QString &)> status;

private:
    QToolButton *modelButton = new QToolButton, *clearButton = new QToolButton;
    QTextBrowser *log = new QTextBrowser;
    QPlainTextEdit *input = new QPlainTextEdit;
    QPushButton *sendButton = new QPushButton("Send");
    QCheckBox *withFile = new QCheckBox("Include file");
    QString transcript;   // markdown of the conversation
    QString live;         // the answer being written
    QString asked;        // the question on its way, to give back when nothing comes of it
    QTimer render;
    static QString readingFamily() {
        static const QString family = [] {
            const auto installed = QFontDatabase::families();
            for (const QString &face : QStringList{"JetBrainsMono Nerd Font Mono", "JetBrainsMono Nerd Font",
                                                    "CaskaydiaCove Nerd Font Mono", "BlexMono Nerd Font Mono",
                                                    "FiraCode Nerd Font Mono", "JetBrains Mono"})
                if (installed.contains(face)) return face;
            return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
        }();
        return family;
    }

    void show() {
        QString md = transcript;
        if (ai->busy()) md += live.isEmpty() ? "*…*" : live;
        log->setMarkdown(md.isEmpty() ? QString("**Ask about your code.**\n\nThe open file (or the selection) goes along when "
                                                 "*Include file* is on. Enter sends, Shift+Enter starts a new line.\n\n"
                                                 "*Model:* ") + ai->model.label()
                                      : md);
        // Qt Markdown assigns the system fixed font to code even with a document stylesheet.
        // Set only the family so headings, emphasis, links and code spans keep their formatting.
        QTextCursor contents(log->document());
        contents.select(QTextCursor::Document);
        QTextCharFormat face;
        face.setFontFamilies({readingFamily()});
        contents.mergeCharFormat(face);
        log->verticalScrollBar()->setValue(log->verticalScrollBar()->maximum());
    }
    void busyChanged() {
        sendButton->setText(ai->busy() ? "Stop" : "Send");
        sendButton->setObjectName(ai->busy() ? "aiStop" : "aiSend");
        sendButton->style()->unpolish(sendButton);
        sendButton->style()->polish(sendButton);
    }
    // the end of a turn without a whole answer: what stays in the conversation stays on the page, and a question that
    // got nothing goes back to the box, ready to send again
    void brokeOff(const QString &why) {
        if (ai->kept && !live.trimmed().isEmpty()) {
            transcript += live.trimmed();
            if (live.count("```") % 2) transcript += "\n```";
            transcript += "\n\n";
        }
        const bool back = !ai->kept && !asked.isEmpty() && input->toPlainText().trimmed().isEmpty();
        transcript += "> ⚠ " + why + (back ? " · your question is back below" : "") + "\n\n";
        live.clear();
        if (back) {
            input->setPlainText(asked);
            input->moveCursor(QTextCursor::End);
        }
        asked.clear();
        show();
    }
    void stopAnswer() {
        ai->stop();
        brokeOff("Stopped");
    }
    static QString quote(const QString &s) {
        QString out;
        for (const auto &line : s.split('\n')) out += "> " + line + "\n";
        return out;
    }

public:
    static QString systemPrompt() {
        return "You are the assistant inside Weles, a code editor on a Linux desktop. Answer briefly and concretely. "
               "When you give code, put it in fenced code blocks with the language named. When the user attaches a file "
               "or a selection, it comes first in their message between <file> tags; refer to it by line when useful.";
    }
    AiPanel() {
        setObjectName("aiPanel");
        auto v = new QVBoxLayout(this);
        v->setContentsMargins(10, 8, 10, 10);
        v->setSpacing(8);
        auto top = new QHBoxLayout;
        modelButton->setObjectName("aiModel");
        modelButton->setToolTip("Choose the model (Assistant: Choose Model…)");
        modelButton->setCursor(Qt::PointingHandCursor);
        clearButton->setText("New chat");
        clearButton->setToolTip("Start over: the model forgets this conversation");
        top->addWidget(modelButton, 1);
        top->addWidget(clearButton);
        v->addLayout(top);
        log->setObjectName("aiLog");
        log->setOpenExternalLinks(true);
        log->document()->setDocumentMargin(4);
        v->addWidget(log, 1);
        input->setObjectName("aiInput");
        input->setPlaceholderText("Ask about the code…");
        input->setTabChangesFocus(true);
        input->installEventFilter(this);
        v->addWidget(input);
        auto bottom = new QHBoxLayout;
        withFile->setChecked(true);
        withFile->setToolTip("Send the open file (or only the selection) with the question");
        bottom->addWidget(withFile);
        bottom->addStretch();
        sendButton->setObjectName("aiSend");
        sendButton->setCursor(Qt::PointingHandCursor);
        bottom->addWidget(sendButton);
        v->addLayout(bottom);
        render.setSingleShot(true);
        render.setInterval(60);
        connect(&render, &QTimer::timeout, this, [this] { show(); });
        connect(modelButton, &QToolButton::clicked, this, [this] { if (pickModel) pickModel(); });
        connect(clearButton, &QToolButton::clicked, this, [this] { clear(); });
        connect(sendButton, &QPushButton::clicked, this, [this] { ai->busy() ? stopAnswer() : submit(); });
        ai->setParent(this);
        ai->text = [this](const QString &d) { live += d; if (!render.isActive()) render.start(); };
        ai->finished = [this](const QString &whole) {
            transcript += whole + "\n\n";
            live.clear();
            asked.clear();
            show();
        };
        ai->failed = [this](const QString &why) {
            brokeOff(why);
            if (status) status(why);
        };
        ai->busyChanged = [this] { busyChanged(); show(); };
        setModelLabel();
        show();
    }
    void setModelLabel() {
        modelButton->setText(ai->model.label() + "  ▾");
        show();
    }
    void clear() {
        ai->reset();
        transcript.clear();
        live.clear();
        asked.clear();
        show();
    }
    void focusInput() { input->setFocus(); }
    void setQuestion(const QString &q) {
        input->setPlainText(q);
        input->moveCursor(QTextCursor::End);
        input->setFocus();
    }
    // `extra` overrides the attachment (Ask About Selection gives the selection)
    void submit(const QString &extra = {}) {
        const auto question = input->toPlainText().trimmed();
        if (question.isEmpty() || ai->busy()) return;
        QString attachment = extra;
        if (attachment.isEmpty() && withFile->isChecked() && context) attachment = context();
        transcript += "**You** · " + question.toHtmlEscaped() + "\n\n";
        if (!attachment.isEmpty()) transcript += "*with " + attachment.section('\n', 0, 0).section('"', 1, 1) + "*\n\n";
        input->clear();
        live.clear();
        asked = question;
        ai->ask(attachment.isEmpty() ? question : attachment + "\n\n" + question, systemPrompt());
        show();
    }
    // the code blocks of the last answer
    QStringList lastCode() const {
        static const QRegularExpression fence("```[^\\n]*\\n(.*?)```", QRegularExpression::DotMatchesEverythingOption);
        const auto last = transcript.trimmed().section("**You** · ", -1);
        QStringList out;
        for (auto it = fence.globalMatch(last); it.hasNext();) out << it.next().captured(1);
        return out;
    }
    void setReadingSize(int zoom) {
        QFont face(readingFamily());
        face.setPixelSize(qBound(13, 15 + zoom, 28));
        face.setHintingPreference(QFont::PreferVerticalHinting);
        const QFontMetricsF metrics(face);
        log->setFont(face);
        log->document()->setDefaultFont(face);
        input->setFont(face);
        input->document()->setDefaultFont(face);
        input->setFixedHeight(qMax(84, qCeil(metrics.lineSpacing() * 3) + 24));
        input->setTabStopDistance(4 * metrics.horizontalAdvance(' '));
        log->setTabStopDistance(input->tabStopDistance());
    }
    void setTheme(const apptheme::Theme &t, int zoom) {
        setReadingSize(zoom);
        log->document()->setDefaultStyleSheet(QString("code, pre { background: %1; } blockquote { color: %2; }")
                                                  .arg(apptheme::mix(t.bg, t.fg, 0.06), t.fgDim));
        show();
    }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj == input && e->type() == QEvent::KeyPress) {
            auto k = static_cast<QKeyEvent *>(e);
            if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && !(k->modifiers() & Qt::ShiftModifier)) {
                submit();
                return true;
            }
            if (k->key() == Qt::Key_Escape && ai->busy()) { stopAnswer(); return true; }
        }
        return false;
    }
};
