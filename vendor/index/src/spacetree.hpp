// spacetree.hpp — INDEX's Tree view: a folder drawn as branches growing to the right. A click on a folder lets its
// contents out beside it, a click again takes them back; the branches are plain thin lines, the heaviest come first, and
// each says what it takes on the disk. Things are dragged from one branch to another (DropView in index.cpp does the dragging and
// the dropping, as for the other views). A folder shows its heaviest entries and "N more", so a folder of thousands is
// a branch and not a wall. Pictures and films show themselves, with the name under them; everything else has its icon.
// Sizes are read by one thread of its own at low priority, never across to another drive.
#pragma once
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScrollBar>
#include <QSet>
#include <QStyle>
#include <QTimer>
#include <QVariantAnimation>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace spacetree {

// What folders take on the disk, asked for one by one and answered in the order that matters: the last asked first.
class Sizer {
public:
    std::function<void(const QString&, qint64)> found;             // called in the worker's thread
    ~Sizer() {
        { std::lock_guard<std::mutex> l(m_mutex); m_stop = true; m_skip = true; }
        m_more.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }
    void ask(const QStringList& folders) {
        {
            std::lock_guard<std::mutex> l(m_mutex);
            for (const QString& f : folders) {
                m_queue.erase(std::remove(m_queue.begin(), m_queue.end(), f), m_queue.end());
                m_queue.push_back(f);
            }
            if (!m_thread.joinable()) m_thread = std::thread([this] { work(); });
        }
        m_more.notify_all();
    }
    void forget() { std::lock_guard<std::mutex> l(m_mutex); m_queue.clear(); m_skip = true; }
    bool idle() { std::lock_guard<std::mutex> l(m_mutex); return m_queue.empty() && !m_busy; }

private:
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_more;
    std::deque<QString> m_queue;
    std::atomic<bool> m_stop{false}, m_skip{false};
    bool m_busy = false;
    using Seen = std::set<std::pair<dev_t, ino_t>>;

    qint64 weigh(int at, const char* name, dev_t dev, Seen& seen, int depth) {
        const int fd = openat(at, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) return 0;
        DIR* d = fdopendir(fd);
        if (!d) { close(fd); return 0; }
        qint64 sum = 0;
        while (dirent* e = readdir(d)) {
            if (m_skip) break;
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            struct stat st;
            if (fstatat(fd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || st.st_dev != dev) continue;
            if (!S_ISDIR(st.st_mode) && st.st_nlink > 1 && !seen.insert({st.st_dev, st.st_ino}).second) continue;     // one file under two names
            sum += qint64(st.st_blocks) * 512;
            if (S_ISDIR(st.st_mode) && depth < 200) sum += weigh(fd, e->d_name, dev, seen, depth + 1);
        }
        closedir(d);
        return sum;
    }
    void work() {
        setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 15);
        for (;;) {
            QString path;
            {
                std::unique_lock<std::mutex> l(m_mutex);
                m_busy = false;
                m_more.wait(l, [this] { return m_stop || !m_queue.empty(); });
                if (m_stop) return;
                path = m_queue.back();
                m_queue.pop_back();
                m_busy = true;
                m_skip = false;
            }
            struct stat st;
            const QByteArray raw = QFile::encodeName(path);
            if (lstat(raw.constData(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
            Seen seen;
            const qint64 sum = qint64(st.st_blocks) * 512 + weigh(AT_FDCWD, raw.constData(), st.st_dev, seen, 0);
            if (!m_skip && found) found(path, sum);
        }
    }
};

struct Look {
    QColor ground, folder, file, line, ink, dim, accent, onAccent, chosen;
    int radius = 6, font = 14, small = 12;
    double zoom = 1, unit = 1;
};

class SpaceTree : public QAbstractScrollArea {
public:
    static constexpr int Few = 24;                                  // how many of a folder's entries show at once
    std::function<void()> selectionChanged;
    std::function<void(const QString&)> activated;                  // a double click or Enter
    std::function<QString(qint64)> sizeWords;
    std::function<bool(const QString&)> pictured;                   // a file that can show itself (a picture, a film)
    std::function<void()> wantPictures;                             // others may be on screen now: picturesWanted()
    std::function<QIcon(const QString&, bool)> iconOf;
    std::function<bool(const QString&)> asleep;                     // a drive that must not be woken by looking at sizes

    explicit SpaceTree(QWidget* parent = nullptr) : QAbstractScrollArea(parent) {
        setFrameShape(QFrame::NoFrame);
        setFocusPolicy(Qt::StrongFocus);
        viewport()->setMouseTracking(true);
        viewport()->setAcceptDrops(true);
        setAcceptDrops(true);
        m_sizer.found = [this](const QString& path, qint64 n) { QMetaObject::invokeMethod(this, [this, path, n] { weighed(path, n); }, Qt::QueuedConnection); };
        m_move.setDuration(220);
        m_move.setStartValue(0.0);
        m_move.setEndValue(1.0);
        m_move.setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(&m_move, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_t = v.toDouble(); viewport()->update(); });
        m_later.setSingleShot(true);
        m_later.setInterval(120);
        QObject::connect(&m_later, &QTimer::timeout, this, [this] { settleSizes(); });
        m_changed.setSingleShot(true);
        m_changed.setInterval(350);
        QObject::connect(&m_changed, &QTimer::timeout, this, [this] { const QSet<QString> dirs = m_dirty; m_dirty.clear(); for (const QString& d : dirs) reread(d); });
        QObject::connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString& d) { m_dirty.insert(d); m_changed.start(); });
        m_spring.setSingleShot(true);
        m_spring.setInterval(650);
        QObject::connect(&m_spring, &QTimer::timeout, this, [this] { if (Node* n = find(m_over); n && n->dir && !n->open) toggle(n); });
        m_edge.setInterval(30);
        QObject::connect(&m_edge, &QTimer::timeout, this, [this] { scrollAtEdge(); });
    }

