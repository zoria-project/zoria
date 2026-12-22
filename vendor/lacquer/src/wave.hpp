// wave.hpp — the song's own shape as the bar to seek on: how loud it is from its start to its end, what has played in
// the cover's colour. A file is read once for it, in the background, and what was found is kept in the cache. A stream
// has no shape to know ahead: a plain line then, and so until a file's shape is known.
#pragma once

#include "core.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <QCryptographicHash>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QSlider>
#include <QWheelEvent>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

namespace music {

constexpr int SHAPE = 240;                      // the points a shape is kept in, 0..255 each

inline QString shapeFile(const QString& path) {
    const QFileInfo fi(path);
    return cacheDir() + "/shapes/" + QString::fromLatin1(QCryptographicHash::hash((fi.absoluteFilePath() + ":" + QString::number(fi.lastModified().toSecsSinceEpoch())).toUtf8(),
                                                                                  QCryptographicHash::Sha1).toHex().left(20));
}
// the shape of a file: empty when it holds no sound that can be read, or when told to stop
inline QByteArray shapeOf(const QString& path, const std::atomic<bool>& stop) {
    AVFormatContext* fmt = nullptr;
    if (avformat_open_input(&fmt, QFile::encodeName(path).constData(), nullptr, nullptr) < 0) return {};
    AVCodecContext* dec = nullptr;
    AVPacket* pkt = av_packet_alloc();
    AVFrame* fr = av_frame_alloc();
    std::vector<float> top;                     // the loudest of every tenth of a second
    if (avformat_find_stream_info(fmt, nullptr) >= 0) {
        const AVCodec* codec = nullptr;
        const int si = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (si >= 0 && codec) dec = avcodec_alloc_context3(codec);
        if (dec && avcodec_parameters_to_context(dec, fmt->streams[si]->codecpar) >= 0 && avcodec_open2(dec, codec, nullptr) >= 0) {
            int64_t seen = 0;
            while (!stop && av_read_frame(fmt, pkt) >= 0) {
                if (pkt->stream_index == si && avcodec_send_packet(dec, pkt) >= 0)
                    while (avcodec_receive_frame(dec, fr) == 0) {
                        const int n = fr->nb_samples, step = std::max(1, fr->sample_rate / 10);
                        const bool planar = av_sample_fmt_is_planar(dec->sample_fmt);
                        const int by = planar ? 1 : std::max(1, fr->ch_layout.nb_channels);       // the first channel speaks for all
                        const uint8_t* d = fr->extended_data[0];
                        for (int i = 0; i < n; i++) {
                            float v = 0;
                            switch (av_get_packed_sample_fmt(dec->sample_fmt)) {
                                case AV_SAMPLE_FMT_U8: v = (float(d[i * by]) - 128.f) / 128.f; break;
                                case AV_SAMPLE_FMT_S16: v = float(reinterpret_cast<const int16_t*>(d)[i * by]) / 32768.f; break;
                                case AV_SAMPLE_FMT_S32: v = float(reinterpret_cast<const int32_t*>(d)[i * by] / 2147483648.0); break;
                                case AV_SAMPLE_FMT_FLT: v = reinterpret_cast<const float*>(d)[i * by]; break;
                                case AV_SAMPLE_FMT_DBL: v = float(reinterpret_cast<const double*>(d)[i * by]); break;
                                default: break;
                            }
                            const size_t at = size_t((seen + i) / step);
                            if (at >= top.size()) top.resize(at + 1, 0.f);
                            top[at] = std::max(top[at], std::fabs(v));
                        }
                        seen += n;
                        av_frame_unref(fr);
                    }
                av_packet_unref(pkt);
            }
        }
    }
    av_frame_free(&fr);
    av_packet_free(&pkt);
    avcodec_free_context(&dec);
    avformat_close_input(&fmt);
    if (stop || top.empty()) return {};
    const float loudest = std::max(1e-4f, *std::max_element(top.begin(), top.end()));
    QByteArray out(SHAPE, '\0');
    for (int i = 0; i < SHAPE; i++) {           // the mean of what falls to a point: a song pressed loud still has a shape
        const size_t from = top.size() * size_t(i) / SHAPE, to = std::max(from + 1, top.size() * size_t(i + 1) / SHAPE);
        double sum = 0;
        for (size_t k = from; k < to && k < top.size(); k++) sum += top[k];
        out[i] = char(uint8_t(std::lround(255 * std::pow(std::clamp(sum / double(to - from) / loudest, 0.0, 1.0), 1.4))));
    }
    return out;
}

// ---- the place in the song: a click goes there (no dragging needed), the wheel steps five seconds
class SeekBar : public QSlider {
public:
    std::function<void(double)> jump;            // 0..1 of the song
    std::function<void(int)> step;               // seconds, back or forth
    QColor ink, faint;
    QByteArray shape;                            // empty: a plain line
    SeekBar() : QSlider(Qt::Horizontal) { setRange(0, 1000); setCursor(Qt::PointingHandCursor); setFocusPolicy(Qt::NoFocus); setFixedHeight(28); setAttribute(Qt::WA_Hover); }
    ~SeekBar() override { leave(); }

