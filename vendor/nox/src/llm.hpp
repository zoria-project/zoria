// llm.hpp — NOX's client for a local llama-server (its OpenAI-compatible API and llama.cpp's extensions), after
// Hermeticus's llm.py: one slot, the prompt cache kept, the reply streamed (reasoning, text and tool calls as they come),
// llama.cpp's timings at the end (prompt read and tokens written, apart: the window's flow shows both).
#pragma once
#include "gguf.hpp"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrl>

#include <atomic>
#include <functional>
#include <map>

namespace nox {

struct Timings {
    int cacheN = 0, promptN = 0, predictedN = 0;     // prompt tokens reused, read (prefill) and generated
    double promptMs = 0, predictedMs = 0;
};

struct Completion {
    QJsonObject message;    // the assistant message, as the history keeps it
    QString finish;         // stop | length | tool_calls
    Timings t;
    QString error;          // non-empty when the request failed
    bool cancelled = false;
    bool cut = false;       // the answer began and never came to its end: the connection closed, or the server went silent
};

// Where a server is (PRESETS D45): "" when it runs on this machine or on the user's own network (loopback, the private
// address ranges, link-local, a .local / .lan / .home.arpa name), else the host a request would leave for. Decided from
// what the address says, never by asking the network: a name that only happens to resolve to this machine is external.
inline QString externalHost(const QString& url) {
    const QString host = QUrl(url).host().toLower();
    if (host.isEmpty()) return "?";
    if (host == "localhost" || host.endsWith(".localhost") || host.endsWith(".local") || host.endsWith(".lan") || host.endsWith(".home.arpa")) return QString();
    QHostAddress a;
    if (!a.setAddress(host)) return host;
    if (a.isLoopback() || a.isLinkLocal() || a.isPrivateUse() || a.isUniqueLocalUnicast()) return QString();
    return host;
}

struct ServerInfo { QString model = "?"; int nCtx = 0; bool ok = false; QJsonObject shape; };

class Llm {
public:
    QString url;
    QByteArray key;          // a hosted provider's key (from the Secret Service, never a file); empty for a local server
    QString wanted;          // the model the settings name; empty: the server's own
    bool hosted = false;     // not llama.cpp on this machine: its own extensions are left out of the request
    // How long a server may say nothing. Before the first word it may be loading the model or reading a long prompt;
    // once it writes, the next word is seconds away. (The tests shorten both: ZORIA_NOX_SILENT_MS="first,next".)
    qint64 firstMs = 15 * 60 * 1000, nextMs = 3 * 60 * 1000;
    explicit Llm(const QString& u) : url(u.endsWith('/') ? u.chopped(1) : u) {
        const QList<QByteArray> ms = qgetenv("ZORIA_NOX_SILENT_MS").split(',');
        if (ms.size() == 2 && ms[0].toLongLong() > 0 && ms[1].toLongLong() > 0) firstMs = ms[0].toLongLong(), nextMs = ms[1].toLongLong();
    }

    ServerInfo info() {
        ServerInfo si;
        QJsonObject m = get("/v1/models");
        if (!m.isEmpty()) {
            const QJsonObject first = m.value("data").toArray().at(0).toObject();
            si.model = first.value("id").toString("?");
            si.nCtx = first.value("meta").toObject().value("n_ctx").toInt();
            si.ok = true;
        }
        QJsonObject p = get("/props");
        if (!p.isEmpty()) {
            si.ok = true;
            if (!si.nCtx) si.nCtx = p.value("default_generation_settings").toObject().value("n_ctx").toInt();
        }
        if (si.ok && !hosted) {                                     // what the model is made of: llama-server names its file, Ollama tells
            if (const QString file = p.value("model_path").toString(); !file.isEmpty() && here()) si.shape = gguf::read(file);
            else if (p.isEmpty()) si.shape = gguf::fromOllama(ask("/api/show", {{"model", wanted.isEmpty() ? si.model : wanted}}));
        }
        return si;
    }

    // Asks the server to let its models go (ROADMAP 198), for the servers that can do it without stopping: llama-server
    // in router mode (GET /models, POST /models/unload) and Ollama (GET /api/ps, then each with keep_alive 0). A plain
    // llama-server holds its one model for as long as it runs: only stopping it frees the memory (the shell does that
    // when it started it). Returns the names that were let go.
    QJsonArray unload() {
        QJsonArray gone;
        for (const auto& v : get("/models").value("data").toArray()) {
            const QJsonObject m = v.toObject();
            const QJsonValue st = m.value("status");
            const QString state = st.isObject() ? st.toObject().value("value").toString() : st.toString();
            if (state != "loaded" && state != "loading") continue;
            if (post("/models/unload", {{"model", m.value("id").toString()}})) gone.append(m.value("id").toString());
        }
        for (const auto& v : get("/api/ps").value("models").toArray()) {
            const QString name = v.toObject().value("name").toString(v.toObject().value("model").toString());
            if (!name.isEmpty() && post("/api/generate", {{"model", name}, {"keep_alive", 0}})) gone.append(name);
        }
        return gone;
    }