    void setLook(const Look& look) {
        m_look = look;
        for (Node* n : shownNodes()) n->iconAsked = false;           // another theme's icons, perhaps
        layout(false);
    }

    // How big a picture is drawn, in the screen's own pixels; which ones on screen (and a little beyond) have none that
    // big yet, the topmost first; and one that came: an empty one says there is none, and the branch is a plain one again.
    int pictureEdge() const { return int(std::ceil(boxW() * devicePixelRatioF())); }
    QStringList picturesWanted(bool all) {
        QStringList out;
        QSet<QString> near;
        const QRectF port = QRectF(viewport()->rect()).adjusted(-viewport()->width() / 2.0, -viewport()->height() / 2.0, viewport()->width() / 2.0, viewport()->height());
        for (Node* n : shownNodes()) {
            if (!shows(n) || !(all || port.intersects(boxOf(n, n->to)))) continue;
            near.insert(n->path);
            const auto it = m_pictures.constFind(n->path);
            if (it == m_pictures.constEnd() || (it->edge < pictureEdge() && std::max(it->image.width(), it->image.height()) >= it->edge - 1)) out.append(n->path);
        }
        if (m_pictures.size() > 200) m_pictures.removeIf([&](const auto& it) { return !near.contains(it.key()); });      // scrolled far away: made again from the cache
        return out;
    }
    void setPicture(const QString& path, const QImage& image, int edge) {
        Node* n = find(path);
        if (!n || n->dir) return;
        if (image.isNull()) { if (n->picture != 0) { n->picture = 0; layout(false); } return; }
        m_pictures.insert(path, {QPixmap::fromImage(image), edge});
        viewport()->update();
    }

    // the folder the tree grows from; the same one again is read anew and keeps what was open
    void setRoot(const QString& path, bool hidden) {
        if (m_root && m_root->path == path && hidden == m_hidden) { rereadOpen(); return; }
        const bool same = m_root && m_root->path == path;
        QStringList open;
        if (same) for (Node* n : shownNodes()) if (n->dir && n->open && n != m_root.get()) open.append(n->path);
        m_hidden = hidden;
        m_sizer.forget();
        if (!same) { m_selected.clear(); m_current.clear(); m_sizes.clear(); m_pictures.clear(); }
        m_root = std::make_unique<Node>();
        m_root->path = path;
        m_root->name = path == "/" ? path : QFileInfo(path).fileName();
        m_root->dir = true;
        m_root->open = true;
        fill(m_root.get());
        for (const QString& p : open) if (Node* n = find(p); n && n->dir) { n->open = true; fill(n); }
        rewatch();
        layout(false);
        verticalScrollBar()->setValue(int(m_root->to.y() - viewport()->height() / 2.0));
        horizontalScrollBar()->setValue(0);
    }
    void clear() { m_root.reset(); m_sizer.forget(); rewatch(); m_selected.clear(); viewport()->update(); }

