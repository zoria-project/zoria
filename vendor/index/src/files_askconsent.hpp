// files_askconsent.hpp — may an app do this: the window ZORIA's portal asks with when the system wants your consent
// (xdg-desktop-portal's Access: pictures of the screen, the camera, where you are, the wallpaper).
//
//   index --choose consent [--about pictures|camera|location|wallpaper] [--lasting] [--from-name NAME]
//                          [--title T] [--subtitle S] [--body B]
//   index --choose consent --about identity --name NAME --login LOGIN [--picture FILE] [--reason R] [--from-name NAME]
//
// Prints "allow" or "deny"; closed without an answer prints nothing and returns 1. What it is about is said in plain
// words, with what the app gets and for how long: your name, login and picture are shown as the app would get them; --lasting when the system keeps the answer and does not ask again.
// Anything else the system may ask one day is shown in the system's own words (--title, --subtitle, --body).
#pragma once
#include "files_openwith.hpp"

#include <QImageReader>
#include <QPainterPath>
#include <QTimer>

namespace askconsent {

struct Question { QString about, who, title, subtitle, body, name, login, picture, reason; bool lasting = false; };
struct Words { QString title, icon, gets, icon2; };

inline Words wordsFor(const QString& about) {
    if (about == "pictures") return {"Take pictures of the screen", "camera-photo-symbolic", "It sees every window you have open", "view-visible-symbolic"};
    if (about == "camera") return {"Use the camera", "camera-web-symbolic", "It sees, and can record, what the camera sees", "view-visible-symbolic"};
    if (about == "location") return {"Know where you are", "find-location-symbolic", "It learns your location", "mark-location-symbolic"};
    if (about == "wallpaper") return {"Change the wallpaper", "preferences-desktop-wallpaper-symbolic", "It puts a picture of its own on your desktop", "image-x-generic-symbolic"};
    if (about == "identity") return {"Know who you are", "", "It gets your name and your login", "user-identity-symbolic"};
    return {};
}

class Asker : public QDialog {
public:
    Asker(const Question& q, const apptheme::Theme& t) {
        setObjectName("askConsent");
        const Words w = wordsFor(q.about);
        const QString who = q.who.size() > 60 ? q.who.left(60) + "…" : q.who;
        setWindowTitle(w.title.isEmpty() ? QString("Permission") : w.title);
        m_box = new QVBoxLayout(this);
        text(w.title.isEmpty() ? (q.title.isEmpty() ? QString("Allow this?") : q.title) : w.title, "owTitle");
        if (!w.title.isEmpty()) {
            text((who.isEmpty() ? QString("An app") : who) + " wants to", "owDim");
            const QImage face = q.about == "identity" ? portrait(q.picture) : QImage();
            if (q.about == "identity") person(face, q.name, q.login);
            row(w.icon2, face.isNull() ? w.gets : "It gets your name, your login and this picture", false);
            if (q.about == "identity") {
                row("clock-symbolic", "This once: it has to ask again next time", false);
                if (!q.reason.trimmed().isEmpty()) text("It says: “" + q.reason.simplified().left(240) + "”", "owDim");     // the app's words, marked as such
            }
            if (q.lasting) row("clock-symbolic", "At any time, without asking again", false), row("edit-undo-symbolic", "You can take it back in Settings, Permissions", true);
        } else {
            if (!q.subtitle.isEmpty()) text(q.subtitle, "owDim");
            if (!q.body.isEmpty()) text(q.body, "owDim");
        }
        m_box->addSpacing(8);
        auto* deny = new QPushButton("Deny");
        m_allow = new QPushButton("Allow");
        m_allow->setObjectName("owOpen");
        m_allow->setDefault(true);
        deny->setAutoDefault(false);
        auto* foot = new QHBoxLayout;
        foot->addStretch(1), foot->addWidget(deny), foot->addWidget(m_allow);
        m_box->addLayout(foot);
        connect(deny, &QPushButton::clicked, this, [this] { say("deny"); });
        connect(m_allow, &QPushButton::clicked, this, [this] { say("allow"); });
        m_rows.reset(new openwith::Rows);
        dress(t);
        apptheme::watch(this, [this](const apptheme::Theme& next) { dress(next); });
        m_allow->setFocus();
    }
    QString answer() const { return m_answer; }
    // as with a screen: an Enter meant for another window must not say yes
    void holdOff(int ms) {
        m_allow->setEnabled(false);
        QTimer::singleShot(ms, this, [this] { m_allow->setEnabled(true); m_allow->setFocus(); });
    }
    // tests: words with commas between — enter, allow, deny, esc, hold, wait:MS
    void drive(const QString& steps) {
        for (const QString& s : steps.split(',', Qt::SkipEmptyParts)) {
            auto key = [&](int k) { QKeyEvent e(QEvent::KeyPress, k, Qt::NoModifier); QApplication::sendEvent(this, &e); };
            if (s == "enter") { show(); key(Qt::Key_Return); }        // the default button takes it only when it can be seen
            else if (s == "esc") key(Qt::Key_Escape);
            else if (s == "allow") m_allow->click();
            else if (s == "deny") say("deny");
            else if (s == "hold") holdOff(300);
            else if (s.startsWith("wait:")) { QEventLoop l; QTimer::singleShot(s.mid(5).toInt(), &l, &QEventLoop::quit); l.exec(); }
        }
    }
    QJsonObject state() const { return {{"text", QJsonArray::fromStringList(m_said)}, {"canAllow", m_allow->isEnabled()}}; }

private:
    QVBoxLayout* m_box;
    QPushButton* m_allow;
    std::unique_ptr<openwith::Rows> m_rows;                          // only for the measures the look sets
    QList<QPair<QLabel*, QString>> m_icons;
    QLabel* m_face = nullptr;
    QImage m_portrait;
    QStringList m_said;
    QString m_answer;

