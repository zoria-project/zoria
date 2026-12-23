// raven.cpp — RAVEN (Rapid, Autonomous, Verified Exchange over Networks; ROADMAP 27): files from this computer to
// another one on the same network, and back. No server of anyone's, no account, nothing leaves the network.
//
//   Autonomous  the computers find each other: each says every few seconds, to its network only, that it is there.
//   Verified    every connection is TLS between two certificates the computers made for themselves (openssl; no
//               cryptography of RAVEN's own). A device is known by its certificate's fingerprint: the first time two
//               meet, both sides show the same six digits to compare, and accepting remembers the device. Each file's
//               SHA-256 is checked on arrival; a file that does not match is not kept.
//   Nothing arrives unasked: an offer waits for `accept`; what is accepted goes into one folder, under a name that is
//   only a name (no path), and never over a file that is there (" (2)").
//
//   zoria-raven serve [--name NAME] [--dir DIR] [--state DIR] [--port N] [--bind ADDR] [--discover ADDR:PORT]
//   zoria-raven identity [--state DIR]        this computer's id and fingerprint, as JSON (made on first use)
//
// One JSON object a line with the shell (services/Raven.qml): events on stdout, commands on stdin.
// Events ("ev"): hello {id, name, fp, port, dir} · peer {id, name, addr, port, fp, known} · gone {id} ·
//   offer {id, from, fp, known, code, files: [{name, size}], total} · progress {id, way: in | out, done, total} ·
//   done {id, way, paths, to | from} · confirm {id, to, fp, code} (sending to a device not met before waits for this) ·
//   error {id, text} · drive {id, way: in | out, name, fp, drive} (the other side's id on RAVEN's drive)
// Commands ("cmd"): send {to: peer id | addr: "host:port", paths: [...]} · accept {id} · refuse {id} ·
//   proceed {id} | cancel {id} (the answer to confirm) · forget {fp} · quit ·
//   driveid {id} (this computer's id on RAVEN's drive, "" when it is off) · drive {to | addr, id} (tell that device
//   this computer's drive id and hear its own: an offer of kind "drive", with the six digits the first time they meet)
//
// RAVEN's drive (scripts/raven-sync.sh, Syncthing of RAVEN's own) pairs two computers by their Syncthing ids; RAVEN
// carries them over its TLS, between devices that have compared the six digits, so no one types an id.
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QProcess>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTimer>
#include <QUdpSocket>
#include <QUuid>

#include <unistd.h>

#include <cstdio>

static const quint16 PORT = 47701;                 // where RAVEN says it is there, and the first port it tries to serve on
static const qint64 CHUNK = 256 * 1024;