    QStringList selected() const { return m_selected; }
    // what an action is about: a thing chosen together with the folder it is in goes with that folder, once
    QStringList chosen() const {
        const QSet<QString> all(m_selected.begin(), m_selected.end());
        QStringList out;
        for (const QString& p : m_selected) {
            bool within = false;
            for (qsizetype i = p.lastIndexOf('/'); i > 0 && !within; i = p.lastIndexOf('/', i - 1)) within = all.contains(p.left(i));
            if (!within) out.append(p);
        }
        return out;
    }
    QString current() const { return m_current; }
    bool isDir(const QString& path) const { const Node* n = find(path); return n ? n->dir : QFileInfo(path).isDir(); }
    void select(const QStringList& paths) {
        QStringList now;
        for (const QString& p : paths) if (Node* n = find(p); n && n != m_root.get()) now.append(p);
        setSelected(now, now.isEmpty() ? m_current : now.last());
    }
    void selectWhere(const std::function<bool(const QString&, bool)>& want) {     // of what shows
        QStringList now;
        for (Node* n : shownNodes()) if (n != m_root.get() && !n->rest && want(n->name, m_selected.contains(n->path))) now.append(n->path);
        setSelected(now, m_current);
    }
    void setFilter(const QString& words) { m_filter = words.toLower(); viewport()->update(); }

    // the folder at a place in the view, "" for anything else; the entry there
    QString folderAt(const QPoint& pos) const { const Node* n = nodeAt(pos); return n && n->dir ? n->path : QString(); }
    QString entryAt(const QPoint& pos) const { const Node* n = nodeAt(pos); return n && !n->rest && n != m_root.get() ? n->path : QString(); }
    void setDropAt(const QPoint& pos, bool taking) {
        const QString over = taking ? folderAt(pos) : QString();
        m_dragAt = pos;
        if (taking) m_edge.start(); else m_edge.stop();
        if (over == m_over) return;
        m_over = over;
        if (over.isEmpty()) m_spring.stop(); else m_spring.start();
        viewport()->update();
    }

    // DropView starts its drag through these
    QModelIndex indexAt(const QPoint&) const { return {}; }
    QModelIndex currentIndex() const { return {}; }
    virtual void startDrag(Qt::DropActions) {}

    // tests
    bool sized() { return m_sizer.idle() && !m_later.isActive(); }
    void openForTest(const QString& path) { if (Node* n = find(path); n && n->dir && !n->open) toggle(n); }
    QRect placeOf(const QString& path) const { const Node* n = find(path); return n ? boxOf(n, n->to).toRect() : QRect(); }
    QJsonObject json() const {
        QJsonArray nodes;
        for (const Node* n : shownNodes()) {
            const QRect r = boxOf(n, n->to).toRect();
            nodes.append(QJsonObject{{"path", n->path}, {"name", n->name}, {"dir", n->dir}, {"open", n->open}, {"size", double(sizeOf(n))}, {"rest", n->rest}, {"picture", m_pictures.contains(n->path) && n->picture > 0},
                                     {"box", QJsonArray{r.x(), r.y(), r.width(), r.height()}}});
        }
        return QJsonObject{{"nodes", nodes}, {"root", m_root ? m_root->path : QString()}};
    }

protected:
    void resizeEvent(QResizeEvent* e) override { QAbstractScrollArea::resizeEvent(e); layout(false); }