    // one streamed completion; onDelta(kind, text) for "reasoning" and "content", onTool(name) when a call starts
    Completion chat(const QJsonArray& messages, const QJsonArray& tools, const QString& model, int maxTokens,
                    const std::function<void(const QString&, const QString&)>& onDelta,
                    const std::function<void(const QString&)>& onTool, std::atomic<bool>* cancel,
                    const std::function<void(const QJsonObject&)>& onProgress = {}) {
        QJsonObject body{{"model", model}, {"messages", messages}, {"tools", tools}, {"stream", true},
                         {"max_tokens", maxTokens}, {"stream_options", QJsonObject{{"include_usage", true}}}};
        if (!hosted) body.insert("cache_prompt", true), body.insert("id_slot", 0), body.insert("timings_per_token", true), body.insert("return_progress", true);
        QNetworkRequest req(QUrl(url + "/v1/chat/completions"));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        if (!key.isEmpty()) req.setRawHeader("Authorization", "Bearer " + key);
        req.setTransferTimeout(0);
        QNetworkReply* r = nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        Completion c;
        QString content, reasoning;
        std::map<int, QJsonObject> calls;            // index -> {id, type, function{name, arguments}}
        QByteArray buf, raw;                         // raw: the body as it came, for an error's message
        bool done = false;
        auto line = [&](const QByteArray& raw) {
            if (!raw.startsWith("data: ")) return;
            const QByteArray data = raw.mid(6).trimmed();
            if (data == "[DONE]") { done = true; return; }
            const QJsonObject chunk = QJsonDocument::fromJson(data).object();
            if (chunk.contains("error")) {
                const QJsonValue e = chunk.value("error");
                c.error = e.isObject() ? e.toObject().value("message").toString() : e.toString();
                return;
            }
            if (const QJsonObject g = chunk.value("prompt_progress").toObject(); !g.isEmpty() && onProgress)
                onProgress({{"phase", "read"}, {"n", g.value("processed")}, {"total", g.value("total")}, {"cache", g.value("cache")}, {"ms", g.value("time_ms")}});
            if (chunk.contains("timings")) {
                const QJsonObject t = chunk.value("timings").toObject();
                c.t = {t.value("cache_n").toInt(), t.value("prompt_n").toInt(), t.value("predicted_n").toInt(),
                       t.value("prompt_ms").toDouble(), t.value("predicted_ms").toDouble()};
                if (onProgress && c.t.predictedN > 0) onProgress({{"phase", "write"}, {"n", c.t.predictedN}, {"total", c.t.cacheN + c.t.promptN}, {"ms", c.t.predictedMs}});
            } else if (chunk.contains("usage") && chunk.value("usage").isObject() && c.t.promptN == 0) {
                const QJsonObject u = chunk.value("usage").toObject();
                const int cached = u.value("prompt_tokens_details").toObject().value("cached_tokens").toInt();
                c.t = {cached, std::max(0, u.value("prompt_tokens").toInt() - cached), u.value("completion_tokens").toInt(), 0, 0};
            }
            for (const auto& chv : chunk.value("choices").toArray()) {
                const QJsonObject ch = chv.toObject(), d = ch.value("delta").toObject();
                if (!ch.value("finish_reason").toString().isEmpty()) c.finish = ch.value("finish_reason").toString();
                if (const QString s = d.value("reasoning_content").toString(); !s.isEmpty()) { reasoning += s; onDelta("reasoning", s); }
                if (const QString s = d.value("content").toString(); !s.isEmpty()) { content += s; onDelta("content", s); }
                if (const QString s = d.value("refusal").toString(); !s.isEmpty()) { content += s; onDelta("content", s); }     // "I can't help with that", sent apart from the text
                for (const auto& tcv : d.value("tool_calls").toArray()) {
                    const QJsonObject tc = tcv.toObject();
                    QJsonObject& slot = calls[tc.value("index").toInt()];
                    if (slot.isEmpty()) slot = QJsonObject{{"id", ""}, {"type", "function"}, {"function", QJsonObject{{"name", ""}, {"arguments", ""}}}};
                    if (!tc.value("id").toString().isEmpty()) slot["id"] = tc.value("id").toString();
                    QJsonObject f = slot.value("function").toObject();
                    const QJsonObject df = tc.value("function").toObject();
                    if (!df.value("name").toString().isEmpty()) { f["name"] = f.value("name").toString() + df.value("name").toString(); onTool(f.value("name").toString()); }
                    if (!df.value("arguments").toString().isEmpty()) f["arguments"] = f.value("arguments").toString() + df.value("arguments").toString();
                    slot["function"] = f;
                }
            }
        };
        QEventLoop loop;
        QTimer tick;
        QElapsedTimer quiet;                         // since the last byte
        quiet.start();
        bool began = false, silent = false;
        QObject::connect(r, &QNetworkReply::readyRead, [&] {
            const QByteArray d = r->readAll();
            quiet.restart();
            if (!d.isEmpty()) began = true;
            if (raw.size() < 65536) raw += d;
            buf += d;
            int nl;
            while ((nl = buf.indexOf('\n')) >= 0) { line(buf.left(nl).trimmed()); buf.remove(0, nl + 1); }
        });
        QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&tick, &QTimer::timeout, [&] {
            if (r->isFinished()) return;
            if (cancel && *cancel) { c.cancelled = true; r->abort(); }
            else if (quiet.elapsed() > (began ? nextMs : firstMs)) { silent = true; r->abort(); }
        });
        tick.start(80);
        if (!r->isFinished()) loop.exec();
        tick.stop();
        const QByteArray rest = r->isOpen() ? r->readAll() : QByteArray();       // an aborted reply is closed: nothing left in it
        raw += rest, buf += rest;
        for (const QByteArray& l : buf.split('\n')) line(l.trimmed());
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool said = !content.isEmpty() || !reasoning.isEmpty() || !calls.empty();
        if (silent) {
            const qint64 s = (began ? nextMs : firstMs) / 1000;
            c.cut = said;
            c.error = QString(began ? "the server went silent in the middle of its answer (nothing for %1)" : "the server gave no sign of an answer for %1")
                          .arg(s >= 120 ? QString("%1 minutes").arg(s / 60) : QString("%1 s").arg(s));
        } else if (!c.cancelled && c.error.isEmpty() && status == 200 && !done && c.finish.isEmpty()) {
            c.cut = said;                            // closed with neither a reason nor [DONE]: what came is a part
            c.error = said ? "the server broke off in the middle of its answer" : "the server closed the connection without an answer";
        }
        if (!c.cancelled && c.error.isEmpty() && (r->error() != QNetworkReply::NoError || status != 200)) {
            const QJsonObject e = QJsonDocument::fromJson(raw).object();
            const QJsonValue why = e.value("error");
            const QString said = why.isObject() ? why.toObject().value("message").toString() : why.toString();
            c.error = QString("HTTP %1: %2").arg(status).arg(said.isEmpty() ? r->errorString() : said);
        }
        r->deleteLater();
        QJsonObject msg{{"role", "assistant"}, {"content", content}};
        if (!reasoning.isEmpty()) msg["reasoning_content"] = reasoning;
        if (!calls.empty()) {
            QJsonArray arr;
            int i = 0;
            for (auto& [idx, call] : calls) {
                if (call.value("id").toString().isEmpty()) call["id"] = QString("call_%1").arg(i);
                arr.append(call), i++;
            }
            msg["tool_calls"] = arr;
        }
        c.message = msg;
        return c;
    }

private:
    QNetworkAccessManager nam;
    bool post(const QString& path, const QJsonObject& body) {
        QNetworkRequest req(QUrl(url + path));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        req.setTransferTimeout(8000);
        if (!key.isEmpty()) req.setRawHeader("Authorization", "Bearer " + key);
        QNetworkReply* r = nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
        QEventLoop loop;
        QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        if (!r->isFinished()) loop.exec();
        const bool ok = r->error() == QNetworkReply::NoError;
        r->deleteLater();
        return ok;
    }
    bool here() const { const QString h = QUrl(url).host().toLower(); return h == "localhost" || QHostAddress(h).isLoopback(); }     // its paths are this machine's
    QJsonObject get(const QString& path) { return fetch(path, nullptr); }
    QJsonObject ask(const QString& path, const QJsonObject& body) { return fetch(path, &body); }
    QJsonObject fetch(const QString& path, const QJsonObject* body) {
        QNetworkRequest req(QUrl(url + path));
        req.setTransferTimeout(4000);
        if (!key.isEmpty()) req.setRawHeader("Authorization", "Bearer " + key);
        if (body) req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        QNetworkReply* r = body ? nam.post(req, QJsonDocument(*body).toJson(QJsonDocument::Compact)) : nam.get(req);
        QEventLoop loop;
        QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        if (!r->isFinished()) loop.exec();
        const QJsonObject o = r->error() == QNetworkReply::NoError ? QJsonDocument::fromJson(r->readAll()).object() : QJsonObject();
        r->deleteLater();
        return o;
    }
};

}  // namespace nox