    void say(const QString& answer) { m_answer = answer; accept(); }
    QLabel* label(const QString& s, const char* name) {
        auto* l = new QLabel(s);
        l->setTextFormat(Qt::PlainText), l->setWordWrap(true);
        if (*name) l->setObjectName(name);
        m_said << s;
        return l;
    }
    // your picture, square, the part in the middle; one that cannot be read is no picture
    static QImage portrait(const QString& file) {
        if (file.isEmpty()) return {};
        QImageReader r(file);
        r.setAutoTransform(true);
        if (const QSize s = r.size(); s.isValid() && std::max(s.width(), s.height()) > 512) r.setScaledSize(s.scaled(512, 512, Qt::KeepAspectRatio));
        const QImage im = r.read();
        const int side = std::min(im.width(), im.height());
        return im.isNull() ? im : im.copy((im.width() - side) / 2, (im.height() - side) / 2, side, side);
    }
    void person(const QImage& face, const QString& name, const QString& login) {
        auto* h = new QHBoxLayout;
        if (!face.isNull()) {
            m_face = new QLabel, m_portrait = face;
            m_face->setAccessibleName("Your picture");
            h->addWidget(m_face);
        }
        auto* said = label(name.isEmpty() || name == login ? login : name + "\n" + login, "");
        said->setProperty("beside", true);
        h->addWidget(said, 1);
        m_box->addSpacing(4), m_box->addLayout(h), m_box->addSpacing(4);
    }
    void text(const QString& s, const char* name) { m_box->addWidget(label(s, name)); }
    void row(const QString& icon, const QString& s, bool dim) {
        auto* h = new QHBoxLayout;
        auto* pic = new QLabel;
        m_icons.append({pic, icon});
        QLabel* said = label(s, dim ? "owDim" : "");
        said->setProperty("row", true);
        h->addWidget(pic), h->addWidget(said, 1);
        m_box->addLayout(h);
    }
    void dress(const apptheme::Theme& t) {
        openwith::dressed(this, m_rows.get(), t);
        const int size = appdialogs::scaled(18, t.uiScale);
        for (const auto& [l, name] : m_icons) {                      // the symbolic picture in the text's own colour
            const QPixmap from = QIcon::fromTheme(name).pixmap(QSize(size, size), devicePixelRatioF());
            l->setFixedWidth(size + appdialogs::scaled(6, t.uiScale));
            if (from.isNull()) { l->clear(); continue; }
            QImage tinted(from.size(), QImage::Format_ARGB32_Premultiplied);
            tinted.setDevicePixelRatio(from.devicePixelRatio());
            tinted.fill(Qt::transparent);
            QPainter p(&tinted);
            p.drawPixmap(0, 0, from);
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);
            p.fillRect(QRect(QPoint(0, 0), QSize(size, size)), QColor(t.fgDim));
            p.end();
            l->setPixmap(QPixmap::fromImage(tinted));
        }
        if (m_face) {                                                // round, as the desktop shows it
            const int side = appdialogs::scaled(52, t.uiScale);
            const double dpr = devicePixelRatioF();
            QPixmap round(QSize(side, side) * dpr);
            round.setDevicePixelRatio(dpr), round.fill(Qt::transparent);
            QPainter p(&round);
            p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            QPainterPath disc;
            disc.addEllipse(0, 0, side, side);
            p.setClipPath(disc);
            p.drawImage(QRect(0, 0, side, side), m_portrait);
            p.end();
            m_face->setFixedSize(side + appdialogs::scaled(6, t.uiScale), side), m_face->setPixmap(round);
        }
        m_width = appdialogs::scaled(420, t.uiScale);
        fitText();
    }
    // as high as its text, no higher: each label's own height at the width it gets
    void fitText() {
        const QMargins m = layout()->contentsMargins();
        const int inside = m_width - m.left() - m.right();
        for (QLabel* l : findChildren<QLabel*>()) {
            if (!l->wordWrap()) continue;
            l->ensurePolished();
            const bool row = l->property("row").toBool();
            const int icon = row && !m_icons.isEmpty() ? m_icons.first().first->width() + layout()->spacing() : l->property("beside").toBool() && m_face ? m_face->width() + layout()->spacing() : 0;
            l->setFixedHeight(QFontMetrics(l->font()).boundingRect(0, 0, inside - icon, 4000, Qt::TextWordWrap, l->text()).height() + 2);
        }
        layout()->invalidate();
        setFixedSize(m_width, layout()->totalHeightForWidth(m_width) > 0 ? layout()->totalMinimumSize().height() : 200);
    }
protected:
    void showEvent(QShowEvent* e) override { fitText(); QDialog::showEvent(e); }
private:
    int m_width = 420;
};

}  // namespace askconsent