    void paintEvent(QPaintEvent*) override {
        QPainter p(viewport());
        p.setRenderHint(QPainter::Antialiasing);
        if (!m_root) return;
        const std::vector<Node*> nodes = shownNodes();
        const QRectF seen = viewport()->rect().adjusted(-20, -20, 20, 20);
        for (const Node* n : nodes) {                               // the branches, under everything
            if (!n->parent) continue;
            const QRectF a = boxOf(n->parent, now(n->parent)), b = boxOf(n, now(n));
            const QPointF from(a.right(), a.center().y()), to(b.left(), b.center().y());
            if (!QRectF(from, to).normalized().adjusted(-12, -12, 12, 12).intersects(seen)) continue;
            // straight lines with one corner, on whole pixels: a trunk the brothers share, and a twig to each
            const int x0 = int(std::lround(from.x())), y0 = int(std::lround(from.y())), x1 = int(std::lround(to.x())), y1 = int(std::lround(to.y()));
            const int trunk = x0 + (x1 - x0) / 2;
            p.fillRect(QRect(x0, y0, trunk - x0 + 1, 1), m_look.line);
            p.fillRect(QRect(trunk, std::min(y0, y1), 1, std::abs(y1 - y0) + 1), m_look.line);
            p.fillRect(QRect(trunk, y1, x1 - trunk, 1), m_look.line);
        }
        QFont font = this->font(), small = this->font();
        font.setPixelSize(textPx());
        small.setPixelSize(std::max(9, int(m_look.small * textScale())));
        const QFontMetrics fm(font), sm(small);
        const double pad = unit(10);
        for (Node* n : nodes) {
            const QRectF whole = boxOf(n, now(n)), r(whole.left(), whole.bottom() - boxH(), whole.width(), boxH());      // r: the line with the name
            if (!whole.intersects(seen)) continue;
            const bool chosen = m_selected.contains(n->path) && !n->rest, over = !m_over.isEmpty() && m_over == n->path;
            const bool faint = !m_filter.isEmpty() && !n->rest && n != m_root.get() && !n->name.toLower().contains(m_filter);
            p.setOpacity(faint ? 0.3 : 1);
            if (!n->rest) {
                p.setBrush(over ? m_look.accent : chosen ? m_look.chosen : n->dir ? m_look.folder : m_look.file);
                p.setPen(QPen(over || n->path == m_current ? m_look.accent : m_look.line, 1));
                p.drawRoundedRect(whole.adjusted(0.5, 0.5, -0.5, -0.5), m_look.radius, m_look.radius);
            }
            const QColor ink = over ? m_look.onAccent : n->rest ? m_look.dim : m_look.ink, dim = over ? m_look.onAccent : m_look.dim;
            const qint64 size = sizeOf(n);
            const QString words = n->rest ? QString() : size < 0 ? QString("…") : sizeWords ? sizeWords(size) : QString::number(size);
            const int w = words.isEmpty() ? 0 : sm.horizontalAdvance(words);
            p.setFont(small);
            p.setPen(dim);
            p.drawText(r.adjusted(pad, 0, -pad, 0), Qt::AlignVCenter | Qt::AlignRight, words);
            p.setFont(font);
            p.setPen(ink);
            double left = pad;
            const bool shown = n->picture > 0;
            const auto pic = shown ? m_pictures.constFind(n->path) : m_pictures.constEnd();
            if (pic != m_pictures.constEnd()) {                     // whole, on the ground's colour
                const QRectF frame(whole.left() + 1, whole.top() + 1, whole.width() - 2, whole.height() - boxH() - 1);
                QPainterPath round;
                round.addRoundedRect(whole.adjusted(1, 1, -1, -1), std::max(0, m_look.radius - 1), std::max(0, m_look.radius - 1));
                p.save();
                p.setClipPath(round);
                p.fillRect(frame, m_look.ground);
                QSizeF size = pic->image.size();
                if (size.width() > frame.width() || size.height() > frame.height()) size.scale(frame.size(), Qt::KeepAspectRatio);
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawPixmap(QRectF(frame.center() - QPointF(size.width() / 2, size.height() / 2), size).toAlignedRect(), pic->image);
                p.restore();
            } else if (!n->rest && iconOf) {
                if (!n->iconAsked) { n->icon = iconOf(n->path, n->dir); n->iconAsked = true; }
                const int side = shown ? int(whole.height() - boxH()) / 2 : int(textPx() * 1.25);      // its picture is on the way
                const QRectF at = shown ? QRectF(whole.center().x() - side / 2.0, whole.top() + side / 2.0, side, side) : QRectF(r.left() + pad * 0.8, r.center().y() - side / 2.0, side, side);
                n->icon.paint(&p, at.toRect());
                if (!shown) left = pad * 0.8 + side + unit(7);
            }
            const QRectF room = r.adjusted(left, 0, -pad - w - (w ? unit(8) : 0), 0);
            p.drawText(room, Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(n->name, Qt::ElideMiddle, int(room.width())));
            p.setOpacity(1);
        }
    }

