// diag.hpp — DIAGNOSTICS: the machine as a rack of framed modules, each with its name cut into the frame's top edge:
// lit segments, oscilloscope traces and the cores as a spectrum. As many columns as there is room for.
#pragma once
#include "ui.hpp"

#include <sys/utsname.h>

namespace vitals {

struct Gpu { QString name, state; double use = -1, c = 0, memUsed = 0, memTotal = 0, watts = 0, fan = -1; };
struct Battery { bool there = false; double pct = 0, watts = 0, health = 0; int cycles = 0; QString status; };
struct Detail {                                                     // what only this view shows; read while it is in front of you
    QString host, kernel, profile, model, governor;
    qint64 throttled = 0;
    double low = 0, high = 0;                                       // GHz, the slowest and the fastest core
    QList<Sensor> heat, fans;
    QList<Gpu> gpus;
    Battery cell;
    double zram = 0;                                                // how many times smaller it is than what it holds
};
inline Detail detail(const Meter& m) {
    Detail d;
    const QString sys = m.sys, proc = m.proc;
    auto word = [](const QString& f) { return QString::fromUtf8(slurp(f)).trimmed(); };
    auto num = [&](const QString& f, double by = 1) { return word(f).toDouble() / by; };
    auto in = [](const QString& dir, const QStringList& like) { return QDir(dir).entryList(like, QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::Name); };
    utsname u{};
    if (uname(&u) == 0) d.host = QString::fromLocal8Bit(u.nodename), d.kernel = QString::fromLocal8Bit(u.release);
    d.profile = word(sys + "/firmware/acpi/platform_profile");
    static const QString model = [&] { for (const QByteArray& l : slurp(proc + "/cpuinfo").split('\n')) if (l.startsWith("model name")) return QString::fromUtf8(l.mid(l.indexOf(':') + 1)).simplified(); return QString(); }();
    d.model = model, d.governor = word(sys + "/devices/system/cpu/cpu0/cpufreq/scaling_governor");
    for (int i = 0; i < m.now.cores.size(); ++i) {
        const QString c = QString("%1/devices/system/cpu/cpu%2/").arg(sys).arg(i);
        if (const double g = num(c + "cpufreq/scaling_cur_freq", 1e6); g > 0) d.low = d.low > 0 ? std::min(d.low, g) : g, d.high = std::max(d.high, g);
        d.throttled += word(c + "thermal_throttle/core_throttle_count").toLongLong();
    }
    QHash<QString, int> same;
    for (const QString& h : in(sys + "/class/hwmon", {"hwmon*"})) {
        const QString dir = sys + "/class/hwmon/" + h + "/", chip = kindOf(word(dir + "name"));
        for (const QString& f : in(dir, {"temp*_input"})) {
            const QString one = dir + QString(f).remove("_input");
            const double c = num(one + "_input", 1000), max = num(one + "_max", 1000), crit = num(one + "_crit", 1000);
            if (c <= 0 || c > 150) continue;
            QString name = (chip + " " + word(one + "_label")).trimmed().toUpper();
            if (const int k = ++same[name]; k > 1) name += QString(" %1").arg(k);
            d.heat << Sensor{name, c, crit > 40 && crit < 130 ? crit : max > 40 && max < 130 ? max : 100};
        }
    }
    d.fans = m.now.fans;
    for (const QString& c : in(sys + "/class/drm", {"card?"})) {
        const QString dev = sys + "/class/drm/" + c + "/device/";
        if (word(dev + "vendor") == "0x10de" && word(dev + "power/runtime_status") == "suspended") { Gpu g; g.name = "NVIDIA", g.state = "asleep", d.gpus << g; continue; }      // and it is left so
        if (!QFile::exists(dev + "gpu_busy_percent")) continue;
        Gpu g;
        g.name = word(dev + "vendor") == "0x1002" ? "AMD " + c : c, g.state = word(dev + "power_dpm_force_performance_level"), g.use = num(dev + "gpu_busy_percent", 100);
        g.memUsed = num(dev + "mem_info_vram_used"), g.memTotal = num(dev + "mem_info_vram_total");
        for (const QString& h : in(dev + "hwmon", {"hwmon*"})) {
            const QString w = dev + "hwmon/" + h + "/";
            g.c = num(w + "temp1_input", 1000), g.watts = num(w + "power1_average", 1e6);
            if (g.watts <= 0) g.watts = num(w + "power1_input", 1e6);
        }
        d.gpus << g;
    }
    for (const QString& b : in(sys + "/class/power_supply", {"BAT*"})) {
        const QString w = sys + "/class/power_supply/" + b + "/";
        Battery& e = d.cell;
        double full = num(w + "energy_full"), design = num(w + "energy_full_design");
        if (full <= 0 || design <= 0) full = num(w + "charge_full"), design = num(w + "charge_full_design");
        e.there = true, e.pct = num(w + "capacity"), e.status = word(w + "status"), e.cycles = word(w + "cycle_count").toInt(), e.health = design > 0 ? full / design : 0;
        e.watts = QFile::exists(w + "power_now") ? num(w + "power_now", 1e6) : num(w + "current_now", 1e6) * num(w + "voltage_now", 1e6);
        break;
    }
    double whole = 0, small = 0;
    for (const QString& z : in(sys + "/block", {"zram*"})) { const QStringList f = word(sys + "/block/" + z + "/mm_stat").simplified().split(' '); whole += f.value(0).toDouble(), small += f.value(1).toDouble(); }
    d.zram = small > 0 ? whole / small : 0;
    return d;
}

}  // namespace vitals

