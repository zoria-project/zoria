// The queue without a window: a command a line on the standard input, as JSON; its state after each change of note.
#include "core.hpp"
#include <QSocketNotifier>
#include <cstdio>
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    int code;
    {
        siphon::Core core;
        core.ended = [](const siphon::Job& j) { printf("ended %d %s\n", j.id, qPrintable(j.status)); fflush(stdout); };
        QByteArray rest;
        QSocketNotifier in(0, QSocketNotifier::Read);
        QObject::connect(&in, &QSocketNotifier::activated, &app, [&] {
          char some[4096];
          const ssize_t got = read(0, some, sizeof some);
          if (got <= 0) { app.quit(); return; }
          for (rest += QByteArray(some, got); rest.contains('\n'); rest.remove(0, rest.indexOf('\n') + 1)) {
            const QJsonObject o = QJsonDocument::fromJson(rest.left(rest.indexOf('\n'))).object();
            const QString d = o["do"].toString();
            const int id = o["id"].toInt();
            if (d == "add") printf("%d\n", core.add(o["url"].toString(), o["mode"].toString(), o["from"].toString(), o["to"].toString()));
            else if (d == "cancel") core.cancel(id);
            else if (d == "retry") core.retry(id);
            else if (d == "forget") core.forget(id);
            else if (d == "clear") core.clearFinished();
            else if (d == "report") core.report(o);
            else if (d == "set") core.setSettings(o);
            else if (d == "state") printf("%s\n", QJsonDocument(core.json()).toJson(QJsonDocument::Compact).constData());
            fflush(stdout);
          }
        });
        code = app.exec();
    }
    return code;
}
