// SPDX-License-Identifier: MPL-2.0
// weles_welcome.hpp — Weles's welcome page, shown while no file is open: who you are (the git identity and the GitHub
// avatar), a year of contributions as the familiar grid of green squares, ways to start and the recent projects.
//
// The grid comes from the public contributions calendar of the GitHub account (github.com/users/<login>/contributions,
// no token needed); without a network, or without an account, it counts your own commits in the recent folders
// instead. Both are fetched with curl and git in the background and cached under ~/.cache/zoria/Weles.
#pragma once
#include "weles_home.hpp"
#include "apptheme.hpp"
#include <QtWidgets>
#include <functional>

namespace welcome {

// a row to click: a label on the left, a dimmer detail (a shortcut, a path) on the right
class Row : public QAbstractButton {
public:
    QString detail;
    QIcon glyph;
    apptheme::Theme theme;
    Row(const QString &label, const QString &detail, QWidget *parent = nullptr) : QAbstractButton(parent), detail(detail) {
        setText(label);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setAttribute(Qt::WA_Hover);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    QSize sizeHint() const override { return {240, fontMetrics().height() + 14}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hot = underMouse() || hasFocus();
        if (hot) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(apptheme::mix(theme.bg, theme.fg, theme.dark ? 0.07 : 0.05)));
            p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
        }
        auto r = rect().adjusted(10, 0, -10, 0);
        if (!glyph.isNull()) {
            glyph.paint(&p, QRect(r.left(), r.center().y() - 8, 16, 16));
            r.setLeft(r.left() + 24);
        }
        const int dw = detail.isEmpty() ? 0 : qMin(r.width() / 2, fontMetrics().horizontalAdvance(detail) + 12);
        p.setPen(QColor(hot ? theme.accent : theme.fg));
        p.drawText(r.adjusted(0, 0, -dw, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   fontMetrics().elidedText(text(), Qt::ElideRight, r.width() - dw));
        if (dw) {
            p.setPen(QColor(theme.fgDim));
            p.drawText(r, Qt::AlignVCenter | Qt::AlignRight, fontMetrics().elidedText(detail, Qt::ElideLeft, dw));
        }
    }
};

// the year of squares
class Grid : public QWidget {
public:
    QMap<QDate, int> counts, levels;   // levels 0..4, as GitHub gives them (or as the counts make them)
    apptheme::Theme theme;
    Grid() {
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    QDate first() const {   // the Sunday 52 weeks before this week's
        const QDate today = QDate::currentDate();
        return today.addDays(-(today.dayOfWeek() % 7) - 52 * 7);
    }
    int cell() const { return qBound(7, (width() - left()) / 53 - gap(), 13); }
    int gap() const { return 3; }
    int left() const { return fontMetrics().horizontalAdvance("Wed") + 8; }
    int top() const { return fontMetrics().height() + 6; }
    int rowsHeight() const { return top() + 7 * (cell() + gap()) + 2; }
    void resizeEvent(QResizeEvent *) override {
        if (height() != rowsHeight()) setFixedHeight(rowsHeight());
    }
    QSize sizeHint() const override { return {53 * 16 + 40, rowsHeight()}; }
    QSize minimumSizeHint() const override { return {300, top() + 7 * 10}; }
    QColor colour(int level) const {
        static const char *dark[] = {"#0e4429", "#006d32", "#26a641", "#39d353"};
        static const char *light[] = {"#9be9a8", "#40c463", "#30a14e", "#216e39"};
        if (level <= 0) return QColor(apptheme::mix(theme.bg, theme.fg, theme.dark ? 0.09 : 0.07));
        return QColor((theme.dark ? dark : light)[qMin(level, 4) - 1]);
    }
    QRect square(int week, int day) const {
        const int c = cell(), step = c + gap();
        const int span = 53 * step - gap();
        const int x0 = left() + qMax(0, (width() - left() - span) / 2);
        return {x0 + week * step, top() + day * step, c, c};
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QDate start = first(), today = QDate::currentDate();
        p.setPen(QColor(theme.fgDim));
        int lastMonth = -1;
        for (int w = 0; w < 53; ++w) {
            const QDate d = start.addDays(w * 7);
            if (d.month() != lastMonth && d.day() <= 7 && w < 52) {
                p.drawText(square(w, 0).left(), 0, 40, top() - 4, Qt::AlignLeft | Qt::AlignBottom,
                           QLocale(QLocale::English).monthName(d.month(), QLocale::ShortFormat));
                lastMonth = d.month();
            } else if (w == 0)
                lastMonth = d.month();
            for (int day = 0; day < 7; ++day) {
                const QDate date = start.addDays(w * 7 + day);
                if (date > today) break;
                p.setPen(Qt::NoPen);
                p.setBrush(colour(levels.value(date)));
                const auto r = QRectF(square(w, day));
                p.drawRoundedRect(r, 2.5, 2.5);
                if (date == today) {
                    p.setBrush(Qt::NoBrush);
                    p.setPen(QPen(QColor(theme.fgDim), 1));
                    p.drawRoundedRect(r.adjusted(-1.5, -1.5, 1.5, 1.5), 3.5, 3.5);
                }
            }
            p.setPen(QColor(theme.fgDim));
        }
        for (auto [day, name] : {std::pair{1, "Mon"}, {3, "Wed"}, {5, "Fri"}})
            p.drawText(QRect(0, square(0, day).top() - 3, left() - 6, cell() + 6), Qt::AlignRight | Qt::AlignVCenter, name);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        const QDate start = first();
        for (int w = 0; w < 53; ++w)
            for (int day = 0; day < 7; ++day)
                if (square(w, day).adjusted(-1, -1, 2, 2).contains(e->position().toPoint())) {
                    const QDate date = start.addDays(w * 7 + day);
                    if (date > QDate::currentDate()) return QToolTip::hideText();
                    const int n = counts.value(date);
                    QToolTip::showText(e->globalPosition().toPoint(),
                                       QString("%1 on %2").arg(n == 0 ? QString("No contributions")
                                                                      : QString("%1 contribution%2").arg(n).arg(n == 1 ? "" : "s"),
                                                               QLocale(QLocale::English).toString(date, "dddd, MMMM d")),
                                       this);
                    return;
                }
        QToolTip::hideText();
    }
};

// the round picture, or the initials on a disc while there is none
class Avatar : public QWidget {
public:
    QPixmap picture;
    QString initials;
    apptheme::Theme theme;
    Avatar() { setFixedSize(76, 76); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF r = QRectF(rect()).adjusted(2, 2, -2, -2);
        QPainterPath clip;
        clip.addEllipse(r);
        if (!picture.isNull()) {
            p.setClipPath(clip);
            p.drawPixmap(r.toRect(), picture.scaled(r.size().toSize() * devicePixelRatioF(), Qt::KeepAspectRatioByExpanding,
                                                    Qt::SmoothTransformation));
            p.setClipping(false);
        } else {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, QColor(theme.accent));
            g.setColorAt(1, QColor(apptheme::mix(theme.accent, theme.bg, 0.45)));
            p.setPen(Qt::NoPen);
            p.setBrush(g);
            p.drawEllipse(r);
            QFont f = font();
            f.setPixelSize(26);
            f.setWeight(QFont::DemiBold);
            p.setFont(f);
            p.setPen(QColor(theme.onAccent));
            p.drawText(r, Qt::AlignCenter, initials);
        }
        QColor ring(theme.fg);
        ring.setAlphaF(0.14f);
        p.setPen(QPen(ring, 1));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(r);
    }
};

} // namespace welcome