static void out(QJsonObject o, const char* ev) {
    o.insert("ev", ev);
    const QByteArray line = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    fwrite(line.constData(), 1, size_t(line.size()), stdout);
    fflush(stdout);
}
static QByteArray line(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n'; }
static QString fingerprint(const QSslCertificate& c) { return c.isNull() ? QString() : QString::fromLatin1(c.digest(QCryptographicHash::Sha256).toHex()); }
// the six digits both sides show the first time they meet: the same on both, from both fingerprints
static QString code(const QString& a, const QString& b) {
    const QByteArray h = QCryptographicHash::hash((a < b ? a + b : b + a).toLatin1(), QCryptographicHash::Sha256);
    const quint32 n = (quint32(quint8(h[0])) << 24 | quint32(quint8(h[1])) << 16 | quint32(quint8(h[2])) << 8 | quint32(quint8(h[3]))) % 1000000u;
    return QString("%1").arg(n, 6, 10, QChar('0'));
}
// a Syncthing device id: eight groups of seven, A-Z and 2-7
static bool driveIdOk(const QString& d) {
    static const QRegularExpression re("^[A-Z2-7]{7}(-[A-Z2-7]{7}){7}$");
    return re.match(d).hasMatch();
}
// a name that is only a name: no folders, no dots that climb, nothing hidden
static QString safeName(QString n) {
    n = QFileInfo(n.replace('\\', '/')).fileName().trimmed();
    while (n.startsWith('.')) n.remove(0, 1);
    n.remove(QChar('\0'));
    return n.isEmpty() ? QString("file") : n.left(200);
}
// a path inside the folder things arrive in: each part only a name, nothing that climbs out ("" when nothing is left)
static QString safeRel(QString n) {
    n.replace('\\', '/');
    QStringList parts;
    for (const QString& part : n.split('/', Qt::SkipEmptyParts)) {
        if (part == ".." || part == ".") continue;           // nothing climbs: "../../x" is x, here
        // only the top is kept from hiding (what lands in the inbox is seen); inside a folder a dot file stays one
        QString name = part.trimmed();
        name.remove(QChar('\0'));
        if (parts.isEmpty() || name.isEmpty() || name.count('.') == name.size()) name = safeName(part);
        parts.append(name.left(200));
    }
    if (parts.isEmpty() || parts.size() > 64) return QString();
    return parts.join('/');
}
static QString freePath(const QString& dir, const QString& name) {
    QString p = dir + "/" + name;
    if (!QFileInfo::exists(p) && !QFileInfo::exists(p + ".part")) return p;
    const QFileInfo fi(name);
    const QString stem = fi.completeBaseName().isEmpty() ? name : fi.completeBaseName(), ext = fi.completeBaseName().isEmpty() || fi.suffix().isEmpty() ? QString() : "." + fi.suffix();
    for (int n = 2;; n++) {
        p = QString("%1/%2 (%3)%4").arg(dir, stem).arg(n).arg(ext);
        if (!QFileInfo::exists(p) && !QFileInfo::exists(p + ".part")) return p;
    }
}

// ---------------------------------------------------------------------------------------------- who this computer is
struct Identity {
    QString dir, id, fp;
    QSslCertificate cert;
    QSslKey key;
    QString problem;

    explicit Identity(const QString& stateDir) : dir(stateDir) {
        QDir().mkpath(dir);
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QString certPath = dir + "/cert.pem", keyPath = dir + "/key.pem";
        if (!QFileInfo::exists(certPath) || !QFileInfo::exists(keyPath)) {
            QProcess p;                                   // openssl makes the certificate: no cryptography of RAVEN's own
            p.start("openssl", {"req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", "3650",
                                "-subj", "/CN=raven-" + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8), "-keyout", keyPath, "-out", certPath});
            if (!p.waitForFinished(30000) || p.exitCode() != 0) { problem = "openssl could not make this computer's certificate"; return; }
            QFile::setPermissions(keyPath, QFile::ReadOwner | QFile::WriteOwner);
        }
        QFile cf(certPath), kf(keyPath);
        if (!cf.open(QIODevice::ReadOnly) || !kf.open(QIODevice::ReadOnly)) { problem = "the certificate cannot be read"; return; }
        cert = QSslCertificate(cf.readAll(), QSsl::Pem);
        key = QSslKey(kf.readAll(), QSsl::Ec, QSsl::Pem);
        if (cert.isNull() || key.isNull()) { problem = "the certificate is not usable"; return; }
        fp = fingerprint(cert);
        id = fp.left(16);
    }
    QSslConfiguration tls() const {
        QSslConfiguration c = QSslConfiguration::defaultConfiguration();
        c.setLocalCertificate(cert);
        c.setPrivateKey(key);
        c.setPeerVerifyMode(QSslSocket::QueryPeer);          // both show a certificate; which one is checked here, by fingerprint
        c.setProtocol(QSsl::TlsV1_3OrLater);
        return c;
    }
    // the devices met before: fingerprint -> the name it had
    QJsonObject known() const {
        QFile f(dir + "/known.json");
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    }
    bool knows(const QString& f) const { return known().contains(f); }
    void remember(const QString& f, const QString& name) const {
        QJsonObject k = known();
        k.insert(f, name);
        QFile out(dir + "/known.json");
        if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) out.write(QJsonDocument(k).toJson());
    }
    void forget(const QString& f) const {
        QJsonObject k = known();
        k.remove(f);
        QFile out(dir + "/known.json");
        if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) out.write(QJsonDocument(k).toJson());
    }
};

