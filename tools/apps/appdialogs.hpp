// appdialogs.hpp — one size rule for every dialog of the shell's own programs (INDEX, DRAGNET; ROADMAP 196).
//
// A dialog never opens below a least size, the same in every program (Least, at the usual interface scale; a bigger
// scale makes it bigger), and never smaller than what it holds; a program may ask more for a kind of its own. It
// gives that size to the window manager as its least, so a tiling or a stingy one cannot squeeze it under its content
// (a field a few pixels high, buttons cut off), and it never grows past nine tenths of the screen it opens on.
//
// fit(dialog, w, h, uiScale) sizes one dialog now. install(app, uiScale) sizes every dialog of the program when it
// first shows, the ones Qt makes by itself too (a web page's alert, confirm, prompt and file chooser in DRAGNET);
// a dialog already fitted (the "fitted" property) is left as it is.
#pragma once
#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QLabel>
#include <QLayout>
#include <QMessageBox>
#include <QScreen>
#include <QSize>

#include <algorithm>
#include <cmath>

namespace appdialogs {

inline constexpr int LeastWidth = 520, LeastHeight = 190;

inline int scaled(int base, int uiScale) {
    return std::max(1, int(std::lround(base * std::clamp(uiScale > 0 ? uiScale : 100, 75, 200) / 100.0)));
}

// the size a dialog asking for (w, h) at the usual scale opens at: what it holds, at least that, at most 90 % of
// the screen
inline QSize fitted(QWidget* dlg, int w, int h, int uiScale) {
    w = std::max(w, LeastWidth), h = std::max(h, LeastHeight);
    dlg->ensurePolished();
    if (dlg->layout()) dlg->layout()->activate();
    QSize want = dlg->sizeHint().expandedTo(QSize(scaled(w, uiScale), scaled(h, uiScale)));
    QScreen* screen = dlg->screen() ? dlg->screen() : QGuiApplication::primaryScreen();
    if (screen) {
        QSize room = screen->availableGeometry().size() * 0.9;
        if (room.width() > 0 && room.height() > 0) want = want.boundedTo(room);
    }
    return want;
}

inline void fit(QWidget* dlg, int w, int h, int uiScale) {
    if (auto* box = qobject_cast<QMessageBox*>(dlg)) {
        // a message box sizes itself to its text and will not be resized: its text is given the width instead
        if (auto* text = box->findChild<QLabel*>("qt_msgbox_label")) text->setMinimumWidth(scaled(std::max(w, LeastWidth) - 120, uiScale));
        dlg->setProperty("fitted", true);
        return;
    }
    QSize want = fitted(dlg, w, h, uiScale);
    dlg->setMinimumSize(want);
    dlg->resize(want);
    dlg->setProperty("fitted", true);
}

class Sizer : public QObject {
public:
    Sizer(QObject* parent, int uiScale) : QObject(parent), m_scale(uiScale) {}
    void setScale(int uiScale) { m_scale = uiScale; }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::Show) {
            auto* dlg = qobject_cast<QDialog*>(watched);
            if (dlg && !dlg->property("fitted").toBool()) fit(dlg, LeastWidth, LeastHeight, m_scale);
        }
        return false;
    }
private:
    int m_scale;
};

inline Sizer* install(QApplication* app, int uiScale) {
    auto* sizer = new Sizer(app, uiScale);
    app->installEventFilter(sizer);
    return sizer;
}

}  // namespace appdialogs
