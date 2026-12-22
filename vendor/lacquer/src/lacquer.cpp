// lacquer.cpp — LACQUER, a music player (SHELLAC until 2026-12-19). The
// A program of its own (it began inside the ReviSH desktop shell and still wears that shell's look when it runs in
// one): a library by genre, artist and album read from the tags,
// playlists and automatic playlists, ratings and play counts, a queue, and a ten-band equaliser with profiles
// (core.hpp), played by libmpv and reachable from the desktop's media keys (play.hpp), in a window with a
// normal application menu and the shell's look (ui.hpp).
//
//   lacquer [FILE...]                        the window; files given are played
//   lacquer --shot FILE.png [DIR...]         the window drawn into a picture (for a look, and the tests), then gone
//   lacquer --shot-now FILE.png [DIR...]     the same, with "now playing" over the whole window
//   lacquer --shot-as WHAT FILE.png [DIR...] the same, showing WHAT: albums or artists (:NAME, that one in the middle), songs,
//                                            find:TEXT (what a search lays out), album:NAME (its head over its songs), web (the page of
//                                            the web; with LACQUER_YTDLP it may search: web:QUERY), now:PICTURE or bar:PICTURE
//                                            (one of the pictures of the sound: bars mirror scope curve waterfall horizon binary; large also: field)
//   lacquer --cables-check [DIR...]          the library among its cords, clicked and typed at, as JSON (for the tests)
//   lacquer --web search QUERY | save URL DIR [FORMAT] | list URL DIR [FORMAT]   yt-dlp asked as the window asks it (for the tests)
//   lacquer --play-check FILE [PROFILE]      plays a moment and says what happened, as JSON (for the tests)
//   lacquer --stream-check URL               plays a station until sound comes (20 s at most): playing, codec, level
//   lacquer --gapless-check FILE FILE        plays the first to its end and says how the second began
//   lacquer --seek-check FILE                skips and clicks through a song and says where it was each time
//   lacquer --station list | add NAME URL | remove URL
//   lacquer --feed-parse FILE.xml URL        what a podcast feed holds (no network: the file is read)
//   lacquer --retag FILE KEY=VALUE...        writes tags (title, artist, album_artist, album, genre, track, disc, date)
// A second start hands its files to the one that runs (over MPRIS) and ends.
//
//   lacquer --scan DIR...                    read the library; prints how much there is
//   lacquer --tracks DIR...                  every track as JSON
//   lacquer --eq list | af NAME | use NAME | save NAME G31 G62 G125 G250 G500 G1k G2k G4k G8k G16k | forget NAME
//   lacquer --rate FILE 0..5 | --played FILE | --stats FILE
//   lacquer --playlist list | show NAME | add NAME FILE... | remove NAME
//   lacquer --auto list | show NAME DIR...
//   lacquer --debug-theme [mix A B,T | rgba C ALPHA] | --debug-tags FILE...      (for the tests)
#include "theme.hpp"
#include "ui.hpp"
#include "icon.gen.hpp"       // made by build.sh from packaging/lacquer.svg

#include <QDBusConnectionInterface>

extern "C" {
#include <libavutil/log.h>
}

#include <cstdio>

static void put(const QJsonDocument& d) { printf("%s\n", d.toJson(QJsonDocument::Indented).constData()); }
static void put(const QJsonObject& o) { put(QJsonDocument(o)); }
static void put(const QJsonArray& a) { put(QJsonDocument(a)); }
static int fail(const QString& why) { fprintf(stderr, "lacquer: %s\n", qPrintable(why)); return 1; }
static QJsonObject shown(const music::Track& t) { QJsonObject o = t.json(); o.remove("m"); return o; }

// (for the pictures and the checks) the second song of the library, with the whole of it as the queue
static void playSecond(music::Engine& engine) {
    QStringList all;
    for (auto& t : engine.library) if (!music::Engine::isStream(t.path)) all << t.path;
    if (all.size() > 1) engine.play(all, 1);
}

static int usage() {
    fprintf(stderr, "usage: lacquer --scan DIR... | --tracks DIR... | --eq list|af NAME|use NAME|save NAME G×10|forget NAME\n"
                    "       | --rate FILE N | --played FILE | --stats FILE | --playlist list|show NAME|add NAME FILE...|remove NAME\n"
                    "       | --auto list|show NAME DIR...\n");
    return 2;
}