// ---------------------------------------------------------------------------------------------- a file coming in
class Incoming : public QObject {
public:
    Incoming(QSslSocket* s, const Identity& me, const QString& dir, const QString& id, const QString* myDrive, const QString* myName, QObject* parent)
        : QObject(parent), id(id), sock(s), me(me), dir(dir), myDrive(myDrive), myName(myName) {
        s->setParent(this);
        connect(s, &QSslSocket::readyRead, this, [this] { read(); });
        connect(s, &QSslSocket::disconnected, this, [this] { if (!finished) fail("the other side went away"); deleteLater(); });
        if (s->bytesAvailable()) QTimer::singleShot(0, this, [this] { read(); });
    }
    void answer(bool yes) {
        if (state != Asked) return;
        if (!yes) { sock->write(line({{"accept", false}})); sock->flush(); finished = true; sock->disconnectFromHost(); return; }
        me.remember(fp, from);
        if (!theirDrive.isNull()) { swapDrive(); return; }
        QDir().mkpath(dir);
        sock->write(line({{"accept", true}}));
        state = Meta;
        read();
    }
    QString id;

private:
    enum State { Header, Asked, Meta, Body, Sum, Done } state = Header;
    QSslSocket* sock;
    const Identity& me;
    QString dir, from, fp;
    const QString* myDrive;
    const QString* myName;
    QString theirDrive;                                   // not null: this connection only tells each other the drive ids
    QStringList names;                                    // what was offered, each a path inside the inbox
    QHash<QString, QString> tops;                         // a folder that was offered -> where it is made here
    qint64 total = 0, got = 0, left = 0;
    int index = 0, count = 0;
    QFile file;
    QString target;
    QCryptographicHash hash{QCryptographicHash::Sha256};
    QJsonArray saved;
    bool finished = false;
    qint64 told = 0;

