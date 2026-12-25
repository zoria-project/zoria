#include <random>
// SPDX-License-Identifier: MPL-2.0
// Compile with Qt6Widgets Qt6Test. Run in an isolated offscreen session.
#define WELES_TEST
#include "../src/weles.cpp"
#include <QTest>
#include <QTcpServer>
#include <QTcpSocket>

static void check(bool result, const char *what) {
    if (!result)
        qFatal("%s", what);
}
static void waitFor(std::function<bool()> done, const char *what) {
    for (int i = 0; i < 200 && !done(); ++i)
        QTest::qWait(50);
    check(done(), what);
}
struct IntegrationTest {
#ifdef WELES_ZORIA
    static QMenu *styxMenu(Weles &win, Buffer *b, QPoint at) { return win.styxMenuFor(b, at); }
#endif
    static void viEscape() {
        Weles win;
        win.show();
        auto b = win.openFile();
        win.center->setCurrentWidget(win.sides);
        b->setPlainText("completion\n");
        if (!win.viAction->isChecked()) win.viAction->trigger();
        auto vi = win.viOf(b);
        b->moveCursor(QTextCursor::End);
        b->setFocus();
        QTest::qWait(50);
        auto esc = [b] { QTest::keyClick(b,Qt::Key_Escape); };
        QTest::keyClicks(b,"icom");
        win.wordCompletion(b,true);
        win.requestedBuffer = b;
        win.requestedPosition = b->textCursor().position();
        win.requestedRevision = b->document()->revision();
        check(vi->mode()==Vi::Insert && b->completing(),"Vi insert with completions");
        esc();
        check(vi->mode()==Vi::Normal && !b->completing() && win.viLabel->text()=="NORMAL",
              "one Esc must close completion and leave Insert");
        check(!win.requestedBuffer,"Esc invalidates delayed completion");
        QTest::keyClicks(b,"0vl");
        check(vi->mode()==Vi::Visual && b->textCursor().hasSelection(),"Vi visual selection");
        esc();
        check(vi->mode()==Vi::Normal && !b->textCursor().hasSelection() && b->textCursor().positionInBlock()==1,
              "Vi visual Escape keeps the active character");
        QTest::keyClicks(b,"V");
        check(vi->mode()==Vi::VisualLine,"Vi line selection");
        esc();
        check(vi->mode()==Vi::Normal && !b->textCursor().hasSelection(),"Vi line Escape");
        QTest::keyClicks(b,"d");
        check(!vi->pending().isEmpty(),"Vi pending operator");
        esc();
        check(vi->pending().isEmpty(),"Vi cancelled operator");
        QTest::keyClicks(b,"i");
        b->autoComplete.start();
        QTest::keyClick(b,Qt::Key_BracketLeft,Qt::ControlModifier);
        check(vi->mode()==Vi::Normal && !b->autoComplete.isActive(),"Ctrl+[ cancels pending autocomplete");
        check(b->toPlainText()=="completion\ncom","no command keys inserted");
        win.viAction->trigger();
        b->moveCursor(QTextCursor::End);
        win.wordCompletion(b,true);
        esc();
        check(!vi->enabled() && !b->completing(),"ordinary Escape without Vi");
        b->document()->setModified(false);
    }
    // copies of unsaved text (weles_recover.hpp). A window that is destroyed without closing stands for one that crashed.
    static void recovery() {
        const auto home = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/" WELES_HOME "/weles-recovery";
        auto copies = [home] {
            int n = 0;
            for (const auto &d : QDir(home).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                n += int(QDir(home + "/" + d).entryList({"*.json"}, QDir::Files).size());
            return n;
        };
        QDir(home).removeRecursively();
        QTemporaryDir tmp;
        const auto put = [&](const QString &name, const QByteArray &bytes) {
            QFile f(tmp.filePath(name));
            check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "recovery fixture");
            f.close();
            return QFileInfo(f).canonicalFilePath();
        };
        const auto get = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("?"); };
        const auto one = put("one.txt", "first\r\nsecond\r\n"), two = put("two.txt", "kept\n"), gone = put("gone.txt", "old\n");
        const auto pasted = QString::fromUtf8("no-break\u00a0space, zażółć");
        auto type = [](Buffer *b, const QString &text) {
            b->moveCursor(QTextCursor::End);
            b->textCursor().insertText(text);
        };
        {
            Weles win;
            win.restoreSessionEnabled = false;
            win.show();
            type(win.openFile(one), "third");
            type(win.openFile(gone), "newer\n");
            auto saved = win.openFile(two);
            type(saved, "and saved\n");
            auto untitled = win.openFile();
            type(untitled, pasted);
            check(copies() == 0, "no copy before its time");
            waitFor([&] { return copies() == 4; }, "a copy of every changed document, on its own");
            const auto dir = home + "/" + QDir(home).entryList(QDir::Dirs | QDir::NoDotAndDotDot).value(0);
            struct stat st{};
            check(::stat(QFile::encodeName(dir).constData(), &st) == 0 && (st.st_mode & 0777) == 0700, "the folder is private");
            check(win.save(saved), "save");
            win.recovery.settle();
            check(copies() == 3, "a saved document has no copy");
            type(untitled, "!");               // typed right before the end: the last flush has it
            Weles other;                       // a window beside one that is open is not offered that one's text
            check(other.recovery.left().isEmpty(), "an open window's copies are its own");
            type(other.openFile(), "discarded");
            other.recovery.flush();
            other.recovery.settle();
            check(copies() == 4, "the second window has its own copy");
            for (auto b : other.buffers()) b->document()->setModified(false);
            check(other.close(), "close the second window");
            other.recovery.settle();
            check(copies() == 3, "a window that closed leaves nothing");
        }
        check(get(one) == "first\r\nsecond\r\n" && get(two) == "kept\nand saved\n", "the files on disk are untouched");
        put("gone.txt", "changed by someone else\n");
        {   // Not Now keeps them for the next start
            Weles win;
            win.show();
            QTimer::singleShot(100, &win, [&win] { QTest::keyClick(win.findChild<QFrame *>("prompt"), Qt::Key_Escape); });
            win.recoverUnsaved();
            check(copies() == 3 && win.buffers().size() <= 1, "Not Now changes nothing");
        }
        {
            Weles win;
            win.show();
            QTimer::singleShot(100, &win, [&win] { win.findChild<QPushButton *>("primary")->click(); });
            win.recoverUnsaved();
            check(win.buffers().size() == 3, "every document is back, in no spare tab");
            auto b = win.openFile(one);
            check(b->document()->isModified() && b->toPlainText() == "first\nsecond\nthird" && b->bytes().contains("\r\n"), "the text and its line ends");
            check(get(one) == "first\r\nsecond\r\n", "restoring writes no file");
            check(copies() == 3, "restored text has its copies again, and only those");
            b->undo();
            check(b->toPlainText() == "first\nsecond\n", "Undo gives back the file on disk");
            b->redo();
            check(win.save(b) && get(one) == "first\r\nsecond\r\nthird", "saved after restoring");
            Buffer *untitled = nullptr;
            for (auto x : win.buffers()) if (x->path.isEmpty()) untitled = x;
            check(untitled && untitled->bytes() == (pasted + "!").toUtf8(), "an untitled document, to the last letter");
            auto moved = win.openFile(gone);
            QTimer::singleShot(100, &win, [&win] { QTest::keyClick(win.findChild<QFrame *>("prompt"), Qt::Key_Escape); });
            check(!win.save(moved) && get(gone) == "changed by someone else\n", "a file that changed since is not overwritten unasked");
            check(win.recovery.left().isEmpty(), "nothing left behind");
            win.recovery.setEnabled(false, win.buffers());
            win.recovery.settle();
            check(copies() == 0, "switched off: no copies");
            win.recovery.setEnabled(true, win.buffers());
        }
        {   // the review: one restored, then the rest discarded, which takes two clicks
            Weles win;
            win.show();
            auto review = [&win](std::function<void(weles::RecoverDialog *)> act) {
                QTimer::singleShot(100, &win, [&win, act] {
                    auto d = static_cast<weles::RecoverDialog *>(win.findChild<QDialog *>("recover"));
                    check(d, "the review opened");
                    act(d);
                });
                win.recoverUnsaved(true);
            };
            check(win.recovery.left().size() == 2, "two documents left");
            review([&](weles::RecoverDialog *d) {
                auto list = d->findChild<QListWidget *>("recoverList");
                auto diff = d->findChild<QPlainTextEdit *>("recoverDiff");
                for (int i = 0; i < list->count(); ++i) {
                    list->setCurrentRow(i);
                    if (list->item(i)->text().startsWith("gone.txt"))
                        check(diff->toPlainText().contains("-changed by someone else") && diff->toPlainText().contains("+newer") &&
                              d->findChild<QLabel *>("recoverAbout")->text().contains("changed on disk"), "the review shows both sides");
                    else list->item(i)->setCheckState(Qt::Unchecked);
                }
                d->findChild<QPushButton *>("recoverRestore")->click();
            });
            check(win.current()->path == gone && copies() == 2, "only the one that was chosen");
            review([&](weles::RecoverDialog *d) {
                auto drop = d->findChild<QPushButton *>("recoverDiscard");
                drop->click();
                check(d->isVisible(), "discarding is asked twice");
                drop->click();
            });
            check(copies() == 1, "the other one is discarded");
            win.current()->document()->setModified(false);
            check(win.close(), "close after recovery");
        }
        check(copies() == 0 && QDir(home).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty(), "no folders left over");
        check(weles::lineDiff("a\nb\nc", "a\nx\nc") == QStringList({" a", "-b", "+x", " c"}), "line diff");
        check(weles::lineDiff("1\n2\n3\n4\n5\n6", "1\n2\n3\n4\n5\n6\n7") == QStringList({"⋯", " 4", " 5", " 6", "+7"}), "line diff context");
    }
    // a turn that brings no whole answer: the conversation goes on, whatever the reason
    static void answers() {
        QTcpServer server;
        check(server.listen(QHostAddress::LocalHost), "assistant fixture");
        const auto url = "http://127.0.0.1:" + QByteArray::number(server.serverPort());
        qputenv("ANTHROPIC_BASE_URL", url);
        qputenv("ANTHROPIC_API_KEY", "test");
        Weles win;
        win.show();
        win.setAiEnabled(true);
        auto panel = win.aiPanel;
        auto ai = panel->ai;
        panel->withFile->setChecked(false);
        QByteArray request;
        QTcpSocket *socket = nullptr;
        auto ask = [&](const QString &q) {
            panel->input->setPlainText(q);
            panel->submit();
            check(panel->input->toPlainText().isEmpty(), "the question left the box");
            waitFor([&] { return server.hasPendingConnections(); }, "assistant request");
            socket = server.nextPendingConnection();
            request.clear();
            waitFor([&] {
                request += socket->readAll();
                const int body = request.indexOf("\r\n\r\n") + 4;
                static const QRegularExpression length("content-length: (\\d+)", QRegularExpression::CaseInsensitiveOption);
                const auto m = length.match(QString::fromLatin1(request.left(body)));
                return body > 3 && m.hasMatch() && request.size() - body >= m.captured(1).toInt();
            }, "assistant payload");
            return QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
        };
        auto say = [&](const QByteArray &body, const QByteArray &status = "200 OK") {
            socket->write("HTTP/1.1 " + status + "\r\nConnection: close\r\n\r\n" + body);
            socket->disconnectFromHost();
            waitFor([&] { return !ai->busy(); }, "the turn ends");
        };
        // what a provider takes: the turns alternate, from the user to the user, and none is empty
        auto sound = [&](const QJsonObject &body, int size, const char *what) {
            const auto list = body[body.contains("input") ? "input" : "messages"].toArray();
            bool ok = list.size() == size;
            for (int i = 0; i < list.size(); ++i) {
                const auto m = list[i].toObject();
                ok &= m["role"] == (i % 2 ? "assistant" : "user");
                if (m["content"].isString()) ok &= !m["content"].toString().trimmed().isEmpty();
                else {
                    const auto blocks = m["content"].toArray();
                    ok &= !blocks.isEmpty() && blocks.last().toObject()["type"] == "text";
                    for (auto b : blocks) ok &= b.toObject()["type"] != "text" || !b.toObject()["text"].toString().trimmed().isEmpty();
                }
            }
            check(ok, what);
        };
        auto event = [](const QByteArray &json) { return "data: " + json + "\n\n"; };
        auto block = [&](int i, const QByteArray &type, const QByteArray &text) {
            const auto n = QByteArray::number(i);
            return event("{\"type\":\"content_block_start\",\"index\":" + n + ",\"content_block\":{\"type\":\"" + type + "\"" +
                         (type == "text" ? ",\"text\":\"\"" : type == "thinking" ? ",\"thinking\":\"\",\"signature\":\"\"" : "") + "}}") +
                   (text.isEmpty() ? QByteArray() : event("{\"type\":\"content_block_delta\",\"index\":" + n + ",\"delta\":{\"type\":\"" +
                         (type == "text" ? "text_delta\",\"text\":\"" : "signature_delta\",\"signature\":\"") + text + "\"}}"));
        };
        auto over = [&](const QByteArray &reason, const QByteArray &more = {}) {
            return event("{\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"" + reason + "\"" + more + "}}") +
                   event("{\"type\":\"message_stop\"}");
        };
        auto page = [&] { return panel->log->toPlainText(); };
        auto returned = [&](const QString &q) { return panel->input->toPlainText() == q; };

        ai->model = {"anthropic", "fixture"};
        sound(ask("one"), 1, "the first question");
        say(block(0, "thinking", "sig") + block(1, "text", "first answer") + over("end_turn"));
        check(ai->turns() == 2 && page().contains("first answer") && returned(""), "a whole answer");
        // refused before a word, refused half way, nothing at all, only thinking, an error, a server gone
        const QList<QPair<QByteArray, QString>> nothing{
            {over("refusal", ",\"stop_details\":{\"type\":\"refusal\",\"category\":\"cyber\"}"), "declined to answer (cyber)"},
            {block(0, "text", "half a refusal") + over("refusal", ",\"stop_details\":null"), "declined to answer"},
            {over("end_turn"), "gave no answer"},
            {block(0, "text", "") + over("end_turn"), "gave no answer"},
            {block(0, "thinking", "sig") + over("max_tokens"), "length limit before answering"},
            {QByteArray(), "broke off"},
            {event("{\"type\":\"error\",\"error\":{\"message\":\"Overloaded\"}}"), "Overloaded"}};
        for (const auto &[body, why] : nothing) {
            sound(ask("two"), 3, "a request after a turn without an answer");
            say(body);
            check(ai->turns() == 2 && page().contains(why) && returned("two"), qPrintable("nothing came: " + why));
            check(!page().contains("half a refusal"), "a refused half is thrown away");
        }
        ask("two");
        say("{\"error\":{\"message\":\"too many requests\"}}", "429 Too Many Requests");
        check(ai->turns() == 2 && page().contains("too many requests") && returned("two"), "an HTTP error gives the question back");
        // half an answer stays, and the next question builds on it
        ask("two");
        say(block(0, "thinking", "sig") + block(1, "text", "half an"));
        check(ai->turns() == 4 && page().contains("half an") && page().contains("broke off") && returned(""), "a broken answer is kept");
        auto body = ask("three");
        sound(body, 5, "a request after a broken answer");
        check(body["messages"].toArray()[3].toObject()["content"] == "half an", "the half goes along as text");
        socket->write("HTTP/1.1 200 OK\r\n\r\n" + block(0, "text", "```\\nstopped here"));
        waitFor([&] { return panel->live.contains("stopped"); }, "the answer grows");
        panel->sendButton->click();
        check(!ai->busy() && ai->turns() == 6 && page().contains("stopped here") && page().contains("Stopped") && returned(""), "Stop keeps what came");
        ask("four");
        QTest::keyClick(panel->input, Qt::Key_Escape);
        check(!ai->busy() && ai->turns() == 6 && returned("four"), "Stop before a word gives the question back");
        // a server that went silent
        ai->patience = 300;
        ask("four");
        waitFor([&] { return !ai->busy(); }, "silence ends");
        check(ai->turns() == 6 && page().contains("sent nothing for") && returned("four"), "silence gives the question back");
        ai->patience = 0;
        // a fallback model took over half way: the marks stay, the thinking before them does not
        ask("four");
        say(block(0, "thinking", "old") + block(1, "text", "begun") + block(2, "fallback", "") + block(3, "thinking", "new") +
            block(4, "text", " and finished") + block(5, "text", "") + over("end_turn"));
        body = ask("five");
        sound(body, 9, "a request after a fallback");
        QStringList kinds;
        for (auto b : body["messages"].toArray()[7].toObject()["content"].toArray()) kinds << b.toObject()["type"].toString();
        check(kinds == QStringList({"text", "fallback", "thinking", "text"}), "a fallback answer as the API takes it");
        say(block(0, "text", "fine") + over("end_turn"));
        ai->model.name = "claude-haiku-fixture";
        body = ask("six");
        check(!request.contains("anthropic-beta") && body["messages"].toArray()[7].toObject()["content"] == "begun and finished",
              "no fallback marks without their header");
        say(block(0, "text", "six is fine") + over("end_turn"));
        // another provider: asked first, then the whole conversation in plain text
        ai->ollama = url;
        auto answer = [&](int button) {
            QTimer::singleShot(50, &win, [&win, button] {
                auto card = win.findChild<QFrame *>("prompt");
                for (auto b : card->findChildren<QPushButton *>())
                    if (b->text() == QStringList({"Take It Along", "New Chat", "Cancel"})[button]) return b->click();
                check(false, "the question about the conversation");
            });
            win.setAiModel({"ollama", "fixture"});
        };
        answer(2);
        check(ai->model.provider == "anthropic" && ai->turns() == 12, "Cancel changes nothing");
        answer(0);
        check(ai->model.provider == "ollama" && ai->turns() == 12, "the conversation comes along");
        body = ask("seven");
        const auto list = body["messages"].toArray();
        check(list.size() == 14 && list[2].toObject()["content"] == "first answer", "Claude's blocks as plain text");
        say("{\"message\":{\"content\":\"\"},\"done\":true,\"done_reason\":\"stop\"}\n");
        check(ai->turns() == 12 && page().contains("gave no answer") && returned("seven"), "an empty local answer");
        ask("seven");
        say("{\"message\":{\"content\":\"half\"}}\n");
        check(ai->turns() == 14 && page().contains("broke off"), "a local answer cut short");
        // the providers' own words for no
        ai->answer.clear();
        ai->read("");
        ai->model = {"google-free", "fixture"};
        ai->read("data: {\"promptFeedback\":{\"blockReason\":\"SAFETY\"}}\n");
        check(ai->stopReason == "refusal" && ai->declined == "SAFETY", "Gemini blocks a question");
        ai->model = {"openai", "fixture"};
        ai->read("data: {\"type\":\"response.incomplete\",\"response\":{\"incomplete_details\":{\"reason\":\"max_output_tokens\"}}}\n");
        check(ai->stopReason == "max_tokens" && ai->errorText.isEmpty(), "OpenAI's length limit");
        // an edit takes a whole answer or none: a refusal must never land in the code
        Ai edit;
        edit.model = {"anthropic", "fixture"};
        QString got, why;
        edit.finished = [&](const QString &s) { got = s; };
        edit.failed = [&](const QString &s) { why = s; };
        for (const auto &reason : {"refusal", "max_tokens"}) {
            got.clear(); why.clear();
            edit.once("code", "test");
            waitFor([&] { return server.hasPendingConnections(); }, "edit request");
            socket = server.nextPendingConnection();
            waitFor([&] { return socket->bytesAvailable() > 0; }, "edit payload");
            QTest::qWait(50);
            socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n" + block(0, "text", "int x") + over(reason));
            socket->disconnectFromHost();
            waitFor([&] { return !edit.busy(); }, "the edit ends");
            check(got.isEmpty() && !why.isEmpty(), "half an edit is no edit");
        }
        qunsetenv("ANTHROPIC_BASE_URL");
        qunsetenv("ANTHROPIC_API_KEY");
        panel->clear();
        for (auto b : win.buffers()) b->document()->setModified(false);
    }
    static void inlineMi() {
        Weles win;
        win.show();
        check(win.menuBar() == win.menuWidget() && win.projectButton->window() == &win, "menuBar() leaves the header alone");
        win.setAiEnabled(true);
        auto b = win.openFile();
        win.center->setCurrentWidget(win.sides);
        b->setPlainText(QString(2200,'x')+"return ");
        b->moveCursor(QTextCursor::End);
        auto original = b->toPlainText();
        QTcpServer server, other;
        check(server.listen(QHostAddress::LocalHost) && other.listen(QHostAddress::LocalHost),"local model fixtures");
        win.aiPanel->ai->model = {"ollama","fixture"};
        win.aiPanel->ai->ollama = "http://127.0.0.1:"+QString::number(server.serverPort());
        auto request = [&](bool send=true) {
            check(win.current()==b && b->textCursor().atBlockEnd() && !b->textCursor().hasSelection(),"ready for MI");
            QTimer::singleShot(0,&win,[&,send] {
                auto dlg = win.findChild<QDialog *>("miReview");
                check(dlg,"MI preview opened");
                auto text = dlg->findChild<QPlainTextEdit *>()->toPlainText();
                check(text==original.right(2048),"MI context preview");
                if (send) dlg->findChild<QPushButton *>("miAccept")->click();
                else dlg->reject();
            });
            win.requestEdit(true);
        };
        request(false);
        check(!win.editJob && !server.hasPendingConnections(),"reject before sending");
        auto receive = [&](bool rewrite=false) {
            waitFor([&]{return server.hasPendingConnections();},"Ollama request");
            auto socket = server.nextPendingConnection();
            QByteArray data;
            waitFor([&]{data+=socket->readAll(); return data.contains("\r\n\r\n") && data.endsWith('}');},"Ollama payload");
            check(data.startsWith("POST /api/chat ") && !data.toLower().contains("authorization:"),"no cloud token");
            auto body = QJsonDocument::fromJson(data.mid(data.indexOf("\r\n\r\n")+4)).object();
            auto messages = body["messages"].toArray();
            if (rewrite) check(messages.last().toObject()["content"]=="Request: rewrite\n\nSelection:\nreturn ","selection only");
            else check(messages.size()==2 && messages.last().toObject()["content"]==original.right(2048),"bounded prefix, no chat");
            return socket;
        };
        request();
        auto socket = receive();
        socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n{\"message\":{\"content\":\"42;\\nextra\"},\"done\":true}\n");
        socket->disconnectFromHost();
        waitFor([&]{return b->ghost=="42;";},"inline response");
        check(b->toPlainText()==original,"preview only");
        QTest::keyClick(b,Qt::Key_Tab);
        check(b->toPlainText()==original+"42;" && b->ghost.isEmpty(),"Tab accepts suffix");
        b->undo();
        check(b->toPlainText()==original,"single undo");
        win.viAction->trigger();
        QTest::keyClicks(b,"A");
        check(win.viOf(b)->mode()==Vi::Insert,"MI in Insert");
        request();
        socket = receive();
        QTest::keyClick(b,Qt::Key_Escape);
        waitFor([&]{return socket->state()==QAbstractSocket::UnconnectedState;},"Esc aborts request");
        check(!win.editJob && b->toPlainText()==original,"cancel preserves code");
        check(win.viOf(b)->mode()==Vi::Normal,"one Esc cancels MI and returns to Normal");
        win.viAction->trigger();
        b->moveCursor(QTextCursor::End);
        request();
        socket = receive();
        b->insertPlainText("x");
        check(!win.editJob && b->ghost.isEmpty(),"typing cancels request");
        b->undo();
        request();
        socket = receive();
        socket->write("HTTP/1.1 307 Temporary Redirect\r\nLocation: http://127.0.0.1:"+QByteArray::number(other.serverPort())+"/external\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        socket->disconnectFromHost();
        waitFor([&]{return !win.editJob || other.hasPendingConnections();},"redirect rejected");
        check(!other.hasPendingConnections() && b->ghost.isEmpty(),"no redirected code");
        b->setPlainText("prefix return ");
        b->moveCursor(QTextCursor::End);
        auto c = b->textCursor();
        c.setPosition(7,QTextCursor::KeepAnchor);
        b->setTextCursor(c);
        QTimer::singleShot(0,&win,[&] {
            auto line = win.prompt->findChild<QLineEdit *>();
            line->setText("rewrite");
            QTest::keyClick(line,Qt::Key_Return);
        });
        win.requestEdit(false);
        socket = receive(true);
        QTimer review;
        QObject::connect(&review,&QTimer::timeout,&win,[&] {
            auto dlg = win.findChild<QDialog *>("miReview");
            if (!dlg) return;
            auto panes=dlg->findChildren<QPlainTextEdit *>();
            check(panes.size()==2 && panes[0]->toPlainText()=="return " && panes[1]->toPlainText()=="new","review before replacing");
            dlg->findChild<QPushButton *>("miAccept")->click();
        });
        review.start(20);
        socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n{\"message\":{\"content\":\"new\"},\"done\":true}\n");
        socket->disconnectFromHost();
        waitFor([&]{return b->toPlainText()=="prefix new";},"review applies selection");
        b->undo();
        check(b->toPlainText()=="prefix return ","undo rewrite");
        b->document()->setModified(false);
    }
    static void themes() {
        Weles win;
        const QString key = "json:pulse.json", path = win.themeDir+"/pulse.json";
        Weles::Look parsed;
        QString why;
        for (auto bad : {R"({"name":"X","diagnostics":{"warn":"#123456"}})",
                         R"({"name":"X","diagnostics":{"info":"red"}})",
                         R"({"name":"X","diagnostics":[]})"})
            check(!Weles::readLook(bad,key,parsed,why),"reject invalid diagnostics");
#ifdef WELES_SYNTAX
        check(!Weles::readLook(R"({"name":"X","syntax":"missing-xyz-987"})",key,parsed,why),"reject unknown syntax");
#endif
        auto write = [&](QByteArray data) {
            QSaveFile f(path);
            check(f.open(QIODevice::WriteOnly) && f.write(data)==data.size() && f.commit(),"save pulse");
        };
        write(R"({"name":"Pulse","bg":"#123456"})");
        win.loadLooks();
        win.setLook(key);
        auto b = win.openFile(path);
        check(b,"open theme");
        b->selectAll();
        b->insertPlainText(R"({"name":"Draft","bg":"#345678","diagnostics":{"error":"#aabbcc"}})");
        waitFor([&]{return win.theme.bg=="#345678" && b->diagnosticColor(1)==QColor("#aabbcc");},"unsaved preview");
        win.setLook("graphite");
        check(win.theme.bg!="#345678","leave draft");
        win.setLook(key);
        waitFor([&]{return win.theme.bg=="#345678";},"resume draft");
        b->insertPlainText("!");
        waitFor([&]{return win.themeWarning.contains("line 1");},"invalid draft warning");
        check(win.theme.bg=="#345678","hold last preview");
        b->undo();
        b->undo();
        waitFor([&]{return win.theme.bg=="#123456" && win.themeWarning.isEmpty();},"undo theme");
        write("{");
        win.settings.sync();
        Weles restored;
        check(restored.theme.bg=="#123456" && restored.themeWarning.contains("pulse.json"),"recover disk palette on restart");
        write(R"({"name":"Fixed","bg":"#654321"})");
        waitFor([&]{return restored.theme.bg=="#654321" && restored.themeWarning.isEmpty();},"recover after repair");
    }
    static void workspaceEdits() {
        QTemporaryDir tmp;
        Weles win;
        win.show();
        win.setRoot(tmp.path());
        auto file = [&](QString name) {
            QFile f(tmp.filePath(name));
            check(f.open(QIODevice::WriteOnly), "prepare workspace");
            f.write("abc\n");
            f.close();
            return win.openFile(f.fileName());
        };
        auto other = file("second.txt");
        auto b = file("first.txt");
        auto snapshot = [&] {
            Weles::LspSnapshot s{b,{},QDateTime::currentMSecsSinceEpoch()};
            for (auto tab : win.buffers()) s.tabs.insert(tab->uri(), {tab,tab->document()->revision()});
            return s;
        };
        const QJsonObject patch = QJsonDocument::fromJson(R"({"range":{"start":{"line":0,"character":0},"end":{"line":0,"character":2}},"newText":"xy"})").object();
        auto edits = [&](QJsonArray second) {
            return QJsonObject{{"changes",QJsonObject{{b->uri(),QJsonArray{patch}}, {other->uri(),second}}}};
        };
        auto respond = [&](Qt::Key key) {
            QTimer::singleShot(50, &win, [&win,key] {
                check(win.prompt->isOpen(), "multi-file confirmation");
                QTest::keyClick(QApplication::focusWidget(), key);
            });
        };
        respond(Qt::Key_Escape);
        win.applyWorkspaceEdit(edits({patch}), snapshot());
        check(!b->document()->isModified() && !other->document()->isModified(), "cancel multi-file edit");
        respond(Qt::Key_Return);
        win.applyWorkspaceEdit(edits({patch,patch}), snapshot());
        check(!b->document()->isModified() && !other->document()->isModified(), "no partial overlapping edits");
        auto old = snapshot();
        other->insertPlainText("user");
        respond(Qt::Key_Return);
        win.applyWorkspaceEdit(edits({patch}), old);
        check(!b->document()->isModified() && other->toPlainText()=="userabc\n", "protect newer unsaved edits");
        other->undo();
        respond(Qt::Key_Return);
        win.applyWorkspaceEdit(edits({patch}), snapshot());
        for (auto tab : {b,other}) {
            check(tab->toPlainText()=="xyc\n" && tab->document()->isModified(), "multi-file change in memory");
            QFile f(tab->path);
            check(f.open(QIODevice::ReadOnly) && f.readAll()=="abc\n", "no implicit save");
            tab->undo();
            check(tab->toPlainText()=="abc\n", "undo per file");
        }
    }
    static void language(Weles &win, Buffer *b) {
        const auto initial = b->toPlainText();
        win.hoverAt(b, QCursor::pos(), 0, 5, {});
        waitFor([] { return QToolTip::text().contains("twice"); }, "clangd hover");
        QToolTip::hideText();
        auto input = win.palette->findChild<QLineEdit *>();
        auto items = win.palette->findChild<QListWidget *>();
        QTest::keyClick(b, Qt::Key_F12, Qt::ShiftModifier);
        waitFor([&] { return win.palette->isVisible() && items->count() == 2; }, "references on unsaved code");
        for (int i=0; i<items->count(); ++i)
            if (items->item(i)->text().contains(":2:")) items->setCurrentRow(i);
        QTest::keyClick(input, Qt::Key_Return);
        check(b->textCursor().blockNumber() == 1, "reference navigation");
        auto cursor = b->textCursor();
        cursor.setPosition(initial.indexOf("twice(21)") + 6);
        b->setTextCursor(cursor);
        win.statusBar()->clearMessage();
        QTest::keyClick(b, Qt::Key_Space, Qt::ControlModifier | Qt::ShiftModifier);
        waitFor([&] { return win.statusBar()->currentMessage().contains("twice("); }, "signature help");
        b->goToLine(0, 5);
        QTimer::singleShot(40, &win, [&win] {
            auto field = win.prompt->findChild<QLineEdit *>();
            check(field->isVisible() && field->text()=="twice", "rename symbol prompt");
            field->setText("doubled");
            QTest::keyClick(field, Qt::Key_Return);
        });
        QTest::keyClick(b, Qt::Key_F2);
        waitFor([&] { return b->toPlainText().count("doubled") == 2; }, "rename definition and use");
        check(b->document()->isModified(), "rename stays unsaved");
        b->undo();
        check(b->toPlainText() == initial, "rename is one undo operation");
        cursor.setPosition(initial.indexOf("twice(21);") + 9);
        cursor.deleteChar();
        b->setTextCursor(cursor);
        waitFor([&] { return !b->errors.isEmpty(); }, "missing semicolon diagnostic");
        QTest::keyClick(b, Qt::Key_Period, Qt::ControlModifier);
        waitFor([&] { return win.palette->isVisible() && items->count(); }, "quick fix list");
        QTest::keyClick(input, Qt::Key_Return);
        waitFor([&] { return b->toPlainText() == initial; }, "apply clangd quick fix");
        b->goToLine(0, 3);
        b->insertPlainText("    ");
        win.statusBar()->clearMessage();
        QTest::keyClick(b, Qt::Key_I, Qt::ControlModifier | Qt::ShiftModifier);
        waitFor([&] { return win.statusBar()->currentMessage()=="Formatted"; }, "clangd formatting");
        check(b->toPlainText().startsWith("int twice"), "format removes extra spaces");
        b->undo();
        b->undo();
        check(b->toPlainText()==initial, "undo formatting and typing");
        b->goToLine(0, 4);
    }

#ifdef WELES_VTERM
    static void debug(Weles &win) {
        if (QStandardPaths::findExecutable("gdb").isEmpty()) return;
        win.debugProgram({"/usr/bin/true", "two words"});
        QPointer<WelesTerminal> view = win.debugger;
        waitFor([&] { return view && view->visibleText().contains("(gdb)"); }, "debugger prompt");
        check(view != win.terminal && win.terminal, "dedicated GDB terminal");
        QTest::keyClicks(view, "show args");
        QTest::keyClick(view, Qt::Key_Return);
        waitFor([&] { return view && view->visibleText().contains("words"); }, "program arguments");
        QTest::keyClicks(view, "quit");
        QTest::keyClick(view, Qt::Key_Return);
        waitFor([&] { return view.isNull(); }, "close GDB");
        win.openTerminal();
    }
#endif
    static void providers(QTemporaryDir &tmp) {
        auto path = qgetenv("PATH");
        for (auto cmd : {"secret-tool","codex"}) {
            QFile f(tmp.filePath(cmd));
            check(f.open(QIODevice::WriteOnly), "mock executable");
            f.write("#!/bin/sh\n");
            f.write(cmd == QString("codex") ? "grep -q min-prompt && echo mock-answer\n" :
                    "case $1 in store) cat >$HOME/test-token;; lookup) cat $HOME/test-token;; clear) rm $HOME/test-token;; esac\n");
            f.setPermissions(QFile::ReadOwner|QFile::ExeOwner);
        }
        qputenv("PATH",tmp.path().toUtf8()+":"+path);
        Ai ai;
        ai.model={"google-free","fixture"};
        ai.read("data: {}\ndata: {\"candidates\":[{\"content\":{\"parts\":[{\"thought\":true,\"text\":\"skip\"},");
        ai.read("{\"text\":\"hello\"}]}}]}\n");
        check(ai.answer=="hello","Gemini fragmented stream");
        ai.model={"openai","fixture"};
        ai.read("data: {\"type\":\"response.output_text.delta\",\"delta\":\" world\"}\n");
        check(ai.answer=="hello world","OpenAI stream");
        ai.model={"codex","default"};
        ai.ask("min-prompt","test");
        waitFor([&]{return !ai.busy();},"CLI response");
        check(ai.turns()==2 && ai.history.last().toObject()["content"]=="mock-answer","CLI input and output");
        for (bool gh : {false,true}) {
            QString user;
            WelesAccount a(nullptr,gh,[&](QString who){user=who;});
            int calls=0;
            a.client->setText("test-client");
            a.fixture=[&](QString url,QUrlQuery form,QByteArray token)->QJsonObject {
                if (!token.isEmpty()) {
                    check(token=="test-access" && url.endsWith("/user"),"verified bearer");
                    return {{gh?"login":"username","test-user"}};
                }
                if (form.hasQueryItem("scope")) {
                    check(form.queryItemValue("scope")== (gh?"read:user":"read_user"),"minimal scope");
                    return {{"device_code","device"},{"verification_uri",a.base+"/device"},{"user_code","123456"}};
                }
                check(form.queryItemValue("device_code")=="device","OAuth device exchange");
                if(++calls==1) return {{"error","authorization_pending"}};
                if(calls==2) return {{"error","slow_down"}};
                return {{"access_token","test-access"}};
            };
            a.start();
            a.exchange();
            a.exchange();
            check(a.poll.isActive() && a.delay==10,"OAuth backoff");
            a.exchange();
            check(user=="test-user" && !a.poll.isActive(),"OAuth profile linked");
            user.clear();
            a.checkButton->click();
            check(user=="test-user","OAuth stored token");
            a.logout->click();
            check(user.isEmpty() && welessecrets::run("lookup",a.slot).isEmpty(),"OAuth sign-out");
        }
        qputenv("PATH",path);
    }
    static void reading(Weles &win) {
        win.showAi();
        auto log = win.aiPanel->findChild<QTextBrowser *>("aiLog");
        auto input = win.aiPanel->findChild<QPlainTextEdit *>("aiInput");
        check(log && input, "assistant reading widgets");
        win.aiPanel->ai->finished("**Zażółć gęślą jaźń** · `size_t`\n\n```cpp\nint count = 42;\n```");
        win.aiPanel->setQuestion("Popraw czytelność kodu.");
        const auto family = log->font().family();
        if (QFontDatabase::families().contains("JetBrainsMono Nerd Font Mono"))
            check(family == "JetBrainsMono Nerd Font Mono", "preferred assistant font");
        auto verify = [&] {
            check(input->font().family() == family && input->document()->defaultFont().family() == family, "assistant input font");
            for (auto part : {"Zażółć", "size_t", "int count"}) {
                auto c = log->document()->find(part);
                check(!c.isNull() && c.charFormat().font().family() == family, "assistant markdown font");
            }
            check(log->document()->find("Zażółć").charFormat().fontWeight() >= QFont::Bold, "assistant emphasis");
        };
        verify();
        win.applyZoom(1);
        check(log->document()->defaultFont().pixelSize() == 16 && input->font().pixelSize() == 16, "assistant zoom");
        win.applyZoom(0);
        win.setLook("paper");
        verify();
        check(input->toPlainText() == "Popraw czytelność kodu.", "assistant draft preserved");
        check(log->font().pixelSize() == 15 && input->font().pixelSize() == 15, "assistant zoom reset");
        QTest::qWait(100);
        if (auto shot = qEnvironmentVariable("WELES_TEST_ASSISTANT_SHOT"); !shot.isEmpty()) win.aiPanel->grab().save(shot);
        win.aiPanel->clear();
        input->clear();
    }
    // Help → Welcome over an open file: Esc, Back, Welcome again or opening that file return to it
    static void welcomeOverFile(Weles &win, const QString &file) {
        auto b = win.current();
        auto onWelcome = [&] { return win.center->currentWidget() == win.welcome; };
        win.showWelcome();
        check(onWelcome(), "welcome over a file");
        QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : win.welcome, Qt::Key_Escape);
        check(!onWelcome() && win.current() == b, "Esc returns to the file");
        win.showWelcome();
        auto actions = win.welcome->actions();
        check(!actions.isEmpty() && actions.first().label.startsWith("Back to "), "Back row first");
        actions.first().run();
        check(!onWelcome(), "Back returns to the file");
        win.showWelcome();
        win.showWelcome();
        check(!onWelcome(), "Welcome again returns to the file");
        win.showWelcome();
        check(win.openFile(file) == b && !onWelcome(), "opening the same file returns to it");
    }
    // keys.json: a key for a command, a key taken away, a sequence and programs with their outputs
    static void scriptableKeys(Weles &win) {
        QPointer<Buffer> before = win.current();
        auto write = [](const QByteArray &json) {
            QDir().mkpath(QFileInfo(weleskeys::path()).path());
            QSaveFile f(weleskeys::path());
            check(f.open(QIODevice::WriteOnly), "keys.json");
            f.write(json);
            check(f.commit(), "keys.json commit");
        };
        write(R"({"bindings": [
            {"key": "Ctrl+Alt+Y", "command": "Word Wrap"},
            {"key": "Alt+Z", "name": "Grab Alt+Z", "commands": ["Word Wrap", "Word Wrap"]},
            {"key": "", "command": "Duplicate Line"},
            {"key": "Ctrl+Alt+S", "name": "Unique Lines", "run": ["sort", "-u"], "input": "selection", "output": "replace"},
            {"key": "Ctrl+Alt+I", "name": "Insert Line", "run": ["sh", "-c", "printf 'L%s' \"$WELES_LINE\""], "output": "insert"},
            {"key": "Ctrl+Alt+C", "name": "Wrap Twice", "run": ["printf", "Word Wrap\nView: Word Wrap\n"], "output": "commands"},
            {"key": "Ctrl+Alt+N", "name": "Arg", "run": ["printf", "%s", "{line}"], "output": "new"},
            {"key": "Nonsense+Key", "command": "Word Wrap"},
            {"key": "F7", "command": "No Such Command"}
        ]})");
        win.loadKeys(true);
        auto wrap = win.commandNamed("Word Wrap");
        check(wrap && wrap->shortcuts() == QList<QKeySequence>{QKeySequence("Ctrl+Alt+Y")}, "key for a command");
        check(win.commandNamed("Duplicate Line")->shortcuts().isEmpty(), "own key taken away");
        auto grab = win.commandNamed("Grab Alt+Z");
        check(grab && grab->shortcuts() == QList<QKeySequence>{QKeySequence("Alt+Z")}, "sequence keeps its key");
        check(win.statusBar()->currentMessage().contains("unknown key") &&
              win.statusBar()->currentMessage().contains("No Such Command"), "problems reported");
        check(win.commandItems().size() > 0, "palette");
        bool listed = false;
        for (const auto &item : win.commandItems()) listed |= item.label == "Scripts: Unique Lines";
        check(listed, "scripts in the palette");
        const bool wrapped = wrap->isChecked();
        grab->trigger();
        check(wrap->isChecked() == wrapped, "sequence runs both");
        auto b = win.openFile();
        b->setPlainText("pear\napple\nfig\napple\n");
        QTextCursor c(b->document());
        c.setPosition(0);
        c.setPosition(b->document()->characterCount() - 1, QTextCursor::KeepAnchor);
        b->setTextCursor(c);
        win.commandNamed("Unique Lines")->trigger();
        waitFor([&] { return b->toPlainText() == "apple\nfig\npear\n"; }, "sort -u replaces the selection");
        b->undo();
        check(b->toPlainText() == "pear\napple\nfig\napple\n", "one undo step");
        c = b->textCursor();
        c.setPosition(5);   // line 2
        b->setTextCursor(c);
        win.commandNamed("Insert Line")->trigger();
        waitFor([&] { return b->toPlainText() == "pear\nL2apple\nfig\napple\n"; }, "insert at the cursor with WELES_LINE");
        win.commandNamed("Wrap Twice")->trigger();
        waitFor([&] { return win.statusBar()->currentMessage().isEmpty() || wrap->isChecked() == wrapped; }, "commands from a program");
        check(wrap->isChecked() == wrapped, "two commands from a program");
        const int tabsBefore = win.tabs->count();
        win.commandNamed("Arg")->trigger();
        waitFor([&] { return win.tabs->count() == tabsBefore + 1; }, "output in a new tab");
        check(win.current()->toPlainText() == "2", "placeholder in arguments");
        // taken away again: back to the defaults
        write(R"({"bindings": []})");
        win.loadKeys();
        check(win.commandNamed("Word Wrap")->shortcuts() == QList<QKeySequence>{QKeySequence("Alt+Z")}, "default key back");
        check(!win.commandNamed("Duplicate Line")->shortcuts().isEmpty(), "own key back");
        check(!win.commandNamed("Unique Lines"), "scripts gone with their bindings");
        for (auto e : win.buffers()) e->document()->setModified(false);
        for (auto e : win.buffers())   // the untitled tabs of this test go; the file in front before it comes back
            if (e->path.isEmpty()) win.closeTab(win.tabs->indexOf(e));
        if (before) win.tabs->setCurrentWidget(before);
    }
    static void customization(Weles &win) {
        auto old = win.settings.value("welcome/login");
        win.showWelcome();
        QTimer::singleShot(40, [&] {
            auto field = qobject_cast<QLineEdit *>(QApplication::focusWidget());
            check(field,"name prompt");
            field->setText("  Łucja  ");
            QTest::keyClick(field,Qt::Key_Return);
        });
        check(!win.findChild<QToolButton *>("editNickname"), "no inline rename");
        check(win.menus.contains("Assistant") && !win.menus.contains("MI") && !win.menus.contains("AI"), "Assistant menu");
        check(win.menus.contains("Settings"), "Settings menu");
        win.editNickname();
        check(win.findChild<QLabel *>("welcomeGreeting")->text().endsWith(", Łucja"), "immediate rename");
        check(win.settings.value("welcome/login")==old,"independent login");
        auto write=[&](QByteArray color){
            QSaveFile f(win.themeDir+"/fixture.json");
            check(f.open(QIODevice::WriteOnly),"theme file");
            f.write("{\"name\":\"Fixture\",\"bg\":\""+color+"\"}");
            check(f.commit(),"theme commit");
        };
        write("#123456");
        waitFor([&]{ return win.looks().size()==14; },"detect new theme");
        win.setLook("json:fixture.json");
        check(win.theme.bg=="#123456","theme inheritance");
        write("#abcdef");
        waitFor([&]{return win.theme.bg=="#abcdef";},"theme reload");
        write("bad");
        QTest::qWait(400);
        check(win.theme.bg=="#abcdef","retain valid palette");
        write("#abc123");
        waitFor([&]{return win.theme.bg=="#abc123";},"theme recovery");

        // Categorized settings dialog & ZORIA panel disable option
        win.openSettings();
        auto dlg = win.findChild<QDialog *>("welesSettings");
        check(dlg && dlg->isVisible(), "settings dialog opens");
        auto nav = dlg->findChild<QListWidget *>("settingsNav");
        check(nav && nav->count() == 6, "six categorized settings pages");
        auto search = dlg->findChild<QLineEdit *>("settingsSearch");
        check(search != nullptr, "settings search field");
#ifdef WELES_ZORIA
        search->setText("zoria panel");
        check(nav->currentRow() == 2, "search selects ZORIA & Workspace category");
        auto zoriaCheck = dlg->findChild<QCheckBox *>("zoriaPanelToggle");
        check(zoriaCheck && zoriaCheck->isChecked(), "ZORIA panel enabled by default");
        zoriaCheck->setChecked(false);
        check(!win.findChild<QToolButton *>("desktopActions")->isVisible(), "ZORIA header button hidden when disabled");
        check(!win.menus["ZORIA"]->menuAction()->isVisible(), "ZORIA menu hidden when disabled");
        for (auto a : win.menus["ZORIA"]->actions())
            check(!a->isEnabled(), "ZORIA actions disabled when panel off");
        check(!win.settings.value("ui/zoriaPanel", true).toBool(), "ZORIA panel setting persisted");
        {
            Weles standalone;
            standalone.show();
            QTest::qWait(40);
            check(!standalone.findChild<QToolButton *>("desktopActions")->isVisible(), "ZORIA panel stays off on new window");
            check(!standalone.menus["ZORIA"]->menuAction()->isVisible(), "ZORIA menu stays off on new window");
        }
        zoriaCheck->setChecked(true);
        check(win.findChild<QToolButton *>("desktopActions")->isVisible(), "ZORIA header button restored");
        check(win.menus["ZORIA"]->menuAction()->isVisible(), "ZORIA menu restored");
#else
        check(!dlg->findChild<QCheckBox *>("zoriaPanelToggle"), "on its own: no ZORIA switch in the settings");
#endif
        search->clear();
        dlg->close();
    }
#ifdef WELES_ZORIA
    // Windows as files: a program holding a window's events gets STYX's X and hands it back (ROADMAP 174)
    static void fileServer() {
        Weles win;
        win.show();
        win.startFileServer();
        check(win.fileServer && win.fileServer->running(), "file server mounts under XDG_RUNTIME_DIR");
        const auto mount = qEnvironmentVariable("WELES_FS");
        check(QFileInfo(mount).isDir() && mount.endsWith("/weles/" + QString::number(getpid())), "WELES_FS names the mount");
        auto b = win.openFile();
        win.center->setCurrentWidget(win.sides);
        b->setPlainText("hello world\n");
        const int id = win.winId(b);
        const std::string dir = QFile::encodeName(mount + "/" + QString::number(id)).toStdString();
        std::atomic<bool> done{false};
        std::string got, body;
        std::thread program([&] {   // FUSE answers through the GUI thread, so the program runs beside it
            int ev = ::open((dir + "/event").c_str(), O_RDWR);
            if (ev < 0) { done = true; return; }
            char buf[512];
            ssize_t n = ::read(ev, buf, sizeof buf);   // waits for the X
            if (n > 0) got.assign(buf, size_t(n));
            const std::string back = "MX6 11\n";
            if (::write(ev, back.data(), back.size()) != ssize_t(back.size())) got += " (write-back failed)";
            int fd = ::open((dir + "/body").c_str(), O_RDONLY);
            if (fd >= 0) { n = ::read(fd, buf, sizeof buf); if (n > 0) body.assign(buf, size_t(n)); ::close(fd); }
            ::close(ev);
            done = true;
        });
        waitFor([&] { return win.fileServer->reading(id) || done; }, "event file opened");
        QTemporaryDir desk;   // STYX's own rules, not the test's custom styx.rules
        const auto oldDesk = qgetenv("ZORIA_FS");
        qputenv("ZORIA_FS", desk.path().toUtf8());
        QApplication::clipboard()->clear();
        QTextCursor c(b->document());
        c.setPosition(6);
        c.setPosition(11, QTextCursor::KeepAnchor);
        b->setTextCursor(c);
        win.route(b);
        waitFor([&] { return bool(done); }, "program got the X");
        program.join();
        check(got == "MX6 11 0 5 world\n", qPrintable("X event as acme writes it, got: " + QString::fromStdString(got)));
        check(QApplication::clipboard()->text() == "world", "the X written back runs STYX's default");
        check(body == "hello world\n", "body through the mount");
        qputenv("ZORIA_FS", oldDesk);
        win.stopFileServer();
        check(!win.fileServer && !QFileInfo::exists(mount), "unmounts and leaves no folder");
    }
#endif
    // ---- for the first days with an editor --------------------------------------------------------------------------
    static QString put(const QTemporaryDir &tmp, const QString &name, const QByteArray &text) {
        const auto path = tmp.filePath(name);
        QFile f(path);
        check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "write a sample");
        return path;
    }
    // what an undo, a paste or a replace changed is lit, typing is not; what is not saved has its bar
    static void changes(const QTemporaryDir &tmp) {
        Weles win;
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile(put(tmp, "colours.txt", "red\ngreen\nblue\nred\n"));
        auto label = win.unsavedLabel;
        check(b->notSaved().isEmpty() && !label->isVisible(), "a file just opened is saved");
        b->moveCursor(QTextCursor::End);
        QTest::keyClicks(b, "x");
        waitFor([&] { return b->notSaved().lines == QList<int>{4}; }, "the typed line is not saved");
        check(b->lit().isEmpty(), "typing does not light a line");
        check(label->isVisible() && label->text().contains("1 unsaved"), "how much is not saved");
        win.findBox->setText("red");
        win.replaceBox->setText("pink");
        win.replaceAll();
        check(b->lit().lines == QList<int>({0, 3}), "a replace lights its lines");
        check(win.hints->showing() == "undo" && win.hints->text().startsWith("2 lines changed"), "the hint says how to take it back");
        QTest::keyClick(b, Qt::Key_Z, Qt::ControlModifier);
        check(b->toPlainText().startsWith("red\ngreen"), "undone");
        check(b->lit().lines == QList<int>({0, 3}), "an undo lights its lines");
        check(win.hints->showing().isEmpty(), "the hint goes once its key is used");
        waitFor([&] { return b->lit().isEmpty(); }, "the light goes out");
        QTextCursor c(b->document());
        c.movePosition(QTextCursor::NextBlock);
        c.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        waitFor([&] { return b->notSaved().cuts == QList<int>{1}; }, "a cut line is not saved either");
        b->undo();
        QApplication::clipboard()->setText("one\ntwo\n");
        b->moveCursor(QTextCursor::Start);
        b->paste();
        check(b->lit().lines == QList<int>({0, 1}), "a paste lights its lines");
        check(win.save(b), "saved");
        check(b->notSaved().isEmpty() && !label->isVisible(), "nothing left to save");
        // vi goes its own way to the text
        win.viAction->trigger();
        QTest::keyClicks(b, "u");
        check(!b->lit().isEmpty(), "u lights its lines");
        win.viAction->trigger();
        // a hint is gone for good after its key has been used three times
        for (int i = 0; i < 3; ++i) QTest::keyClick(b, Qt::Key_Z, Qt::ControlModifier);
        check(win.hints->done("undo"), "learned");
        win.hints->offer("undo", "again");
        check(win.hints->showing() != "undo", "a learned hint stays away");
        b->document()->setModified(false);
        // formatting touches only what differs
        b->setPlainText("a\nb\nc");
        for (const auto &[from, to] : QList<QPair<QString, QString>>{{"a\nb\nc", "a\nB\nc"}, {"a\nb\nc", "a\nc"}, {"a\nc", "a\nb\nc"}, {"a\nb", "a\nb\nc"}, {"a\nb\nc", "a\nb"},
                                                                    {"a\nb", "b"}, {"b", "a\nb"}, {"", "a\n"}, {"a\n", ""}, {"a\na\na", "a"}, {"x", "y\nz\n"}}) {
            b->setPlainText(from);
            b->become(to);
            check(b->toPlainText() == to, qPrintable("become: " + from + " → " + to + ", got " + b->toPlainText()));
        }
        b->document()->setModified(false);
    }