namespace ui {

class Diag : public QAbstractScrollArea {
public:
    vitals::Meter& m;
    vitals::Detail d;
    QList<vitals::Gpu> asked;                                       // the cards that a program has to be asked about
    QStringList shown;                                              // the modules' names, for the tests
    explicit Diag(vitals::Meter& x) : m(x) { setFrameShape(NoFrame); setFocusPolicy(Qt::StrongFocus); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); }
    QString words() const {                                         // the same, to be read by NOX
        QStringList s{d.host + ", " + d.kernel, d.model + (d.governor.isEmpty() ? "" : ", governor " + d.governor), QString("load %1 %2 %3, processor %4%").arg(m.now.load[0]).arg(m.now.load[1]).arg(m.now.load[2]).arg(qRound(m.now.cpu * 100))};
        for (const auto& x : d.heat) s << QString("%1: %2 °C (limit %3)").arg(x.name).arg(qRound(x.now)).arg(qRound(x.high));
        for (const auto& x : d.fans) s << QString("%1: %2 rpm").arg(x.name).arg(qRound(x.now));
        for (const auto& g : d.gpus + asked) s << QString("GPU %1 %2: load %3%, %4 °C, memory %5 of %6 GB, %7 W").arg(g.name, g.state).arg(qRound(std::max(0.0, g.use) * 100)).arg(qRound(g.c)).arg(gb(g.memUsed), gb(g.memTotal)).arg(g.watts, 0, 'f', 1);
        s << "memory: " + gb(m.now.memUsed) + " of " + gb(m.now.memTotal) + " GB, swap " + gb(m.now.swapUsed) + " of " + gb(m.now.swapTotal) + " GB";
        if (d.cell.there) s << QString("battery: %1%, %2, health %3%").arg(qRound(d.cell.pct)).arg(d.cell.status.toLower()).arg(qRound(d.cell.health * 100));
        return s.join('\n');
    }
    void read() { d = vitals::detail(m); fit(); viewport()->update(); }
    void fit() {
        airy = 1, modules(), place();
        if (const double spare = viewport()->height() - longest; spare > 0 && longest > 0) airy = 1 + std::min(0.45, spare / longest * 0.9), modules(), place();
        if (longest > viewport()->height() && airy > 1) airy = 1, modules(), place();
        shown.clear();
        for (const Module& x : std::as_const(all)) shown << x.name;
    }
protected:
    struct Module { QString name, note; double h = 0; std::function<void(QPainter&, QRectF)> draw; bool grows = false; };
    QList<Module> all;
    static double unit(double n) { return n * ink.u; }
    static QFont big(int size) { QFont f = face(size); if (QFontDatabase::hasFamily(ink.display)) f.setFamily(ink.display); return f; }
    static QColor heat(double f) { return f >= 0.9 ? ink.critical : f >= 0.7 ? ink.amber : ink.fg; }
    static QString gb(double b) { return b > 0 ? QString::number(b / 1073741824, 'f', 1) : QString("0"); }