    void swapDrive() {
        sock->write(line({{"accept", true}, {"drive", *myDrive}, {"name", *myName}}));
        sock->flush();
        finished = true;
        state = Done;
        out({{"id", id}, {"way", "in"}, {"name", from}, {"fp", fp}, {"drive", theirDrive}}, "drive");
        sock->disconnectFromHost();
    }
    void fail(const QString& why) {
        if (finished) return;
        finished = true;
        if (file.isOpen()) { file.close(); file.remove(); }
        out({{"id", id}, {"text", why}}, "error");
        sock->disconnectFromHost();
    }
    void read() {
        for (;;) {
            if (state == Header || state == Meta || state == Sum) {
                if (!sock->canReadLine()) { if (sock->bytesAvailable() > 65536) fail("not RAVEN's protocol"); return; }
                const QJsonObject o = QJsonDocument::fromJson(sock->readLine()).object();
                if (state == Header) {
                    fp = fingerprint(sock->peerCertificate());
                    if (fp.isEmpty() || o.value("v").toInt() != 1) { fail("not RAVEN's protocol"); return; }
                    from = o.value("from").toString().left(80);
                    if (o.contains("drive")) {                // the drive ids, not files
                        theirDrive = o.value("drive").toString();
                        if (!driveIdOk(theirDrive)) { fail("not a drive id"); return; }
                        state = Asked;
                        if (me.knows(fp)) { swapDrive(); return; }
                        out({{"id", id}, {"kind", "drive"}, {"from", from}, {"fp", fp}, {"known", false}, {"code", code(me.fp, fp)}, {"files", QJsonArray()},
                             {"total", 0}, {"addr", sock->peerAddress().toString()}}, "offer");
                        return;
                    }
                    QJsonArray files;
                    for (const auto& f : o.value("files").toArray()) {
                        const QJsonObject fo = f.toObject();
                        const qint64 size = qint64(fo.value("size").toDouble());
                        if (size < 0 || size > (qint64(1) << 48)) { fail("not RAVEN's protocol"); return; }
                        const QString rel = safeRel(fo.value("name").toString());
                        if (rel.isEmpty()) { fail("a file without a name was offered"); return; }
                        files.append(QJsonObject{{"name", rel}, {"size", double(size)}});
                        names.append(rel);
                        total += size;
                    }
                    count = files.size();
                    if (count == 0 || count > 10000) { fail("nothing was offered"); return; }
                    state = Asked;
                    out({{"id", id}, {"from", from}, {"fp", fp}, {"known", me.knows(fp)}, {"code", code(me.fp, fp)}, {"files", files}, {"total", double(total)},
                         {"addr", sock->peerAddress().toString()}}, "offer");
                    return;
                }
                if (state == Meta) {
                    left = qint64(o.value("size").toDouble(-1));
                    if (left < 0 || left > total - got) { fail("the sender sent more than it offered"); return; }
                    // only what was offered, in its order; a file in a folder goes into that folder, made anew beside
                    // what is there ("Photos (2)" when "Photos" is taken)
                    const QString rel = safeRel(o.value("file").toString());
                    if (rel.isEmpty() || rel != names.value(index)) { fail("the sender sent what it had not offered"); return; }
                    if (!rel.contains('/')) target = freePath(dir, rel);
                    else {
                        const QString top = rel.section('/', 0, 0);
                        if (!tops.contains(top)) tops.insert(top, freePath(dir, top));
                        target = tops.value(top) + "/" + rel.section('/', 1);
                        if (!QDir().mkpath(QFileInfo(target).absolutePath())) { fail("cannot write into " + dir); return; }
                        target = freePath(QFileInfo(target).absolutePath(), QFileInfo(target).fileName());
                    }
                    file.setFileName(target + ".part");
                    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) { fail("cannot write into " + dir); return; }
                    hash.reset();
                    state = Body;
                    continue;
                }
                // Sum: the sender's SHA-256 of what it sent
                const bool kept = file.flush();
                file.close();
                if (!kept) { file.remove(); fail("cannot write into " + dir + ": is the disk full?"); return; }
                if (QString::fromLatin1(hash.result().toHex()) != o.value("sha256").toString()) { file.remove(); fail(QFileInfo(target).fileName() + " arrived damaged and was not kept"); return; }
                if (!QFile::rename(target + ".part", target)) { fail("cannot write into " + dir); return; }
                saved.append(target);
                if (++index == count) {
                    sock->write(line({{"ok", true}}));
                    sock->flush();
                    finished = true;
                    state = Done;
                    out({{"id", id}, {"way", "in"}, {"paths", saved}, {"folders", QJsonArray::fromStringList(tops.values())}, {"from", from}}, "done");
                    sock->disconnectFromHost();
                    return;
                }
                state = Meta;
                continue;
            }
            if (state == Body) {
                while (left > 0 && sock->bytesAvailable() > 0) {
                    const QByteArray d = sock->read(qMin(left, CHUNK));
                    if (d.isEmpty()) break;
                    if (file.write(d) != d.size()) { file.close(); file.remove(); fail("cannot write into " + dir + ": is the disk full?"); return; }
                    hash.addData(d);
                    left -= d.size();
                    got += d.size();
                }
                if (got - told > 1024 * 1024 || left == 0) { told = got; out({{"id", id}, {"way", "in"}, {"done", double(got)}, {"total", double(total)}}, "progress"); }
                if (left > 0) return;
                state = Sum;
                continue;
            }
            return;
        }
    }
};

