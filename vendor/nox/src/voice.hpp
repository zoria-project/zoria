// voice.hpp — what you say, written down on this computer: pw-record listens, whisper-cli (whisper.cpp) writes. The sound is
// kept in memory only, goes from one to the other through a pipe, and is gone afterwards. Nothing here ever sends words on.
#pragma once
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <functional>

namespace nox {

class Voice : public QObject {
public:
    enum State { Off, Listening, Writing };
    static constexpr int Rate = 16000, Longest = 120, Bars = 24;      // two minutes at most: then it is written down as it is
    State state = Off;
    QList<double> levels;                                             // the last loudnesses, 0 to 1, the newest at the end
    QString trouble;                                                  // why there are no words, when there are none
    std::function<void()> changed = [] {};
    std::function<void(QString)> said = [](const QString&) {};
    std::function<QString()> wantedModel = [] { return QString(); }, moreFolders = [] { return QString(); };

    explicit Voice(QObject* parent = nullptr) : QObject(parent) {
        limit.setSingleShot(true), tail.setSingleShot(true);
        connect(&limit, &QTimer::timeout, this, [this] { done(); });
        connect(&tail, &QTimer::timeout, this, [this] { if (rec) rec->terminate(); });
    }
    ~Voice() override { changed = [] {}; drop(); }

    bool on() const { return state != Off; }
    int seconds() const { return state == Off ? 0 : int(sound.size() / 2 / Rate); }

    // the model in the settings, or the best one found: the large turbo one first, the small ones guess wildly at anything but English
    static QString model(const QString& wanted, const QString& folders) {
        if (!wanted.isEmpty()) { const QString p = home(wanted); return QFileInfo(p).isFile() ? p : QString(); }
        QStringList in = folders.split(':', Qt::SkipEmptyParts);
        const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        in << data + "/whisper" << data + "/whisper.cpp" << "/usr/share/whisper";
        for (const QString& d : QDir("/usr/share").entryList({"whisper.cpp-model-*"}, QDir::Dirs)) in << "/usr/share/" + d;
        QString best;
        int rank = 99;
        for (const QString& d : in)
            for (const QFileInfo& f : QDir(home(d)).entryInfoList({"ggml-*.bin"}, QDir::Files)) {
                const QString n = f.fileName();
                if (n.contains("silero")) continue;                   // tells speech from noise, writes nothing
                int r = n.contains("turbo") ? 0 : n.contains("large") ? 1 : n.contains("medium") ? 2 : n.contains("small") ? 3 : n.contains("base") ? 4 : 5;
                if (n.contains(".en")) r += 10;                       // English only
                if (r < rank) rank = r, best = f.absoluteFilePath();
            }
        return best;
    }

    void start() {
        if (state != Off) return;
        trouble.clear(), sound.clear(), levels.clear();
        for (const char* need : {"pw-record", "whisper-cli"})
            if (QStandardPaths::findExecutable(need).isEmpty()) { fail(QString("Speaking needs %1 (%2)").arg(need, need[0] == 'p' ? "PipeWire" : "whisper.cpp")); return; }
        with = model(wantedModel(), moreFolders());
        if (with.isEmpty()) { fail(wantedModel().isEmpty() ? "No speech model: put ggml-large-v3-turbo-q5_0.bin into ~/.local/share/whisper" : "The speech model in the settings is not there"); return; }
        state = Listening;
        rec = new QProcess(this);
        QProcess* p = rec;
        connect(p, &QProcess::readyReadStandardOutput, this, [this, p] { hear(p->readAllStandardOutput()); });
        connect(p, &QProcess::finished, this, [this, p] { heard(p); });
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) heard(p); });
        p->start("pw-record", {"--rate", QString::number(Rate), "--channels", "1", "--format", "s16", "--latency", "40ms", "--raw", "-P", "{ application.name = \"NOX\" media.name = \"your voice\" }", "-"});
        limit.start(Longest * 1000);
        changed();
    }
    // written down; a moment more is heard, since a key goes up on the last syllable
    void done() { if (state == Listening && !tail.isActive()) { limit.stop(); tail.start(200); } }
    // thrown away, at any point
    void drop() {
        limit.stop(), tail.stop();
        for (QProcess** p : {&rec, &wri}) if (*p) { (*p)->disconnect(this); (*p)->kill(); (*p)->waitForFinished(500); (*p)->deleteLater(); *p = nullptr; }
        sound.clear(), sound.squeeze(), levels.clear();
        if (state != Off) { state = Off; changed(); }
    }