#ifdef WELES_VTERM
    static void finished(Weles &win) { waitFor([&] { return win.runView && !win.runView->running(); }, "the run ends"); }
    static void running(const QTemporaryDir &tmp) {
        Weles win;
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile(put(tmp, "sum.py", "for i in range(3)\n    print('row', i)\n"));
        check(win.runButton->isVisible(), "a Run button for a file that runs");
        QTest::keyClick(b, Qt::Key_F5, Qt::ControlModifier);
        finished(win);
        auto card = win.runView->card;
        check(win.runView->stateText().contains("with an error"), qPrintable(win.runView->stateText()));
        check(card->isVisible() && card->content().say.contains("Line 1") && card->content().say.contains("colon"), qPrintable(card->content().say));
        check(card->content().original.contains("expected ':'"), "the tool's own words");
        QTest::mouseClick(card->findChild<QPushButton *>("explainFix"), Qt::LeftButton);
        QTest::qWait(30);
        check(b->toPlainText().startsWith("for i in range(3):\n") && b->lit().lines == QList<int>{0}, "the button puts it right and lights the line");
        check(!card->isVisible(), "nothing left to explain");
        QTest::keyClick(b, Qt::Key_F5, Qt::ControlModifier);          // saves first
        finished(win);
        check(!b->document()->isModified(), "saved before it ran");
        check(win.runView->stateText().endsWith("no errors") && win.runView->screen()->visibleText().contains("row 2"), qPrintable(win.runView->stateText()));
        check(win.panel->indexOf(win.runView) >= 2 && b->hasFocus(), "back in the text");
        // C: built away from the source, and a crash is told as one
        b = win.openFile(put(tmp, "crash.c", "int main(void)\n{\n\tvolatile int *p = 0;\n\n\treturn *p;\n}\n"));
        win.runFile();
        finished(win);
        check(win.runView->stateText().startsWith("Crashed") && win.runView->card->content().say.contains("memory"), qPrintable(win.runView->stateText()));
        check(QDir(tmp.path()).entryList({"crash*", "a.out"}, QDir::Files) == QStringList{"crash.c"}, "nothing written beside the source");
        b = win.openFile(put(tmp, "semi.c", "#include <stdio.h>\nint main(void)\n{\n\tputs(\"a\")\n\treturn 0;\n}\n"));
        win.runFile();
        finished(win);
        check(win.runView->stateText().startsWith("Not started") && win.runView->card->content().button == "Add the semicolon", qPrintable(win.runView->card->content().say));
        // one that would never end
        b = win.openFile(put(tmp, "wait.sh", "#!/bin/sh\nsleep 60 &\nwait\n"));
        win.runFile();
        check(win.runView->running(), "running");
        QTest::qWait(150);
        win.runFile();
        check(win.statusBar()->currentMessage().startsWith("Still running"), "one at a time");
        win.runView->stop();
        finished(win);
        check(win.runView->stateText().startsWith("Stopped"), "stopped");
        win.openFile(put(tmp, "notes.txt", "a"));
        check(!win.runButton->isVisible(), "no Run button for a text");
        win.runFile();
        check(win.statusBar()->currentMessage().contains("does not know how"), "and it says so");
        win.runView->closed();
        QTest::qWait(30);
        check(!win.runView && win.panel->count() == 2, "the panel closes");
    }
    // until a theme is picked: the desktop's colours where ZORIA has written them, else Graphite; a picked one stays
    static void firstLook(const QTemporaryDir &tmp) {
        for (auto name : {"ZORIA_PROFILE_STATE", "REVISH_PROFILE_STATE", "ZAIAC_PROFILE_STATE"}) qunsetenv(name);      // never the look of the desktop this runs on
        QSettings settings(WELES_HOME, "weles");
        settings.remove("look");
        { Weles win; check(win.look == "graphite", "no desktop: graphite"); }
        const auto path = apptheme::path();
        check(path.startsWith(tmp.path()), "a state folder of its own");
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        check(f.open(QIODevice::WriteOnly) && f.write(R"({"preset":"TEST","bg":"#f4f1ea","fg":"#222222"})") > 0, "a desktop's look");
        f.close();
        { Weles win; check(win.look.isEmpty() && win.theme.bg == "#f4f1ea", "the desktop's colours"); }
        settings.setValue("look", "lilac");
        { Weles win; check(win.look == "lilac" && win.theme.bg != "#f4f1ea", "a picked theme stays"); }
        settings.remove("look");
        QFile::remove(path);
    }
    static void firstSteps() {
        using S = weles::FirstSteps;
        Weles win;
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        win.firstSteps();
        auto b = win.current();
        auto steps = win.steps;
        check(steps->isVisible() && b == win.practiceTab && b->path.endsWith(win.practice.name), "the practice file");
        win.runFile();
        finished(win);
        check(steps->done(S::Run) && !steps->done(S::Fix), "first: run");
        check(!steps->done(S::Save), "a run that saves is not the last step");
        QTest::mouseClick(win.runView->card->findChild<QPushButton *>("explainFix"), Qt::LeftButton);
        QTest::qWait(30);
        check(steps->done(S::Fix), "second: put it right");
        b->undo();
        check(!steps->done(S::Undo), "undo counts after the change it takes back");
        b->redo();
        win.findBox->setText(win.practice.from);
        win.replaceBox->setText(win.practice.to);
        win.replaceAll();
        check(steps->done(S::Change), "third: several lines");
        b->undo();
        check(steps->done(S::Undo), "fourth: back");
        check(win.save(b) && steps->done(S::Save), "fifth: save");
        // again: a fresh file, and the changed one is kept
        const auto path = b->path;
        win.firstSteps();
        check(win.current()->path == path && win.current()->toPlainText() == win.practice.text && !steps->done(S::Run), "a fresh start");
        check(QFileInfo::exists(QFileInfo(path).path() + "/" + QFileInfo(path).completeBaseName() + "-1." + QFileInfo(path).suffix()), "the old one is kept");
        win.setHints(false);
        check(!steps->isVisible() && !win.named("First Steps")->isVisible(), "one switch for all of it");
        win.hints->offer("run", "no");
        check(win.hints->showing().isEmpty(), "no hints either");
        win.setHints(true);
    }
#endif
    static void conventions(const QTemporaryDir &tmp) {
        Weles win;
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile(put(tmp, "style.c", "#include <stdio.h>\n\nint main(void) {\n    int n = 1;\n    if(n) {\n        puts(\"a\");\n    }\n    return (n);\n}\n"));
        check(b->notes.isEmpty() && !win.styleButton->isVisible() && !b->useTabs, "no convention, no notes");
        win.setConvention("c", "openbsd");
        check(b->useTabs && b->indentWidth == 8 && b->ruler == 80, "its indentation and its ruler");
        const auto rules = [&] {
            QStringList l;
            for (auto v : b->notes) l << v.toObject()["weles"].toString();
            return l;
        };
        check(rules().contains("type-line") && rules().contains("keyword") && rules().contains("return"), qPrintable(rules().join(' ')));
        check(win.styleButton->isVisible() && win.styleButton->text().startsWith("OpenBSD"), "named in the status bar");
        win.updateProblems();
        check(win.panel->tabText(0).contains("Style"), "and in the panel");
        win.showPanel(0);
        for (int i = 0; i < win.problems->count(); ++i)
            if (win.problems->item(i)->data(Qt::UserRole + 2).toJsonObject()["weles"] == "return") win.problems->setCurrentRow(i);
        check(win.problemCard->isVisible() && win.problemCard->content().why.contains("style(9)"), "the reason names its source");
        QTest::mouseClick(win.problemCard->findChild<QPushButton *>("explainFix"), Qt::LeftButton);
        QTest::qWait(30);
        check(b->toPlainText().contains("return n;") && !rules().contains("return") && !b->lit().isEmpty(), "one place put right");
        check(b->diagnosticAt(4, 5).contains("space goes between"), "the tooltip");
        if (!QStandardPaths::findExecutable("clang-format").isEmpty()) {
            win.formatDocument();
            check(b->toPlainText().contains("int\nmain(void)\n{\n\tint n = 1;"), qPrintable(b->toPlainText()));
            for (const auto &r : rules()) check(r == "single" || r == "initial", qPrintable("left after formatting: " + r));
        }
        // a new problem from a server does not drop the notes, and the server never hears of them
        const auto notes = b->notes;
        b->setErrors({QJsonObject{{"range", QJsonObject{{"start", QJsonObject{{"line", 0}, {"character", 0}}}, {"end", QJsonObject{{"line", 0}, {"character", 1}}}}}, {"severity", 1}, {"message", "x"}}});
        check(b->errors.size() == notes.size() + 1 && b->reported.size() == 1 && b->errorCount(1) == 1, "kept apart");
        b->setErrors({});
        {   // a long file is read beside the window
            QByteArray text = "int f(int);\n";
            for (int i = 0; i < 2000; ++i) text += "int a" + QByteArray::number(i) + ";\n";
            auto l = win.openFile(put(tmp, "long.c", text));
            check(l->notes.isEmpty(), "nothing to say");
            l->moveCursor(QTextCursor::End);
            l->insertPlainText("int g(int name);\n");
            waitFor([&] { return l->notes.size() == 1; }, "a note in a long file");
            l->document()->setModified(false);
        }
        auto h = win.openFile(put(tmp, "style.h", "int f(int a);\n"));
        check(win.conventionOf(h) && h->notes.size() == 1, "a header follows C's");
        win.setConvention("c", {});
        check(b->notes.isEmpty() && h->notes.isEmpty() && !win.styleButton->isVisible(), "and none again");
        win.openSettings(0);
        QTest::qWait(30);
        check(win.settingsDialog->findChildren<QComboBox *>().size() > 9, "a choice for each language");
        win.settingsDialog->close();
        b->document()->setModified(false);
    }

    // ---- many cursors ------------------------------------------------------------------------------------------------
    static void pinned(const QTemporaryDir &tmp) {
        const auto path = QFileInfo(tmp.path()).canonicalFilePath() + "/pins.c";
        QStringList t{"#ifndef X", "#define X", "", "static int", "read_field(struct line *l,", "    int max)", "{"};   // 1-7
        for (int i = 0; i < 30; ++i) t << "\tint a;";                                                               // 8-37
        t << "\twhile (a) {";                                                                                       // 38
        for (int i = 0; i < 20; ++i) t << "\t\ta++;";                                                              // 39-58
        t << "\t\tif (b) {" << "\t\t\tfor (;;) {";                                                              // 59 60
        for (int i = 0; i < 20; ++i) t << "\t\t\t\tb++;";                                                        // 61-80
        t << "\t\t\t}" << "\t\t}" << "\t}" << "}" << "";                                                       // 81-85
        for (int i = 0; i < 60; ++i) t << QString("int x%1;").arg(i);                                                // 86-145
        t << "#endif" << "";
        { QFile f(path); check(f.open(QIODevice::WriteOnly) && f.write(t.join('\n').toUtf8()) > 0, "write"); }
        Weles win;
        win.resize(900, 520);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile(path);
        const auto top = [&](int line) {   // that line first in sight; what is pinned over it
            b->verticalScrollBar()->setValue(line - 1);
            check(b->cursorForPosition(QPoint(1, 2)).blockNumber() == line - 1, "scrolled");
            QStringList out;
            if (b->pins->isVisible()) for (int n : b->pins->lines) out << QString::number(n + 1);
            return out.join(' ');
        };
        const auto is = [&](int line, const QString &want) { const auto got = top(line); check(got == want, qPrintable(QString("line %1: %2, not %3").arg(line).arg(got, want))); };
        is(20, "");
        win.commandNamed("Function at the Top")->trigger();
        is(1, "");
        is(5, "");
        is(8, "5");
        is(20, "5");
        is(37, "5");
        is(38, "5 38");
        is(45, "5 38");
        is(62, "5 59 60");   // four around it: the function and the two nearest
        is(83, "");
        is(90, "");
        // a click goes there, and Back returns
        b->goToLine(70);
        QTest::qWait(30);
        top(65);
        QTest::mouseClick(b->pins, Qt::LeftButton, {}, QPoint(200, b->pins->row / 2));
        check(b->textCursor().blockNumber() == 4, "to the function");
        win.travel(win.back, win.forward);
        check(b->textCursor().blockNumber() == 70, "and back");
        // the cursor never stays beneath
        top(62);
        b->goToLine(66);
        QTest::qWait(30);
        top(62);
        for (int i = 0; i < 40; ++i) {
            QTest::keyClick(b, Qt::Key_Up);
            QTest::qWait(1);
            const int edge = b->pins->isVisible() ? b->pins->height() - 1 : 0;
            check(b->cursorRect().top() >= edge, qPrintable(QString("line %1 is in sight").arg(b->textCursor().blockNumber() + 1)));
        }
        // the wheel over it scrolls the text
        top(45);
        QWheelEvent wheel(QPointF(50, 5), b->pins->mapToGlobal(QPointF(50, 5)), {}, QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(b->pins, &wheel);
        check(b->verticalScrollBar()->value() > 44, "the wheel");
        // folded, edited, low
        b->foldLines({58});
        top(50);
        check(b->pins->lines == QList<int>({4, 37}), "a fold below changes nothing");
        b->unfoldAll();
        top(20);
        QTextCursor c(b->document());
        c.insertText("int first;\n");
        QTest::qWait(30);
        check(b->pins->lines == QList<int>{5}, "a line written above moves it");
        b->undo();
        win.resize(900, 260);
        QTest::qWait(30);
        check(!b->pins->isVisible(), "no room for it in a low window");
        win.resize(900, 520);
        // what is remembered while scrolling says the same as looking it up anew
        b->setPlainText(QString("namespace n {\nclass A {\n    int f(int a) {\n        switch (a) {\n        case 1: {\n            a++;\n        }\n        case 2:\n            if (a) {\n                a--;\n            } else {\n                a++;\n            }\n            break;\n        }\n    }\n\n    int b;\n};\n}\n\nint\ng(int a,\n  int b)\n{\n    while (a) {\n        b++;\n    }\n}\n").repeated(4));
        for (const int step : {1, 7, 11, 13}) for (int i = 0, n = b->blockCount(); i < n; ++i) {
            const auto line = b->document()->findBlockByNumber(i * step % n);
            const auto quick = b->around(line);
            const auto kept = b->outer;
            b->outer.clear();
            check(b->around(line) == quick, qPrintable(QString("the blocks around line %1").arg(line.blockNumber() + 1)));
            b->outer = kept;
        }
        // Python, C++ and what is not one
        b->setPlainText("class A:\n    # note\n    def f(self):\n        if a:\n" + QString("            b()\n").repeated(60));
        b->lang = "python";
        b->verticalScrollBar()->setValue(30);
        QTest::qWait(30);
        check(weles::holder("class Weles : public QMainWindow {") && weles::holder("export class A {") && !weles::holder("struct line *read(int a)") && !weles::holder("static void f(struct x *y)"), "what holds functions");
        check(!weles::pinnable("#ifdef A") && !weles::pinnable("/* a") && weles::pinnable("if (a) {") && weles::pinnable("#main {"), "what is worth a line");
        // a long file
        QString big = "namespace a {\nclass B {\n";
        for (int i = 0; i < 3000; ++i) big += QString("    int f%1(void) {\n        if (a) {\n            b();\n        }\n    }\n").arg(i);
        b->setPlainText(big + "};\n}\n");
        b->goToLine(14000);
        QTest::qWait(30);
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < 200; ++i) b->verticalScrollBar()->setValue(13000 + i);
        const auto scroll = clock.restart();
        for (int i = 0; i < 50; ++i) { QTest::keyClicks(b, "x"); QCoreApplication::processEvents(); }
        const auto typed = clock.restart();
        b->setPins(false);
        for (int i = 0; i < 200; ++i) b->verticalScrollBar()->setValue(12000 + i);
        const auto bare = clock.restart();
        for (int i = 0; i < 50; ++i) { QTest::keyClicks(b, "x"); QCoreApplication::processEvents(); }
        qWarning() << "15000 lines, pinned: a line scrolled" << scroll / 200.0 << "ms (" << bare / 200.0 << "without), a letter" << typed / 50.0 << "ms (" << clock.elapsed() / 50.0 << "without)";
        b->document()->setModified(false);
        win.settings.remove("pinBlocks");
        win.close();
    }
    static void scrollMarks(const QTemporaryDir &tmp) {
        const auto dir = QFileInfo(tmp.path()).canonicalFilePath() + "/marks";
        QDir().mkpath(dir);
        const auto write = [&](const QString &name, const QByteArray &text) { QFile f(dir + "/" + name); check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "write"); return f.fileName(); };
        QByteArrayList lines;
        for (int i = 1; i <= 200; ++i) lines << "word" + QByteArray::number(i) + ";";
        const auto path = write("a.c", lines.join('\n') + "\n");
        git(dir, {"init", "-q", "-b", "main"});
        git(dir, {"config", "commit.gpgsign", "false"});
        git(dir, {"add", "."});
        git(dir, {"-c", "user.name=Ada", "-c", "user.email=ada@example.invalid", "commit", "-qm", "First"});
        lines[21] = "changed;";
        lines.insert(60, "new;");
        lines.insert(61, "new;");
        write("a.c", lines.join('\n') + "\n");
        Weles win;
        win.resize(1000, 500);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile(path);
        const auto is = [&](const QString &what) {   // lines counted from one
            QStringList out;
            for (const auto &m : b->bar->all()) if (m.what.startsWith(what)) out << (m.from == m.to ? QString::number(m.from + 1) : QString("%1-%2").arg(m.from + 1).arg(m.to + 1));
            return out.join(' ');
        };
        waitFor([&] { return is("Changed") == "22" && is("New") == "61-62"; }, "what changed since the commit");
        check(b->bar->isVisible() && b->bar->width() == 14, qPrintable(QString("the bar is %1 wide").arg(b->bar->width())));
        b->goToLine(118);
        QTest::keyClicks(b, "x");
        waitFor([&] { return is("Not saved") == "119"; }, "what is not saved");
        {   // the margin says so as well, on that line and no other
            auto gutter = b->findChild<QWidget *>("gutter");
            const auto picture = gutter->grab().toImage();
            const auto wide = [&](int n) { return picture.pixelColor(3, b->middleOf(n - 1)) != picture.pixelColor(12, b->middleOf(n - 1)); };
            check(wide(119) && !wide(118) && !wide(120), "a wide bar where a line is not saved");
        }
        b->setErrors(QJsonArray{QJsonObject{{"severity", 1}, {"message", "wrong"}, {"range", QJsonObject{{"start", QJsonObject{{"line", 149}}}, {"end", QJsonObject{{"line", 149}, {"character", 3}}}}}},
                                QJsonObject{{"severity", 2}, {"message", "odd"}, {"range", QJsonObject{{"start", QJsonObject{{"line", 99}}}, {"end", QJsonObject{{"line", 99}, {"character", 3}}}}}}});
        waitFor([&] { return is("Error") == "150" && is("Warning") == "100"; }, "errors and warnings");
        check(is("Found").isEmpty(), "nothing is searched for");
        win.openFind(false);
        win.findBox->setText("word19");
        waitFor([&] { return is("Found").startsWith("19 192 193"); }, qPrintable("matches: " + is("Found")));
        win.closeFind();
        waitFor([&] { return is("Found").isEmpty(); }, "they go with the search");
        // a click on a mark, by the place it is drawn in
        const auto click = [&](int line) { QTest::mouseClick(b->bar, Qt::LeftButton, {}, QPoint(6, b->bar->heightOf(b->rowOf(line - 1)) + 1)); return b->textCursor().blockNumber() + 1; };
        b->goToLine(0);
        check(click(150) == 150 && b->hasFocus(), "to the error");
        check(click(22) == 22, "to the change");
        win.travel(win.back, win.forward);
        check(b->textCursor().blockNumber() == 149, "Back returns");
        b->goToLine(21);
        check(click(23) == 22, "under the handle as well");
        // elsewhere it only scrolls
        const int before = b->verticalScrollBar()->value();
        check(click(180) == 22 && b->verticalScrollBar()->value() > before + 80, "an empty place scrolls there");
        b->verticalScrollBar()->setValue(0);
        QTest::mousePress(b->bar, Qt::LeftButton, {}, QPoint(6, 10));
        QMouseEvent moved(QEvent::MouseMove, QPointF(6, b->bar->height()), b->bar->mapToGlobal(QPointF(6, b->bar->height())), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(b->bar, &moved);
        QTest::mouseRelease(b->bar, Qt::LeftButton, {}, QPoint(6, b->bar->height()));
        check(b->verticalScrollBar()->value() == b->verticalScrollBar()->maximum() && b->textCursor().blockNumber() == 21, "the handle is dragged to the end");
        // folded
        b->setPlainText("{\n" + QString("  a;\n").repeated(100) + "}\nlast\n");
        b->setErrors(QJsonArray{QJsonObject{{"severity", 1}, {"message", "wrong"}, {"range", QJsonObject{{"start", QJsonObject{{"line", 50}}}, {"end", QJsonObject{{"line", 50}}}}}}});
        b->foldAll();
        waitFor([&] { for (const auto &m : b->barMarks()) if (m.what == "Error") return m.row == 0 && m.from == 50; return false; }, "a folded error is at the line that is left");
        b->unfoldAll();
        waitFor([&] { for (const auto &m : b->bar->all()) if (m.what == "Error") return m.row == 50; return false; }, "and back");
        // off
        win.commandNamed("Marks on the Scroll Bar")->trigger();
        check(!b->bar->isOn() && b->bar->sizeHint().width() != 14, "off");
        win.commandNamed("Marks on the Scroll Bar")->trigger();
        check(b->bar->isOn(), "on");
        win.splitEditor();
        const auto told = [](Buffer *v) { QStringList out; for (const auto &m : v->bar->all()) out << QString("%1 %2-%3 at %4").arg(m.what).arg(m.from).arg(m.to).arg(m.row); return out.join(", "); };
        waitFor([&] { return win.current()->bar->isOn() && told(win.current()) == told(b); }, qPrintable("both sides have them: " + told(b) + " | " + told(win.current())));
        for (auto x : win.buffers()) x->document()->setModified(false);
        win.settings.remove("scrollMarks");
        win.close();
    }
    static void folding(const QTemporaryDir &tmp) {
        const QDir dir(QFileInfo(tmp.path()).canonicalFilePath() + "/folds");
        QDir().mkpath(dir.path());
        const auto put = [&](const char *name, const QByteArray &text) {
            QFile f(dir.filePath(name));
            check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), name);
            return f.fileName();
        };
        const QByteArray code = "int\nadd(int a, int b)\n{\n\tint t = a;\n\tif (t < b) {\n\t\tt = 0;\n\t} else {\n\t\tt = 1;\n\t}\n\treturn t;\n}\n\nint\nmain(void)\n{\n\tadd(1, 2);\n\treturn 0;\n}\n";
        const auto c = put("a.c", code), py = put("b.py", "def f(a):\n    if a:\n        x()\n\n    return {\n        1: 2,\n    }\n\nclass A:\n    pass\n"), other = put("c.txt", "c\n");
        {
        Weles win;
        win.resize(1200, 700);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile(c);
        const auto hidden = [](Buffer *v) {   // the lines not shown, counted from one
            QStringList out;
            for (auto x = v->document()->begin(); x.isValid(); x = x.next()) if (!x.isVisible()) out << QString::number(x.blockNumber() + 1);
            return out.join(' ');
        };
        const auto is = [&](const QString &want, const char *what) { check(hidden(b) == want, qPrintable(QString("%1: %2").arg(what, hidden(b)))); };
        const auto at = [&](int line, int column = 0) {
            QTextCursor k(b->document());
            k.setPosition(b->document()->findBlockByNumber(line - 1).position() + column);
            b->setTextCursor(k);
        };
        const auto line = [&] { return b->textCursor().blockNumber() + 1; };
        const auto run = [&](const char *name) { auto a = win.commandNamed(name); check(a, name); a->trigger(); };
        const auto fresh = [&] {
            if (b->toPlainText() != QString(code)) b->setPlainText(code);
            b->unfoldAll();
            at(1);
        };
        // where blocks are
        const auto region = [&](Buffer *v, int n) { const auto q = v->regionAt(v->document()->findBlockByNumber(n - 1)); return q.last < 0 ? 0 : (q.last + 1) * (q.tail ? 1 : -1); };
        check(region(b, 3) == 11 && region(b, 5) == -6 && region(b, 7) == 9 && region(b, 15) == 18 && !region(b, 1) && !region(b, 4), "blocks by brackets");
        auto v = win.openFile(py);
        check(region(v, 1) == -7 && region(v, 2) == -3 && region(v, 5) == 7 && region(v, 9) == -10 && !region(v, 3) && !region(v, 4), "blocks by indentation");
        win.openFile(c);

        // the keys
        at(6, 2);
        QTest::keyClick(b, Qt::Key_BracketLeft, Qt::ControlModifier | Qt::ShiftModifier);
        is("6", "the block one is in");
        check(line() == 5 && b->textCursor().atBlockEnd() && win.foldButton->text() == "1 folded" && win.foldButton->isVisible(), "the cursor stays in sight");
        QTest::keyClick(b, Qt::Key_BracketLeft, Qt::ControlModifier | Qt::ShiftModifier);
        is("4 5 6 7 8 9 10 11", "then the one around it");
        check(line() == 3 && win.foldButton->text() == "1 folded", "one mark in sight");
        const int lines = b->document()->lineCount();
        check(lines == b->blockCount() - 8, qPrintable(QString("the scroll bar knows: %1").arg(lines)));
        QTest::keyClick(b, Qt::Key_BracketRight, Qt::ControlModifier | Qt::ShiftModifier);
        is("6", "open again, with what was folded inside");
        run("Unfold All");
        is("", "all of it");
        check(!win.foldButton->isVisible(), "nothing to say");
        at(2);
        run("Fold");
        is("4 5 6 7 8 9 10 11", "from the line above the bracket");
        run("Unfold");
        is("", "and back from there");
        run("Fold All");
        is("4 5 6 7 8 9 10 11 16 17 18", "every block");
        check(b->foldedLines().size() == 4 && win.foldButton->text() == "2 folded", "two in sight");
        at(12);
        run("Fold");
        is("4 5 6 7 8 9 10 11 16 17 18", "nothing to fold on an empty line");

        // moving
        at(2, 3);
        QTest::keyClick(b, Qt::Key_Down);
        check(line() == 3, "down to the folded line");
        QTest::keyClick(b, Qt::Key_Down);
        check(line() == 12, "and over it");
        QTest::keyClick(b, Qt::Key_Up);
        check(line() == 3, "up");
        QTest::keyClick(b, Qt::Key_End);
        QTest::keyClick(b, Qt::Key_Right);
        check(line() == 12 && b->textCursor().positionInBlock() == 0, "right goes over it");
        QTest::keyClick(b, Qt::Key_Left);
        check(line() == 3 && b->textCursor().atBlockEnd(), "left as well");
        QTest::keyClick(b, Qt::Key_Down, Qt::ShiftModifier);
        check(b->textCursor().hasSelection() && line() == 12, "selecting over it");
        at(1);
        QTest::keyClick(b, Qt::Key_PageDown);
        QTest::keyClick(b, Qt::Key_PageUp);
        is("4 5 6 7 8 9 10 11 16 17 18", "none of it opens a block");
        at(2);
        b->addOnLine(1);
        b->addOnLine(1);
        check(b->cursors() == 3 && b->more.last().blockNumber() == 11, "a cursor on the next line in sight");
        b->oneCursor();

        // what goes inside opens it
        b->goToLine(7);
        is("6 16 17 18", "a jump opens the blocks it goes into, no other");
        run("Fold All");
        win.openFind(false);
        win.findBox->setText("return 0");
        win.findNext(false);
        is("4 5 6 7 8 9 10 11", "so does a match");
        win.closeFind();
        fresh();
        run("Fold All");
        at(3);
        b->moveCursor(QTextCursor::Start);
        b->moveCursor(QTextCursor::Down);
        b->addEveryPlace();
        is("4 5 6 7 8 9 10 11", "and a cursor put there");
        b->oneCursor();

        // writing around it
        fresh();
        b->foldLines({2});
        at(1);
        QTest::keyClicks(b, "x");
        QTest::keyClick(b, Qt::Key_Return);
        is("5 6 7 8 9 10 11 12", "a line above");
        at(4, 0);
        QTest::keyClick(b, Qt::Key_Return);
        is("6 7 8 9 10 11 12 13", "the folded line moved down");
        at(5, 1);
        QTest::keyClicks(b, " //");
        is("6 7 8 9 10 11 12 13", "words after the bracket");
        QTest::keyClick(b, Qt::Key_Return);
        is("", "Enter there writes inside");
        fresh();
        b->foldLines({2});
        at(12);
        QTest::keyClick(b, Qt::Key_Backspace);
        is("", "Backspace into the last line");
        fresh();
        b->foldLines({2});
        at(3, 1);
        QTest::keyClick(b, Qt::Key_Delete);
        is("", "Delete into the first");
        fresh();
        b->foldLines({2});
        at(3);
        b->deleteLines();
        is("", "the line it stood under is gone");
        check(b->toPlainText() == QString(code).replace("{\n\tint t", "\tint t"), "only that one");
        QTest::keyClick(b, Qt::Key_Z, Qt::ControlModifier);
        check(b->toPlainText() == QString(code), "undo");
        is("", "and nothing hides again by itself");
        fresh();
        b->foldLines({2});
        at(12);
        b->moveLines(-1);
        is("", "a line moved past it");
        fresh();
        b->foldLines({14});
        at(4);
        b->moveCursor(QTextCursor::EndOfBlock);
        QTest::keyClicks(b, "/");
        QTest::keyClicks(b, "*");
        for (auto x = b->document()->begin(); x.isValid(); x = x.next())
            check(x.isVisible() || (x.blockNumber() > 14 && x.blockNumber() < 18), "an open comment hides nothing more");
        // whatever is written, a hidden line is one a fold holds, and the cursor is in sight
        fresh();
        std::mt19937 dice(11);
        const auto roll = [&](int n) { return int(dice() % unsigned(n)); };
        for (int i = 0; i < 2500; ++i) {
            const int what = roll(9), n = b->document()->characterCount();
            const int start = b->document()->findBlock(roll(n)).position();
            QTextCursor e(b->document());
            if (what == 0) b->undo();
            else if (what == 1) b->redo();
            else if (what == 2) b->foldAll();
            else if (what == 3) b->foldLines({roll(b->blockCount())});
            else if (what == 4) QTest::keyClick(b, QList<Qt::Key>{Qt::Key_Down, Qt::Key_Up, Qt::Key_Left, Qt::Key_Right, Qt::Key_Return, Qt::Key_Backspace}.at(roll(6)));
            else if (what == 5) { e.setPosition(start); b->setTextCursor(e); }
            else {
                e.setPosition(what == 6 ? start : roll(n));
                if (what == 7) e.setPosition(qMin(n - 1, e.position() + roll(9)), QTextCursor::KeepAnchor);
                e.insertText(QStringList{"x", "", "{\n", "}\n", "\n", "\tif (a) {\n\t\tb;\n\t}\n", "\t", "(", "/*"}.at(roll(9)));
            }
            QSet<int> held;
            for (const int h : b->foldedLines()) for (int k = h + 1; k <= b->foldedTo(h); ++k) held.insert(k);
            int shown = 0;
            for (auto x = b->document()->begin(); x.isValid(); x = x.next()) {
                if (x.isVisible() == held.contains(x.blockNumber())) check(false, qPrintable(QString("a line hidden for no reason, step %1 (%2)").arg(i).arg(what)));
                shown += x.isVisible();
            }
            if (!b->textCursor().block().isVisible()) check(false, qPrintable(QString("the cursor in sight, step %1 (%2)").arg(i).arg(what)));
            if (b->document()->lineCount() != shown) check(false, qPrintable(QString("the scroll bar, step %1 (%2): %3, %4").arg(i).arg(what).arg(b->document()->lineCount()).arg(shown)));
        }

        // the mouse
        fresh();
        b->moveCursor(QTextCursor::Start);
        QTest::qWait(30);
        auto gutter = b->findChild<QWidget *>("gutter");
        check(gutter, "the margin");
        const auto middle = [&](int n) { return b->middleOf(n - 1); };
        const QPoint arrow(gutter->width() - 9, middle(3));
        QTest::mouseClick(gutter, Qt::LeftButton, {}, arrow);
        is("4 5 6 7 8 9 10 11", "the arrow folds");
        QTest::mouseClick(gutter, Qt::LeftButton, {}, arrow);
        is("", "and opens");
        QTest::mouseClick(gutter, Qt::LeftButton, {}, QPoint(gutter->width() - 9, middle(4)));
        check(b->textCursor().hasSelection(), "a line without one is selected");
        b->foldLines({2});
        const auto chip = b->chipOf(b->document()->findBlockByNumber(2), 10);
        check(chip.text == "⋯ 7 lines" && chip.tail == "}", qPrintable(chip.text + chip.tail));
        QTest::mouseClick(b->viewport(), Qt::LeftButton, {}, chip.rect.center());
        is("", "a click on the mark opens it");
        b->foldLines({4});
        check(b->chipOf(b->document()->findBlockByNumber(4), 5).text == "⋯ 1 line" && b->chipOf(b->document()->findBlockByNumber(4), 5).tail.isEmpty(), "else stays on a line of its own");
        win.foldButton->click();
        is("", "the status bar opens them all");
        // wrapped lines
        b->setWrap(true);
        b->foldLines({2});
        b->setWrap(false);
        is("4 5 6 7 8 9 10 11", "wrapping keeps it");

        // each side its own
        win.splitEditor();
        auto t = win.current();
        check(hidden(t) == hidden(b), "the other side begins the same");
        t->unfoldAll();
        is("4 5 6 7 8 9 10 11", "and then is its own");
        QTextCursor e(t->document());
        e.setPosition(t->document()->findBlockByNumber(3).position());
        e.insertText("\tint z;\n");
        is("4 5 6 7 8 9 10 11 12", "written in sight there, still folded here");
        check(b->toPlainText() == t->toPlainText(), "one text");
        t->undo();
        check(t->toPlainText() == QString(code), "back");
        t->foldLines({14});
        b->unfoldAll();
        b->foldLines({2});
        b->document()->setModified(false);

        // Vi
        win.closeTab(t);
        fresh();
        win.viAction->setChecked(true);
        at(6);
        b->setFocus();
        QTest::keyClicks(b, "zc");
        is("6", "zc");
        QTest::keyClicks(b, "j");
        check(line() == 7, "j goes over it");
        QTest::keyClicks(b, "kza");
        is("", "za");
        QTest::keyClicks(b, "zM");
        is("4 5 6 7 8 9 10 11 16 17 18", "zM");
        at(1);
        QTest::keyClicks(b, "3j");
        check(line() == 12, "a folded block is one line");
        QTest::keyClicks(b, "zR");
        is("", "zR");
        win.viAction->setChecked(false);

        // kept with the file
        b->foldLines({2});
        win.openFile(other);
        win.closeTab(b);
        b = win.openFile(c);
        is("4 5 6 7 8 9 10 11", "closed and opened again");
        win.splitEditor();
        win.current()->unfoldAll();
        win.current()->foldLines({14});
        win.saveSession();
        for (auto x : win.buffers()) x->document()->setModified(false);
        win.close();
        }
        {
            Weles again;
            again.resize(1200, 700);
            again.show();
            again.restoreSession();
            Buffer *first = nullptr;
            for (auto x : again.buffers()) if (x->path == c) first = x;
            check(first && first->twin && first->foldedLines() == QList<int>{2} && first->twin->foldedLines() == QList<int>{14}, "both sides as they were");
            settingsClean(again);
            again.saveFolds(first);
            put("a.c", "\n" + code);
        }
        Weles win;
        win.resize(900, 600);
        win.show();
        auto b = win.openFile(c);
        check(b->foldedLines().isEmpty(), "another text, no folds");
        // a long file
        QString big;
        for (int i = 0; i < 4000; ++i) big += QString("int f%1(void)\n{\n\tif (a) {\n\t\tb();\n\t}\n}\n").arg(i);
        b->setPlainText(big);
        QElapsedTimer clock;
        clock.start();
        b->moveCursor(QTextCursor::Start);
        for (int i = 0; i < 20; ++i) QTest::keyClicks(b, "x");
        const auto plain = clock.restart();
        b->foldAll();
        const auto fold = clock.restart();
        b->moveCursor(QTextCursor::Start);
        for (int i = 0; i < 20; ++i) QTest::keyClicks(b, "x");
        const auto typed = clock.restart();
        b->unfoldAll();
        qWarning() << "24000 lines: folded in" << fold << "ms, a letter" << typed / 20.0 << "ms (" << plain / 20.0 << "without folds), opened in" << clock.elapsed() << "ms";
        check(b->foldedLines().isEmpty(), "open");
        b->document()->setModified(false);
        for (const char *key : {"folds", "foldsBeside"}) win.settings.remove(key);
        win.close();
    }
    static void lineAuthor(const QTemporaryDir &tmp) {
        // the line it was
        check(weles::lineBefore({}, 3) == 3 && weles::lineBefore({{2, 0, 2, 1}}, 2) == -1 && weles::lineBefore({{2, 0, 2, 1}}, 3) == 2, "a new line above");
        check(weles::lineBefore({{1, 2, 1, 0}}, 0) == 0 && weles::lineBefore({{1, 2, 1, 0}}, 1) == 3, "lines gone above");
        check(weles::lineBefore({{1, 1, 1, 1}}, 1) == -1 && weles::lineBefore({{1, 1, 1, 1}}, 2) == 2, "a line changed");
        const qint64 now = 1000000000;
        const auto ago = [&](qint64 s) { return weles::howLongAgo(now - s, now); };
        check(ago(5) == "just now" && ago(-50) == "just now" && ago(60) == "1 minute ago" && ago(7200) == "2 hours ago" && ago(86400 * 3) == "3 days ago" &&
              ago(86400 * 20) == "2 weeks ago" && ago(86400 * 150) == "5 months ago" && ago(86400 * 800) == "2 years ago", "how long ago");
        check(!weles::authoredFrom("") && !weles::authoredFrom(QByteArray(40, '0') + " 1 1 1\nauthor Not Committed Yet\n"), "no commit");

        const auto dir = QFileInfo(tmp.path()).canonicalFilePath() + "/line authors";
        QDir().mkpath(dir);
        const auto write = [&](const QString &name, const QByteArray &text) { QFile f(dir + "/" + name); check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "write"); };
        const auto commit = [&](const QString &who, const QString &say, const QString &at) {
            git(dir, {"add", "."});
            git(dir, {"-c", "user.name=" + who, "-c", "user.email=weles@example.invalid", "commit", "-qm", say, "--date", at});
        };
        git(dir, {"init", "-q", "-b", "main"});
        git(dir, {"config", "commit.gpgsign", "false"});
        write("żuraw 1.c", "one\ntwo\nthree\n");
        write("b.txt", "b\n");
        commit("Tomek", "First version", "2020-07-11T09:40:00");
        write("żuraw 1.c", "one\n2\nthree\n");
        commit("Ada Ł", "Say it <b>shorter</b>", "2021-12-19T14:02:00");
        write("new.c", "x\n");

        Weles win;
        win.resize(1200, 700);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile(dir + "/żuraw 1.c");
        waitFor([&] { return b->headRead; }, "the last commit");
        QTest::qWait(200);
        check(b->note.isEmpty() && b->authored.isEmpty(), "nothing is asked until one wants it");
        QTest::keyClick(b, Qt::Key_K, Qt::ControlModifier);
        QTest::keyClick(b, Qt::Key_B, Qt::ControlModifier);
        check(win.authorAction->isChecked(), "the keys");
        waitFor([&] { return b->note.startsWith("Tomek, ") && b->note.endsWith(" years ago · First version"); }, "who wrote the first line");
        QTest::keyClick(b, Qt::Key_Down);
        waitFor([&] { return b->note.startsWith("Ada Ł, ") && b->note.endsWith(" · Say it <b>shorter</b>"); }, "the note follows the cursor");
        // a line put in above moves the rest, and is nobody's yet
        b->moveCursor(QTextCursor::Start);
        QTest::keyClicks(b, "new");
        QTest::keyClick(b, Qt::Key_Return);
        QTest::keyClick(b, Qt::Key_Up);
        waitFor([&] { return b->note == "Not committed yet" && !b->noteOpens; }, "a new line");
        QTest::keyClick(b, Qt::Key_Down);
        QTest::keyClick(b, Qt::Key_Down);
        waitFor([&] { return b->note.startsWith("Ada Ł"); }, "the same line, one lower");
        // the card
        const auto r = b->noteRect();
        check(r.width() > 80, "the note has room");
        QTest::mouseClick(b->viewport(), Qt::LeftButton, {}, r.center());
        waitFor([&] { return b->commitCard && b->commitCard->isVisible(); }, "a click opens the commit");
        check(b->textCursor().blockNumber() == 2, "and leaves the cursor");
        waitFor([&] { return b->commitCard->text().endsWith(" · 1 file changed"); }, "how much was in it");
        check(b->commitCard->text().startsWith("Say it <b>shorter</b>\nAda Ł · 19 December 2021, 14:02\n"), qPrintable(b->commitCard->text()));
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        check(b->commitCard->isHidden() && b->hasFocus(), "Esc goes back to the text");
        win.commandNamed("Commit of This Line…")->trigger();
        check(b->commitCard->isVisible(), "by name as well");
        b->commitCard->copy();
        check(QApplication::clipboard()->text() == b->file()->authored.value(1).hash, "the hash");
        b->commitCard->open();
        auto diff = win.findChild<QPlainTextEdit *>("gitDiff");
        check(diff, "the commit");
        waitFor([&] { return diff->toPlainText().contains("+2") && diff->toPlainText().contains("shorter"); }, "what it changed");
        diff->window()->close();
        QTest::keyClick(b, Qt::Key_Down);
        check(b->commitCard->isHidden(), "it goes with the cursor");
        // the line after the last one has no author
        b->moveCursor(QTextCursor::End);
        QTest::qWait(200);
        check(b->note.isEmpty(), "no line, no note");
        // only the side being worked in has it
        b->moveCursor(QTextCursor::Start);
        b->moveCursor(QTextCursor::Down);
        win.splitEditor();
        auto t = win.current();
        t->moveCursor(QTextCursor::Start);
        t->moveCursor(QTextCursor::Down);
        waitFor([&] { return t->note.startsWith("Tomek") && b->note.isEmpty(); }, "on one side");
        win.closeTab(t);
        // a file git does not have, and one outside
        auto n = win.openFile(dir + "/new.c");
        waitFor([&] { return n->note == "Not committed yet"; }, "a file not added");
        win.commandNamed("Line Author")->trigger();
        check(n->note.isEmpty(), "off again");
        for (auto x : win.buffers()) x->document()->setModified(false);
        win.settings.remove("lineAuthor");
        win.close();
    }
    static void twoSides(const QTemporaryDir &tmp) {
        const QDir dir(tmp.filePath("sides"));
        QDir().mkpath(dir.path());
        const auto put = [&](const char *name, const QByteArray &text) {
            QFile f(dir.filePath(name));
            check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), name);
            return QFileInfo(f).absoluteFilePath();
        };
        const auto one = put("one.c", "int one;\nint two;\n"), two = put("two.txt", "two\n"), three = put("three.txt", "three\n");
        {
        Weles win;
        win.resize(1200, 700);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        const auto run = [&](const char *name) { auto a = win.commandNamed(name); check(a, name); a->trigger(); };
        auto a = win.openFile(one);
        check(!win.split() && !win.right->isVisible(), "one side");
        check(!win.left->property("worked").toBool(), "and no mark on it");

        // the same file on both
        QTest::keyClick(a, Qt::Key_Backslash, Qt::ControlModifier);
        auto t = win.current();
        check(win.split() && t != a && t->of == a && a->twin == t && win.tabs == win.right && win.right->isVisible(), "on the other side too");
        check(qAbs(win.left->width() - win.right->width()) < 12, "halves");
        check(win.buffers().size() == 1 && win.views().size() == 2, "one file, two views");
        check(win.right->property("worked").toBool() && !win.left->property("worked").toBool(), "the mark is where one types");
        check(t->hasFocus(), "and so is the focus");
        const auto same = [&](const char *what) { check(a->toPlainText() == t->toPlainText(), what); };
        same("same text");
        const auto original = a->toPlainText();
        QTextCursor c(a->document());
        c.setPosition(12);
        a->setTextCursor(c);
        t->moveCursor(QTextCursor::Start);
        QTest::keyClicks(t, "// x ");
        same("typed on the right");
        check(a->document()->isModified() && t->document()->isModified(), "both unsaved");
        check(a->textCursor().position() == 17, "the other cursor stays in its place");
        check(win.left->tabText(0) == win.right->tabText(0), "both tabs say so");
        QTest::keyClick(t, Qt::Key_Z, Qt::ControlModifier);
        same("undone on the right");
        check(a->toPlainText() == original && !a->document()->isModified() && !t->document()->isModified(), "a typed word is one step");
        QTest::keyClick(t, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        same("redone");
        check(t->toPlainText().startsWith("// x int"), "redo");
        a->setFocus();
        check(win.tabs == win.left && win.current() == a, "a click on the left works there");
        a->moveCursor(QTextCursor::End);
        QTest::keyClicks(a, "end");
        same("typed on the left");
        // several cursors on the second view are one step as well
        t->setFocus();
        t->moveCursor(QTextCursor::Start);
        const auto before = t->toPlainText();
        t->addOnLine(1);
        check(t->cursors() == 2, "two cursors on the right");
        QTest::keyClicks(t, "abc");
        same("typed at two places");
        QTest::keyClick(t, Qt::Key_Z, Qt::ControlModifier);
        same("and undone");
        check(t->toPlainText() == before, "in one step");
        t->oneCursor();
        // whatever is done on either side
        std::mt19937 dice(7);
        const auto roll = [&](int n) { return int(dice() % unsigned(n)); };
        for (int i = 0; i < 1500; ++i) {
            auto b = roll(2) ? a : t;
            const int what = roll(10), n = b->document()->characterCount();
            if (what == 0) b->undo();
            else if (what == 1) b->redo();
            else {
                QTextCursor e(b->document());
                e.setPosition(roll(n));
                if (what < 5) e.setPosition(qMin(n - 1, e.position() + roll(12)), QTextCursor::KeepAnchor);
                e.insertText(QStringList{"x", "", "a\nb", "\n", "ąę", "{ }", "\n\n", "int"}.at(roll(8)));
            }
            if (a->toPlainText() != t->toPlainText()) check(false, qPrintable(QString("the same after step %1").arg(i)));
        }
        while (a->document()->isUndoAvailable()) t->undo();
        same("all the way back");
        check(a->toPlainText() == original, "to the text on the disk");

        // saving from the second view
        t->setFocus();
        t->moveCursor(QTextCursor::Start);
        QTest::keyClicks(t, "//");
        QTest::keyClick(t, Qt::Key_S, Qt::ControlModifier);
        QFile saved(one);
        check(saved.open(QIODevice::ReadOnly) && saved.readAll().startsWith("//int one;"), "saved from the right");
        check(!a->document()->isModified() && !t->document()->isModified() && t->notSaved().lines.isEmpty(), "neither is unsaved");
        a->setErrors(QJsonArray{QJsonObject{{"severity", 1}, {"message", "wrong"}}});
        check(t->errorCount(1) == 1, "problems on both");
        a->setErrors({});

        // the first view goes, the second one's place stays
        QTest::keyClicks(t, "z");
        t->moveCursor(QTextCursor::End);
        const int place = t->textCursor().position();
        win.closeTab(a);
        QTest::qWait(20);
        check(!win.split() && win.views().size() == 1 && win.current() == a && !a->twin && win.tabs == win.left, "one view left, and one side");
        check(a->textCursor().position() == place && a->document()->isModified(), "where the other one was, unsaved");
        QTest::keyClick(a, Qt::Key_Z, Qt::ControlModifier);
        check(a->toPlainText().startsWith("//int"), "and Undo still knows the way");
        a->document()->setModified(false);

        // tabs of its own
        auto b = win.openFile(two), d = win.openFile(three);
        win.moveAcross(d);
        check(win.split() && win.sideOf(d) == win.right && win.left->count() == 2 && win.current() == d, "a tab goes across");
        check(win.openFile(two) == b && win.tabs == win.left, "an open file is found on its side");
        win.activate(win.right);
        auto fresh = win.openFile();
        check(win.sideOf(fresh) == win.right, "a new one opens where one works");
        run("Work on the Other Side");
        check(win.tabs == win.left, "the other side by key");
        // the border
        win.sides->setSizes({300, 900});
        QTest::mouseDClick(win.sides->handle(1), Qt::LeftButton);
        check(qAbs(win.left->width() - win.right->width()) < 12, "a double click centres it");
        // dragged over the other side
        auto bar = win.left->tabBar();
        const auto from = bar->tabRect(win.left->indexOf(b)).center();
        const auto over = bar->mapFromGlobal(win.right->mapToGlobal(QPoint(win.right->width() / 2, 300)));
        QTest::mousePress(bar, Qt::LeftButton, {}, from);
        check(!win.dropSide->isVisible(), "a click shows no place to drop");
        QMouseEvent moved(QEvent::MouseMove, over, bar->mapToGlobal(over), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &moved);
        check(win.dropSide->isVisible() && win.dropSide->text() == "Open on this side", "where it would go lights up");
        QTest::mouseRelease(bar, Qt::LeftButton, {}, over);
        QTest::qWait(30);
        check(!win.dropSide->isVisible() && win.sideOf(b) == win.right && win.current() == b, "and there it is");
        // back to one
        const int all = win.views().size();
        run("One Side Again");
        check(!win.split() && win.left->count() == all && win.current() == b, "the tabs go to the left");
        win.closeTab(fresh);
        // an only tab dragged across is shown on both; closing the second view asks nothing
        win.activate(win.left);
        run("Split Editor");
        check(win.current()->of == b, "split");
        QTest::keyClicks(win.current(), "w");
        win.closeTab(win.current());
        QTest::qWait(20);
        check(!win.split() && win.current() == b && b->document()->isModified(), "the second view closes unasked");
        b->document()->setModified(false);
        run("Split Editor");
        win.left->setCurrentWidget(a);
        win.saveSession();
        QApplication::processEvents();
        for (auto x : win.buffers()) x->document()->setModified(false);
        win.close();
        }
        Weles again;
        again.resize(1200, 700);
        again.show();
        again.restoreSession();
        check(again.split() && again.right->count() == 1 && Weles::pathOf(again.right) == two && Weles::pathOf(again.left) == one, "the sides come back");
        check(again.tabs == again.right && again.current()->of, "with the file on both");
        again.joinSides();
        check(!again.split() && again.views().size() == again.buffers().size(), "and join");
        settingsClean(again);
    }
    static void settingsClean(Weles &w) {
        for (const char *key : {"files", "right", "both", "fronts", "inRight", "current", "sides"}) w.settings.remove(QString("session/") + key);
    }
    static void manyCursors() {
        Weles win;
        win.resize(1100, 760);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        auto b = win.openFile();
        b->lang = "c";
        const auto text = [&](const QString &t) { b->setPlainText(t); b->oneCursor(); b->setFocus(); };
        const auto at = [&](int from, int to = -1) { QTextCursor c(b->document()); c.setPosition(from); if (to >= 0) c.setPosition(to, QTextCursor::KeepAnchor); b->setTextCursor(c); };
        const auto is = [&](const QString &want, const char *what) { check(b->toPlainText() == want, qPrintable(QString("%1: %2").arg(what, b->toPlainText()))); };
        const auto run = [&](const char *name) { auto a = win.commandNamed(name); check(a, name); a->trigger(); };
        const QString code = "int total = a;\nif (total < subtotal)\n    total = 0;\nreturn total;";

        text(code);
        at(6);
        run("Select Next Occurrence");
        check(b->cursors() == 1 && b->textCursor().selectedText() == "total", "first the word");
        run("Select Next Occurrence");
        run("Select Next Occurrence");
        check(b->cursors() == 3 && win.posButton->text() == "3 cursors", "then its next places, not a part of another word");
        QTest::qWait(20);
        check(b->others.size() == 1, "the one not taken is framed");
        QTest::keyClicks(b, "sum");
        is("int sum = a;\nif (sum < subtotal)\n    sum = 0;\nreturn total;", "typed in each");
        check(b->cursors() == 3 && !b->completing(), "they stay, and no list opens");
        QTest::keyClick(b, Qt::Key_Z, Qt::ControlModifier);
        is(code, "one step back takes the whole word away");
        check(b->cursors() == 3, "and the cursors are kept");
        QTest::keyClick(b, Qt::Key_Y, Qt::ControlModifier);
        is("int sum = a;\nif (sum < subtotal)\n    sum = 0;\nreturn total;", "and one forward");
        QTest::keyClick(b, Qt::Key_Escape);
        check(b->cursors() == 1 && b->textCursor().blockNumber() == 0 && win.posButton->text().startsWith("Ln 1"), "Esc keeps the first");

        text(code);
        at(6);
        run("Select Every Occurrence");
        check(b->cursors() == 4, "every place at once");
        run("Select Next Occurrence");
        check(b->cursors() == 4 && win.statusBar()->currentMessage().contains("Every place"), "none left");
        QTest::keyClick(b, Qt::Key_Delete);
        QTest::keyClick(b, '(');
        is("int () = a;\nif (() < subtotal)\n    () = 0;\nreturn ();", "a bracket closes itself in each");
        QTest::keyClick(b, Qt::Key_Backspace);
        is("int  = a;\nif ( < subtotal)\n     = 0;\nreturn ;", "and goes with it");
        QTest::keyClick(b, Qt::Key_Left);
        QTest::keyClick(b, 'x');
        is("intx  = a;\nif x( < subtotal)\n   x  = 0;\nreturnx ;", "the arrows move them all");
        QTest::keyClick(b, Qt::Key_Home);
        QTest::keyClick(b, Qt::Key_End);
        QTest::keyClick(b, '!');
        is("intx  = a;!\nif x( < subtotal)!\n   x  = 0;!\nreturnx ;!", "Home and End too");
        QTest::keyClick(b, Qt::Key_Left, Qt::ShiftModifier);
        check(b->textCursor().selectedText() == "!" && b->more.first().selectedText() == "!", "with Shift they select");
        QTest::keyClick(b, Qt::Key_Return);
        is("intx  = a;\n\nif x( < subtotal)\n\n   x  = 0;\n   \nreturnx ;\n", "Enter keeps each line's own indentation");

        text("red\ngreen\nblue\n\nwhite");
        at(1);
        for (int i = 0; i < 4; ++i) run("Add Cursor Below");
        check(b->cursors() == 5 && b->more[2].positionInBlock() == 0 && b->more[3].positionInBlock() == 1, "down the lines, an empty one has its start");
        run("Add Cursor Below");
        check(b->cursors() == 5, "no line below the last");
        QTest::keyClick(b, Qt::Key_Home);
        QTest::keyClick(b, Qt::Key_Tab);
        is("    red\n    green\n    blue\n    \n    white", "Tab in each");
        QTest::keyClick(b, Qt::Key_Backspace);
        is("red\ngreen\nblue\n\nwhite", "and one Backspace takes the step back");
        run("Toggle Comment");
        is("// red\n// green\n// blue\n\n// white", "a comment on each line");
        run("Toggle Comment");
        QTest::keyClick(b, Qt::Key_Home);
        QTest::keyClick(b, Qt::Key_End, Qt::ShiftModifier);
        run("Upper Case");
        is("RED\nGREEN\nBLUE\n\nWHITE", "capitals in each");
        run("Copy");
        check(QApplication::clipboard()->text() == "RED\nGREEN\nBLUE\n\nWHITE", "copied line by line");
        QTest::keyClick(b, Qt::Key_X, Qt::ControlModifier);
        is("\n\n\n\n", "cut from each");
        run("Paste");
        is("RED\nGREEN\nBLUE\n\nWHITE", "and each gets its own back");
        QApplication::clipboard()->setText("-");
        QTest::keyClick(b, Qt::Key_Home);
        run("Paste");
        is("-RED\n-GREEN\n-BLUE\n-\n-WHITE", "one text goes to every place");
        QInputMethodEvent dead;
        dead.setCommitString("ż");
        QApplication::sendEvent(b, &dead);
        is("-żRED\n-żGREEN\n-żBLUE\n-ż\n-żWHITE", "a letter from a dead key as well");

        text("ab ab");
        at(0);
        const auto click = [&](int p, Qt::KeyboardModifiers m) { QTextCursor c(b->document()); c.setPosition(p); QTest::mouseClick(b->viewport(), Qt::LeftButton, m, b->cursorRect(c).center()); };
        click(3, Qt::AltModifier);
        check(b->cursors() == 2 && b->more[0].position() == 3 && b->textCursor().position() == 0, "Alt+click adds one");
        QTest::keyClick(b, 'x');
        is("xab xab", "both type");
        click(5, Qt::AltModifier);
        check(b->cursors() == 1, "Alt+click on it takes it away");
        click(3, Qt::AltModifier);
        click(6, Qt::NoModifier);
        check(b->cursors() == 1 && b->textCursor().position() == 6, "a plain click leaves one");
        text("ab");
        at(0);
        b->toggleCursor([&] { QTextCursor c(b->document()); c.setPosition(2); return c; }());
        QTest::keyClick(b, Qt::Key_End);
        check(b->cursors() == 1, "two that meet are one");
        QTest::keyClick(b, 'c');
        is("abc", "and type once");
        text("same line same");
        at(0);
        run("Select Every Occurrence");
        run("Toggle Comment");
        is("// same line same", "a line with two cursors gets it once");
        QTest::keyClick(b, Qt::Key_Escape);

        QString lots;
        for (int i = 0; i < 3000; ++i) lots += "word here\n";
        text(lots);
        at(1);
        QElapsedTimer clock;
        clock.start();
        run("Select Every Occurrence");
        check(b->cursors() == Buffer::most && win.statusBar()->currentMessage().contains("2000"), "a limit, and it is told");
        QTest::keyClicks(b, "abc");
        check(b->toPlainText().count("abc here") == Buffer::most, "typed in two thousand places");
        fprintf(stderr, "2000 cursors, three letters: %lld ms\n", static_cast<long long>(clock.elapsed()));
        check(clock.elapsed() < 5000, "in good time");
        win.viAction->setChecked(true);
        check(b->cursors() == 1, "Vi has one");
        run("Add Cursor Below");
        check(b->cursors() == 1 && win.statusBar()->currentMessage().contains("Vi"), "and says so");
        win.viAction->setChecked(false);
        b->document()->setModified(false);
    }

    // ---- what a project's .editorconfig says ---------------------------------------------------------------------------
    static void projectRules(const QTemporaryDir &tmp) {
        const auto dir = QFileInfo(tmp.path()).canonicalFilePath() + "/ruled";
        QDir().mkpath(dir + "/own");
        const auto write = [&](const QString &name, const QByteArray &text) { QFile f(dir + "/" + name); check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "write"); };
        write(".editorconfig", "root = true\n[*]\nindent_style = space\nindent_size = 3\ntab_width = 8\nend_of_line = lf\ninsert_final_newline = true\n"
                               "[*.txt]\ntrim_trailing_whitespace = true\nmax_line_length = 72\n[*.bat]\nend_of_line = crlf\ncharset = utf-8-bom\n[*.old]\ncharset = latin1\n");
        write("a.txt", "one  \r\n\ttwo\t\r\nthree");
        write("keep.md", "hard break  \nend\n");
        write("a.c", "int\nmain(void)\n{\n\treturn 0;\n}\n");
        write("own/.editorconfig", "root = true\n");
        write("own/b.txt", "  x  \r\n  y");
        write("x.old", "a\n");
        Weles win;
        win.resize(1100, 760);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        win.setRoot(dir);
        auto b = win.openFile(dir + "/a.txt");
        check(!b->useTabs && b->indentWidth == 3 && b->tab() == 8 && !b->document()->isModified(), "indentation from the project, the text left alone");
        check(qAbs(b->tabStopDistance() - 8 * b->fontMetrics().horizontalAdvance(' ')) < 1, "a tab keeps its own width");
        check(win.indentButton->text() == "Spaces: 3" && win.indentButton->toolTip().contains(".editorconfig") && win.eolButton->text().contains("CRLF"), "the status bar says so");
        QTest::keyClick(b, Qt::Key_Tab);
        check(b->toPlainText().startsWith("   one"), "Tab goes by it");
        QTextCursor c(b->document());
        c.movePosition(QTextCursor::End);
        b->setTextCursor(c);
        check(win.save(b) && disk(dir + "/a.txt") == "   one\n\ttwo\nthree\n", "trimmed, its lines ended with LF, and the last one ended");
        check(b->textCursor().position() == c.position() - 1 && b->textCursor().block().text() == "three", "the cursor stays where it was");
        check(win.statusBar()->currentMessage().contains("end with LF") && win.eolButton->text().contains("UTF-8  LF") && !b->document()->isModified(), "and it is told");
        check(win.save(b) && disk(dir + "/a.txt") == "   one\n\ttwo\nthree\n" && !win.statusBar()->currentMessage().contains("LF"), "nothing more the second time");
        win.toggleLineEnds();
        check(!b->crlf && !b->document()->isModified() && win.statusBar()->currentMessage().contains("says LF"), "the project's line ends are not turned round by a click");
        win.rulerAction->setChecked(true);
        win.applyConvention(b);
        check(b->ruler == 72, "the ruler stands where the project's limit is");
        win.rulerAction->setChecked(false);

        auto kept = win.openFile(dir + "/keep.md");
        win.trimOnSave = true;
        QTextCursor(kept->document()).insertText("a ");
        check(win.save(kept) && disk(dir + "/keep.md") == "a hard break\nend\n", "one's own setting, where the project says nothing");
        auto own = win.openFile(dir + "/own/b.txt");
        win.trimOnSave = false;
        check(own->project == weles::Project{} && own->indentWidth == 2, "a project of its own: only what the file shows");
        QTextCursor(own->document()).insertText("a");
        check(win.save(own) && disk(dir + "/own/b.txt") == "a  x  \r\n  y", "and it is written as it was");
        auto bat = win.openFile(dir + "/run.bat", true);
        check(bat && bat->crlf && bat->bom, "a new file starts as the project wants it");
        bat->setPlainText("a\nb");
        check(win.save(bat) && disk(dir + "/run.bat") == "\xef\xbb\xbf" "a\r\nb\r\n", "and is written so");
        auto old = win.openFile(dir + "/x.old");
        check(win.save(old) && win.statusBar()->currentMessage().startsWith("Saved /"), "plain letters fit anywhere");
        QTextCursor(old->document()).insertText("ż");
        check(win.save(old) && win.statusBar()->currentMessage().contains("latin1"), "a charset Weles cannot write is told");

        // a convention that indents another way steps aside; one that agrees goes on
        auto code = win.openFile(dir + "/a.c");
        win.setConvention("c", "openbsd");
        check(!win.conventionOf(code) && !code->useTabs && code->notes.isEmpty() && win.statusBar()->currentMessage().contains("not in this file"), "the project before the convention");
        auto rules = win.openFile(dir + "/.editorconfig");
        rules->selectAll();
        rules->insertPlainText("root = true\n[*]\nindent_style = tab\nindent_size = 8\n[*.txt]\nindent_size = 5\nindent_style = space\n");
        check(win.save(rules), "the rules are changed");
        check(b->indentWidth == 5 && b->tab() == 5 && !b->project.crlf && win.conventionOf(code) && code->useTabs && code->indentWidth == 8, "and every open file follows at once");
        win.setConvention("c", {});
        write(".editorconfig", "root = true\n[*]\nindent_size = 7\n");
        win.tabs->setCurrentWidget(b);
        check(b->indentWidth == 7 && win.indentButton->text() == "Spaces: 7", "changed by another program: seen on coming to the tab");
        write(".editorconfig", "root = true\n[*]\ntrim_trailing_whitespace = true\n");
        QTextCursor(b->document()).insertText("  \n");
        check(win.save(b) && disk(dir + "/a.txt").startsWith("\n   one"), "and read again before a save");
        win.pickIndent();
        win.palette->hide();
        for (auto x : win.buffers()) x->document()->setModified(false);
    }

    // ---- a commit from the editor -----------------------------------------------------------------------------------
    static QByteArray git(const QString &dir, const QStringList &args, bool fine = true) {
        QProcess p;
        p.setWorkingDirectory(dir);
        p.start("git", args);
        check(p.waitForFinished(10000) && (!fine || !p.exitCode()), qPrintable("git " + args.join(' ') + ": " + p.readAllStandardError()));
        return p.readAllStandardOutput();
    }
    static QByteArray disk(const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(none)");
    }
    static void committing(const QTemporaryDir &tmp) {
        const auto dir = QFileInfo(tmp.path()).canonicalFilePath() + "/work tree";
        QDir().mkpath(dir + "/src");
        const auto write = [&](const QString &name, const QByteArray &text) { QFile f(dir + "/" + name); check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "write"); };
        git(dir, {"init", "-q", "-b", "main"});
        git(dir, {"config", "commit.gpgsign", "false"});
        const QByteArray first = "one\r\ntwo\r\nthree\r\nfour\r\nfive\r\n";
        write("src/żuraw 1.txt", first);
        write("other.txt", "a\n");
        Weles win;
        win.resize(1100, 760);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        win.setRoot(dir);
        win.openCommit();
        const auto row = [&](const QString &name) -> QListWidgetItem * {
            for (int i = 0; i < win.changes->count(); ++i)
                if (win.changes->item(i)->data(Qt::UserRole).toString() == name) return win.changes->item(i);
            return nullptr;
        };
        const auto state = [&](const QString &name) { auto r = row(name); return r ? int(r->checkState()) : -1; };
        const auto detail = [&](const QString &name) { auto r = row(name); return r ? r->data(Qt::UserRole + 3).toString() : QString(); };
        const QString crane = "src/żuraw 1.txt";
        waitFor([&] { return row(crane) && row("other.txt"); }, "the files of a project without a commit");
        check(win.commitWhere->text().startsWith("on main"), "its branch");
        // what is missing is said, and nothing is committed
        win.commitButton->click();
        check(win.commitError->text() == "Say what changed", "no message");
        win.commitMessage->setPlainText("First\n\n# not a comment");
        check(win.commitError->text().isEmpty(), "the word goes once it is being answered");
        win.commitButton->click();
        check(win.commitError->text() == "Tick a file first", "no file");
        win.allChanges->click();
        waitFor([&] { return state(crane) == Qt::Checked && state("other.txt") == Qt::Checked; }, "all of them");
        check(win.commitButton->text() == "Commit 2 files", qPrintable(win.commitButton->text()));
        win.commitButton->click();                          // nobody has told git who this is
        waitFor([&] { return win.commitError->text().contains("who you are"); }, "a reason in plain words");
        check(win.commitMessage->toPlainText().startsWith("First"), "the message is kept");
        git(dir, {"config", "user.name", "Weles Test"});
        git(dir, {"config", "user.email", "weles@example.invalid"});
        QTest::keyClick(win.commitMessage, Qt::Key_Return, Qt::ControlModifier);
        waitFor([&] { return win.commits->count() == 1 || (!win.committing && !win.commitError->text().isEmpty()); }, "the commit in the list");
        check(win.commitError->text().isEmpty(), qPrintable("committed, not: " + win.commitError->text() + win.commitError->toolTip()));
        check(git(dir, {"log", "-1", "--format=%B"}).trimmed() == "First\n\n# not a comment", "the whole message");
        check(win.commitMessage->toPlainText().isEmpty() && win.commitBox->isHidden(), "ready for the next one");
        // two places in one file with CRLF ends; one of them goes in
        auto b = win.openFile(dir + "/" + crane);
        waitFor([&] { return b->hasHead; }, "the last commit's text");
        check(b->gitChanges.isEmpty(), "no marks on an unchanged file");
        const auto edit = [&](int line, const QString &text) {
            QTextCursor c(b->document()->findBlockByNumber(line));
            c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            c.insertText(text);
        };
        edit(1, "TWO");
        edit(3, "FOUR\nand a half");
        waitFor([&] { return b->gitChanges.size() == 2; }, "marks while typing");
        check(win.save(b), "save");
        const auto click = [&](int line) {
            const auto r = b->cursorRect(QTextCursor(b->document()->findBlockByNumber(line)));
            for (auto w : b->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
                if (w->cursor().shape() == Qt::PointingHandCursor && w->isVisible()) QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier, QPoint(4, r.center().y()));
        };
        click(1);
        auto card = b->hunkCard;
        check(card && card->isVisible() && card->findChild<QLabel *>("hunkWas")->text() == "- two" && card->findChild<QLabel *>("hunkNow")->text() == "+ TWO", "what was there");
        auto in = card->findChild<QCheckBox *>("hunkIn");
        waitFor([&] { return in->isVisible(); }, "whether it is in the commit");
        check(!in->isChecked(), "not yet");
        in->click();
        waitFor([&] { return state(crane) == Qt::PartiallyChecked && detail(crane) == "1 of 2"; }, "a part of the file");
        check(git(dir, {"show", ":" + crane}) == "one\r\nTWO\r\nthree\r\nfour\r\nfive\r\n", "only that place, its line ends kept");
        check(disk(dir + "/" + crane).contains("FOUR"), "the file itself is not touched");
        QTest::keyClick(card, Qt::Key_Escape);
        check(card->isHidden() && b->hasFocus(), "Esc closes the card");
        win.commitMessage->setPlainText("Two");
        win.commitButton->click();
        waitFor([&] { return win.commits->count() == 2 && b->gitChanges.size() == 1; }, "one place left after the commit");
        check(git(dir, {"show", "HEAD:" + crane}).contains("TWO\r\nthree\r\nfour\r\n"), "the other place stayed out");
        // put the other one back: in the text, undoable, and out of the commit it was already in
        click(3);
        waitFor([&] { return in->isVisible(); }, "the second place");
        in->click();
        waitFor([&] { return state(crane) == Qt::Checked; }, "in");
        card->findChild<QPushButton *>("hunkBack")->click();
        waitFor([&] { return b->toPlainText() == "one\nTWO\nthree\nfour\nfive\n"; }, "the old lines are back");
        check(!b->lit().isEmpty() && b->gitChanges.isEmpty() && card->isHidden(), "lit, and no mark left");
        waitFor([&] { return git(dir, {"diff", "--cached", "--name-only"}).isEmpty(); }, "and out of the commit");
        b->undo();
        check(b->toPlainText().contains("FOUR"), "an undo has it again");
        b->redo();
        check(win.save(b), "save");
        // text not saved yet: asked, then in the commit
        edit(0, "ONE");
        check(win.save(b), "save");
        waitFor([&] { return state(crane) == Qt::Unchecked; }, "changed again");
        row(crane)->setCheckState(Qt::Checked);
        waitFor([&] { return !git(dir, {"diff", "--cached", "--name-only"}).isEmpty() && state(crane) == Qt::Checked; }, "ticked");
        edit(4, "FIVE");
        win.commitMessage->setPlainText("Three");
        QTimer::singleShot(150, &win, [&] { QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return); });
        win.commitButton->click();
        waitFor([&] { return win.commits->count() == 3; }, "saved and committed");
        check(git(dir, {"show", "HEAD:" + crane}).startsWith("ONE\r\n") && git(dir, {"show", "HEAD:" + crane}).endsWith("FIVE\r\n"), "with the newest text");
        // out again, a file taken away, a refusing hook
        write("other.txt", "b\n");
        win.refreshChanges();
        waitFor([&] { return state("other.txt") == Qt::Unchecked; }, "another file");
        row("other.txt")->setCheckState(Qt::Checked);
        waitFor([&] { return !git(dir, {"diff", "--cached", "--name-only"}).isEmpty() && state("other.txt") == Qt::Checked; }, "in");
        row("other.txt")->setCheckState(Qt::Unchecked);
        waitFor([&] { return git(dir, {"diff", "--cached", "--name-only"}).isEmpty() && state("other.txt") == Qt::Unchecked; }, "out");
        QFile::remove(dir + "/other.txt");
        win.refreshChanges();
        waitFor([&] { return detail("other.txt") == "deleted"; }, "deleted");
        row("other.txt")->setCheckState(Qt::Checked);
        waitFor([&] { return git(dir, {"diff", "--cached", "--name-status"}).startsWith("D"); }, "a file taken away goes in too");
        write(".git/hooks/pre-commit", "#!/bin/sh\necho 'the hook says no' >&2\nexit 1\n");
        QFile::setPermissions(dir + "/.git/hooks/pre-commit", QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        win.commitMessage->setPlainText("Four");
        win.commitButton->click();
        waitFor([&] { return win.commitError->text() == "the hook says no"; }, "a hook's own words");
        check(win.commits->count() == 3 && win.commitMessage->toPlainText() == "Four", "nothing committed, nothing lost");
        // Run has no place on the start page over an open file
        auto script = win.openFile(put(tmp, "run.sh", "#!/bin/sh\ntrue\n"));
#ifdef WELES_VTERM
        check(script && win.runButton->isVisible(), "Run for a script");
#endif
        win.showWelcome();
        check(!win.runButton->isVisible(), "no Run on the start page");
        win.leaveWelcome();
        check(win.runButton->isVisible(), "and back again");
    }
    static void folderReplace(const QTemporaryDir &tmp) {
        const auto dir = QFileInfo(tmp.path()).canonicalFilePath() + "/replace";
        QDir().mkpath(dir + "/src");
        const auto write = [&](const QString &name, const QByteArray &text) { QFile f(dir + "/" + name); check(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "write"); };
        write("src/a.c", "int total = total;\r\nint subtotal;\r\n");
        write("src/b.c", "total\n");
        write("c.txt", "the total\n");
        write("moved.txt", "total one\n");
        write("bin.dat", QByteArray("total\0x", 7));
        QFile::link(dir + "/src/b.c", dir + "/link.c");
        Weles win;
        win.resize(1100, 760);
        win.show();
        check(QTest::qWaitForWindowActive(&win), "window");
        win.setRoot(dir);
        auto open = win.openFile(dir + "/c.txt");
        open->moveCursor(QTextCursor::Start);
        open->insertPlainText("new line\n");                  // not saved: searched as it stands
        win.searchWord->setChecked(true);
        win.searchBox->setText("total");
        win.openSearch(true);
        check(win.folderReplace->isVisible() && win.replaceButton->isVisible(), "the second field");
        win.folderReplace->setText("sum");
        win.runSearch();
        waitFor([&] { return !win.searching; }, "searched");
        check(win.places.size() == 5 && win.results->topLevelItemCount() == 4, qPrintable(QString::number(win.places.size()) + " places"));
        QTest::qWait(10);
        check(win.replaceButton->text() == "Replace 5 in 4 files", qPrintable(win.replaceButton->text()));
        const auto file = [&](const QString &name) -> QTreeWidgetItem * {
            for (int i = 0; i < win.results->topLevelItemCount(); ++i)
                if (win.results->topLevelItem(i)->text(0).startsWith(name)) return win.results->topLevelItem(i);
            return nullptr;
        };
        const auto before = win.tabs->count();
        file("src/a.c")->child(1)->setCheckState(0, Qt::Unchecked);
        QTest::qWait(10);
        check(win.replaceButton->text() == "Replace 4 in 4 files" && file("src/a.c")->text(0).endsWith("1 of 2") && file("src/a.c")->checkState(0) == Qt::PartiallyChecked, "one left out");
        check(win.tabs->count() == before, "a tick opens nothing");
        write("moved.txt", "gone one\n");                      // changed behind the list's back
        check(disk(dir + "/src/b.c") == "total\n", "nothing written before the button");
        win.replaceButton->click();
        waitFor([&] { return !win.writing; }, "replaced");
        check(disk(dir + "/src/a.c") == "int sum = total;\r\nint subtotal;\r\n", "the ticked place, and the line ends");
        check(disk(dir + "/src/b.c") == "sum\n" && disk(dir + "/moved.txt") == "gone one\n", "a file that changed is left alone");
        check(open->toPlainText() == "new line\nthe sum\n" && open->document()->isModified() && disk(dir + "/c.txt") == "the total\n", "an open file waits in its tab");
        check(win.searchStatus->text().startsWith("3 places changed in 3 files") && win.searchStatus->text().contains("moved.txt"), qPrintable(win.searchStatus->text()));
        check(QFileInfo(dir + "/link.c").isSymLink(), "a link stays a link");
        write("src/b.c", "mine\n");                            // written since: not taken back
        win.takeBackButton->click();
        waitFor([&] { return !win.writing; }, "taken back");
        check(disk(dir + "/src/a.c") == "int total = total;\r\nint subtotal;\r\n" && open->toPlainText() == "new line\nthe total\n", "as it was");
        check(disk(dir + "/src/b.c") == "mine\n" && win.searchStatus->text().contains("b.c"), "and what was written since stays");
        check(!win.takeBackButton->isVisible(), "once");
        // finding only: no ticks, one row for a line, a click opens the place
        win.openSearch(false);
        waitFor([&] { return !win.searching && win.results->topLevelItemCount() == 2; }, "found");
        check(!win.replaceButton->isVisible() && win.places.size() == 2 && !file("src/a.c")->child(0)->data(0, Qt::CheckStateRole).isValid(), "no ticks");
        win.results->itemActivated(file("src/a.c")->child(0), 0);
        check(win.current()->path.endsWith("a.c") && win.current()->textCursor().selectedText() == "total", "opened at the place");
        open->document()->setModified(false);
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QTemporaryDir tmp;
    check(tmp.isValid(), "tmp");
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, tmp.path());
    qputenv("XDG_STATE_HOME", tmp.path().toUtf8());
    qputenv("ZORIA_FS", tmp.path().toUtf8());
    if (argc > 1 && QByteArray(argv[1]) == "--learn") {   // tests/test_weles.sh runs this beside the rest
        QSettings(WELES_HOME, "weles").setValue("welcome/login", "");
        qputenv("XDG_DATA_HOME", tmp.filePath("data").toUtf8());
        IntegrationTest::firstLook(tmp);
        IntegrationTest::changes(tmp);
#ifdef WELES_VTERM
        IntegrationTest::running(tmp);
        IntegrationTest::firstSteps();
#endif
        IntegrationTest::conventions(tmp);
        return 0;
    }
    if (argc > 1 && QByteArray(argv[1]) == "--project") {
        QSettings(WELES_HOME, "weles").setValue("welcome/login", "");
        qputenv("XDG_DATA_HOME", tmp.filePath("data").toUtf8());
        qputenv("GIT_CONFIG_GLOBAL", "/dev/null");
        qputenv("GIT_CONFIG_SYSTEM", "/dev/null");
        qputenv("GIT_CONFIG_COUNT", "1");             // no name guessed from the machine
        qputenv("GIT_CONFIG_KEY_0", "user.useConfigOnly");
        qputenv("GIT_CONFIG_VALUE_0", "true");
        IntegrationTest::manyCursors();
        IntegrationTest::twoSides(tmp);
        IntegrationTest::lineAuthor(tmp);
        IntegrationTest::folding(tmp);
        IntegrationTest::scrollMarks(tmp);
        IntegrationTest::pinned(tmp);
        IntegrationTest::projectRules(tmp);
        IntegrationTest::folderReplace(tmp);
        IntegrationTest::committing(tmp);
        return 0;
    }
    QFile selection(tmp.filePath("selection"));
    check(selection.open(QIODevice::ReadWrite), "selection");
    QFile src(tmp.filePath("próba 1.c"));
    check(src.open(QIODevice::WriteOnly), "source");
    src.write("\xef\xbb\xbfint twice(int x) { return x * 2; }\r\nint main(void) { return missing(21); }\r\n");
    src.close();
    auto git = [&](QStringList args) {
        args.prepend(tmp.path());
        args.prepend("-C");
        check(QProcess::execute("git", args) == 0, "test repository");
    };
    check(QDir(tmp.path()).mkdir(".git"),"empty Git placeholder");
    check(!gitMarker(QDir(tmp.path())),"ignore empty Git directory");
    git({"init", "-q"});
    check(gitMarker(QDir(tmp.path())),"detect real Git repository");
    git({"add", src.fileName()});
    git({"-c", "user.name=Weles Test", "-c", "user.email=weles@example.invalid",
         "commit", "-qm", "Initial test"});
    QFile workspace(tmp.filePath("workspace"));
    check(workspace.open(QIODevice::WriteOnly), "workspace");
    workspace.write("3\n");
    workspace.close();
    IntegrationTest::providers(tmp);
    // settings saved under the old name (MIN) come along the first time Weles starts
    QSettings("zoria","min").setValue("welcome/login", "");
    QSettings(WELES_HOME,"weles").setValue("welcome/login", "");
    QSettings("zoria","min").setValue("legacy/probe", "carried");
    Weles win;
    if (welesZoriaHome)
        check(QSettings("zoria","weles").value("legacy/probe").toString() == "carried", "settings carried over from MIN");
    else
        check(!QSettings(WELES_HOME,"weles").contains("legacy/probe"), "on its own: nothing of ZORIA's MIN comes along");
    win.ensureDocument();
    win.show();
    QTest::qWait(100);
    check(win.findChild<QLabel *>("welcomeGreeting")->isVisible(),"fresh launch opens welcome");
    auto b = win.openFile(src.fileName());
    check(b != nullptr, "open");
    win.show();
    QTest::qWait(120);
    check(b == win.openFile(src.fileName()), "duplicate tab");
    IntegrationTest::welcomeOverFile(win, src.fileName());
    check(b->bytes() == b->original, "preserve BOM and CRLF");
    auto list = win.findChild<QListWidget *>("diagnostics");
    waitFor([&] { return list->count() > 0; }, "clangd reported no errors");
    qInfo() << list->item(0)->text();
    check(list->item(0)->text().contains("missing"), "wrong diagnostic");
    if (argc > 1)
        win.grab().save(argv[1]);
    check(b->find("missing"), "find");
    b->insertPlainText("twice");
    waitFor([&] { return !list->count(); }, "stale diagnostics");
    b->moveCursor(QTextCursor::Left);
    QTest::keyClick(b, Qt::Key_F12);
    waitFor([&] { return b->textCursor().blockNumber() == 0; }, "definition");
    check(b->textCursor().positionInBlock() == 4, "wrong target");
    IntegrationTest::language(win, b);
    QTest::keyClick(b, Qt::Key_S, Qt::ControlModifier);
    check(src.open(QIODevice::ReadOnly), "reopen");
    auto disk = src.readAll();
    check(!disk.contains("missing") && disk.startsWith("\xef\xbb\xbf") && disk.endsWith("\r\n"), "save");
    auto c = b->textCursor();
    c.select(QTextCursor::WordUnderCursor);
    b->setTextCursor(c);
    QTest::keyClick(b, Qt::Key_Return, Qt::ControlModifier);
