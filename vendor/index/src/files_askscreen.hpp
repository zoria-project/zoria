// files_askscreen.hpp — which screen an app may see: the window ZORIA's portal asks with when a screen is to be shared.
//
//   index --choose screen [--from APP-ID] [--from-name NAME]
//
// The chosen screen's output name (eDP-1) is printed; closed, cancelled, or no screen at all prints nothing and
// returns 1, and nothing is shared. One screen is asked about too: the question is whether, not only which.
// The picture is the screen as it was the moment before the window opened (grim); without grim there is only the list.
#pragma once
#include "files_openwith.hpp"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QProcess>
#include <QScreen>

namespace askscreen {

struct Screen { QString output, name, note; QSize size; QImage look; };

// what a person calls it: by how it is connected, the maker's model only where two are connected the same way
inline QString plainName(const QString& output) {
    if (output.startsWith("eDP") || output.startsWith("LVDS") || output.startsWith("DSI")) return "Built-in screen";
    if (output.startsWith("HDMI")) return "HDMI screen";
    if (output.startsWith("DP")) return "DisplayPort screen";
    if (output.startsWith("DVI")) return "DVI screen";
    if (output.startsWith("VGA")) return "VGA screen";
    return output;
}
inline void nameAll(QList<Screen>& all, const QStringList& models) {
    for (int i = 0; i < all.size(); ++i) all[i].name = plainName(all[i].output);
    QStringList names;
    for (const Screen& s : all) names << s.name;
    for (int i = 0; i < all.size(); ++i)
        if (names.count(names[i]) > 1) all[i].name += ", " + (models.value(i).isEmpty() || models.count(models.value(i)) > 1 ? all[i].output : models.value(i));
}

inline QList<Screen> readScreens() {
    QList<Screen> all;
    QStringList models;
    const QString grim = QStandardPaths::findExecutable("grim");
    std::vector<std::unique_ptr<QProcess>> runs;
    for (const QScreen* s : QGuiApplication::screens()) {
        const QSize real = (QSizeF(s->size()) * s->devicePixelRatio()).toSize();
        all.append({s->name(), {}, QString("%1 × %2").arg(real.width()).arg(real.height()), real, {}});
        models << s->model();
        runs.push_back(std::make_unique<QProcess>());
        if (!grim.isEmpty()) runs.back()->start(grim, {"-t", "ppm", "-s", "0.5", "-o", s->name(), "-"});      // all at once; read below
    }
    QElapsedTimer since;
    since.start();
    for (int i = 0; i < all.size(); ++i) {                           // a picture that does not come does not hold the question up
        if (runs[i]->state() == QProcess::NotRunning && runs[i]->error() == QProcess::FailedToStart) continue;
        if (runs[i]->waitForFinished(std::max(1, 1500 - int(since.elapsed()))) && runs[i]->exitCode() == 0) all[i].look = QImage::fromData(runs[i]->readAllStandardOutput(), "PPM");
        else runs[i]->kill(), runs[i]->waitForFinished(200);
    }
    nameAll(all, models);
    return all;
}

// the screen's picture, whole, in a quiet frame
class Look : public QWidget {
public:
    QImage image;
    QSize shape{16, 9};
    QColor frame, ground, dim;
    int radius = 8;
    using QWidget::QWidget;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QSizeF fit = QSizeF(shape).scaled(QSizeF(size()) - QSizeF(2, 2), Qt::KeepAspectRatio);
        const QRectF r(QPointF((width() - fit.width()) / 2, (height() - fit.height()) / 2), fit);
        QPainterPath edge;
        edge.addRoundedRect(r, radius, radius);
        p.fillPath(edge, ground);
        p.save();
        p.setClipPath(edge);
        const qreal dpr = devicePixelRatioF();
        if (!image.isNull()) p.drawImage(r, image.scaled((fit * dpr).toSize(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        p.restore();
        if (image.isNull()) p.setPen(dim), p.drawText(r, Qt::AlignCenter, "No preview");
        p.setPen(QPen(frame, 1));
        p.drawPath(edge);
    }
};

class Asker : public QDialog {
public:
    Asker(const QList<Screen>& all, const QString& who, const apptheme::Theme& t) : m_all(all) {
        setObjectName("askScreen");
        setWindowTitle("Share a screen");
        auto* v = new QVBoxLayout(this);
        auto* title = new QLabel("Share a screen");
        title->setObjectName("owTitle");
        m_who = new QLabel((who.isEmpty() ? QString("An app") : who.size() > 60 ? who.left(60) + "…" : who) + " wants to see it");
        m_who->setObjectName("owDim");
        m_who->setTextFormat(Qt::PlainText);
        m_who->setWordWrap(true);
        m_look = new Look;
        m_list = new QListWidget;
        m_list->setObjectName("owList");
        m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_list->setMouseTracking(true);
        m_list->setItemDelegate(m_rows = new openwith::Rows(m_list));
        auto* cancel = new QPushButton("Cancel");
        m_share = new QPushButton("Share");
        m_share->setObjectName("owOpen");
        m_share->setDefault(true);
        cancel->setAutoDefault(false);
        auto* foot = new QHBoxLayout;
        foot->addStretch(1), foot->addWidget(cancel), foot->addWidget(m_share);
        v->addWidget(title), v->addWidget(m_who), v->addWidget(m_look, 1), v->addWidget(m_list), v->addLayout(foot);
        for (const Screen& s : m_all) {
            const bool own = s.name.startsWith("Built-in");
            auto* i = new QListWidgetItem(QIcon::fromTheme(own ? "computer-laptop" : "video-display", QIcon::fromTheme("video-display")), s.name, m_list);
            i->setData(openwith::RoleKind, "app"), i->setData(openwith::RoleId, s.output), i->setData(openwith::RoleNote, s.note);
        }
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(m_share, &QPushButton::clicked, this, [this] { take(); });
        connect(m_list, &QListWidget::itemActivated, this, [this] { take(); });
        connect(m_list, &QListWidget::currentRowChanged, this, [this](int at) { show(at); });
        dress(t);
        apptheme::watch(this, [this](const apptheme::Theme& next) { dress(next); });
        m_list->setCurrentRow(m_all.isEmpty() ? -1 : 0);
        m_list->setFocus();
    }
    QString chosen() const { return m_chosen; }
    // The window can come up under someone who is typing: an Enter meant for another window must not share a screen.
    void holdOff(int ms) {
        m_ready = false;
        m_share->setEnabled(false);
        QTimer::singleShot(ms, this, [this] { m_ready = true; m_share->setEnabled(m_list->currentRow() >= 0); });
    }
    // tests: words with commas between — down, up, enter, share, cancel, wait:MS
    void drive(const QString& steps) {
        for (const QString& s : steps.split(',', Qt::SkipEmptyParts)) {
            auto key = [&](int k) { QKeyEvent e(QEvent::KeyPress, k, Qt::NoModifier); QApplication::sendEvent(m_list, &e); };
            if (s == "down") key(Qt::Key_Down);
            else if (s == "up") key(Qt::Key_Up);
            else if (s == "enter") key(Qt::Key_Return);
            else if (s == "share") m_share->click();
            else if (s == "cancel") reject();
            else if (s == "hold") holdOff(300);
            else if (s.startsWith("wait:")) { QEventLoop l; QTimer::singleShot(s.mid(5).toInt(), &l, &QEventLoop::quit); l.exec(); }
        }
    }
    QJsonObject state() const {
        QJsonArray rows;
        for (const Screen& s : m_all) rows.append(QJsonArray{s.output, s.name, s.note});
        return {{"who", m_who->text()}, {"rows", rows}, {"current", m_list->currentRow() < 0 ? QString() : m_all[m_list->currentRow()].output}, {"canShare", m_share->isEnabled()}};
    }

private:
    QList<Screen> m_all;
    QString m_chosen;
    bool m_ready = true;
    QLabel* m_who;
    Look* m_look;
    QListWidget* m_list;
    openwith::Rows* m_rows;
    QPushButton* m_share;

    using QDialog::show;
    void show(int at) {
        m_share->setEnabled(m_ready && at >= 0);
        if (at < 0) return;
        m_look->image = m_all[at].look;
        m_look->shape = m_all[at].size.isEmpty() ? QSize(16, 9) : m_all[at].size;
        m_look->update();
    }
    void take() {
        if (!m_ready || m_list->currentRow() < 0) return;
        m_chosen = m_all[m_list->currentRow()].output;
        accept();
    }
    void dress(const apptheme::Theme& t) {
        openwith::dressed(this, m_rows, t);
        const int rows = std::clamp(int(m_all.size()), 1, 5);
        m_list->setFixedHeight(rows * m_rows->row + 2);
        m_look->setMinimumHeight(appdialogs::scaled(150, t.uiScale));
        m_look->frame = QColor(apptheme::mix(t.bg, t.fg, 0.16)), m_look->ground = QColor(t.bg), m_look->dim = QColor(t.fgDim), m_look->radius = m_rows->radius;
        m_look->update();
        m_list->doItemsLayout();
        appdialogs::fit(this, 460, 380 + rows * 40, t.uiScale);
    }
};

}  // namespace askscreen