// ---------------------------------------------------------------------------------------------- files going out
class Outgoing : public QObject {
public:
    Outgoing(const Identity& me, const QString& name, const QString& host, quint16 port, const QString& expectFp, const QStringList& paths, const QString& id,
             QObject* parent, const QString& drive = QString()) : QObject(parent), id(id), me(me), name(name), expect(expectFp), paths(paths), drive(drive) {
        sock = new QSslSocket(this);
        sock->setSslConfiguration(me.tls());
        connect(sock, &QSslSocket::sslErrors, this, [this](const QList<QSslError>&) { sock->ignoreSslErrors(); });      // self-made certificates: checked below, by fingerprint
        connect(sock, &QSslSocket::encrypted, this, [this] { met(); });
        connect(sock, &QSslSocket::readyRead, this, [this] { read(); });
        connect(sock, &QSslSocket::bytesWritten, this, [this] { pump(); });
        connect(sock, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) { if (!finished) fail(sock->errorString()); });
        connect(sock, &QSslSocket::disconnected, this, [this] { if (!finished) fail("the other side went away"); deleteLater(); });
        to = host + ":" + QString::number(port);
        sock->connectToHostEncrypted(host, port);
    }
    void proceed(bool yes) {
        if (!waiting) return;
        waiting = false;
        if (!yes) { finished = true; sock->disconnectFromHost(); return; }
        offer();
    }
    QString id;

private:
    const Identity& me;
    QSslSocket* sock;
    QString name, expect, to, fp;
    QStringList paths;
    QString drive;                                        // not null: tell the drive id instead of sending files
    QList<QPair<QString, qint64>> files;
    QStringList rels;                                     // each file's path as the other side sees it: a name, or folder/…/name
    qint64 total = 0, sent = 0, told = 0;
    int index = -1;
    QFile file;
    QCryptographicHash hash{QCryptographicHash::Sha256};
    bool waiting = false, accepted = false, finished = false, tail = false;

    void fail(const QString& why) {
        if (finished) return;
        finished = true;
        out({{"id", id}, {"text", why}}, "error");
        sock->disconnectFromHost();
    }
    void met() {
        fp = fingerprint(sock->peerCertificate());
        if (fp.isEmpty()) { fail("the other side showed no certificate"); return; }
        // the device that answered must be the one that was meant
        if (!expect.isEmpty() && fp != expect) { fail("another device answered at that address (its fingerprint is not the expected one): nothing was sent"); return; }
        if (!me.knows(fp)) {                                   // never met: both sides compare the six digits first
            waiting = true;
            out({{"id", id}, {"to", to}, {"fp", fp}, {"code", code(me.fp, fp)}}, "confirm");
            return;
        }
        offer();
    }
    void offer() {
        if (!drive.isNull()) { sock->write(line({{"v", 1}, {"from", name}, {"drive", drive}})); return; }
        QJsonArray list;
        auto take = [&](const QFileInfo& fi, const QString& rel) {
            files.append({fi.absoluteFilePath(), fi.size()});
            rels.append(rel);
            total += fi.size();
            list.append(QJsonObject{{"name", rel}, {"size", double(fi.size())}});
        };
        for (const QString& p : paths) {
            const QFileInfo fi(p);
            if (fi.isDir() && !fi.isSymLink()) {               // a folder: every file in it, kept in its folders; links are not followed
                const QDir base(fi.absoluteFilePath());
                QDirIterator it(base.path(), QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
                while (it.hasNext()) {
                    const QFileInfo f(it.next());
                    if (!f.isReadable()) { fail(f.absoluteFilePath() + " cannot be read"); return; }
                    take(f, fi.fileName() + "/" + base.relativeFilePath(f.absoluteFilePath()));
                }
                continue;
            }
            if (!fi.isFile() || !fi.isReadable()) { fail(p + " is not a file that can be read"); return; }
            take(fi, fi.fileName());
        }
        if (files.size() > 10000) { fail("more than 10 000 files at once"); return; }
        if (files.isEmpty()) { fail("nothing to send"); return; }
        sock->write(line({{"v", 1}, {"from", name}, {"files", list}}));
    }
    void read() {
        while (sock->canReadLine()) {
            const QJsonObject o = QJsonDocument::fromJson(sock->readLine()).object();
            if (!accepted) {
                if (!o.value("accept").toBool()) { fail("the other side said no"); return; }
                accepted = true;
                me.remember(fp, to);
                if (!drive.isNull()) {
                    const QString theirs = o.value("drive").toString();
                    finished = true;
                    out({{"id", id}, {"way", "out"}, {"name", o.value("name").toString().left(80)}, {"fp", fp},
                         {"drive", driveIdOk(theirs) ? theirs : QString()}}, "drive");
                    sock->disconnectFromHost();
                    return;
                }
                next();
            } else if (o.value("ok").toBool()) {
                finished = true;
                QJsonArray done;
                for (const auto& f : files) done.append(f.first);
                out({{"id", id}, {"way", "out"}, {"paths", done}, {"to", to}}, "done");
                sock->disconnectFromHost();
            }
        }
    }
    void next() {
        if (++index >= files.size()) return;
        file.setFileName(files[index].first);
        if (!file.open(QIODevice::ReadOnly)) { fail(files[index].first + " cannot be read"); return; }
        hash.reset();
        tail = false;
        sock->write(line({{"file", rels[index]}, {"size", double(files[index].second)}}));
        pump();
    }
    void pump() {
        if (!accepted || finished || index < 0 || index >= files.size() || !file.isOpen()) return;
        while (sock->encryptedBytesToWrite() + sock->bytesToWrite() < 4 * CHUNK) {
            const qint64 want = files[index].second - file.pos();
            if (want <= 0) break;
            const QByteArray d = file.read(qMin(want, CHUNK));
            if (d.isEmpty()) { fail(files[index].first + " changed while it was being sent"); return; }
            hash.addData(d);
            sock->write(d);
            sent += d.size();
        }
        if (sent - told > 1024 * 1024 || sent == total) { told = sent; out({{"id", id}, {"way", "out"}, {"done", double(sent)}, {"total", double(total)}}, "progress"); }
        if (file.pos() >= files[index].second && !tail) {
            tail = true;
            file.close();
            sock->write(line({{"sha256", QString::fromLatin1(hash.result().toHex())}}));
            next();
        }
    }
};