#ifdef WELES_ZORIA
    check(QApplication::clipboard()->text() == "twice", "STYX");   // on its own a plain word opens nothing
    {   // the right click on a plain word: its default is a copy, and Copy is the standard menu's: no second one
        std::unique_ptr<QMenu> menu(IntegrationTest::styxMenu(win, b, b->cursorRect(c).center() - QPoint(6, 0)));
        int copies = 0;
        for (auto a : menu->actions()) copies += a->text().remove('&').startsWith("Copy");
        check(copies == 1, "one Copy in the right click's menu");
        check(b->textCursor().selectedText() == "twice", "lost selection");
    }
#endif
    QTest::keyClick(b, Qt::Key_N, Qt::ControlModifier);
    const auto shownSide = [](const QWidget &w) {   // the right side is hidden until something is on it
        for (auto side : w.findChildren<QTabWidget *>("documents"))
            if (!side->isHidden()) return side;
        return static_cast<QTabWidget *>(nullptr);
    };
    auto tabs = shownSide(win);
    check(tabs->count() == 2, "new tab");
    QTest::keyClick(tabs->currentWidget(), Qt::Key_W, Qt::ControlModifier);
    QTest::qWait(100);
    check(tabs->count() == 1, "close");
    b->moveCursor(QTextCursor::End);
    b->insertPlainText("int next(void) { return ");
    QTest::keyClicks(b, "twi");
    waitFor([&] { return b->completing(); }, "automatic completion");
    QTest::keyClick(b, Qt::Key_Escape);
    QTest::keyClick(b, Qt::Key_Space, Qt::ControlModifier);
    waitFor([&] { return b->completing(); }, "completion popup");
    auto popup = b->findChild<QListWidget *>("completion");
    auto matches = popup->findItems("twice", Qt::MatchContains);
    check(!matches.isEmpty(), "missing completion");
    popup->setCurrentItem(matches.first());
    QTest::keyClick(b, Qt::Key_Return);
    check(b->toPlainText().endsWith("twice"), "completion insertion");
    auto fresh = win.openFile(tmp.filePath("new.txt"), true);
    check(fresh && !QFileInfo::exists(fresh->path), "new path created before save");
    fresh->insertPlainText("a\u00a0b");
    QTest::keyClick(fresh, Qt::Key_S, Qt::ControlModifier);
    check(QFileInfo::exists(fresh->path) && fresh->original == QStringLiteral("a\u00a0b").toUtf8(),
          "new file save");
    auto route = [&](QString value) {
        fresh->setPlainText(value);
        fresh->selectAll();
        QTest::keyClick(fresh, Qt::Key_Return, Qt::ControlModifier);
    };
    route(src.fileName() + ":2");
    check(tabs->currentWidget() == b && b->textCursor().blockNumber() == 1, "STYX file and line");
    tabs->setCurrentWidget(fresh);
    fresh->setFocus();
    struct UrlProbe : QTextBrowser {
        QVariant loadResource(int, const QUrl &) override { return QStringLiteral("test"); }
    } browser;
    QUrl url("https://example.org/a?q=1&b=2");
    QDesktopServices::setUrlHandler("https", &browser, "setSource");
    route(url.toString() + "\n");
    check(browser.source() == url, "wrong browser URL");
    QDesktopServices::unsetUrlHandler("https");
    route("./missing.txt");
    check(win.statusBar()->currentMessage().contains(welesZoria ? "Cannot read" : "Nothing to open"), "missing file feedback");
    QImage img(16, 16, QImage::Format_RGB32);
    img.fill(Qt::red);
    check(img.save(tmp.filePath("red.png")), "write png");
    route("red.png");
    auto preview = win.findChild<QDialog *>();
    check(preview && preview->isVisible(), "image preview");
    preview->close();
    QTest::qWait(100);
    QFile note(tmp.filePath("a b.txt"));
    check(note.open(QIODevice::WriteOnly), "create note");
    note.write("read this");
    note.close();
    fresh->setPlainText("a b.txt\n");
    fresh->selectAll();