// the window (or its picture, or a moment of playing): everything that needs the toolkit
static int gui(int argc, char** argv, QStringList args) {
    QApplication app(argc, argv);
    app.setApplicationName("lacquer");
    // its icon: the installed one (the desktop's icon theme may restyle it), else the one built into the program
    QIcon icon = QIcon::fromTheme("lacquer");
    if (icon.isNull()) { QPixmap pm; if (pm.loadFromData(QByteArray(LACQUER_ICON_SVG), "SVG")) icon = QIcon(pm); }
    app.setWindowIcon(icon);
    app.setDesktopFileName("lacquer");
    const QString mode = !args.isEmpty() && args[0].startsWith("--") ? args.takeFirst() : QString();
    if (mode.isEmpty()) {                                           // one LACQUER: a second start hands over its files and ends
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered("org.mpris.MediaPlayer2.lacquer")) {
            for (const QString& a : args)
                bus.call(QDBusMessage::createMethodCall("org.mpris.MediaPlayer2.lacquer", "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", "OpenUri")
                         << QUrl::fromLocalFile(QFileInfo(a).absoluteFilePath()).toString());
            bus.call(QDBusMessage::createMethodCall("org.mpris.MediaPlayer2.lacquer", "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2", "Raise"));
            return 0;
        }
    }
    music::Engine engine;
    if (!engine.start()) return fail(engine.error);
    if (mode == "--play-check") {                                   // a moment of real playing, into whatever LACQUER_AO says
        if (args.isEmpty()) return usage();
        const QString file = music::Engine::isStream(args[0]) ? args[0] : QFileInfo(args[0]).absoluteFilePath();   // a file, or a web page's ytdl://
        if (args.size() > 1) engine.useProfile(args[1]);
        if (!music::Engine::isStream(file)) engine.library = {music::readTags(file)};
        engine.play({file}, 0);
        double peak = 0;
        QTimer watch;
        QObject::connect(&watch, &QTimer::timeout, &app, [&] { peak = std::max({peak, engine.level[0], engine.level[1]}); });
        watch.start(30);
        QTimer::singleShot(1500, &app, [&] {
            char* af = mpv_get_property_string(engine.mpv, "af");
            put(QJsonObject{{"playing", engine.playing()}, {"position", engine.position}, {"length", engine.length}, {"level", peak},
                            {"plays", engine.stats.plays(file)}, {"af", QString::fromUtf8(af ? af : "")}, {"profile", engine.eq.current},
                            {"opened", engine.opened}, {"error", engine.error}});
            mpv_free(af);
            app.quit();
        });
        return app.exec();
    }
    if (mode == "--viz-check") {                                    // the pictures' second reading: what it hears at the place mpv is at
        if (args.isEmpty()) return usage();
        const QString file = QFileInfo(args[0]).absoluteFilePath();
        const double jump = args.size() > 1 ? args[1].toDouble() : 0;
        engine.library = {music::readTags(file)};
        engine.play({file}, 0);
        music::Tap tap;
        QJsonArray seen;
        auto look = [&](const QString& when) {
            std::vector<float> s(2048);
            bool got = tap.samples(engine.position, 2048, s.data());
            float b[48];
            music::Tap::bands(s.data(), 2048, 48, b);
            int top = int(std::max_element(b, b + 48) - b);
            double rms = 0;
            for (float v : s) rms += double(v) * v;
            seen.append(QJsonObject{{"when", when}, {"got", got}, {"place", engine.position}, {"band", top}, {"level", b[top]},
                                    {"hz", 40 * std::pow(400.0, (top + 0.5) / 48)}, {"rms", std::sqrt(rms / 2048)}});
        };
        QTimer::singleShot(300, &app, [&] { tap.open(file, false); });
        QTimer::singleShot(900, &app, [&] { tap.samples(engine.position, 2048, std::vector<float>(2048).data()); });
        QTimer::singleShot(1400, &app, [&] { look("playing"); if (jump > 0) engine.seek(jump); });
        QTimer::singleShot(2000, &app, [&] { tap.samples(engine.position, 2048, std::vector<float>(2048).data()); });
        QTimer::singleShot(2600, &app, [&] { look("after the seek"); put(QJsonObject{{"seen", seen}}); app.quit(); });
        return app.exec();
    }
    if (mode == "--stream-check") {                                 // a station heard for real: does it play, and what does it send
        if (args.isEmpty() || !music::streamAddress(args[0])) return usage();
        const QString url = args[0];
        engine.play({url}, 0);
        double peak = 0;
        int waited = 0;
        QTimer watch;
        QObject::connect(&watch, &QTimer::timeout, &app, [&] {
            peak = std::max({peak, engine.level[0], engine.level[1]});
            waited += 100;
            if ((engine.position < 2.0 || peak <= 0) && waited < 20000) return;
            char* codec = mpv_get_property_string(engine.mpv, "audio-codec-name");
            char* rate = mpv_get_property_string(engine.mpv, "audio-params/samplerate");
            put(QJsonObject{{"url", url}, {"playing", engine.playing()}, {"position", engine.position}, {"level", peak},
                            {"codec", QString::fromUtf8(codec ? codec : "")}, {"samplerate", QString::fromUtf8(rate ? rate : "")}});
            mpv_free(codec);
            mpv_free(rate);
            app.quit();
        });
        watch.start(100);
        return app.exec();
    }
    if (mode == "--gapless-check") {                                // the second song begins as the first ends: mpv is never idle between
        if (args.size() != 2) return usage();
        QStringList files = {QFileInfo(args[0]).absoluteFilePath(), QFileInfo(args[1]).absoluteFilePath()};
        engine.library = {music::readTags(files[0]), music::readTags(files[1])};
        engine.sessionFile = music::stateDir() + "/check-session.json";
        engine.play(files, 0);
        bool wentIdle = false, started = false;
        int changes = 0;
        engine.trackChanged.push_back([&] { changes++; });
        QTimer watch;
        QObject::connect(&watch, &QTimer::timeout, &app, [&] {
            if (!engine.idle) started = true;
            if (started && engine.idle && engine.at == 0) wentIdle = true;
            if (engine.at == 1 && engine.position > 0.3) {
                engine.saveSession();
                put(QJsonObject{{"second", engine.at == 1}, {"idleBetween", wentIdle}, {"firstCounted", engine.stats.plays(files[0])}, {"position", engine.position},
                                {"changes", changes}, {"session", music::readObject(engine.sessionFile)}});
                app.quit();
            }
        });
        watch.start(20);
        QTimer::singleShot(20000, &app, [&] { put(QJsonObject{{"second", false}, {"timeout", true}}); app.quit(); });
        return app.exec();
    }
    if (mode == "--seek-check") {                                   // five seconds on, back, and a click on the bar: where the song is after each
        if (args.isEmpty()) return usage();
        const QString file = QFileInfo(args[0]).absoluteFilePath();
        music::Window w(&engine);
        w.open({file}, true);
        QJsonObject got;
        QTimer::singleShot(700, &app, [&] { w.skip(5); });
        QTimer::singleShot(1500, &app, [&] { got["forward"] = engine.position; w.skip(-5); });
        QTimer::singleShot(2300, &app, [&] { got["back"] = engine.position; w.skip(-5); w.skip(-5); });
        QTimer::singleShot(3000, &app, [&] { got["start"] = engine.position; w.seek->jump(0.75); });
        QTimer::singleShot(3800, &app, [&] { got["click"] = engine.position; w.skip(500); });
        QTimer::singleShot(4500, &app, [&] { got["end"] = engine.position; got["length"] = engine.length; got["still"] = !engine.idle; put(got); app.quit(); });
        return app.exec();
    }
    if (mode == "--now-check") {                                    // "now playing" put up and away again: where the controls are each time
        music::Window w(&engine);
        if (!args.isEmpty()) { w.cfg["folders"] = QJsonArray::fromStringList(args); w.rescan(); }
        w.show();
        QTimer::singleShot(400, &app, [&] { playSecond(engine); });
        QJsonObject out;
        auto where = [&](const char* key) {
            w.refreshBar();
            QCoreApplication::processEvents();
            out[key] = QJsonObject{{"bar", w.bar->isVisible()}, {"seekInBar", w.seekBox->parentWidget() == w.bar}, {"buttonsInBar", w.transportBox->parentWidget() == w.bar},
                                   {"seekShown", w.seekBox->isVisible()}, {"buttonsShown", w.transportBox->isVisible()}, {"rows", w.upNext->count()},
                                   {"head", w.nextHead->text()}, {"first", w.upNext->count() ? w.upNext->item(0)->text() : QString()}, {"panel", w.queuePanel->isVisible()}, {"next", w.stage->next}, {"wave", !w.seek->shape.isEmpty()},
                                   {"title", w.stage->now}, {"by", w.stage->by}, {"meta", w.stage->meta}};
        };
        int guessing = 0;
        for (const QLabel* l : w.foreignText()) guessing += l->textFormat() != Qt::PlainText;
        out["guessing"] = guessing;                                 // labels that would read a song's title as markup
        QTimer::singleShot(1200, &app, [&] { where("library"); w.showNow(true); });
        QTimer::singleShot(1700, &app, [&] { where("now"); w.showNow(false); });
        QTimer::singleShot(2200, &app, [&] { where("back"); w.showNow(true); });
        QTimer::singleShot(2700, &app, [&] { where("again"); put(out); app.quit(); });
        return app.exec();
    }
    if (mode == "--cables-check") {                                 // the library among its cords, clicked and typed at as a person would
        music::Window w(&engine);
        if (!args.isEmpty()) { w.cfg["folders"] = QJsonArray::fromStringList(args); w.rescan(); }
        w.show();
        QJsonObject out;
        auto say = [&](const char* key) {
            const auto& c = *w.cables;
            QJsonArray near;
            for (auto& k : c.cords) if (k.p == 0) near.append(QJsonObject{{"album", c.albums[size_t(c.nodes[size_t(k.q)].album)].name}, {"why", k.link.why}});
            out[key] = QJsonObject{{"middle", c.middle() < 0 ? QString() : c.albums[size_t(c.middle())].name}, {"near", near}, {"shown", int(c.nodes.size())}, {"cords", w.patched()},
                                   {"songs", w.tracks->topLevelItemCount()}, {"head", w.albumHead->isVisible() ? w.headTitle->text() : QString()}, {"note", c.note},
                                   {"back", w.backBtn->isVisible()}, {"queue", engine.queue.size()}, {"playing", engine.current() ? engine.current()->title : QString()}};
        };
        auto click = [&](int node) {
            const QPointF at = w.cables->nodes[size_t(node)].at - QPointF(4, 4);
            for (auto t : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                QMouseEvent ev(t, at, w.cables->mapToGlobal(at), t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(w.cables, &ev);
            }
        };
        auto key = [&](QWidget* on, int k, Qt::KeyboardModifiers m = Qt::NoModifier) { QKeyEvent ev(QEvent::KeyPress, k, m); QApplication::sendEvent(on, &ev); };
        auto titles = [&] { QJsonArray a; for (int i = 0; i < std::min(4, w.upNext->count()); i++) a.append(w.upNext->item(i)->text()); return a; };
        QTimer::singleShot(300, &app, [&] { say("start"); if (w.cables->nodes.size() > 1) click(1); });
        QTimer::singleShot(900, &app, [&] { say("clicked"); click(0); });
        QTimer::singleShot(1200, &app, [&] { say("opened"); key(w.tracks, Qt::Key_Escape); });
        QTimer::singleShot(1500, &app, [&] { say("closed"); w.search->setText("zzzz"); say("nothing"); w.search->clear(); say("cleared"); key(w.cables, Qt::Key_Right); say("right"); w.playOrStart(); });
        QTimer::singleShot(2000, &app, [&] { say("played"); w.showNow(true); });
        QTimer::singleShot(2300, &app, [&] {
            out["next"] = titles();
            w.upNext->moved(1, -1);
            QCoreApplication::processEvents();
            out["earlier"] = titles();
            w.upNext->setCurrentRow(0);
            w.upNext->setFocus();
            key(w.upNext, Qt::Key_Down, Qt::AltModifier);
            out["later"] = titles();
            w.upNext->setCurrentRow(0);
            key(w.upNext, Qt::Key_Delete);
            QCoreApplication::processEvents();
            out["taken"] = titles();
            const int picture = w.stage->mode;
            for (QWidget* on : {static_cast<QWidget*>(w.stage), w.upNext->viewport()}) {
                QWheelEvent ev(QPointF(60, 60), on->mapToGlobal(QPointF(60, 60)), QPoint(), QPoint(0, -1200), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                QApplication::sendEvent(on, &ev);
            }
            out["wheelKeepsPicture"] = w.stage->mode == picture;
            QElapsedTimer t;
            QImage to(w.size(), QImage::Format_ARGB32_Premultiplied);
            t.start();
            for (int i = 0; i < 20; i++) { w.stage->step(); w.stage->render(&to, QPoint(), QRegion(), QWidget::DrawWindowBackground); }
            out["fieldMs"] = double(t.elapsed()) / 20;
            t.start();
            for (int i = 0; i < 20; i++) w.cables->render(&to, QPoint(), QRegion(), QWidget::DrawWindowBackground);
            out["cordsMs"] = double(t.elapsed()) / 20;
            put(out);
            app.quit();
        });
        return app.exec();
    }
    if (mode == "--web") {
        // yt-dlp asked with the window's own questions: a search's (or a link's) answer as JSON, or a save's files
        if (args.size() < 2) return usage();
        const QString what = args.takeFirst(), target = args.takeFirst();
        if (music::ytdlp().isEmpty()) { fprintf(stderr, "lacquer: yt-dlp is not installed\n"); return 1; }
        QProcess p;
        if (what == "search") p.start(music::ytdlp(), music::searchArgs(target));
        else if ((what == "save" || what == "list") && !args.isEmpty()) {
            const QString dir = args.takeFirst();
            p.start(music::ytdlp(), music::saveArgs(target, dir, args.isEmpty() ? QString("opus") : args.first(), what == "list"));
        } else return usage();
        if (!p.waitForFinished(600000)) return 1;
        if (what == "search") {
            music::WebItem whole;
            QJsonArray found;
            for (auto& w : music::parseWeb(p.readAllStandardOutput(), &whole))
                found.append(QJsonObject{{"url", w.url}, {"title", w.title}, {"by", w.by}, {"site", w.site}, {"length", w.length}, {"thumb", w.thumb},
                                         {"stream", music::webTrack(w).path}});
            put(QJsonObject{{"found", found}, {"playlist", whole.list}, {"title", whole.title}, {"count", whole.count}});
        } else {
            QJsonArray files;
            for (const QString& l : QString::fromUtf8(p.readAllStandardOutput()).split('\n'))
                if (QFileInfo(l.trimmed()).isAbsolute()) files.append(l.trimmed());
            put(QJsonObject{{"files", files}, {"code", p.exitCode()}});
        }
        return 0;
    }
    if (mode == "--shot" || mode == "--shot-now" || mode == "--shot-as") {
        const QString as = mode == "--shot-as" && !args.isEmpty() ? args.takeFirst() : QString();
        if (args.isEmpty()) return usage();
        const QString out = args.takeFirst();
        music::Window w(&engine);
        if (mode == "--shot-now") QTimer::singleShot(900, &app, [&] { w.showNow(true); });
        if (as.startsWith("now:") || as.startsWith("bar:")) {
            if (as.startsWith("now:")) w.stage->setMode(music::visualIndex(as.mid(4)));
            else w.setVisual(music::visualIndex(as.mid(4)), false);
            if (as.startsWith("now:")) QTimer::singleShot(900, &app, [&] { w.showNow(true); });
        }
        if (as.startsWith("album:")) QTimer::singleShot(700, &app, [&] {
            for (int i = 0; i < w.sources->count(); i++) if (w.sources->item(i)->data(Qt::UserRole).toString() == "albums") w.sources->setCurrentRow(i);
            for (const music::Album& a : w.cables->albums) if (a.name == as.mid(6)) { w.openAlbum(a.key); break; }
        });
        for (const char* of : {"albums", "artists", "songs"}) if (as == of || as.startsWith(QString(of) + ":")) QTimer::singleShot(700, &app, [&, of] {
            for (int i = 0; i < w.sources->count(); i++) if (w.sources->item(i)->data(Qt::UserRole).toString() == (of == QString("songs") ? QString("library") : QString(of))) w.sources->setCurrentRow(i);
            const QString name = as.section(':', 1);
            for (size_t i = 0; i < w.cables->albums.size(); i++) if (!name.isEmpty() && w.cables->albums[i].name == name) w.cables->go(int(i), false);
        });
        if (as.startsWith("find:")) QTimer::singleShot(700, &app, [&] { w.search->setText(as.mid(5)); });
        if (as.startsWith("web")) QTimer::singleShot(600, &app, [&] {
            for (int i = 0; i < w.sources->count(); i++) if (w.sources->item(i)->data(Qt::UserRole).toString() == "web") w.sources->setCurrentRow(i);
            if (as.startsWith("web:")) { w.webQuery->setText(as.mid(4)); w.webSearch(); }
        });
        if (!args.isEmpty()) { w.cfg["folders"] = QJsonArray::fromStringList(args); w.rescan(); }
        if (const QStringList size = qEnvironmentVariable("LACQUER_SHOT_SIZE").split('x'); size.size() == 2) w.resize(size[0].toInt(), size[1].toInt());
        w.show();
        QTimer::singleShot(400, &app, [&] { playSecond(engine); });
        QTimer::singleShot(as.startsWith("web:") ? 3000 : 1600, &app, [&] { w.grab().save(out); app.quit(); });
        return app.exec();
    }
    music::Mpris mpris(&engine);
    music::Window w(&engine);
    mpris.raise = [&w] { w.show(); w.raise(); w.activateWindow(); };
    mpris.openUri = [&w](const QString& path) { w.open({path}, true); };
    QObject::connect(&app, &QApplication::aboutToQuit, &app, [&] { w.saveCfg(); engine.saveSession(); });
    mpris.start();                                                  // without a session bus the player still plays
    w.show();
    if (!args.isEmpty()) {
        QStringList files;
        for (const QString& a : args) files << QFileInfo(a).absoluteFilePath();
        w.open(files, true);
    }
    return app.exec();
}

// LACQUER was SHELLAC until 2026-12-19 (its files under "shellac"), and "revish-music" while it lived inside ReviSH:
// they move over once, whole, and only when nothing is under the new name yet (nothing is ever merged or overwritten).
static void migrate() {
    using namespace music;
    const std::pair<QString, QString> homes[] = {
        {envDir("XDG_CACHE_HOME", QDir::homePath() + "/.cache"), "cache"}, {envDir("XDG_STATE_HOME", QDir::homePath() + "/.local/state"), "state"},
        {envDir("XDG_DATA_HOME", QDir::homePath() + "/.local/share"), "data"}, {configHome(), "config"}};
    for (auto& [base, kind] : homes) {
        Q_UNUSED(kind);
        const QString now = base + "/lacquer";
        for (const char* old : {"/shellac", "/revish-music"})
            if (QFileInfo(base + old).isDir() && !QFileInfo::exists(now)) QDir().rename(base + old, now);
    }
    // what it remembers sat in a session's private folder as well, a second set beside the user's own: they become one.
    // The private one is kept aside, and a link stands in its place, so that an older LACQUER finds the same set.
    const QString own = envDir("XDG_STATE_HOME", QDir::homePath() + "/.local/state") + "/lacquer", all = stateDir();
    if (const QFileInfo was(own); own != all && was.isDir() && !was.isSymLink() && was.canonicalFilePath() != QFileInfo(all).canonicalFilePath()) {
        QString aside = own + ".before-one-set";
        for (int i = 2; QFileInfo::exists(aside); i++) aside = own + QString(".before-one-set-%1").arg(i);
        if (mergeState(own, all) && QDir().rename(own, aside)) QFile::link(all, own);
    }
    // its settings also sat inside a ReviSH session's private folder (under either name): they come out to the user's own
    QString session = envDir("XDG_CONFIG_HOME", QDir::homePath() + "/.config");
    if (session != configHome() && !QFileInfo::exists(configDir())) {
        QDir().mkpath(configHome());
        for (const char* name : {"/lacquer", "/shellac", "/revish-music"})
            if (QFileInfo(session + name).isDir() && !QFileInfo::exists(configDir())) {
                if (!QDir().rename(session + name, configDir())) {            // another file system: copied, the old one left where it is
                    QDir().mkpath(configDir());
                    for (const QString& f : QDir(session + name).entryList(QDir::Files)) QFile::copy(session + name + "/" + f, configDir() + "/" + f);
                }
            }
    }
}

int main(int argc, char** argv) {
    migrate();
    QStringList first;
    for (int i = 1; i < argc; i++) first << QString::fromLocal8Bit(argv[i]);
    av_log_set_level(AV_LOG_QUIET);
    static const QStringList terminal = {"--scan", "--tracks", "--eq", "--rate", "--played", "--stats", "--playlist", "--auto", "--debug-theme", "--debug-tags", "--help",
                                         "--station", "--feed-parse", "--retag", "--icon", "--covered"};
    if (first.isEmpty() || !terminal.contains(first[0])) return gui(argc, argv, first);
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments().mid(1);
    const QString cmd = args.takeFirst();

    if (cmd == "--debug-theme") {                                   // the apps' look (theme.hpp), for the tests
        if (args.size() == 3 && args[0] == "mix") printf("%s\n", qPrintable(apptheme::mix(args[1], args[2].section(',', 0, 0), args[2].section(',', 1).toDouble())));
        else if (args.size() == 3 && args[0] == "rgba") printf("%s\n", qPrintable(apptheme::rgba(args[1], args[2].toDouble())));
        else printf("%s\n", QJsonDocument(apptheme::json(apptheme::load())).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (cmd == "--icon") { fputs(LACQUER_ICON_SVG, stdout); return 0; }     // the icon it carries, as SVG
    if (cmd == "--debug-tags") {
        std::vector<music::Track> ts;
        for (const QString& f : args) ts.push_back(music::readTags(f));
        music::groupCompilations(ts);
        QJsonArray out;
        for (auto& t : ts) out.append(shown(t));
        put(out);
        return 0;
    }
    if (cmd == "--covered") {                                       // is FOLDER already read with ROOTS? (adding a folder again)
        if (args.size() < 2) return usage();
        const QString folder = args.takeFirst();
        printf("%s\n", music::coveredBy(folder, args) ? "true" : "false");
        return 0;
    }
    if (cmd == "--scan" || cmd == "--tracks") {
        if (args.isEmpty()) return usage();
        auto lib = music::scan(args);
        music::Stats stats;
        stats.load();
        bool fresh = false;
        for (auto& t : lib) fresh |= stats.noteAdded(t);
        if (fresh) stats.save();
        if (cmd == "--tracks") {
            QJsonArray out;
            for (auto& t : lib) out.append(shown(t));
            put(out);
            return 0;
        }
        QSet<QString> artists, albums, genres;
        double length = 0;
        for (auto& t : lib) { artists.insert(t.artist); albums.insert(t.artist + "\n" + t.album); genres.insert(t.genre); length += t.length; }
        put(QJsonObject{{"tracks", int(lib.size())}, {"artists", int(artists.size())}, {"albums", int(albums.size())}, {"genres", int(genres.size())}, {"seconds", std::floor(length)}});
        return 0;
    }
    if (cmd == "--eq") {
        if (args.isEmpty()) return usage();
        music::Equaliser eq;
        eq.load();
        const QString what = args.takeFirst();
        if (what == "list") {
            QJsonArray out;
            for (auto& p : eq.all()) {
                QJsonArray g;
                for (double v : p.gain) g.append(v);
                out.append(QJsonObject{{"name", p.name}, {"gain", g}, {"builtin", music::Equaliser::isBuiltin(p.name)}, {"current", p.name.compare(eq.current, Qt::CaseInsensitive) == 0}});
            }
            put(out);
            return 0;
        }
        if (args.isEmpty()) return usage();
        const QString name = args.takeFirst();
        music::Profile p;
        if (what == "af") {
            if (!eq.find(name, &p)) return fail("there is no profile called " + name);
            printf("%s\n", qPrintable(music::filterChain(p)));
            return 0;
        }
        if (what == "use") {
            if (!eq.find(name, &p)) return fail("there is no profile called " + name);
            eq.current = p.name;
            return eq.save() ? 0 : fail("the equaliser could not be saved");
        }
        if (what == "save") {
            if (args.size() != music::BANDS) return fail("a profile is ten gains, 31 Hz to 16 kHz");
            double g[music::BANDS];
            for (int i = 0; i < music::BANDS; i++) {
                bool ok = false;
                g[i] = args[i].toDouble(&ok);
                if (!ok) return fail(args[i] + " is not a gain in dB");
            }
            if (!eq.store(name, g)) return fail(music::Equaliser::isBuiltin(name) ? name + " is a built-in profile: save yours under another name" : "that is no name for a profile");
            return eq.save() ? 0 : fail("the equaliser could not be saved");
        }
        if (what == "forget") {
            if (!eq.forget(name)) return fail(music::Equaliser::isBuiltin(name) ? "a built-in profile stays" : "there is no profile of yours called " + name);
            return eq.save() ? 0 : fail("the equaliser could not be saved");
        }
        return usage();
    }
    if (cmd == "--rate" || cmd == "--played" || cmd == "--stats") {
        if (args.isEmpty()) return usage();
        music::Stats stats;
        stats.load();
        const QString path = QFileInfo(args[0]).absoluteFilePath();
        if (cmd == "--rate") {
            bool ok = false;
            int n = args.value(1).toInt(&ok);
            if (!ok || n < 0 || n > 5) return fail("a rating is 0 to 5");
            stats.rate(path, n);
        } else if (cmd == "--played") stats.played(path, QDateTime::currentSecsSinceEpoch());
        if (cmd != "--stats" && !stats.save()) return fail("the ratings could not be saved");
        put(QJsonObject{{"rating", stats.rating(path)}, {"plays", stats.plays(path)}, {"last", stats.last(path)}});
        return 0;
    }
    if (cmd == "--playlist") {
        if (args.isEmpty()) return usage();
        const QString what = args.takeFirst();
        if (what == "list") { put(QJsonArray::fromStringList(music::playlists())); return 0; }
        if (args.isEmpty()) return usage();
        const QString name = args.takeFirst();
        if (what == "show") { put(QJsonArray::fromStringList(music::readPlaylist(name))); return 0; }
        if (what == "add") {
            QStringList have = music::readPlaylist(name);
            for (const QString& f : args) have << QFileInfo(f).absoluteFilePath();
            return music::writePlaylist(name, have) ? 0 : fail("that is no name for a playlist");
        }
        if (what == "remove") return music::removePlaylist(name) ? 0 : fail("there is no playlist called " + name);
        return usage();
    }
    if (cmd == "--station") {
        if (args.isEmpty()) return usage();
        const QString what = args.takeFirst();
        if (what == "list") {
            QJsonArray out;
            for (auto& st : music::stations()) out.append(QJsonObject{{"name", st.name}, {"url", st.url}});
            put(out);
            return 0;
        }
        if (what == "shipped") {                                    // the ones that come with the program
            QJsonArray out;
            for (auto& st : music::shippedStations()) out.append(QJsonObject{{"name", st.name}, {"url", st.url}});
            put(out);
            return 0;
        }
        if (what == "add" && args.size() == 2) return music::addStation(args[0], args[1]) ? 0 : fail("that is not the address of a stream");
        if (what == "remove" && args.size() == 1) return music::removeStation(args[0]) ? 0 : fail("there is no such station");
        return usage();
    }
    if (cmd == "--feed-parse") {
        if (args.size() != 2) return usage();
        QFile f(args[0]);
        if (!f.open(QIODevice::ReadOnly)) return fail("that file cannot be read");
        music::Feed feed = music::parseFeed(f.readAll(), args[1]);
        QJsonArray eps;
        for (auto& e : feed.episodes) eps.append(QJsonObject{{"title", e.title}, {"url", e.url}, {"date", e.date}, {"length", e.length}});
        put(QJsonObject{{"title", feed.title}, {"url", feed.url}, {"episodes", eps}});
        return 0;
    }
    if (cmd == "--retag") {
        if (args.size() < 2) return usage();
        QMap<QString, QString> tags;
        for (int i = 1; i < args.size(); i++) {
            int eq = args[i].indexOf('=');
            if (eq <= 0) return fail(args[i] + " is not KEY=VALUE");
            tags[args[i].left(eq)] = args[i].mid(eq + 1);
        }
        QString why = music::retag(QFileInfo(args[0]).absoluteFilePath(), tags);
        return why.isEmpty() ? 0 : fail(why);
    }
    if (cmd == "--auto") {
        if (args.isEmpty()) return usage();
        const QString what = args.takeFirst();
        auto list = music::autos();
        if (what == "list") {
            QJsonArray out;
            for (auto& a : list) out.append(music::autoJson(a));
            put(out);
            return 0;
        }
        if (what == "show" && args.size() >= 2) {
            const QString name = args.takeFirst();
            for (auto& a : list) {
                if (a.name.compare(name, Qt::CaseInsensitive) != 0) continue;
                music::Stats stats;
                stats.load();
                auto lib = music::scan(args);
                bool fresh = false;
                for (auto& t : lib) fresh |= stats.noteAdded(t);
                if (fresh) stats.save();
                QJsonArray out;
                for (auto& t : music::autoTracks(lib, stats, a, QDateTime::currentSecsSinceEpoch())) out.append(shown(t));
                put(out);
                return 0;
            }
            return fail("there is no automatic playlist called " + name);
        }
        return usage();
    }
    return usage();
}
