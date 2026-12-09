// music.cpp — SHELLAC (Songs, History, Equaliser, Library, Lists, Albums, Cues; the user's name, 2026-12-09), ReviSH's
// music player. The program and its app id stay revish-music. The
// music half of what GLOAM was, as a program of its own: a library by genre, artist and album read from the tags,
// playlists and automatic playlists, ratings and play counts, a queue, and a ten-band equaliser with profiles
// (music_core.hpp), played by libmpv and reachable from the desktop's media keys (music_play.hpp), in a window with a
// normal application menu and the shell's look (music_ui.hpp).
//
//   revish-music [FILE...]                        the window; files given are played
//   revish-music --shot FILE.png [DIR...]         the window drawn into a picture (for a look, and the tests), then gone
//   revish-music --play-check FILE [PROFILE]      plays a moment and says what happened, as JSON (for the tests)
//
//   revish-music --scan DIR...                    read the library; prints how much there is
//   revish-music --tracks DIR...                  every track as JSON
//   revish-music --eq list | af NAME | use NAME | save NAME G31 G62 G125 G250 G500 G1k G2k G4k G8k G16k | forget NAME
//   revish-music --rate FILE 0..5 | --played FILE | --stats FILE
//   revish-music --playlist list | show NAME | add NAME FILE... | remove NAME
//   revish-music --auto list | show NAME DIR...
//   revish-music --debug-theme [mix A B,T | rgba C ALPHA] | --debug-tags FILE...      (for the tests)
#include "apptheme.hpp"
#include "music_ui.hpp"

extern "C" {
#include <libavutil/log.h>
}

#include <cstdio>

static void put(const QJsonDocument& d) { printf("%s\n", d.toJson(QJsonDocument::Indented).constData()); }
static void put(const QJsonObject& o) { put(QJsonDocument(o)); }
static void put(const QJsonArray& a) { put(QJsonDocument(a)); }
static int fail(const QString& why) { fprintf(stderr, "revish-music: %s\n", qPrintable(why)); return 1; }
static QJsonObject shown(const music::Track& t) { QJsonObject o = t.json(); o.remove("m"); return o; }

static int usage() {
    fprintf(stderr, "usage: revish-music --scan DIR... | --tracks DIR... | --eq list|af NAME|use NAME|save NAME G×10|forget NAME\n"
                    "       | --rate FILE N | --played FILE | --stats FILE | --playlist list|show NAME|add NAME FILE...|remove NAME\n"
                    "       | --auto list|show NAME DIR...\n");
    return 2;
}

// the window (or its picture, or a moment of playing): everything that needs the toolkit
static int gui(int argc, char** argv, QStringList args) {
    QApplication app(argc, argv);
    app.setApplicationName("revish-music");
    app.setDesktopFileName("revish-music");
    const QString mode = !args.isEmpty() && args[0].startsWith("--") ? args.takeFirst() : QString();
    music::Engine engine;
    if (!engine.start()) return fail(engine.error);
    if (mode == "--play-check") {                                   // a moment of real playing, into whatever REVISH_MUSIC_AO says
        if (args.isEmpty()) return usage();
        const QString file = QFileInfo(args[0]).absoluteFilePath();
        if (args.size() > 1) engine.useProfile(args[1]);
        engine.library = {music::readTags(file)};
        engine.play({file}, 0);
        double peak = 0;
        QTimer watch;
        QObject::connect(&watch, &QTimer::timeout, &app, [&] { peak = std::max({peak, engine.level[0], engine.level[1]}); });
        watch.start(30);
        QTimer::singleShot(1500, &app, [&] {
            char* af = mpv_get_property_string(engine.mpv, "af");
            put(QJsonObject{{"playing", engine.playing()}, {"position", engine.position}, {"length", engine.length}, {"level", peak},
                            {"plays", engine.stats.plays(file)}, {"af", QString::fromUtf8(af ? af : "")}, {"profile", engine.eq.current}});
            mpv_free(af);
            app.quit();
        });
        return app.exec();
    }
    if (mode == "--shot") {
        if (args.isEmpty()) return usage();
        const QString out = args.takeFirst();
        music::Window w(&engine);
        if (!args.isEmpty()) { w.cfg["folders"] = QJsonArray::fromStringList(args); w.rescan(); }
        w.show();
        QTimer::singleShot(400, &app, [&] {
            if (w.tracks->topLevelItemCount() > 1) w.playFrom(w.tracks->topLevelItem(1));
        });
        QTimer::singleShot(1600, &app, [&] { w.grab().save(out); app.quit(); });
        return app.exec();
    }
    music::Mpris mpris(&engine);
    music::Window w(&engine);
    mpris.raise = [&w] { w.show(); w.raise(); w.activateWindow(); };
    mpris.start();                                                  // without a session bus the player still plays
    w.show();
    if (!args.isEmpty()) {
        QStringList files;
        for (const QString& a : args) files << QFileInfo(a).absoluteFilePath();
        for (const QString& f : files) if (!w.find(f)) engine.library.push_back(music::readTags(f));
        engine.play(files, 0);
    }
    return app.exec();
}

int main(int argc, char** argv) {
    QStringList first;
    for (int i = 1; i < argc; i++) first << QString::fromLocal8Bit(argv[i]);
    av_log_set_level(AV_LOG_QUIET);
    static const QStringList terminal = {"--scan", "--tracks", "--eq", "--rate", "--played", "--stats", "--playlist", "--auto", "--debug-theme", "--debug-tags", "--help"};
    if (first.isEmpty() || !terminal.contains(first[0])) return gui(argc, argv, first);
    QCoreApplication app(argc, argv);
    QStringList args = app.arguments().mid(1);
    const QString cmd = args.takeFirst();

    if (cmd == "--debug-theme") {                                   // the apps' look (apptheme.hpp), for the tests
        if (args.size() == 3 && args[0] == "mix") printf("%s\n", qPrintable(apptheme::mix(args[1], args[2].section(',', 0, 0), args[2].section(',', 1).toDouble())));
        else if (args.size() == 3 && args[0] == "rgba") printf("%s\n", qPrintable(apptheme::rgba(args[1], args[2].toDouble())));
        else printf("%s\n", QJsonDocument(apptheme::json(apptheme::load())).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (cmd == "--debug-tags") {
        std::vector<music::Track> ts;
        for (const QString& f : args) ts.push_back(music::readTags(f));
        music::groupCompilations(ts);
        QJsonArray out;
        for (auto& t : ts) out.append(shown(t));
        put(out);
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
