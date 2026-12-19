// SPDX-License-Identifier: MPL-2.0
#pragma once
#include "weles_home.hpp"
#include "weles_secrets.hpp"
#include <QtNetwork>
#include <QtWidgets>

// Public clients only. The verification code goes to the user, the device code
// stays in memory. Credentials never cross providers or enter QSettings.
class WelesAccount final : public QDialog {
#ifdef WELES_TEST
    friend struct IntegrationTest;
#endif
    const bool github;
    const QString service, base, slot;
    QNetworkAccessManager net;
    QSettings prefs{WELES_HOME, "weles"};
    QLineEdit *client = new QLineEdit;
    QLabel *status = new QLabel;
    QPushButton *connectButton = new QPushButton("Sign in");
    QPushButton *checkButton = new QPushButton("Check account");
    QPushButton *logout = new QPushButton("Sign out locally");
    QPushButton *open = new QPushButton("Open browser");
    QTimer poll;
    QDeadlineTimer deadline;
    QString device, verification, refresh;
    int delay = 5;
    std::function<void(QString)> linked;
    using Json = QJsonObject;
    using Callback = std::function<void(Json)>;

    void state(QString message, bool busy = false) {
        status->setText(message);
        for (auto button : {connectButton, checkButton, logout})
            button->setEnabled(!busy);
        client->setEnabled(!busy);
        if (!busy) {
            poll.stop();
            open->hide();
            device.clear();
        }
    }
#ifdef WELES_TEST
    std::function<Json(QString, QUrlQuery, QByteArray)> fixture;
#endif
    void request(const QString &url, const QUrlQuery &form, QByteArray token, Callback done) {
#ifdef WELES_TEST
        if (fixture) return done(fixture(url, form, token));
#endif
        QNetworkRequest req{QUrl(url)};
        req.setRawHeader("Accept", "application/json");
        req.setRawHeader("User-Agent", "Weles-editor");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setTransferTimeout(15000);
        QNetworkReply *r;
        if (!token.isEmpty()) {
            req.setRawHeader("Authorization", "Bearer " + token);
            r = net.get(req);
        } else {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
            QByteArray encoded;
            for (const auto &item : form.queryItems(QUrl::FullyDecoded)) {
                if (!encoded.isEmpty())
                    encoded += '&';
                encoded += QUrl::toPercentEncoding(item.first) + "=" + QUrl::toPercentEncoding(item.second);
            }
            r = net.post(req, encoded);
        }
        connect(r, &QNetworkReply::finished, this, [this, r, done] {
            r->deleteLater();
            if (!isVisible())
                return;
            auto obj = QJsonDocument::fromJson(r->readAll()).object();
            if (obj.isEmpty() || (r->error() != QNetworkReply::NoError && !obj.contains("error")))
                return state("Could not verify account. Check the network and sign in again.");
            done(obj);
        });
    }
    void verify(Json credentials, bool persist) {
        auto access = credentials["access_token"].toString().toUtf8();
        if (access.isEmpty())
            return state("No saved session. Sign in or unlock your keyring.");
        request(github ? "https://api.github.com/user" : base + "/api/v4/user", {}, access,
                [this, credentials, persist](Json obj) {
                    auto user = obj[github ? "login" : "username"].toString();
                    if (user.isEmpty())
                        return state("Invalid profile response.");
                    if (persist && !welessecrets::save(slot, QJsonDocument(credentials).toJson(QJsonDocument::Compact)))
                        return state("Profile verified, but could not save the session. Unlock Secret Service and "
                                     "check secret-tool.");
                    if (persist) prefs.setValue(slot + "/client", client->text().trimmed());
                    prefs.setValue(slot + "/user", user);
                    if (linked)
                        linked(user);
                    state("Signed in as @" + user);
                });
    }
    void exchange(bool renewing = false) {
        if (!renewing && deadline.hasExpired())
            return state("Code expired. Sign in again.");
        QUrlQuery form;
        form.addQueryItem("client_id", client->text().trimmed());
        form.addQueryItem("grant_type", renewing ? "refresh_token" : "urn:ietf:params:oauth:grant-type:device_code");
        form.addQueryItem(renewing ? "refresh_token" : "device_code", renewing ? refresh : device);
        request(base + (github ? "/login/oauth/access_token" : "/oauth/token"), form, {}, [this, renewing](Json obj) {
            auto error = obj["error"].toString();
            if (!renewing && (error == "authorization_pending" || error == "slow_down")) {
                if (error == "slow_down")
                    delay = qMin(delay + 5, 120);
                poll.start(delay * 1000);
                return;
            }
            if (!error.isEmpty() || obj["access_token"].toString().isEmpty())
                return state("Authorization failed or expired. Sign in again.");
            if (obj.contains("expires_in"))
                obj["expires_at"] = QDateTime::currentSecsSinceEpoch() + obj["expires_in"].toInt();
            verify(obj, true);
        });
    }
    void start() {
        auto id = client->text().trimmed();
        if (!QRegularExpression("^[a-zA-Z0-9._-]{5,160}$").match(id).hasMatch())
            return state("Enter your public OAuth application client ID.");
        if (QStandardPaths::findExecutable("secret-tool").isEmpty())
            return state("Install secret-tool (libsecret) to store your session.");

        state("Requesting a device code…", true);
        QUrlQuery form;
        form.addQueryItem("client_id", id);
        form.addQueryItem("scope", github ? "read:user" : "read_user");
        request(base + (github ? "/login/device/code" : "/oauth/authorize_device"), form, {}, [this](Json obj) {
            device = obj["device_code"].toString();
            verification = obj["verification_uri"].toString();
            auto code = obj["user_code"].toString();
            if (device.isEmpty() || code.isEmpty() || QUrl(verification).scheme() != "https" ||
                QUrl(verification).host() != QUrl(base).host())
                return state("Check the OAuth application ID and enable device authorization.");
            delay = qBound(1, obj["interval"].toInt(5), 120);
            deadline = QDeadlineTimer(qBound(1, obj["expires_in"].toInt(600), 3600) * 1000);
            state("Enter this code in your browser\n\n" + code + "\n\n" + verification, true);
            open->show();
            poll.start(delay * 1000);
        });
    }

