// desktop.hpp — ZORIA's shell, when this is its build (SYSADMIN_ZORIA): it keeps the settings NOX goes by. Without it, or
// when it does not answer, what it would have allowed is not done.
#pragma once
#include <QtCore>

class Desktop : public QObject {
public:
    QString root, qs;
    Desktop() {
#ifdef SYSADMIN_ZORIA
        root = qEnvironmentVariable("ZORIA_SHELL_ROOT");
        for (const QString& d : {QCoreApplication::applicationDirPath() + "/..", QString("/usr/share/zoria")})
            if (root.isEmpty() && QFile::exists(d + "/shell.qml")) root = QDir::cleanPath(d);
        if (!root.isEmpty()) qs = QStandardPaths::findExecutable("qs");
#endif
    }
#ifdef SYSADMIN_ZORIA
    static constexpr bool ours = true;
#else
    static constexpr bool ours = false;
#endif
    void call(const QStringList& what, std::function<void(bool, QString)> then) {
        if (qs.isEmpty()) { then(false, {}); return; }
        auto* p = new QProcess(this);
        QTimer::singleShot(6000, p, [p] { p->kill(); });
        connect(p, &QProcess::finished, this, [p, then](int code, QProcess::ExitStatus st) { p->deleteLater(); then(st == QProcess::NormalExit && !code, QString::fromUtf8(p->readAllStandardOutput()).trimmed()); });
        connect(p, &QProcess::errorOccurred, this, [p, then](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); then(false, {}); } });
        p->start(qs, QStringList{"-p", root, "ipc", "call"} + what);
    }
};