#ifdef WELES_ZORIA
    {   // the right click inside a selection keeps it: STYX's first entry is its default, then the verbs, no Copy of its own
        std::unique_ptr<QMenu> menu(IntegrationTest::styxMenu(win, fresh, QPoint(10, 10)));
        QAction *first = nullptr;
        QStringList texts;
        for (auto a : menu->actions()) {
            texts << a->text();
            if (!first && !a->isSeparator() && a->font().bold()) first = a;
        }
        check(first && first->text().startsWith("Preview: a b.txt"), qPrintable("STYX's default first, got: " + texts.join(" | ")));
        check(texts.filter("Lock with LOCKET").size() == 1 && texts.filter("Sign with LOCKET").size() == 1, "the verbs for a file");
        check(texts.filter("Copy to Clipboard").isEmpty() && texts.filter("Download").isEmpty(), "no verb that does not fit, no second Copy");
        first->trigger();
    }
#else
    win.activateWindow();                    // the image preview had the focus: the window's shortcut needs it back
    fresh->setFocus();
    QTest::qWait(50);
    QTest::keyClick(fresh, Qt::Key_Return, Qt::ControlModifier);
#endif
    auto opened = qobject_cast<QPlainTextEdit *>(tabs->currentWidget());
    check(opened && opened->toPlainText() == "read this", "relative path with spaces");