// ---------------------------------------------------------------------------------------------- the service
class Raven : public QObject {
public:
    Raven(const Identity& me, const QString& name, const QString& dir, const QHostAddress& bind, quint16 port, const QHostAddress& discoverTo, quint16 discoverPort)
        : me(me), name(name), dir(dir), bindAddr(bind), discoverTo(discoverTo), discoverPort(discoverPort) {
        server.setSslConfiguration(me.tls());
        connect(&server, &QSslServer::pendingConnectionAvailable, this, [this] {
            while (auto* s = qobject_cast<QSslSocket*>(server.nextPendingConnection())) {
                const QString id = QString("r%1").arg(++seq);
                incoming.insert(id, new Incoming(s, this->me, this->dir, id, &driveId, &this->name, this));
                connect(incoming[id], &QObject::destroyed, this, [this, id] { incoming.remove(id); });
            }
        });
        connect(&server, &QSslServer::sslErrors, this, [](QSslSocket* s, const QList<QSslError>&) { s->ignoreSslErrors(); });
        for (int p = port; p < port + 20 && p <= 65535 && !server.isListening(); p++) server.listen(bind, quint16(p));
        udp.bind(bind.isLoopback() ? QHostAddress(QHostAddress::AnyIPv4) : QHostAddress(QHostAddress::AnyIPv4), discoverPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
        connect(&udp, &QUdpSocket::readyRead, this, [this] { heard(); });
        connect(&tick, &QTimer::timeout, this, [this] { announce(); expire(); });
        tick.start(3000);
        out({{"id", me.id}, {"name", name}, {"fp", me.fp}, {"port", server.serverPort()}, {"dir", dir}, {"ok", server.isListening()}}, "hello");
        if (!server.isListening()) out({{"id", ""}, {"text", "no port to listen on: " + server.errorString()}}, "error");
        announce();
    }
    void command(const QJsonObject& c) {
        const QString cmd = c.value("cmd").toString(), id = c.value("id").toString();
        if (cmd == "accept" || cmd == "refuse") { if (auto* in = incoming.value(id)) in->answer(cmd == "accept"); }
        else if (cmd == "proceed" || cmd == "cancel") { if (auto* o = outgoing.value(id)) o->proceed(cmd == "proceed"); }
        else if (cmd == "forget") me.forget(c.value("fp").toString());
        else if (cmd == "driveid") driveId = driveIdOk(c.value("id").toString()) ? c.value("id").toString() : QString("");
        else if (cmd == "send" || cmd == "drive") {
            if (cmd == "drive") {
                driveId = c.value("id").toString();
                if (!driveIdOk(driveId)) { driveId = ""; out({{"id", QString("s%1").arg(++seq)}, {"text", "RAVEN's drive is off: no id to tell"}}, "error"); return; }
            }
            QString host, fp;
            quint16 port = 0;
            if (c.contains("to")) {
                const Peer p = peers.value(c.value("to").toString());
                host = p.addr, port = p.port, fp = p.fp;
            } else {
                const QString a = c.value("addr").toString();
                host = a.section(':', 0, -2), port = quint16(a.section(':', -1).toUInt());
            }
            QStringList paths;
            for (const auto& p : c.value("paths").toArray()) paths << p.toString();
            const QString tid = QString("s%1").arg(++seq);
            if (host.isEmpty() || port == 0) { out({{"id", tid}, {"text", "that device is not on the network now"}}, "error"); return; }
            outgoing.insert(tid, new Outgoing(me, name, host, port, fp, paths, tid, this, cmd == "drive" ? driveId : QString()));
            connect(outgoing[tid], &QObject::destroyed, this, [this, tid] { outgoing.remove(tid); });
        }
    }

private:
    struct Peer { QString name, addr, fp; quint16 port = 0; qint64 seen = 0; };
    const Identity& me;
    QString name, dir;
    QHostAddress bindAddr, discoverTo;
    quint16 discoverPort;
    QSslServer server;
    QUdpSocket udp;
    QTimer tick;
    QHash<QString, Peer> peers;
    QHash<QString, Incoming*> incoming;
    QHash<QString, Outgoing*> outgoing;
    QString driveId = "";                                 // this computer's id on RAVEN's drive; "" when it is off
    int seq = 0;

    // "I am here": to this network only (each interface's broadcast address), never beyond it
    void announce() {
        if (!server.isListening()) return;
        const QByteArray msg = QJsonDocument(QJsonObject{{"raven", 1}, {"id", me.id}, {"name", name}, {"port", server.serverPort()}, {"fp", me.fp}}).toJson(QJsonDocument::Compact);
        if (!discoverTo.isNull()) { udp.writeDatagram(msg, discoverTo, discoverPort); return; }
        for (const QNetworkInterface& ni : QNetworkInterface::allInterfaces()) {
            if (!(ni.flags() & QNetworkInterface::IsUp) || (ni.flags() & QNetworkInterface::IsLoopBack)) continue;
            for (const QNetworkAddressEntry& e : ni.addressEntries())
                if (!e.broadcast().isNull()) udp.writeDatagram(msg, e.broadcast(), discoverPort);
        }
    }
    void heard() {
        while (udp.hasPendingDatagrams()) {
            const QNetworkDatagram d = udp.receiveDatagram(2048);
            const QJsonObject o = QJsonDocument::fromJson(d.data()).object();
            const QString id = o.value("id").toString();
            if (o.value("raven").toInt() != 1 || id.isEmpty() || id == me.id) continue;
            const QString addr = QHostAddress(d.senderAddress().toIPv4Address()).toString();
            const bool fresh = !peers.contains(id);
            Peer& p = peers[id];
            const bool changed = fresh || p.addr != addr || p.name != o.value("name").toString().left(80) || p.fp != o.value("fp").toString() || p.port != o.value("port").toInt();
            p.name = o.value("name").toString().left(80), p.addr = addr, p.port = quint16(o.value("port").toInt()), p.fp = o.value("fp").toString();
            p.seen = QDateTime::currentSecsSinceEpoch();
            if (changed) out({{"id", id}, {"name", p.name}, {"addr", p.addr}, {"port", p.port}, {"fp", p.fp}, {"known", me.knows(p.fp)}}, "peer");
        }
    }
    void expire() {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        for (auto it = peers.begin(); it != peers.end();)
            if (now - it->seen > 12) { out({{"id", it.key()}}, "gone"); it = peers.erase(it); } else ++it;
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("zoria-raven");
    QCommandLineParser p;
    p.addHelpOption();
    p.addPositionalArgument("command", "serve | identity");
    const QString home = QDir::homePath();
    const QString state = qEnvironmentVariable("XDG_STATE_HOME", home + "/.local/state") + "/zoria/raven";
    p.addOption({"name", "what this computer is called to the others", "NAME", QHostInfo::localHostName()});
    p.addOption({"dir", "where what arrives is put", "DIR", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + "/RAVEN"});
    p.addOption({"state", "where its certificate and the devices it knows are kept", "DIR", state});
    p.addOption({"port", "the first port to try to serve on", "N", QString::number(PORT)});
    p.addOption({"bind", "the address to serve on", "ADDR", "0.0.0.0"});
    p.addOption({"discover", "say \"I am here\" to this address only (tests)", "ADDR:PORT"});
    p.process(app);
    const QString what = p.positionalArguments().value(0);
    if (!QSslSocket::supportsSsl()) { fprintf(stderr, "zoria-raven: this Qt has no TLS\n"); return 1; }
    const Identity me(p.value("state"));
    if (!me.problem.isEmpty()) { fprintf(stderr, "zoria-raven: %s\n", qPrintable(me.problem)); return 1; }
    if (what == "identity") {
        printf("%s\n", QJsonDocument(QJsonObject{{"id", me.id}, {"fp", me.fp}}).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (what != "serve") { fprintf(stderr, "usage: zoria-raven serve | identity  (--help)\n"); return 2; }
    QHostAddress discoverTo;
    quint16 discoverPort = PORT;
    if (p.isSet("discover")) {
        discoverTo = QHostAddress(p.value("discover").section(':', 0, -2));
        discoverPort = quint16(p.value("discover").section(':', -1).toUInt());
    }
    Raven raven(me, p.value("name").left(80), p.value("dir"), QHostAddress(p.value("bind")), quint16(p.value("port").toUInt()), discoverTo, discoverPort);
    QByteArray buf;
    QSocketNotifier in(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&in, &QSocketNotifier::activated, [&] {
        char chunk[65536];
        const ssize_t n = ::read(STDIN_FILENO, chunk, sizeof chunk);
        if (n <= 0) { in.setEnabled(false); app.quit(); return; }          // the shell went away
        buf.append(chunk, int(n));
        int nl;
        while ((nl = buf.indexOf('\n')) >= 0) {
            const QJsonObject c = QJsonDocument::fromJson(buf.left(nl)).object();
            buf.remove(0, nl + 1);
            if (c.value("cmd").toString() == "quit") { app.quit(); return; }
            if (!c.isEmpty()) raven.command(c);
        }
    });
    return app.exec();
}