class Welcome : public QWidget {
public:
    struct Action {
        QString label, shortcut;
        std::function<void()> run;
    };
    struct Recent {
        QString name, path;
        bool folder;
        std::function<void()> open;
    };
    std::function<QList<Action>()> actions;
    std::function<QList<Recent>()> recent;
    std::function<void()> editLogin;
    QSettings *settings = nullptr;

private:
    apptheme::Theme theme;
    welcome::Avatar *avatar = new welcome::Avatar;
    welcome::Grid *grid = new welcome::Grid;
    QLabel *greeting = new QLabel, *who = new QLabel, *source = new QLabel, *stats = new QLabel, *gridTitle = new QLabel;
    QLabel *startTitle = new QLabel("Start"), *recentTitle = new QLabel("Recent"), *hint = new QLabel;
    QVBoxLayout *startList = new QVBoxLayout, *recentList = new QVBoxLayout;
    QFrame *card = new QFrame, *legend = new QFrame;
    QString name, email, login;
    bool loaded = false;
    int generation = 0, localGeneration = 0, total = -1;

    static QString cacheDir() {
        auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/" WELES_HOME "/Weles";
        QDir().mkpath(dir);
        return dir;
    }
    static QString git(const QStringList &args, const QString &dir = {}) {
        QProcess p;
        if (!dir.isEmpty()) p.setWorkingDirectory(dir);
        p.start("git", args);
        if (!p.waitForFinished(1500)) { p.kill(); p.waitForFinished(200); return {}; }
        return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    }
    static bool fresh(const QString &path, int hours) {
        QFileInfo info(path);
        return info.exists() && info.size() > 0 && info.lastModified().secsTo(QDateTime::currentDateTime()) < hours * 3600;
    }
    // runs curl in the background; `done(ok)` on the GUI thread
    void fetch(const QString &url, const QString &target, std::function<void(bool)> done) {
        auto p = new QProcess(this);
        const int gen = generation;
        connect(p, &QProcess::finished, this, [this, p, target, done, gen](int code, QProcess::ExitStatus status) {
            p->deleteLater();
            if (gen != generation) return;
            const bool ok = status == QProcess::NormalExit && code == 0 && QFileInfo(target + ".part").size() > 0;
            if (ok) { QFile::remove(target); QFile::rename(target + ".part", target); }
            else QFile::remove(target + ".part");
            done(ok);
        });
        connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) { p->deleteLater(); done(false); }
        });
        p->start("curl", {"-fsSL", "-m", "12", "-A", "Weles-editor", "-o", target + ".part", url});
    }

    void loadIdentity() {
        name = git({"config", "--get", "user.name"});
        email = git({"config", "--get", "user.email"});
        login = settings ? settings->value("welcome/login").toString() : QString();
        const bool detect = !settings || !settings->contains("welcome/login");
        if (detect && login.isEmpty()) login = git({"config", "--get", "github.user"});
        if (detect && login.isEmpty() && recent) {   // the owner of a github.com remote of a recent project
            static const QRegularExpression owner(R"(github\.com[:/]([A-Za-z0-9-]+)/)");
            for (const auto &r : recent()) {
                if (!r.folder) continue;
                auto m = owner.match(git({"remote", "get-url", "origin"}, r.path));
                if (m.hasMatch()) { login = m.captured(1); break; }
            }
        }
        static const QRegularExpression handle("^[A-Za-z0-9](?:[A-Za-z0-9-]{0,38})$");
        if (detect && login.isEmpty() && handle.match(name).hasMatch()) login = name;   // a name that is a handle, as a guess
        if (!handle.match(login).hasMatch()) login.clear();
        updateGreeting();
        updateWho();
    }
    void updateGreeting() {
        auto shown = settings ? settings->value("welcome/nickname").toString() : QString();
        if (shown.isEmpty()) shown = name.isEmpty() ? qEnvironmentVariable("USER") : name;
        QString initials;
        for (const auto &part : shown.split(QRegularExpression("[\\s._-]+"), Qt::SkipEmptyParts).mid(0, 2))
            initials += part[0].toUpper();
        avatar->initials = initials.isEmpty() ? "?" : initials;
        const int hour = QTime::currentTime().hour();
        greeting->setText(QString("%1, %2").arg(hour < 5 ? "Good night" : hour < 12 ? "Good morning" : hour < 18 ? "Good afternoon" : "Good evening",
                                               shown.isEmpty() ? "there" : shown));
        avatar->update();
    }
    void updateWho() {
        QStringList parts;
        if (!login.isEmpty()) parts << "<a href=\"login\" style=\"color:" + theme.fgDim + ";text-decoration:none\">@" + login.toHtmlEscaped() + "</a>";
        else parts << "<a href=\"login\" style=\"color:" + theme.accent + ";text-decoration:none\">Connect your GitHub username…</a>";
        if (total >= 0) parts << QString("%L1 contribution%2 in the last year").arg(total).arg(total == 1 ? "" : "s");
        who->setText(parts.join("  ·  "));
    }
    void loadAvatar() {
        const bool localOnly = settings && settings->value("welcome/localOnly", false).toBool();
        if (localOnly || login.isEmpty()) return;
        const auto file = cacheDir() + "/avatar-" + login + ".png";
        auto show = [this, file] {
            QPixmap pix(file);
            if (!pix.isNull()) { avatar->picture = pix; avatar->update(); }
        };
        show();
        if (!fresh(file, 24))
            fetch("https://github.com/" + login + ".png?size=200", file, [show](bool ok) { if (ok) show(); });
    }
    void loadGrid() {
        const bool localOnly = settings && settings->value("welcome/localOnly", false).toBool();
        if (localOnly || login.isEmpty()) return localGrid();
        const auto file = cacheDir() + "/contributions-" + login + ".html";
        if (fresh(file, 3)) { if (!parseGitHub(file)) localGrid(); return; }
        source->setText("Loading github.com/" + login + " …");
        fetch("https://github.com/users/" + login + "/contributions", file, [this, file](bool ok) {
            if (!(ok || QFileInfo::exists(file)) || !parseGitHub(file)) localGrid();
        });
    }
    bool parseGitHub(const QString &file) {
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly)) return false;
        const QString html = QString::fromUtf8(f.readAll());
        static const QRegularExpression td(R"re(<td[^>]*ContributionCalendar-day[^>]*>)re"),
            date(R"re(data-date="(\d{4}-\d\d-\d\d)")re"), level(R"re(data-level="(\d)")re"), id(R"re(\bid="([^"]+)")re"),
            tip(R"re(<tool-tip[^>]*\bfor="([^"]+)"[^>]*>([^<]*)</tool-tip>)re"), number(R"re((\d[\d,]*)\s+contribution)re");
        QHash<QString, int> tips;
        for (auto it = tip.globalMatch(html); it.hasNext();) {
            auto m = it.next();
            auto n = number.match(m.captured(2));
            tips.insert(m.captured(1), n.hasMatch() ? n.captured(1).remove(',').toInt() : 0);
        }
        QMap<QDate, int> counts, levels;
        for (auto it = td.globalMatch(html); it.hasNext();) {
            const auto tag = it.next().captured();
            const auto d = QDate::fromString(date.match(tag).captured(1), Qt::ISODate);
            if (!d.isValid()) continue;
            const int lv = level.match(tag).captured(1).toInt();
            levels.insert(d, lv);
            counts.insert(d, tips.value(id.match(tag).captured(1), lv));
        }
        if (levels.isEmpty()) return false;
        show(counts, levels, "github.com/" + login);
        return true;
    }
    // without GitHub: your commits of the last year in the recent folders that are git repositories
    void localGrid() {
        if (!recent) return;
        QStringList repos;
        for (const auto &r : recent())
            if (r.folder && QFileInfo::exists(r.path + "/.git") && !repos.contains(r.path)) repos << r.path;
        if (repos.isEmpty()) {
            show({}, {}, login.isEmpty() ? "Open a git project to see your commits" : "Could not reach GitHub");
            return;
        }
        const auto author = email.isEmpty() ? name : email;
        const int gen = ++localGeneration;
        auto counts = std::make_shared<QMap<QDate, int>>();
        auto left = std::make_shared<int>(repos.size());
        for (const auto &repo : repos) {
            auto p = new QProcess(this);
            p->setWorkingDirectory(repo);
            connect(p, &QProcess::finished, this, [=] {
                p->deleteLater();
                if (gen != localGeneration) return;
                for (const auto &line : QString::fromUtf8(p->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts))
                    if (auto d = QDate::fromString(line.trimmed(), Qt::ISODate); d.isValid()) (*counts)[d]++;
                if (--*left > 0) return;
                QList<int> values = counts->values();
                std::sort(values.begin(), values.end());
                auto quantile = [&](double q) { return values.isEmpty() ? 1 : values[qMin(int(values.size()) - 1, int(q * values.size()))]; };
                QMap<QDate, int> levels;
                for (auto it = counts->cbegin(); it != counts->cend(); ++it)
                    levels[it.key()] = it.value() >= quantile(0.9) ? 4 : it.value() >= quantile(0.65) ? 3 : it.value() >= quantile(0.35) ? 2 : 1;
                show(*counts, levels, QString("Local commits · %1 repositor%2").arg(repos.size()).arg(repos.size() == 1 ? "y" : "ies"));
            });
            QStringList args{"log", "--all", "--since=1 year ago", "--format=%ad", "--date=short"};
            if (!author.isEmpty()) args << "--author=" + author;
            p->start("git", args);
        }
    }
    void show(const QMap<QDate, int> &counts, const QMap<QDate, int> &levels, const QString &from) {
        grid->counts = counts;
        grid->levels = levels;
        grid->update();
        source->setText(from);
        total = 0;
        int longest = 0, run = 0, currentRun = 0;
        QMap<int, int> weekdays;
        const QDate today = QDate::currentDate(), start = today.addDays(-364);
        for (QDate d = start; d <= today; d = d.addDays(1)) {
            const int n = counts.value(d);
            total += n;
            weekdays[d.dayOfWeek()] += n;
            run = n > 0 ? run + 1 : 0;
            longest = qMax(longest, run);
        }
        for (QDate d = today; counts.value(d) > 0 || (d == today && counts.value(d.addDays(-1)) > 0); d = d.addDays(-1))
            if (counts.value(d) > 0) ++currentRun;
        int busiest = 1;
        for (auto it = weekdays.cbegin(); it != weekdays.cend(); ++it)
            if (it.value() > weekdays.value(busiest)) busiest = it.key();
        QStringList parts{QString("Longest streak <b>%1</b> day%2").arg(longest).arg(longest == 1 ? "" : "s"),
                          QString("Current streak <b>%1</b>").arg(currentRun)};
        if (total) parts << "Busiest on <b>" + QLocale(QLocale::English).dayName(busiest) + "s</b>";
        stats->setText(parts.join("   ·   "));
        updateWho();
    }
    void fill() {
        auto clear = [](QVBoxLayout *l) {
            while (auto item = l->takeAt(0)) { delete item->widget(); delete item; }
        };
        clear(startList);
        clear(recentList);
        if (actions)
            for (const auto &a : actions()) {
                auto row = new welcome::Row(a.label, a.shortcut);
                row->theme = theme;
                row->setFont(font());
                connect(row, &QAbstractButton::clicked, this, a.run);
                startList->addWidget(row);
            }
        startList->addStretch();
        int n = 0;
        if (recent)
            for (const auto &r : recent()) {
                if (n++ >= 8) break;
                auto home = QDir::homePath();
                auto where = QFileInfo(r.path).absolutePath();
                if (where.startsWith(home)) where = "~" + where.mid(home.size());
                auto row = new welcome::Row(r.name, where);
                row->theme = theme;
                row->glyph = glyph(r.folder);
                connect(row, &QAbstractButton::clicked, this, r.open);
                recentList->addWidget(row);
            }
        if (n == 0) {
            auto none = new QLabel("Nothing opened yet. Open a folder to begin.");
            none->setObjectName("welcomeDim");
            recentList->addWidget(none);
        }
        recentList->addStretch();
    }
    QIcon glyph(bool folder) const {
        const auto path = folder ? "M3 7V18H21V8H12L10 5H3Z" : "M6 3H14L19 8V21H6Z M14 3V8H19";
        QByteArray svg = QString(R"(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 24 24"><path d="%1" stroke="%2" fill="none" stroke-width="1.6" stroke-linejoin="round"/></svg>)")
                             .arg(path, folder ? theme.accent : theme.fgDim).toUtf8();
        QPixmap pix;
        pix.loadFromData(svg, "SVG");
        return QIcon(pix);
    }
    void paintLegend() {
        auto l = legend->layout();
        while (auto item = l->takeAt(0)) { delete item->widget(); delete item; }
        auto less = new QLabel("Less");
        less->setObjectName("welcomeDim");
        l->addWidget(less);
        for (int i = 0; i <= 4; ++i) {
            auto sq = new QLabel;
            sq->setFixedSize(11, 11);
            sq->setStyleSheet(QString("background:%1;border-radius:2px;").arg(grid->colour(i).name()));
            l->addWidget(sq);
        }
        auto more = new QLabel("More");
        more->setObjectName("welcomeDim");
        l->addWidget(more);
    }

public:
    ~Welcome() override {
        // A child process may emit finished while QWidget tears down the calendar.
        for (auto p : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly)) {
            p->disconnect(this);
            if (p->state() != QProcess::NotRunning) {
                p->kill();
                p->waitForFinished(1000);
            }
        }
    }
    Welcome() {
        setObjectName("welcome");
        setAttribute(Qt::WA_StyledBackground);
        auto scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setObjectName("welcomeScroll");
        auto outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->addWidget(scroll);
        auto page = new QWidget;
        page->setObjectName("welcomePage");
        scroll->setWidget(page);
        auto center = new QHBoxLayout(page);
        center->setContentsMargins(32, 40, 32, 32);
        auto column = new QWidget;
        column->setMaximumWidth(940);
        center->addStretch();
        center->addWidget(column, 100);
        center->addStretch();
        auto v = new QVBoxLayout(column);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(22);

        auto head = new QHBoxLayout;
        head->setSpacing(18);
        head->addWidget(avatar);
        auto names = new QVBoxLayout;
        names->setSpacing(4);
        names->addStretch();
        greeting->setObjectName("welcomeGreeting");
        who->setObjectName("welcomeWho");
        who->setTextFormat(Qt::RichText);
        who->setOpenExternalLinks(false);
        connect(who, &QLabel::linkActivated, this, [this] { if (editLogin) editLogin(); });
        greeting->setTextFormat(Qt::PlainText);
        greeting->setWordWrap(true);
        names->addWidget(greeting);
        names->addWidget(who);
        names->addStretch();
        head->addLayout(names, 1);
        v->addLayout(head);

        card->setObjectName("welcomeCard");
        auto c = new QVBoxLayout(card);
        c->setContentsMargins(20, 16, 20, 14);
        c->setSpacing(12);
        auto top = new QHBoxLayout;
        gridTitle->setText("Contributions");
        gridTitle->setObjectName("welcomeSection");
        source->setObjectName("welcomeDim");
        top->addWidget(gridTitle);
        top->addStretch();
        top->addWidget(source);
        c->addLayout(top);
        c->addWidget(grid);
        auto bottom = new QHBoxLayout;
        stats->setObjectName("welcomeDim");
        stats->setTextFormat(Qt::RichText);
        bottom->addWidget(stats);
        bottom->addStretch();
        auto legendRow = new QHBoxLayout(legend);
        legendRow->setContentsMargins(0, 0, 0, 0);
        legendRow->setSpacing(3);
        bottom->addWidget(legend);
        c->addLayout(bottom);
        v->addWidget(card);

        auto columns = new QHBoxLayout;
        columns->setSpacing(28);
        for (auto [title, list] : {std::pair{startTitle, startList}, {recentTitle, recentList}}) {
            auto box = new QVBoxLayout;
            box->setSpacing(2);
            title->setObjectName("welcomeSection");
            box->addWidget(title);
            box->addSpacing(6);
            box->addLayout(list);
            list->setSpacing(1);
            columns->addLayout(box, 1);
        }
        v->addLayout(columns);
        hint->setObjectName("welcomeDim");
        hint->setAlignment(Qt::AlignCenter);
        hint->setText("Ctrl+Shift+P  all commands   ·   Ctrl+P  go to file   ·   Ctrl+,  settings");
        v->addSpacing(8);
        v->addWidget(hint);
        v->addStretch();
    }
    void setTheme(const apptheme::Theme &t) {
        theme = t;
        avatar->theme = grid->theme = t;
        avatar->update();
        grid->update();
        paintLegend();
        updateWho();
        if (loaded) fill();
    }
    QString greetingText() const { return greeting->text(); }
    int contributions() const { return total; }
    QString gridSource() const { return source->text(); }
    QString streakText() const { return QTextDocumentFragment::fromHtml(stats->text()).toPlainText(); }
    const welcome::Grid &calendar() const { return *grid; }
    void setNickname(const QString &value) {
        if (settings) settings->setValue("welcome/nickname",value.simplified());
        updateGreeting();
    }
    void setLogin(const QString &value) {
        if (settings) settings->setValue("welcome/login", value.trimmed());
        loaded = false;
        avatar->picture = {};
        refresh();
    }
    QString currentLogin() const { return login; }
    // fills the page; the network and git work happens once (and again on setLogin)
    void refresh() {
        fill();
        if (loaded) return;
        loaded = true;
        ++generation;
        ++localGeneration;
        total = -1;
        loadIdentity();
        loadAvatar();
        loadGrid();
    }
};