#ifdef WELES_ZORIA
    tabs->setCurrentWidget(fresh);
    {   // nothing selected: the right click takes the path under the pointer
        fresh->setPlainText("see red.png now\n");
        QTextCursor at(fresh->document());
        at.setPosition(6);
        fresh->setTextCursor(at);
        std::unique_ptr<QMenu> menu(IntegrationTest::styxMenu(win, fresh, fresh->cursorRect(at).center()));
        check(fresh->textCursor().selectedText() == "red.png", qPrintable("the path under the pointer, got: " + fresh->textCursor().selectedText()));
        bool preview = false;
        for (auto a : menu->actions()) preview = preview || (a->font().bold() && a->text().startsWith("Preview: red.png"));
        check(preview, "and STYX's default for it");
    }
    {   // Ctrl+click is the definition again, never STYX
        fresh->setPlainText("https://example.org/x\n");
        fresh->selectAll();
        QApplication::clipboard()->clear();
        QTest::mouseClick(fresh->viewport(), Qt::LeftButton, Qt::ControlModifier, QPoint(10, 10));
        check(!fresh->textCursor().hasSelection() || fresh->textCursor().selectedText() != "https://example.org/x", "Ctrl+click no longer sends the selection");
    }
#endif
    tabs->setCurrentWidget(fresh);
    win.activateWindow();
    fresh->setFocus();
    waitFor([&] { return fresh->hasFocus(); }, "editor focus");