  public:
    WelesAccount(QWidget *owner, bool gh, std::function<void(QString)> callback)
        : QDialog(owner), github(gh), service(gh ? "GitHub" : "GitLab"),
          base(gh ? "https://github.com" : "https://gitlab.com"), slot("oauth-" + service.toLower()), linked(callback) {
        setWindowTitle(service + " · Weles");
        setMinimumWidth(440);
        auto layout = new QVBoxLayout(this);
        auto desc = new QLabel("Public OAuth client ID · profile access only");
        layout->addWidget(desc);
        client->setPlaceholderText("Client ID");
        client->setText(
            prefs.value(slot + "/client", qEnvironmentVariable(gh ? "WELES_GITHUB_CLIENT_ID" : "WELES_GITLAB_CLIENT_ID",
                                      qEnvironmentVariable(gh ? "MIN_GITHUB_CLIENT_ID" : "MIN_GITLAB_CLIENT_ID")))
                .toString());
        layout->addWidget(client);
        status->setTextFormat(Qt::PlainText);
        status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        status->setWordWrap(true);
        layout->addWidget(status);
        auto buttons = new QHBoxLayout;
        layout->addLayout(buttons);
        for (auto b : {connectButton, checkButton, logout, open})
            buttons->addWidget(b);
        auto user = prefs.value(slot + "/user").toString();
        state(user.isEmpty() ? "Sign in through the browser. Closing this window cancels authorization."
                             : "Last verified @" + user);
        poll.setSingleShot(true);
        connect(&poll, &QTimer::timeout, this, [this] { exchange(); });
        connect(open, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl(verification)); });
        connect(connectButton, &QPushButton::clicked, this, [this] { start(); });
        connect(checkButton, &QPushButton::clicked, this, [this] {
            state("Verifying…", true);
            auto obj = QJsonDocument::fromJson(welessecrets::run("lookup", slot)).object();
            refresh = obj["refresh_token"].toString();
            if (!refresh.isEmpty() && obj["expires_at"].toInteger() <= QDateTime::currentSecsSinceEpoch() + 60) {
                client->setText(prefs.value(slot + "/client").toString());
                exchange(true);
            } else
                verify(obj, false);
        });
        connect(logout, &QPushButton::clicked, this, [this] {
            if (!welessecrets::save(slot, {}))
                return state("Cannot clear credentials. Check the system keyring.");
            prefs.remove(slot + "/user");
            if (linked)
                linked({});
            state("Signed out locally. Revoke the grant on " + service + " to withdraw access.");
        });
    }
};
