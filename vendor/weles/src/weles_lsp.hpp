// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <QtCore>

// One language server process (clangd, rust-analyzer, pyright, gopls…) per kind per window: the window keeps one WelesLsp
// for every server it started and hands each the buffers of its languages. Whole-text sync and no snippets — just the
// supports navigation, diagnostics, completion, signature help, formatting and text edits.
class WelesLsp : public QObject {
    using Json = QJsonObject;
    using Response = std::function<void(QJsonValue, QString)>;
    enum Kind { Definition, Completion, Hover, Format, Interactive };
    struct Pending {
        Kind kind;
        QString uri;
        int version;
        Response respond;
    };
    QProcess server;
    QByteArray input;
    QHash<QString, int> versions;
    QHash<int, Pending> pending;
    bool ready = false;
    int serial = 1, attempts = 0;

    void send(Json msg) {
        msg["jsonrpc"] = "2.0";
        auto body = QJsonDocument(msg).toJson(QJsonDocument::Compact);
        server.write("Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    }
    void notify(QString method, Json params) { send({{"method", method}, {"params", params}}); }
    void reply(const QJsonValue &id, const QJsonValue &result) { send({{"id", id}, {"result", result}}); }
    static QString flatten(const QJsonValue &v) {
        if (v.isString())
            return v.toString();
        if (v.isArray()) {
            QStringList parts;
            for (auto part : v.toArray())
                if (auto s = flatten(part); !s.trimmed().isEmpty())
                    parts << s.trimmed();
            return parts.join("\n\n");
        }
        auto o = v.toObject();
        if (o.contains("language"))
            return "```" + o["language"].toString() + "\n" + o["value"].toString() + "\n```";
        return o["value"].toString();
    }
    void receive(const Json &msg) {
        const auto method = msg["method"].toString();
        const auto params = msg["params"].toObject();
        if (!method.isEmpty() && msg.contains("id")) {   // a request from the server
            if (method == "workspace/configuration") {
                QJsonArray none;
                for (int i = 0; i < params["items"].toArray().size(); ++i)
                    none.append(QJsonValue());
                reply(msg["id"], none);
            } else if (method == "client/registerCapability" || method == "client/unregisterCapability" ||
                       method == "window/workDoneProgress/create")
                reply(msg["id"], QJsonValue());
            else if (method == "workspace/workspaceFolders")
                reply(msg["id"], QJsonArray{Json{{"uri", rootUri}, {"name", QFileInfo(root).fileName()}}});
            else
                send({{"id", msg["id"]}, {"error", Json{{"code", -32601}, {"message", "Unsupported request"}}}});
            return;
        }
        if (method == "textDocument/publishDiagnostics") {
            auto uri = params["uri"].toString();
            if (versions.contains(uri) && params["version"].toInt(versions[uri]) == versions[uri])
                diagnostics(uri, params["diagnostics"].toArray());
            return;
        }
        if (method == "window/showMessage") {
            if (params["type"].toInt() <= 2)
                status(name + ": " + params["message"].toString().section('\n', 0, 0));
            return;
        }
        if (!method.isEmpty())
            return;
        int id = msg["id"].toInt(-1);
        if (id == 1 && !ready) {
            if (!msg["result"].isObject()) {
                server.kill();
                return;
            }
            ready = true;
            attempts = 0;
            capabilities = msg["result"].toObject()["capabilities"].toObject();
            notify("initialized", Json{});
            status(name);
            initialized();
            return;
        }
        if (!pending.contains(id))
            return;
        auto p = pending.take(id);
        if (versions.value(p.uri, -1) != p.version)
            return;
        if (p.kind == Interactive) {
            p.respond(msg["result"], msg["error"].toObject()["message"].toString());
            return;
        }
        if (msg.contains("error"))
            return;
        auto result = msg["result"];
        switch (p.kind) {
        case Interactive: break;
        case Completion:
            complete(p.uri, result.isArray() ? result.toArray() : result.toObject()["items"].toArray());
            break;
        case Hover:
            if (result.isObject())
                hover(p.uri, flatten(result.toObject()["contents"]).trimmed());
            break;
        case Format:
            formatted(p.uri, result.toArray());
            break;
        case Definition: {
            auto location = result.isArray() ? result.toArray().at(0).toObject() : result.toObject();
            QUrl target(location.contains("targetUri") ? location["targetUri"].toString() : location["uri"].toString());
            auto range = location.contains("targetSelectionRange") ? location["targetSelectionRange"].toObject()
                                                                   : location["range"].toObject();
            if (target.isLocalFile())
                definition(target.toLocalFile(), range["start"].toObject());
            else
                status("No definition found");
        }
        }
    }
    void read() {
        input += server.readAllStandardOutput();
        while (true) {
            auto end = input.indexOf("\r\n\r\n");
            if (end < 0) {
                if (input.size() > 8192)
                    server.kill();
                return;
            }
            int size = -1;
            for (auto line : input.left(end).split('\n')) {
                if (line.toLower().startsWith("content-length:"))
                    size = line.mid(15).trimmed().toInt();
            }
            if (size <= 0 || size > 67108864) {
                server.kill();
                return;
            }
            if (input.size() < end + 4 + size)
                return;
            auto msg = QJsonDocument::fromJson(input.mid(end + 4, size)).object();
            input.remove(0, end + 4 + size);
            receive(msg);
        }
    }
    void ask(Kind kind, QString method, QString uri, Json params, Response respond = {}) {
        if (!ready || !versions.contains(uri))
            return;
        params["textDocument"] = Json{{"uri", uri}};
        int id = ++serial;
        // only the newest request of a kind matters: an older answer would land on a cursor that moved on
        for (auto it = pending.begin(); it != pending.end();)
            it = it->kind == kind ? pending.erase(it) : std::next(it);
        pending.insert(id, {kind, uri, versions.value(uri), std::move(respond)});
        send({{"id", id}, {"method", method}, {"params", params}});
    }

public:
    QString name, root, rootUri;
    Json capabilities;
    std::function<void()> initialized;
    std::function<void(QString)> status;
    std::function<void(QString, QJsonArray)> diagnostics;
    std::function<void(QString, Json)> definition;
    std::function<void(QString, QJsonArray)> complete;
    std::function<void(QString, QString)> hover;
    std::function<void(QString, QJsonArray)> formatted;
    WelesLsp() {
        server.setStandardErrorFile(QProcess::nullDevice());
        connect(&server, &QProcess::readyReadStandardOutput, this, [this] { read(); });
        connect(&server, &QProcess::finished, this, [this] {
            ready = false;
            versions.clear();
            pending.clear();
            status(name + " stopped");
        });
        connect(&server, &QProcess::errorOccurred, this, [this](auto error) {
            if (error == QProcess::FailedToStart)
                status(name + " unavailable");
        });
    }
    ~WelesLsp() override {
        server.disconnect(this);
        if (server.state() != QProcess::NotRunning) {
            server.closeWriteChannel();
            if (!server.waitForFinished(150)) {
                server.kill();
                server.waitForFinished(500);
            }
        }
    }
    bool running() const { return ready; }
    bool can(const char *capability) const {
        auto v = capabilities.value(capability);
        return v.isObject() || v.toBool();
    }
    // Starts the server once; a server that keeps dying is left alone after three tries.
    void start(QString dir, QString exe, QStringList args, Json options = {}) {
        if (server.state() != QProcess::NotRunning || attempts >= 3)
            return;
        ++attempts;
        input.clear();
        root = dir;
        rootUri = QUrl::fromLocalFile(dir).toString(QUrl::FullyEncoded);
        status("Starting " + name + "…");
        server.setWorkingDirectory(dir);
        server.start(exe, args);
        const QJsonArray kinds{"quickfix", "refactor", "refactor.extract", "refactor.inline", "refactor.rewrite", "source.organizeImports"};
        Json literal{{"codeActionKind", Json{{"valueSet", kinds}}}};
        Json signature{{"parameterInformation", Json{{"labelOffsetSupport", true}}}};
        Json text{{"publishDiagnostics", Json{{"versionSupport", true}}},
                  {"completion", Json{{"completionItem", Json{{"snippetSupport", false}}}}},
                  {"hover", Json{{"contentFormat", QJsonArray{"plaintext", "markdown"}}}},
                  {"signatureHelp", Json{{"signatureInformation", signature}}},
                  {"codeAction", Json{{"codeActionLiteralSupport", literal}}},
                  {"definition", Json{{"linkSupport", true}}},
                  {"synchronization", Json{{"didSave", false}}}};
        Json params{{"processId", QCoreApplication::applicationPid()},
                    {"clientInfo", Json{{"name", "Weles"}}},
                    {"rootUri", rootUri},
                    {"workspaceFolders", QJsonArray{Json{{"uri", rootUri}, {"name", QFileInfo(dir).fileName()}}}},
                    {"capabilities", Json{{"textDocument", text},
                                          {"workspace", Json{{"workspaceEdit", Json{{"documentChanges", true}}}, {"configuration", true}, {"workspaceFolders", true}}}}}};
        if (!options.isEmpty())
            params["initializationOptions"] = options;
        send({{"id", 1}, {"method", "initialize"}, {"params", params}});
    }
    void update(QString uri, QString language, QString text) {
        if (!ready)
            return;
        bool first = !versions.contains(uri);
        Json doc{{"uri", uri}, {"version", versions[uri] = ++serial}};
        if (first) {
            doc["languageId"] = language;
            doc["text"] = text;
            notify("textDocument/didOpen", {{"textDocument", doc}});
        } else
            notify("textDocument/didChange",
                   {{"textDocument", doc}, {"contentChanges", QJsonArray{Json{{"text", text}}}}});
    }
    void closeFile(QString uri) {
        if (versions.remove(uri))
            notify("textDocument/didClose", {{"textDocument", Json{{"uri", uri}}}});
    }
    bool has(const QString &uri) const { return versions.contains(uri); }
    int version(const QString &uri) const { return versions.value(uri, -1); }
    void request(QString operation, QString uri, Json params, Response respond) {
        ask(Interactive, "textDocument/" + operation, uri, params, std::move(respond));
    }
    void lookup(QString uri, int line, int column, bool completion) {
        ask(completion ? Completion : Definition, completion ? "textDocument/completion" : "textDocument/definition",
            uri, {{"position", Json{{"line", line}, {"character", column}}}});
    }
    void hoverAt(QString uri, int line, int column) {
        ask(Hover, "textDocument/hover", uri, {{"position", Json{{"line", line}, {"character", column}}}});
    }
    void format(QString uri, int tabSize, bool spaces) {
        ask(Format, "textDocument/formatting", uri, {{"options", Json{{"tabSize", tabSize}, {"insertSpaces", spaces}}}});
    }
};