#ifdef WELES_ZORIA                           // STYX's rules send to the desktop: ZORIA's build only
    QFile rules(tmp.filePath("styx.rules"));
    check(rules.open(QIODevice::WriteOnly), "create rules");
    rules.write("kind=url match=.* verb=default -> download:add\n");
    rules.close();
    route(url.toString());
    qInfo() << win.statusBar()->currentMessage() << selection.size();
    check(selection.readAll() == url.toEncoded(), "custom shell action");
#endif
    check(note.open(QIODevice::WriteOnly), "external write");
    note.write("new text");
    note.close();
    waitFor([&] { return opened->toPlainText() == "new text"; }, "disk change");
    opened->insertPlainText("user edit");
    check(note.open(QIODevice::WriteOnly), "conflicting write");
    note.write("another change");
    note.close();
    QTest::qWait(250);
    check(opened->toPlainText().contains("user edit"), "lost unsaved changes");
    fresh->setPlainText("first\n// TODO: review selection\n// FIXME: status");
    QTest::keyClick(fresh, Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
    auto todos = win.findChild<QListWidget *>("fileTodos");
    waitFor([&] { return todos->count() == 2; }, "TODO sidebar");
    auto input = win.findChild<QLineEdit *>("taskInput");
    auto tasks = win.findChild<QListWidget *>("projectTasks");
    check(input->hasFocus(), "focus new task");
    QTest::keyClicks(input, "test the terminal");
    QTest::keyClick(input, Qt::Key_Return);
    check(tasks->count()==1 && tasks->item(0)->text()=="test the terminal", "write task");
    tasks->item(0)->setCheckState(Qt::Checked);
    tasks->item(0)->setText("test edited");
    todos->itemActivated(todos->item(1));
    check(fresh->textCursor().blockNumber() == 2, "TODO jump");
    const QString partialName = "próba staged [1].txt";
    QFile partial(tmp.filePath(partialName));
    check(partial.open(QIODevice::WriteOnly), "prepare staged file");
    partial.write("first\nsecond\n");
    partial.close();
    git({"--literal-pathspecs", "add", "--", partialName});
    check(partial.open(QIODevice::Append), "append unstaged line");
    partial.write("third\n");
    partial.close();
    QTest::keyClick(fresh, Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
    auto history = win.findChild<QListWidget *>("commitHistory");
    waitFor([&] { return history->count() == 1; }, "Git history");
    check(history->item(0)->text().contains("Initial test"), "commit subject");
    history->itemActivated(history->item(0));
    auto diff = win.findChild<QDialog *>();
    check(diff != nullptr, "diff window");
    waitFor([&] { return diff->findChild<QPlainTextEdit *>()->toPlainText().contains("int twice"); }, "Git diff");
    auto commitText = diff->findChild<QPlainTextEdit *>();
    check(commitText->find("int main"), "locate committed source line");
    QTest::keyClick(commitText, Qt::Key_Return);
    auto committed = qobject_cast<QPlainTextEdit *>(tabs->currentWidget());
    check(committed && committed != fresh && committed->textCursor().blockNumber() == 1, "commit diff line number");
    auto changes = win.findChild<QListWidget *>("gitChanges");
    auto findChange = [&](QString kind, QString path) -> QListWidgetItem * {
        for (int i=0; i<changes->count(); ++i) {
            auto row = changes->item(i);
            if (row->data(Qt::UserRole).toString()==path && row->data(Qt::UserRole+1).toString()==kind) return row;
        }
        return nullptr;
    };
    waitFor([&] { return findChange("diff",partialName) && findChange("diff",partialName)->checkState() == Qt::PartiallyChecked; }, "a file partly in the next commit");
    check(findChange("open", welesZoria ? "styx.rules" : "red.png"), "new file in Git sidebar");
    auto gitPreview = [&](QString kind, QString content) {
        changes->itemActivated(findChange(kind, partialName));
        QPlainTextEdit *text = nullptr;
        waitFor([&] {
            for (auto v : win.findChildren<QPlainTextEdit *>("gitDiff"))
                if (v->isVisible() && v->toPlainText().contains(content)) { text = v; return true; }
            return false;
        }, "working tree diff with a literal Unicode filename");
        return text;
    };
    auto work = gitPreview("diff","+third");
    check(work->toPlainText().contains("+second"), "all that differs from the last commit");
    check(work->find("+third"), "locate changed line");
    QTest::mouseDClick(work->viewport(), Qt::LeftButton, Qt::NoModifier, work->cursorRect().center());
    auto dest = qobject_cast<QPlainTextEdit *>(tabs->currentWidget());
    check(dest && dest->toPlainText().contains("third") && dest->textCursor().blockNumber()==2, "jump to worktree line");
    tabs->setCurrentWidget(fresh);
    if (welesZoria) check(win.findChild<QToolButton *>("desktopActions")->text().contains("3"), "workspace indicator");
    win.activateWindow();
    fresh->setFocus();
    waitFor([&] { return fresh->hasFocus(); }, "refocus after diff");
    QTest::keyClick(fresh, Qt::Key_C, Qt::ControlModifier | Qt::AltModifier);
    check(QApplication::clipboard()->text() == fresh->path + ":3", "copy source location");
#ifdef WELES_ZORIA                           // "Add Selection to Today" writes to ZORIA's tasks
    QDir(tmp.path()).mkdir("tasks");
    QFile sink(tmp.filePath("tasks/new"));
    check(sink.open(QIODevice::ReadWrite), "task sink");
    QTimer::singleShot(40, [&win] {   // the question is a card in the window, not a dialog of its own
        auto prompt = static_cast<Prompt *>(win.findChild<QWidget *>("promptScrim"));
        check(prompt && prompt->isOpen(), "task confirmation");
        QTest::keyClick(prompt->findChild<QLineEdit *>(), Qt::Key_Return);
    });
    for (auto action : win.actions())
        if (action->text().startsWith("Add Selection to Today")) action->trigger();
    check(sink.readAll() == ("status   " + fresh->path + ":3").toUtf8(), "task with location");
#endif
#ifdef WELES_VTERM
    win.activateWindow();
    fresh->setFocus();
    waitFor([&] { return fresh->hasFocus(); }, "refocus after task dialog");
    QTest::keyClick(fresh, Qt::Key_QuoteLeft, Qt::ControlModifier);
    QPointer<WelesTerminal> term = static_cast<WelesTerminal *>(win.findChild<QWidget *>("embeddedTerminal"));
    check(term, "terminal widget missing");
    waitFor([&] { return term && term->hasFocus(); }, "terminal focus");
    auto enter = [&](QString command) {
        QTest::keyClicks(term, command);
        QTest::keyClick(term, Qt::Key_Return);
    };
    enter("pwd");
    waitFor([&] { return term->visibleText().contains(tmp.path()); }, "terminal project cwd");
    enter("answer=42");
    QTest::keyClick(term, Qt::Key_J, Qt::ControlModifier);
    check(!term->isVisible(), "hide shell");
    QTest::keyClick(fresh, Qt::Key_QuoteLeft, Qt::ControlModifier);
    check(term->isVisible(), "restore shell");
    IntegrationTest::debug(win);
    enter("echo result-$answer");
    waitFor([&] { return term->visibleText().contains("result-42"); }, "persistent shell");
    enter("exit");
    waitFor([&] { return term.isNull(); }, "reap shell");
#endif
    // Themes are picked in the palette; the palette must leave the window's own header in place (menuBar() would not).
    const QStringList themes{"graphite","paper","midnight","ember","fjord","lilac","dune",
                             "vesper","glass","grove","porcelain","attache","wonderland"};
    for (int pick = 1; pick <= themes.size(); ++pick) {
        for (auto action : win.actions())
            if (action->text() == "Theme…") action->trigger();
        auto input = win.findChild<QFrame *>("palette")->findChild<QLineEdit *>();
        for (int k = 0; k < pick; ++k)
            QTest::keyClick(input, Qt::Key_Down);
        QTest::keyClick(input, Qt::Key_Return);
        QTest::qWait(100);
        check(QSettings(WELES_HOME,"weles").value("look").toString() == themes.at(pick-1), "theme selection");
        const auto paper = fresh->palette().color(QPalette::Base);
        check(fresh->viewport()->palette().color(QPalette::Base) == paper, "stale editor background");
        const auto pixels = fresh->viewport()->grab().toImage();
        check(!pixels.isNull() && pixels.pixelColor(pixels.width()/2, pixels.height()-8) == paper, "painted background");
        check(win.findChild<QToolButton *>("desktopActions") != nullptr, "header kept after a theme change");
    }
    IntegrationTest::reading(win);
    IntegrationTest::customization(win);
    IntegrationTest::scriptableKeys(win);
    // Discard the test edits before closing the session.
    for (auto edit : win.findChildren<QPlainTextEdit *>())
        edit->document()->setModified(false);
    check(win.close(), "close session");
    Weles reopened;
    reopened.restoreSession();
    check(QSettings(WELES_HOME,"weles").value("welcome/nickname").toString()=="Łucja","stored nickname");
    auto restored = shownSide(reopened);
    check(restored->count() == 4, "restore tabs including the file opened via Git");
    check(restored->currentWidget() == reopened.openFile(fresh->path), "restore current file");
    check(reopened.openFile(partial.fileName()) && restored->count()==4, "reuse restored Git tab");
    reopened.openFile(fresh->path);
    auto saved = reopened.findChild<QListWidget *>("projectTasks");
    check(saved->count()==1 && saved->item(0)->checkState()==Qt::Checked && saved->item(0)->text()=="test edited", "restore tasks");
    QTemporaryDir other;
    reopened.openFile(other.path());
    check(saved->count()==0, "project-specific tasks");
    for (auto action : reopened.actions())
        if (action->text() == "Welcome") action->trigger();
    check(reopened.findChild<QLabel *>("welcomeGreeting")->text().endsWith(", Łucja"), "restored greeting");
    check(win.windowTitle().contains("Weles"), "editor title");
    IntegrationTest::workspaceEdits();
    IntegrationTest::themes();
    IntegrationTest::recovery();
    IntegrationTest::viEscape();
    IntegrationTest::answers();
    IntegrationTest::inlineMi();
#ifdef WELES_ZORIA
    if (QFileInfo::exists("/dev/fuse")) IntegrationTest::fileServer();
#endif
    qInfo() << "Weles OK";
}