    static void led(QPainter& p, QRectF r, double value, bool ramp) {      // a lit segment has the colour of its place
        const double step = unit(8), w = unit(6);
        const int n = std::max(4, int((r.width() + step - w) / step));
        for (int i = 0; i < n; ++i) {
            const double pos = double(i + 1) / n;
            p.fillRect(QRectF(r.left() + i * step, r.top(), w, r.height()), pos <= std::clamp(value, 0.0, 1.0) + 0.5 / n ? ramp ? heat(pos) : ink.fg : ink.raised);
        }
    }
    static void scope(QPainter& p, QRectF r, const QList<float>& v, int most, double top, QColor c) {
        p.setPen(ink.raised);
        for (int i = 0; i <= 10; ++i) { const double x = qRound(r.left() + i * (r.width() - 1) / 10); p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom())); }
        for (int i = 0; i <= 4; ++i) { const double y = qRound(r.top() + i * r.height() / 4); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y)); }
        if (v.size() < 2) return;
        const double step = r.width() / (most - 1);
        QPolygonF line;
        for (int i = 0; i < v.size(); ++i) line << QPointF(r.right() - (int(v.size()) - 1 - i) * step, r.bottom() - 2 - std::clamp(double(v[i]) / top, 0.0, 1.0) * (r.height() - 4));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (const auto& [w, a] : {std::pair{4.0, 0.18}, std::pair{1.5, 1.0}}) p.setPen(QPen(faded(c, a), unit(w))), p.drawPolyline(line);
        p.restore();
    }
    static inline double airy = 1;                                  // 1..1.45: a tall window gives its room to the rows and the segments too
    static double readoutH() { return unit(21) * airy; }
    static double coresH() { return unit(100) * airy; }
    static void readout(QPainter& p, QRectF r, const QString& name, double value, const QString& say, bool ramp = true) {
        const double a = std::min(unit(132), r.width() * 0.4), b = unit(80);
        p.setFont(big(13)), p.setPen(ink.dim), text(p, QRectF(r.left(), r.top(), a - unit(8), readoutH()), Qt::AlignVCenter, name);
        led(p, QRectF(r.left() + a, r.top() + (readoutH() - unit(12) * airy) / 2, r.width() - a - b, unit(12) * airy), value, ramp);
        p.setFont(big(15)), p.setPen(ramp ? heat(value) : ink.fg), text(p, QRectF(r.right() - b, r.top(), b, readoutH()), Qt::AlignVCenter | Qt::AlignRight, say);
    }
    static void quiet(QPainter& p, QRectF r, const QString& s, QColor c = ink.dim) { p.setFont(big(13)), p.setPen(c), text(p, QRectF(r.left(), r.top(), r.width(), unit(18)), Qt::AlignVCenter, s); }

    void modules() {
        const vitals::Now& n = m.now;
        all.clear();
        all << Module{"CPU", d.model, unit(22 + 48 + 8 + 14) + coresH(), [this](QPainter& p, QRectF r) {
            const vitals::Now& now = m.now;
            quiet(p, r, QString("LOAD %1 %2 %3").arg(now.load[0], 0, 'f', 2).arg(now.load[1], 0, 'f', 2).arg(now.load[2], 0, 'f', 2) + (d.governor.isEmpty() ? QString() : "   GOV " + d.governor.toUpper()) + (d.throttled > 0 ? QString("   THROTTLED ×%1").arg(d.throttled) : QString()), d.throttled > 0 ? ink.amber : ink.dim);
            if (d.high > 0) { p.setFont(big(13)), p.setPen(ink.dim); text(p, QRectF(r.left(), r.top(), r.width(), unit(18)), Qt::AlignVCenter | Qt::AlignRight, QString("%1–%2 GHz").arg(d.low, 0, 'f', 1).arg(d.high, 0, 'f', 1)); }
            const double tall = std::max(unit(48), r.height() - unit(22 + 8 + 14) - coresH());      // the trace takes what room is left
            scope(p, QRectF(r.left(), r.top() + unit(22), r.width(), tall), m.cpu.v, m.cpu.most, 1, ink.fg);
            const int k = int(now.cores.size());
            if (!k) return;
            const double top = r.top() + unit(22 + 8) + tall, step = r.width() / k, w = std::min(unit(24), std::max(2.0, step - unit(k > 32 ? 1 : 4))), sg = unit(2), sh = coresH() / 10 - sg;
            for (int i = 0; i < k; ++i) {                           // the cores, like a spectrum analyser
                const double x = r.left() + i * step + (step - w) / 2;
                for (int s = 0; s < 10; ++s) { const double pos = (10 - s) / 10.0; p.fillRect(QRectF(x, top + s * (sh + sg), w, sh), pos <= now.cores[i] + 0.05 ? heat(pos) : ink.raised); }
                if (step >= unit(13)) p.setFont(big(11)), p.setPen(ink.faint), p.drawText(QRectF(x - unit(4), top + 10 * (sh + sg), w + unit(8), unit(14)), Qt::AlignCenter, QString("%1").arg(i, 2, 10, QChar('0')));
            }
        }, true};
        double peak = 0;
        for (const auto& s : d.heat) peak = std::max(peak, s.now);
        all << Module{"THERMAL", peak > 0 ? QString("PEAK %1°C").arg(qRound(peak)) : QString("NO SENSORS"), unit(48 + 6) + (d.heat.size() + d.fans.size()) * readoutH(), [this](QPainter& p, QRectF r) {
            const double tall = std::max(unit(48), r.height() - unit(6) - (d.heat.size() + d.fans.size()) * readoutH());
            scope(p, QRectF(r.left(), r.top(), r.width(), tall), m.kept.value("PEAK").v, 120, 105, ink.amber);
            r.setTop(r.top() + tall + unit(6));
            for (const auto& s : d.heat) readout(p, r, s.name, s.now / s.high, QString("%1°C").arg(qRound(s.now))), r.setTop(r.top() + readoutH());
            for (const auto& s : d.fans) readout(p, r, s.name, s.now / 6500, s.now > 0 ? QString("%1 RPM").arg(qRound(s.now)) : QString("OFF"), false), r.setTop(r.top() + readoutH());
        }, true};
        for (const vitals::Gpu& g : d.gpus + asked) {
            const bool rest = g.watts > 0 || g.fan >= 0;
            all << Module{"GPU", (g.name + (g.state.isEmpty() ? "" : " · " + g.state)).toUpper(), readoutH() * (1 + (g.c > 0) + (g.memTotal > 0)) + (rest ? unit(18) : 0), [g, rest](QPainter& p, QRectF r) {
                auto next = [&] { r.setTop(r.top() + readoutH()); };
                readout(p, r, "LOAD", std::max(0.0, g.use), g.use < 0 ? QString("–") : QString("%1%").arg(qRound(g.use * 100))), next();
                if (g.c > 0) readout(p, r, "CORE", g.c / 100, QString("%1°C").arg(qRound(g.c))), next();
                if (g.memTotal > 0) readout(p, r, "VRAM", g.memUsed / g.memTotal, gb(g.memUsed) + "/" + gb(g.memTotal) + "G", false), next();
                if (rest) quiet(p, r, (g.watts > 0 ? QString::number(g.watts, 'f', 1) + " W" : QString()) + (g.fan >= 0 ? QString("   FAN %1%").arg(qRound(g.fan)) : QString()));
            }};
        }
        all << Module{"MEMORY", gb(n.memTotal) + "G INSTALLED", readoutH() * (1 + (n.swapTotal > 0)) + (d.zram > 0 ? unit(18) : 0), [this](QPainter& p, QRectF r) {
            const vitals::Now& now = m.now;
            readout(p, r, "RAM", now.memTotal > 0 ? now.memUsed / now.memTotal : 0, gb(now.memUsed) + "G"), r.setTop(r.top() + readoutH());
            if (now.swapTotal > 0) readout(p, r, d.zram > 0 ? "SWAP · ZRAM" : "SWAP", now.swapUsed / now.swapTotal, gb(now.swapUsed) + "G"), r.setTop(r.top() + readoutH());
            if (d.zram > 0) quiet(p, r, QString("ZRAM RATIO ×%1").arg(d.zram, 0, 'f', 1));
        }};
        if (d.cell.there) all << Module{"POWER CELL", d.cell.status.toUpper(), unit(42 + 6 + 16), [this](QPainter& p, QRectF r) {
            const vitals::Battery& c = d.cell;
            const QString s = QString("%1%").arg(qRound(c.pct));
            p.setFont(big(34)), p.setPen(c.pct <= 15 ? ink.critical : ink.fg), text(p, QRectF(r.left(), r.top(), r.width(), unit(42)), Qt::AlignVCenter, s);
            const double x = QFontMetricsF(p.font()).horizontalAdvance(s) + unit(18);
            quiet(p, QRectF(r.left() + x, r.top() + unit(3), r.width() - x, 0), c.watts > 0.05 ? QString::number(c.watts, 'f', 1) + (c.status == "Charging" ? " W IN" : " W DRAW") : QString("NO DRAW"));
            quiet(p, QRectF(r.left() + x, r.top() + unit(21), r.width() - x, 0), (c.health > 0 ? QString("HEALTH %1%").arg(qRound(c.health * 100)) : QString()) + (c.cycles > 0 ? QString("  ·  %1 CYCLES").arg(c.cycles) : QString()), c.health > 0 && c.health < 0.7 ? ink.amber : ink.dim);
            led(p, QRectF(r.left(), r.top() + unit(48), r.width(), unit(16)), c.pct / 100, false);
        }};
    }
    QList<QRectF> at;
    double longest = 0;                                             // the tallest column, before any grows
    double headerH() const { return unit(60); }
    void place() {                                                  // each into the column that is shorter so far
        const double W = viewport()->width() - unit(2), gap = unit(12);
        const int k = std::max(1, std::min(3, int(W / unit(350))));
        const double w = (W - gap * (k - 1)) / k;
        QList<double> y(k, headerH() + unit(6));
        QList<int> in, tall(k, -1);                                 // each one's column; the one in a column that may grow
        at.clear();
        for (const Module& x : std::as_const(all)) {
            const int c = int(std::min_element(y.begin(), y.end()) - y.begin());
            at << QRectF(1 + c * (w + gap), y[c], w, x.h + unit(28));
            y[c] += x.h + unit(28) + unit(16);
            if (x.grows && tall[c] < 0) tall[c] = int(in.size());
            in << c;
        }
        longest = *std::max_element(y.begin(), y.end()) - unit(15);
        for (int c = 0; c < k; ++c) {                               // the rack ends where the view does
            const double more = std::min(unit(260), viewport()->height() - (y[c] - unit(15)));
            if (more <= 0 || tall[c] < 0) continue;
            at[tall[c]].setHeight(at[tall[c]].height() + more), y[c] += more;
            for (int i = tall[c] + 1; i < at.size(); ++i) if (in[i] == c) at[i].translate(0, more);
        }
        const int whole = int(*std::max_element(y.begin(), y.end()) - unit(14)), h = viewport()->height();
        verticalScrollBar()->setRange(0, std::max(0, whole - h)), verticalScrollBar()->setPageStep(h), verticalScrollBar()->setSingleStep(px(40));
    }
    void resizeEvent(QResizeEvent*) override { fit(); }
    void scrollContentsBy(int, int) override { viewport()->update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(viewport());
        p.fillRect(viewport()->rect(), ink.bg);
        p.translate(0, -verticalScrollBar()->value());
        const vitals::Now& n = m.now;
        double x = viewport()->width() - unit(6);
        const double mem = n.memTotal > 0 ? n.memUsed / n.memTotal : 0;
        for (const auto& [name, say, f] : {std::tuple{QString("RAM"), QString("%1%").arg(qRound(mem * 100)), mem}, std::tuple{QString("TEMP"), QString("%1°").arg(qRound(n.temp())), n.temp() / 100}, std::tuple{QString("CPU"), QString("%1%").arg(qRound(n.cpu * 100)), n.cpu}}) {
            p.setFont(big(34));
            const double w = std::max(QFontMetricsF(p.font()).horizontalAdvance("100%"), 1.0);      // the room of the widest: nothing jumps
            p.setPen(heat(f)), p.drawText(QRectF(x - w, unit(14), w, unit(40)), Qt::AlignRight | Qt::AlignVCenter, say);
            p.setFont(big(12)), p.setPen(ink.dim), p.drawText(QRectF(x - w, 0, w, unit(15)), Qt::AlignRight | Qt::AlignVCenter, name);
            x -= w + unit(18);
        }
        p.setFont(big(26)), p.setPen(ink.fg), text(p, QRectF(unit(4), unit(2), x - unit(4), unit(32)), Qt::AlignVCenter, d.host.toUpper());
        p.setFont(big(13)), p.setPen(ink.dim), text(p, QRectF(unit(4), unit(34), x - unit(4), unit(18)), Qt::AlignVCenter, d.kernel + "  //  UP " + cats::span(qint64(n.uptime)).toUpper() + (d.profile.isEmpty() ? "" : "  //  " + d.profile.toUpper()));
        for (int i = 0; i < all.size() && i < at.size(); ++i) frame(p, at[i], all[i]);
    }
    static void frame(QPainter& p, const QRectF& r, const Module& x) {
        const double round = std::min(unit(10), double(ink.radius));
        const QRectF e = r.adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(ink.lineDim), p.setBrush(Qt::NoBrush);
        if (round > 0) p.save(), p.setRenderHint(QPainter::Antialiasing), p.drawRoundedRect(e, round, round), p.restore();
        else {                                                      // square looks have brighter corners
            p.drawRect(r.adjusted(0, 0, -1, -1));
            p.setPen(ink.dim);
            const double s = unit(8);
            for (int cx : {0, 1}) for (int cy : {0, 1}) { const QPointF o(cx ? r.right() - 1 : r.left(), cy ? r.bottom() - 1 : r.top()); p.drawLine(o, o + QPointF(cx ? -s : s, 0)), p.drawLine(o, o + QPointF(0, cy ? -s : s)); }
        }
        const QString name = "[ " + x.name + " ]";
        QFont a = big(15), b = big(12);
        const double wa = QFontMetricsF(a).horizontalAdvance(name), room = r.width() - unit(34) - wa, wb = x.note.isEmpty() ? 0 : std::min(room, QFontMetricsF(b).horizontalAdvance(x.note) + unit(2));
        const QRectF cut(r.left() + unit(11), r.top() - unit(10), wa + (wb > 0 ? wb + unit(8) : 0) + unit(10), unit(20));
        p.fillRect(cut, ink.bg);
        p.setFont(a), p.setPen(ink.fg), p.drawText(QRectF(cut.left() + unit(5), cut.top(), wa + 1, cut.height()), Qt::AlignVCenter, name);
        if (wb > 0) p.setFont(b), p.setPen(ink.dim), text(p, QRectF(cut.left() + unit(5) + wa + unit(8), cut.top(), wb, cut.height()), Qt::AlignVCenter, x.note);
        x.draw(p, r.adjusted(unit(14), unit(16), -unit(14), -unit(12)));
    }
    void keyPressEvent(QKeyEvent* e) override {
        QScrollBar* v = verticalScrollBar();
        switch (e->key()) {
        case Qt::Key_Down: v->triggerAction(QAbstractSlider::SliderSingleStepAdd); return;
        case Qt::Key_Up: v->triggerAction(QAbstractSlider::SliderSingleStepSub); return;
        case Qt::Key_PageDown: v->triggerAction(QAbstractSlider::SliderPageStepAdd); return;
        case Qt::Key_PageUp: v->triggerAction(QAbstractSlider::SliderPageStepSub); return;
        }
        e->ignore();
    }
};

}  // namespace ui