    // the file whose shape is wanted ("": none is). What is still being read for another is given up.
    void follow(const QString& file) {
        if (file == path) return;
        leave();
        path = file;
        shape.clear();
        update();
        if (file.isEmpty()) return;
        QFile kept(shapeFile(file));
        if (kept.open(QIODevice::ReadOnly)) { shape = kept.readAll(); if (shape.size() != SHAPE) shape.clear(); else return; }
        stop = std::make_shared<std::atomic<bool>>(false);
        reader = std::thread([this, file, stop = stop] {
            const QByteArray got = shapeOf(file, *stop);
            if (got.isEmpty()) return;
            writeWhole(shapeFile(file), got);
            QMetaObject::invokeMethod(this, [this, file, got] { if (file == path) { shape = got; update(); } });     // `leave` waits for this thread
        });
    }
    void mousePressEvent(QMouseEvent* ev) override {
        if (ev->button() == Qt::LeftButton && width() > 0) {
            double f = std::clamp(ev->position().x() / double(width()), 0.0, 1.0);
            setValue(int(std::lround(f * 1000)));
            if (jump) jump(f);
        }
        QSlider::mousePressEvent(ev);
    }
    void wheelEvent(QWheelEvent* ev) override { if (step) step(ev->angleDelta().y() > 0 ? 5 : -5); ev->accept(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        const double W = width(), H = height(), at = W * value() / double(std::max(1, maximum()));
        if (shape.isEmpty()) {
            p.setBrush(faint);
            p.drawRoundedRect(QRectF(0, H / 2 - 2, W, 4), 2, 2);
            p.setBrush(ink);
            p.drawRoundedRect(QRectF(0, H / 2 - 2, at, 4), 2, 2);
            p.drawEllipse(QPointF(std::clamp(at, 6.0, std::max(6.0, W - 6)), H / 2), 6, 6);
            return;
        }
        const int n = std::max(1, int(W / 4));                          // a bar every four pixels, three of them ink
        for (int i = 0; i < n; i++) {
            const int from = i * SHAPE / n, to = std::max(from + 1, (i + 1) * SHAPE / n);
            int v = 0;
            for (int k = from; k < to && k < SHAPE; k++) v = std::max(v, int(uint8_t(shape[k])));
            const double h = std::max(2.0, v / 255.0 * (H - 2)), x = i * W / n;
            p.setBrush(x + 1.5 <= at ? ink : faint);
            p.drawRoundedRect(QRectF(x, H / 2 - h / 2, 3, h), 1, 1);
        }
        if (underMouse()) p.fillRect(QRectF(std::clamp(at, 0.0, W - 1.5), 0, 1.5, H), ink);
    }

private:
    QString path;
    std::thread reader;
    std::shared_ptr<std::atomic<bool>> stop;
    void leave() { if (stop) *stop = true; if (reader.joinable()) reader.join(); }
};

}  // namespace music
