// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "weles_home.hpp"
#include <QtCore>

namespace welessecrets {
// Use Secret Service via libsecret. Never put a credential in argv or settings.
// Entries saved under earlier names carry application=revish-weles (the shell's name before ZORIA) or revish-min (Weles
// as MIN): a lookup falls back to them and copies the one it finds under the current name, and clearing a key clears all.
inline QByteArray run1(const QString &op, const QString &account, const QByteArray &input, const QString &application) {
    auto helper = QStandardPaths::findExecutable("secret-tool");
    if (helper.isEmpty())
        return {};
    QStringList args{op};
    if (op == "store")
        args << "--label=Weles · " + account;
    args << "application" << application << "account" << account;
    QProcess p;
    p.start(helper, args);
    if (!p.waitForStarted(1500))
        return {};
    if (!input.isEmpty())
        p.write(input);
    p.closeWriteChannel();
    if (!p.waitForFinished(4500)) {
        p.kill();
        p.waitForFinished(1000);
        return {};
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return {};
    return op == "lookup" ? p.readAllStandardOutput().trimmed() : QByteArray("ok");
}
inline QByteArray run(QString op, QString account, QByteArray input = {}) {
    auto out = run1(op, account, input, WELES_ID);
    for (const char *was : {"revish-weles", "revish-min"}) {
        if (op == "lookup" && out.isEmpty()) {
            out = run1(op, account, input, was);
            if (!out.isEmpty()) run1("store", account, out, WELES_ID);
        }
        if (op == "clear") run1(op, account, input, was);
    }
    return out;
}
inline bool save(const QString &account, const QByteArray &key) {
    return !run(key.isEmpty() ? "clear" : "store", account, key).isEmpty();
}
inline QByteArray apiKey(const QString &profile) {
    auto env = profile == "google-paid"   ? "WELES_GEMINI_PAID_KEY"
               : profile == "google-free" ? "WELES_GEMINI_FREE_KEY"
                                          : "OPENAI_API_KEY";
    auto key = qgetenv(env).trimmed();
    if (key.isEmpty() && profile.startsWith("google-"))   // the names from before the rename
        key = qgetenv(profile == "google-paid" ? "MIN_GEMINI_PAID_KEY" : "MIN_GEMINI_FREE_KEY").trimmed();
    return key.isEmpty() ? run("lookup", profile) : key;
}
} // namespace welessecrets