    void mousePressEvent(QMouseEvent* e) override {
        Node* n = nodeAt(e->pos());
        m_pressed.clear();
        m_pan = false;
        if (e->button() == Qt::RightButton) return;                 // the menu selects what it is about
        if (e->button() != Qt::LeftButton) { e->ignore(); return; }
        m_pressAt = e->pos();
        if (!n) {                                                   // the ground: pulled, it moves the tree
            if (!(e->modifiers() & Qt::ControlModifier)) setSelected({}, m_current);
            m_pan = true;
            m_panFrom = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
            return;
        }
        m_pressed = n->path;
        m_pressedRest = n->rest > 0;
        m_wasSelected = m_selected.contains(n->path);
        if (n->rest || n == m_root.get()) return;
        if (e->modifiers() & Qt::ControlModifier) {
            QStringList now = m_selected;
            if (m_wasSelected) now.removeAll(n->path); else now.append(n->path);
            setSelected(now, n->path);
        } else if (!m_wasSelected) setSelected({n->path}, n->path);
        else setSelected(m_selected, n->path);
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (!(e->buttons() & Qt::LeftButton)) {
            viewport()->setCursor(nodeAt(e->pos()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
            return;
        }
        const QPoint by = e->pos() - m_pressAt;
        if (m_pan) {
            viewport()->setCursor(Qt::ClosedHandCursor);
            horizontalScrollBar()->setValue(m_panFrom.x() - by.x());
            verticalScrollBar()->setValue(m_panFrom.y() - by.y());
            return;
        }
        if (m_pressed.isEmpty() || m_pressedRest || (m_root && m_pressed == m_root->path) || by.manhattanLength() < QApplication::startDragDistance()) return;
        m_pressed.clear();                                          // a drag is no click: the folder stays as it was
        startDrag(Qt::CopyAction | Qt::MoveAction);
        setDropAt(QPoint(), false);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        const QString path = m_pressed;
        m_pressed.clear();
        if (m_pan) viewport()->setCursor(Qt::ArrowCursor);
        m_pan = false;
        if (e->button() != Qt::LeftButton || path.isEmpty()) return;
        Node* n = nodeAt(e->pos());
        if (!n || n->path != path || (e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) return;
        if (n->rest) { n->parent->shown += Few * 2; layout(true); return; }
        if (n != m_root.get()) setSelected({path}, path);
        if (n->dir && n != m_root.get()) toggle(n);
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        Node* n = nodeAt(e->pos());
        m_pressed.clear();
        if (e->button() != Qt::LeftButton || !n || n->rest || n == m_root.get()) return;
        setSelected({n->path}, n->path);
        if (activated) activated(n->path);
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (!m_root) return;
        Node* n = find(m_current);
        if (!n) n = m_root.get();
        Node* to = nullptr;
        switch (e->key()) {
        case Qt::Key_Left: if (n->dir && n->open && n != m_root.get()) toggle(n); else to = n->parent; break;
        case Qt::Key_Right:
            if (n->dir && !n->open) toggle(n);
            else if (n->dir) { const auto k = shownKids(n); if (!k.empty()) to = k[k.size() / 2]; }
            break;
        case Qt::Key_Up: case Qt::Key_Down: {                       // the next one above or below in the same column, whoever's it is
            const bool down = e->key() == Qt::Key_Down;
            for (Node* o : shownNodes())
                if (o != n && o->to.x() == n->to.x() && (down ? o->to.y() > n->to.y() : o->to.y() < n->to.y()) &&
                    (!to || std::abs(o->to.y() - n->to.y()) < std::abs(to->to.y() - n->to.y()))) to = o;
            break;
        }
        default: QAbstractScrollArea::keyPressEvent(e); return;
        }
        if (to && to->rest) { to->parent->shown += Few * 2; layout(true); return; }
        if (to) { setSelected(to == m_root.get() ? QStringList() : QStringList{to->path}, to->path); reveal(to); }
    }

private:
    struct Node {
        QString path, name;
        bool dir = false, link = false, open = false, inOrder = false;
        qint64 bytes = 0;                                           // a file's own; a folder's is in m_sizes
        int rest = 0, shown = Few;
        Node* parent = nullptr;
        std::vector<std::unique_ptr<Node>> kids;
        std::unique_ptr<Node> others;                               // "N more", when there are
        int picture = -1;                                           // shows itself: 1, does not: 0, not looked at yet: -1
        qint64 when = 0;
        QIcon icon;
        bool iconAsked = false;
        QPointF from, to;                                           // the box's left middle, where it was and where it goes
        bool placed = false;
    };
    std::unique_ptr<Node> m_root;
    Look m_look;
    Sizer m_sizer;
    QHash<QString, qint64> m_sizes;
    struct Picture { QPixmap image; int edge = 0; };
    QHash<QString, Picture> m_pictures;
    QStringList m_selected;
    QString m_current, m_over, m_filter, m_pressed;
    QSet<QString> m_dirty;
    bool m_hidden = false, m_pan = false, m_pressedRest = false, m_wasSelected = false;
    QPoint m_pressAt, m_panFrom, m_dragAt;
    QVariantAnimation m_move;
    double m_t = 1;
    QTimer m_later, m_changed, m_spring, m_edge;
    QFileSystemWatcher m_watcher;
    QSizeF m_all;

    double unit(double n) const { return n * m_look.unit; }
    double textScale() const { return std::clamp(1.0 + (m_look.zoom - 1.0) * 0.5, 0.8, 2.0); }
    int textPx() const { return std::max(9, int(std::lround(m_look.font * textScale()))); }
    double boxW() const { return unit(190) * textScale(); }
    double boxH() const { return std::max(unit(26), textPx() * 1.75) * std::max(1.0, m_look.zoom * 0.8); }
    double rowH() const { return boxH() + unit(6); }
    double gapW() const { return unit(46) * textScale(); }

    QPointF now(const Node* n) const { return n->from + (n->to - n->from) * m_t; }
    double pictureH() const { return boxW() * 0.58; }
    bool shows(Node* n) const {
        if (n->picture < 0) n->picture = !n->rest && !n->dir && pictured && pictured(n->path);
        return n->picture > 0;
    }
    double highOf(const Node* n) const { return boxH() + (n->picture > 0 ? pictureH() : 0); }
    QRectF boxOf(const Node* n, const QPointF& at) const {
        const double h = highOf(n);
        return QRectF(at.x() - horizontalScrollBar()->value(), at.y() - h / 2 - verticalScrollBar()->value(), boxW(), h);
    }
    qint64 sizeOf(const Node* n) const { return n->rest ? -1 : n->dir ? m_sizes.value(n->path, -1) : n->bytes; }

    static void walk(Node* n, std::vector<Node*>& out) {
        out.push_back(n);
        if (!n->open) return;
        for (Node* k : shownKids(n)) walk(k, out);
    }
    static std::vector<Node*> shownKids(const Node* n) {
        std::vector<Node*> out;
        for (size_t i = 0; i < n->kids.size() && int(i) < n->shown; ++i) out.push_back(n->kids[i].get());
        if (n->others) out.push_back(n->others.get());
        return out;
    }
    std::vector<Node*> shownNodes() const { std::vector<Node*> out; if (m_root) walk(m_root.get(), out); return out; }
    Node* find(const QString& path) const {
        if (!m_root || path.isEmpty()) return nullptr;
        Node* at = m_root.get();
        while (at && at->path != path) {
            Node* in = nullptr;
            for (const auto& k : at->kids) if (path == k->path || path.startsWith(k->path + "/")) { in = k.get(); break; }
            at = in;
        }
        return at;
    }
    Node* nodeAt(const QPoint& pos) const {
        for (Node* n : shownNodes()) if (boxOf(n, now(n)).contains(pos)) return n;
        return nullptr;
    }

    // what is in the folder now; an entry known already keeps its branch
    void fill(Node* n) {
        std::vector<std::unique_ptr<Node>> before = std::move(n->kids);
        n->kids.clear();
        QHash<QString, int> had;
        for (size_t i = 0; i < before.size(); ++i) had.insert(before[i]->name, int(i));
        const QByteArray raw = QFile::encodeName(n->path);
        bool changed = false;
        QStringList weigh;
        if (DIR* d = opendir(raw.constData())) {
            while (dirent* e = readdir(d)) {
                const QByteArray entry(e->d_name);
                if (entry == "." || entry == ".." || (!m_hidden && entry.startsWith('.'))) continue;
                const QString name = QFile::decodeName(entry);
                struct stat st;
                if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
                std::unique_ptr<Node> k;
                if (const int at = had.value(name, -1); at >= 0 && before[at]) k = std::move(before[at]);
                else { k = std::make_unique<Node>(); changed = true; }
                k->name = name;
                k->path = (n->path == "/" ? QString() : n->path) + "/" + name;
                k->parent = n;
                k->link = S_ISLNK(st.st_mode);
                k->bytes = qint64(st.st_blocks) * 512;
                if (const qint64 when = qint64(st.st_mtim.tv_sec) * 1000 + st.st_mtim.tv_nsec / 1000000; when != k->when) {      // written again: another picture
                    k->when = when;
                    k->picture = -1;
                    m_pictures.remove(k->path);
                }
                struct stat to;
                k->dir = S_ISDIR(st.st_mode) || (k->link && fstatat(dirfd(d), e->d_name, &to, 0) == 0 && S_ISDIR(to.st_mode));
                if (!k->dir) { k->open = false; k->kids.clear(); k->others.reset(); }
                if (k->link && k->dir) m_sizes.insert(k->path, 0);  // what it points to is counted where it is
                else if (k->dir && !m_sizes.contains(k->path)) weigh.append(k->path);
                n->kids.push_back(std::move(k));
            }
            closedir(d);
        }
        for (const auto& b : before) if (b) changed = true;
        if (changed) n->inOrder = false;
        order(n);
        if (!m_sizes.contains(n->path)) weigh.prepend(n->path);     // asked first, answered last: its parts matter more
        if (!weigh.isEmpty() && !(asleep && asleep(n->path))) m_sizer.ask(weigh);
    }
    // The heaviest first. Folders not weighed yet stand in front, by name, until all of them are: one change of places, not many.
    void order(Node* n) {
        if (n->inOrder) return;
        bool whole = true;
        for (const auto& k : n->kids) if (sizeOf(k.get()) < 0) whole = false;
        std::stable_sort(n->kids.begin(), n->kids.end(), [&](const auto& a, const auto& b) {
            if (whole) { const qint64 x = sizeOf(a.get()), y = sizeOf(b.get()); if (x != y) return x > y; }
            else if (a->dir != b->dir) return a->dir;
            else if (!a->dir && a->bytes != b->bytes) return a->bytes > b->bytes;
            return QString::localeAwareCompare(a->name.toLower(), b->name.toLower()) < 0;
        });
        n->inOrder = whole;
    }
    void weighed(const QString& path, qint64 n) {
        m_sizes.insert(path, n);
        if (!m_later.isActive()) m_later.start();                   // many answers, one drawing
    }
    void settleSizes() {
        for (Node* n : shownNodes()) if (n->dir && n->open) order(n);
        layout(true);
    }
    void toggle(Node* n) {
        const double was = now(n).y() - verticalScrollBar()->value();
        n->open = !n->open;
        if (n->open) { n->shown = Few; fill(n); }
        rewatch();
        layout(true);
        verticalScrollBar()->setValue(int(std::lround(n->to.y() - was)));      // what was clicked stays under the pointer
        if (n->open && !n->kids.empty()) {
            const int right = int(n->to.x() + 2 * boxW() + gapW() + unit(20));
            if (right > horizontalScrollBar()->value() + viewport()->width()) horizontalScrollBar()->setValue(right - viewport()->width());
        }
        if (selectionChanged) selectionChanged();
    }
    void rewatch() {
        QStringList want, have = m_watcher.directories();
        for (Node* n : shownNodes()) if (n->dir && n->open && want.size() < 256) want.append(n->path);
        for (const QString& d : have) if (!want.contains(d)) m_watcher.removePath(d);
        for (const QString& d : want) if (!have.contains(d)) m_watcher.addPath(d);
    }
    void reread(const QString& dir) {
        Node* n = find(dir);
        if (!n || !n->open) return;
        fill(n);
        QStringList again;                                          // it and what holds it weigh something else now
        for (Node* up = n; up; up = up->parent) { again.prepend(up->path); up->inOrder = false; }
        if (!(asleep && asleep(dir))) m_sizer.ask(again);
        QStringList left;
        for (const QString& p : std::as_const(m_selected)) if (find(p)) left.append(p);
        rewatch();
        layout(true);
        if (left != m_selected) setSelected(left, find(m_current) ? m_current : dir);
    }
    void rereadOpen() {
        QStringList open;
        for (Node* n : shownNodes()) if (n->dir && n->open) open.append(n->path);
        for (const QString& p : open) if (Node* n = find(p)) fill(n);
        QStringList left;
        for (const QString& p : std::as_const(m_selected)) if (find(p)) left.append(p);
        rewatch();
        layout(true);
        if (left != m_selected) setSelected(left, find(m_current) ? m_current : QString());
    }

    void layout(bool moving) {
        if (!m_root) return;
        double row = 0;
        int deepest = 0;
        std::function<double(Node*, int)> place = [&](Node* n, int depth) -> double {
            deepest = std::max(deepest, depth);
            const QPointF was = n->placed ? now(n) : n->parent ? n->parent->from : QPointF();
            const int over = int(n->kids.size()) - n->shown;
            if (n->open && over > 0) {
                if (!n->others) { n->others = std::make_unique<Node>(); n->others->parent = n; }
                n->others->rest = over;
                n->others->path = n->path + "/\n";                  // no file's name
                n->others->name = QString("%1 more").arg(over);
            } else n->others.reset();
            n->from = was;
            double y;
            const auto kids = n->open ? shownKids(n) : std::vector<Node*>();
            if (kids.empty()) { shows(n); y = row + highOf(n) / 2; row += highOf(n) + unit(6); }
            else {
                double first = 0, last = 0;
                for (size_t i = 0; i < kids.size(); ++i) { const double k = place(kids[i], depth + 1); if (i == 0) first = k; last = k; }
                y = (first + last) / 2;
            }
            n->to = QPointF(unit(14) + depth * (boxW() + gapW()), y);
            return y;
        };
        place(m_root.get(), 0);
        const double high = row, port = viewport()->height(), top = std::max(unit(10), (port - high) / 2) + unit(3);
        const bool first = !m_root->placed;
        for (Node* n : shownNodes()) { n->to.setY(top + n->to.y()); if (first || !moving) n->from = n->to; n->placed = true; }
        m_all = QSizeF(unit(28) + deepest * (boxW() + gapW()) + boxW(), std::max(port, high + unit(20)));
        horizontalScrollBar()->setPageStep(viewport()->width());
        horizontalScrollBar()->setSingleStep(int(unit(30)));
        horizontalScrollBar()->setRange(0, std::max(0, int(m_all.width()) - viewport()->width()));
        verticalScrollBar()->setPageStep(viewport()->height());
        verticalScrollBar()->setSingleStep(int(rowH()));
        verticalScrollBar()->setRange(0, std::max(0, int(m_all.height()) - viewport()->height()));
        m_move.stop();
        if (moving && !first && isVisible() && style()->styleHint(QStyle::SH_Widget_Animation_Duration) > 0) { m_t = 0; m_move.start(); }
        else m_t = 1;
        viewport()->update();
        if (wantPictures) wantPictures();
    }
    void reveal(const Node* n) {
        const QRect r = boxOf(n, n->to).toRect(), v = viewport()->rect().adjusted(10, 10, -10, -10);
        if (r.top() < v.top()) verticalScrollBar()->setValue(verticalScrollBar()->value() + r.top() - v.top());
        else if (r.bottom() > v.bottom()) verticalScrollBar()->setValue(verticalScrollBar()->value() + r.bottom() - v.bottom());
        if (r.left() < v.left()) horizontalScrollBar()->setValue(horizontalScrollBar()->value() + r.left() - v.left());
        else if (r.right() > v.right()) horizontalScrollBar()->setValue(horizontalScrollBar()->value() + r.right() - v.right());
    }
    void scrollAtEdge() {
        const int near = int(unit(36)), step = int(unit(14));
        const QSize v = viewport()->size();
        if (m_dragAt.y() < near) verticalScrollBar()->setValue(verticalScrollBar()->value() - step);
        else if (m_dragAt.y() > v.height() - near) verticalScrollBar()->setValue(verticalScrollBar()->value() + step);
        if (m_dragAt.x() < near) horizontalScrollBar()->setValue(horizontalScrollBar()->value() - step);
        else if (m_dragAt.x() > v.width() - near) horizontalScrollBar()->setValue(horizontalScrollBar()->value() + step);
    }
    void setSelected(const QStringList& now, const QString& current) {
        const bool other = now != m_selected;
        m_selected = now;
        m_current = current;
        viewport()->update();
        if (other && selectionChanged) selectionChanged();
    }
};

}  // namespace spacetree
