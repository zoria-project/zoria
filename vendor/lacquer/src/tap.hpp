// tap.hpp — what is sounding, for the pictures (viz.hpp): the playing song read a second time, quietly, beside mpv,
// by ffmpeg's own decoder, into a few seconds of mono samples kept around the place mpv is at. (libmpv hands out no
// samples; this way the pictures show the very samples of that moment, for a file or a stream alike.) A file is read
// a little ahead of the place and follows a seek; a live stream (a radio) is read as it comes, paced by the clock.
// Spectrum: a Hann window and a radix-2 FFT, folded into bands spaced as the ear hears them.
#pragma once

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include <QString>

#include <atomic>
#include <chrono>
#include <cmath>
#include <complex>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace music {

class Tap {
public:
    static constexpr int RATE = 44100;
    static constexpr int KEEP = RATE * 8;               // eight seconds kept

    ~Tap() { close(); }

    // what mpv plays now; live: a stream with no place to seek to (it is read as it comes)
    void open(const QString& url, bool live) {
        if (url == src && th.joinable()) return;
        close();
        src = url;
        isLive = live;
        quit = false;
        {
            std::lock_guard<std::mutex> l(m);
            written = 0, base = 0, seekTo = -1, wantAt = 0, ended = false;
            ring.assign(KEEP, 0.f);
        }
        if (url.isEmpty()) return;
        th = std::thread([this, u = url.toUtf8()] { run(u); });
    }
    void close() {
        quit = true;
        cv.notify_all();
        if (th.joinable()) th.join();
        src.clear();
    }
    QString source() const { return src; }

    // the n samples that end at t seconds into the song (a live stream: the newest n); false while there are none yet,
    // and the place is asked for (the reading goes there)
    bool samples(double t, int n, float* out) {
        std::unique_lock<std::mutex> l(m);
        wantAt = t;
        int64_t end = isLive ? written : int64_t(std::llround((t - base) * RATE));
        const int64_t oldest = std::max<int64_t>(0, written - KEEP);
        bool have = written > 0 && end > oldest && end <= written;
        // out of what is kept (a seek, a song resumed further on): the reading goes there
        if (!have && !isLive && seekTo < 0 && (end < 0 || end > written + RATE / 2 || end <= oldest)) seekTo = std::max(0.0, t - 0.2);
        if (!have) { std::fill(out, out + n, 0.f); l.unlock(); cv.notify_all(); return false; }
        for (int i = 0; i < n; i++) {                       // before the first sample kept: silence
            int64_t s = end - n + i;
            out[i] = s < oldest ? 0.f : ring[size_t(s % KEEP)];
        }
        l.unlock();
        cv.notify_all();
        return true;
    }
    // where the sample that ends at t sits in the decoded stream, counted in bytes of 16-bit mono (the binary picture's
    // left column)
    int64_t offsetAt(double t) {
        std::lock_guard<std::mutex> l(m);
        return std::max<int64_t>(0, int64_t(std::llround((isLive ? (base + double(written) / RATE) : t) * RATE)) * 2);
    }

    // ---- the spectrum: n (a power of two) samples into count bands from 40 Hz to 16 kHz, 0..1
    static void fft(std::vector<std::complex<float>>& a) {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; i++) {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1) {
            const float ang = -2.f * float(M_PI) / float(len);
            const std::complex<float> wl(std::cos(ang), std::sin(ang));
            for (size_t i = 0; i < n; i += len) {
                std::complex<float> w(1);
                for (size_t k = 0; k < len / 2; k++) {
                    auto u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v, a[i + k + len / 2] = u - v;
                    w *= wl;
                }
            }
        }
    }
    static void bands(const float* x, int n, int count, float* out) {
        std::vector<std::complex<float>> a(static_cast<size_t>(n));
        for (int i = 0; i < n; i++) a[size_t(i)] = x[i] * (0.5f - 0.5f * std::cos(2.f * float(M_PI) * i / (n - 1)));
        fft(a);
        const double lo = 40, hi = 16000, binHz = double(RATE) / n;
        for (int b = 0; b < count; b++) {
            double f0 = lo * std::pow(hi / lo, double(b) / count), f1 = lo * std::pow(hi / lo, double(b + 1) / count);
            int i0 = std::max(1, int(f0 / binHz)), i1 = std::max(i0 + 1, int(std::ceil(f1 / binHz)));
            float best = 0;
            for (int i = i0; i < i1 && i < n / 2; i++) best = std::max(best, std::abs(a[size_t(i)]));
            // decibels under a full-scale sine (n/4 after the window), -66..0 dB to 0..1, the highs lifted a little as
            // the ear would have them
            double db = 20 * std::log10(std::max(1e-9, double(best) / (n / 4.0))) + 9.0 * b / count;
            out[b] = float(std::clamp((db + 66.0) / 66.0, 0.0, 1.0));
        }
    }