private:
    QProcess *rec = nullptr, *wri = nullptr;
    QByteArray sound;
    QTimer limit, tail;
    QString with;

    static QString home(const QString& p) { return p.startsWith("~/") ? QDir::homePath() + p.mid(1) : p; }
    void fail(const QString& why) { trouble = why; sound.clear(), sound.squeeze(); state = Off; changed(); }

    void hear(const QByteArray& more) {
        const qsizetype from = sound.size() / 2;
        sound += more;
        const auto* s = reinterpret_cast<const qint16*>(sound.constData());
        const qsizetype to = sound.size() / 2, step = Rate / 20;                                         // a bar for each twentieth of a second
        for (qsizetype i = from - from % step; i + step <= to; i += step) {
            double sum = 0;
            for (qsizetype j = i; j < i + step; ++j) sum += double(s[j]) * s[j];
            const double db = 20 * std::log10(std::max(1.0, std::sqrt(sum / double(step))) / 32768);
            levels << std::clamp((db + 55) / 45, 0.0, 1.0);
            if (levels.size() > Bars) levels.removeFirst();
        }
        changed();
    }
    void heard(QProcess* p) {
        if (p != rec) return;
        hear(p->readAllStandardOutput());
        const QString why = QString::fromUtf8(p->readAllStandardError()).trimmed().section('\n', -1);
        rec = nullptr, p->deleteLater(), limit.stop(), tail.stop();
        if (sound.size() < Rate / 2) { fail(sound.isEmpty() ? "The microphone gave nothing" + (why.isEmpty() ? QString() : ": " + why) : "Too short: hold it while you speak"); return; }
        // out of silence the model makes up words ("you", "thank you"), so silence never reaches it
        const auto* s = reinterpret_cast<const qint16*>(sound.constData());
        const qsizetype n = sound.size() / 2, step = Rate / 20;
        int loud = 0;
        for (qsizetype i = 0; i + step <= n; i += step) {
            double sum = 0;
            for (qsizetype j = i; j < i + step; ++j) sum += double(s[j]) * s[j];
            loud += std::sqrt(sum / double(step)) > 160;                                                 // about -46 dB
        }
        if (loud < 3) { fail("Heard only silence: is the right microphone on?"); return; }
        state = Writing;
        write(false);
        changed();
    }
    static QByteArray wav(const QByteArray& raw) {
        QByteArray h;
        auto n = [&](quint32 v, int bytes) { for (int i = 0; i < bytes; ++i) h += char(v >> (8 * i) & 255); };
        h += "RIFF", n(quint32(36 + raw.size()), 4), h += "WAVEfmt ", n(16, 4), n(1, 2), n(1, 2), n(Rate, 4), n(Rate * 2, 4), n(2, 2), n(16, 2), h += "data", n(quint32(raw.size()), 4);
        return h + raw;
    }
    void write(bool withoutCard) {
        wri = new QProcess(this);
        QProcess* p = wri;
        auto over = [this, p, withoutCard](bool good) {
            if (p != wri) return;
            const QString words = QString::fromUtf8(p->readAllStandardOutput()).simplified(), why = QString::fromUtf8(p->readAllStandardError()).trimmed().section('\n', -1);
            wri = nullptr, p->deleteLater();
            if (!good && !withoutCard) { write(true); return; }                                          // the graphics card may be full of another model
            if (!good) { fail("whisper-cli could not write it down: " + why); return; }
            // "[BLANK_AUDIO]", "(music)": what it notes when there were no words
            if (words.isEmpty() || (QString("[(*").contains(words[0]) && QString("])*").contains(words.back()))) { fail("No words in it"); return; }
            sound.clear(), sound.squeeze(), state = Off;
            changed();
            said(words);
        };
        connect(p, &QProcess::finished, this, [over](int code, QProcess::ExitStatus st) { over(st == QProcess::NormalExit && code == 0); });
        connect(p, &QProcess::errorOccurred, this, [over](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) over(false); });
        // "-of": told "-" as the sound, it would take its output for a file and say nothing
        QStringList a{"-m", with, "-l", "auto", "-nt", "-np", "-of", "/dev/null"};
        if (withoutCard) a << "-ng";
        p->start("whisper-cli", a << "-");
        p->write(wav(sound));
        p->closeWriteChannel();
    }
};

}  // namespace nox