private:
    QString src;
    bool isLive = false;
    std::thread th;
    std::atomic<bool> quit{false};
    std::mutex m;
    std::condition_variable cv;
    std::vector<float> ring = std::vector<float>(KEEP, 0.f);
    int64_t written = 0;            // samples written since `base` (seconds into the song) began
    double base = 0, seekTo = -1, wantAt = 0;      // base: seconds into the song where the samples kept begin
    bool ended = false;

    void run(QByteArray url) {
        AVFormatContext* fmt = nullptr;
        AVDictionary* o = nullptr;
        av_dict_set(&o, "rw_timeout", "8000000", 0);
        av_dict_set(&o, "reconnect", "1", 0);
        av_dict_set(&o, "user_agent", "lacquer", 0);
        if (avformat_open_input(&fmt, url.constData(), nullptr, &o) < 0) { av_dict_free(&o); return; }
        av_dict_free(&o);
        fmt->interrupt_callback = {[](void* self) { return int(static_cast<Tap*>(self)->quit.load()); }, this};
        if (avformat_find_stream_info(fmt, nullptr) < 0 || quit) { avformat_close_input(&fmt); return; }
        int si = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (si < 0) { avformat_close_input(&fmt); return; }
        AVStream* st = fmt->streams[si];
        const AVCodec* codec = avcodec_find_decoder(st->codecpar->codec_id);
        AVCodecContext* dec = codec ? avcodec_alloc_context3(codec) : nullptr;
        if (!dec || avcodec_parameters_to_context(dec, st->codecpar) < 0 || avcodec_open2(dec, codec, nullptr) < 0) {
            avcodec_free_context(&dec); avformat_close_input(&fmt); return;
        }
        SwrContext* swr = nullptr;
        AVChannelLayout mono = AV_CHANNEL_LAYOUT_MONO;
        if (swr_alloc_set_opts2(&swr, &mono, AV_SAMPLE_FMT_FLT, RATE, &dec->ch_layout, dec->sample_fmt, dec->sample_rate, 0, nullptr) < 0 || swr_init(swr) < 0) {
            swr_free(&swr); avcodec_free_context(&dec); avformat_close_input(&fmt); return;
        }
        AVPacket* pkt = av_packet_alloc();
        AVFrame* fr = av_frame_alloc();
        std::vector<float> buf;
        bool fresh = true;                                  // the next frame's time is where `base` starts
        const auto t0 = std::chrono::steady_clock::now();
        while (!quit) {
            {
                std::unique_lock<std::mutex> l(m);
                if (seekTo >= 0 && !isLive) {
                    int64_t ts = int64_t(seekTo / av_q2d(st->time_base));
                    avformat_seek_file(fmt, si, INT64_MIN, ts, ts, 0);
                    avcodec_flush_buffers(dec);
                    swr_init(swr);
                    written = 0, base = seekTo, seekTo = -1, ended = false, fresh = true;
                }
                // a file: no more than three seconds ahead of the place; a stream: no faster than it plays
                auto ahead = [&] {
                    if (isLive) return double(written) / RATE > std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() + 0.3;
                    return ended || base + double(written) / RATE > wantAt + 3.0;
                };
                if (ahead()) { cv.wait_for(l, std::chrono::milliseconds(40)); continue; }
            }
            int r = av_read_frame(fmt, pkt);
            if (r < 0) { std::lock_guard<std::mutex> l(m); ended = true; continue; }
            if (pkt->stream_index != si) { av_packet_unref(pkt); continue; }
            if (avcodec_send_packet(dec, pkt) < 0) { av_packet_unref(pkt); continue; }
            av_packet_unref(pkt);
            while (avcodec_receive_frame(dec, fr) == 0) {
                int cap = swr_get_out_samples(swr, fr->nb_samples);
                buf.resize(size_t(std::max(cap, 1)));
                uint8_t* outp = reinterpret_cast<uint8_t*>(buf.data());
                int got = swr_convert(swr, &outp, cap, const_cast<const uint8_t**>(fr->extended_data), fr->nb_samples);
                std::lock_guard<std::mutex> l(m);
                if (fresh) {
                    int64_t pts = fr->best_effort_timestamp;
                    if (!isLive && pts != AV_NOPTS_VALUE) base = pts * av_q2d(st->time_base) - (st->start_time != AV_NOPTS_VALUE ? st->start_time * av_q2d(st->time_base) : 0);
                    fresh = false;
                }
                for (int i = 0; i < got; i++) ring[size_t((written + i) % KEEP)] = buf[size_t(i)];
                written += std::max(0, got);
                av_frame_unref(fr);
            }
        }
        av_frame_free(&fr);
        av_packet_free(&pkt);
        swr_free(&swr);
        avcodec_free_context(&dec);
        avformat_close_input(&fmt);
    }
};

}  // namespace music
