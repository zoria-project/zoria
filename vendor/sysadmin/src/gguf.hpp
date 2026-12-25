// gguf.hpp — what a model is made of, from the header of its GGUF file: how many layers, how wide, and the true size of
// every matrix one layer multiplies by. Only the header is read, never a weight. A file that is not what it says is
// refused, never trusted: every length is checked against what is left.
#pragma once
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QRegularExpression>
#include <QVariant>

#include <cstring>

namespace gguf {

class Reader {
public:
    Reader(const uchar* p, qint64 n) : at(p), end(p + n) {}
    bool bad = false;
    template <class T> T num() { T v{}; if (!room(sizeof(T))) return v; memcpy(&v, at, sizeof(T)); at += sizeof(T); return v; }
    QString text() { const quint64 n = num<quint64>(); if (!room(n)) return {}; const QString s = QString::fromUtf8(reinterpret_cast<const char*>(at), qsizetype(n)); at += n; return s; }
    void skipText() { const quint64 n = num<quint64>(); if (room(n)) at += n; }
    void skip(quint64 n) { if (room(n)) at += n; }
    bool room(quint64 n) { if (bad || n > quint64(end - at)) { bad = true; return false; } return true; }
private:
    const uchar *at, *end;
};

inline int sizeOf(quint32 type) { static const int s[] = {1, 1, 2, 2, 4, 4, 4, 1, 0, 0, 8, 8, 8}; return type < 13 ? s[type] : 0; }
inline QVariant value(Reader& r, quint32 type) {
    switch (type) {
    case 0: return r.num<quint8>();
    case 1: return r.num<qint8>();
    case 2: return r.num<quint16>();
    case 3: return r.num<qint16>();
    case 4: return r.num<quint32>();
    case 5: return r.num<qint32>();
    case 6: return r.num<float>();
    case 7: return bool(r.num<quint8>());
    case 8: return r.text();
    case 10: return r.num<quint64>();
    case 11: return r.num<qint64>();
    case 12: return r.num<double>();
    case 9: {                                                       // an array: its first number stands for it (a head count a layer)
        const quint32 of = r.num<quint32>();
        const quint64 n = r.num<quint64>();
        QVariant first;
        if (of == 8) { for (quint64 i = 0; i < n && !r.bad; ++i) r.skipText(); }
        else if (const int size = sizeOf(of); size && n) { if (n > (quint64(1) << 40)) { r.bad = true; return {}; } first = value(r, of); r.skip((n - 1) * quint64(size)); }
        else if (n) r.bad = true;
        return first;
    }
    default: r.bad = true; return {};
    }
}
// an array of numbers or truths kept whole (which blocks look at a window only); empty for any other
inline QVariant whole(Reader& r) {
    const quint32 of = r.num<quint32>();
    const quint64 n = r.num<quint64>();
    const int size = sizeOf(of);
    if (!size || of == 8 || n > 65536) { r.bad = true; return {}; }
    QVariantList out;
    for (quint64 i = 0; i < n && !r.bad; ++i) out << value(r, of);
    return out;
}
inline QString quant(int type) {
    static const QMap<int, QString> names{{0, "F32"}, {1, "F16"}, {2, "Q4_0"}, {3, "Q4_1"}, {7, "Q8_0"}, {8, "Q5_0"}, {9, "Q5_1"}, {10, "Q2_K"}, {11, "Q3_K_S"},
        {12, "Q3_K_M"}, {13, "Q3_K_L"}, {14, "Q4_K_S"}, {15, "Q4_K_M"}, {16, "Q5_K_S"}, {17, "Q5_K_M"}, {18, "Q6_K"}, {19, "IQ2_XXS"}, {20, "IQ2_XS"}, {21, "Q2_K_S"},
        {22, "IQ3_XS"}, {23, "IQ3_XXS"}, {24, "IQ1_S"}, {25, "IQ4_NL"}, {26, "IQ3_S"}, {27, "IQ3_M"}, {28, "IQ2_S"}, {29, "IQ2_M"}, {30, "IQ4_XS"}, {31, "IQ1_M"}, {32, "BF16"}};
    return names.value(type);
}

struct Tensor { QString name; QList<double> dims; };

// the shapes, from the header's values (or Ollama's copy of them) and the tensors' names and sizes. Empty when the file
// does not tell enough to draw it: nothing is guessed.
//   mults: multiplications a token in the weights, with the layers a looped model runs again counted each time they run
//   attn, attnWindow, window: what attention adds a token for every token already in the context (attn: layers that see
//       all of it, attnWindow: layers that see the last `window` tokens), so the count grows with the conversation
//   loops, loopFrom, loopTo, loopMults: a looped model runs blocks loopFrom..loopTo-1 `loops` times; loopMults is one pass
inline QJsonObject shape(const QMap<QString, QVariant>& kv, const QList<Tensor>& tensors) {
    const QString arch = kv.value("general.architecture").toString();
    auto num = [&](const QString& k) { return kv.value(arch + "." + k).toDouble(); };
    const int layers = int(num("block_count"));
    const double width = num("embedding_length");
    if (layers < 1 || layers > 4096 || width < 1) return {};
    const double experts = num("expert_count"), used = num("expert_used_count");
    // the blocks a looped model runs again: Inkling names them loop.start..loop.end, Dory input and recurrent layers
    int loops = int(num("loop.count")), from = int(num("loop.start")), to = int(num("loop.end"));
    if (loops < 1 && num("num_loops") > 0) loops = int(num("num_loops")), from = int(num("input_layer_count")), to = from + int(num("recurrent_layer_count"));
    if (loops < 2 || from < 0 || to <= from || to > layers) loops = 1, from = to = 0;
    static const QRegularExpression blk("^blk\\.(\\d+)\\.");
    QMap<int, QMap<QString, QList<double>>> blocks;                 // each block's matrices, by their names
    QMap<int, double> blockMults;
    double all = 0, embed = 0;
    bool output = false;
    for (const Tensor& t : tensors) {
        if (!t.name.endsWith(".weight") || t.dims.size() < 2) continue;
        double n = t.dims[0] * t.dims[1];
        if (t.dims.size() > 2) n *= experts > 0 && used > 0 ? used : t.dims[2];
        if (t.name == "token_embd.weight") { embed = n; continue; }
        if (t.name == "output.weight") output = true;
        if (const auto m = blk.match(t.name); m.hasMatch()) {
            const int b = m.captured(1).toInt();
            blockMults[b] += n;
            blocks[b].insert(t.name.mid(m.capturedLength()).chopped(7), t.dims);
            if (b >= from && b < to) continue;                      // counted below, once for every pass
        }
        all += n;
    }
    double loopMults = 0;
    for (int b = from; b < to; ++b) loopMults += blockMults.value(b);
    all += loops * loopMults;
    if (!output) all += embed;                                      // the word table is the last matrix too
    // the parts one layer multiplies by
    const char* parts[][3] = {{"attn_qkv", "QKV", "att"}, {"attn_q", "Q", "att"}, {"attn_k", "K", "att"}, {"attn_v", "V", "att"}, {"attn_gate", "G", "att"},
        {"ssm_alpha", "α", "att"}, {"ssm_beta", "β", "att"}, {"attn_output", "O", "out"}, {"ssm_out", "O", "out"},
        {"ffn_gate", "gate", "up"}, {"ffn_gate_exps", "gate", "up"}, {"ffn_gate_up", "gate·up", "up"}, {"ffn_gate_up_exps", "gate·up", "up"},
        {"ffn_up", "up", "up"}, {"ffn_up_exps", "up", "up"}, {"ffn_down", "down", "down"}, {"ffn_down_exps", "down", "down"}};
    // a layer from the middle: a model with experts may begin with plain ones. A hybrid model splits a layer over blocks
    // (Dory: a mixing block, then a feed-forward one): the next blocks join until both halves are there.
    QJsonArray mats;
    QSet<QString> have;
    bool att = false, ff = false;
    for (int b = layers / 2; b < std::min(layers, layers / 2 + 3) && !(att && ff); ++b) {
        const auto here = blocks.value(b);
        bool took = false;
        for (const auto& p : parts) {
            const auto d = here.value(p[0]);
            if (d.size() < 2 || have.contains(p[1])) continue;
            const bool a = QString(p[2]) == "att" || QString(p[2]) == "out";
            if ((a && att) || (!a && ff)) continue;                 // that half came from an earlier block
            mats.append(QJsonObject{{"n", p[1]}, {"part", p[2]}, {"in", d[0]}, {"out", d[1]}}), have << p[1], took = true;
        }
        if (!took) continue;
        for (const auto& m : mats) (QString(m.toObject().value("part").toString()) == "att" || m.toObject().value("part").toString() == "out" ? att : ff) = true;
    }
    if (mats.isEmpty()) return {};
    // attention over the context: a block with Q and K and no recurrent state looks at the tokens before it
    QJsonValue heads = num("attention.head_count"), kv_ = kv.contains(arch + ".attention.head_count_kv") ? num("attention.head_count_kv") : num("attention.head_count");
    const double keyLen = num("attention.key_length") > 0 ? num("attention.key_length") : width / std::max(1.0, heads.toDouble());
    const double valueLen = num("attention.value_length") > 0 ? num("attention.value_length") : keyLen;
    const double window = num("attention.sliding_window");
    const QVariant pattern = kv.value(arch + ".attention.sliding_window_pattern");
    const QVariantList each = pattern.toList();
    auto windowed = [&](int b) {                                    // a list says it for every block; one number: every n-th sees all
        if (window <= 0) return false;
        if (!each.isEmpty()) return b < each.size() && each[b].toBool();
        // gpt-oss does not write it down: llama.cpp knows it, every other block from the first looks at a window
        const int nth = pattern.isValid() ? pattern.toInt() : arch == "gpt-oss" ? 2 : 0;
        return nth > 1 && (b + 1) % nth != 0;
    };
    double attn = 0, attnWindow = 0;
    for (auto i = blocks.begin(); i != blocks.end(); ++i) {
        const bool qk = (i->contains("attn_q") && i->contains("attn_k")) || i->contains("attn_qkv");
        bool state = false;
        for (auto j = i->begin(); j != i->end(); ++j) if (j.key().startsWith("ssm_")) state = true;
        if (!qk || state) continue;
        const double perToken = heads.toDouble() * (keyLen + valueLen) * (i.key() >= from && i.key() < to ? loops : 1);
        (windowed(i.key()) ? attnWindow : attn) += perToken;
    }
    return {{"arch", arch}, {"name", kv.value("general.name").toString()}, {"layers", layers}, {"width", width}, {"heads", heads}, {"kv", kv_},
            {"ctx", num("context_length")}, {"quant", kv.contains("general.file_type") ? quant(kv.value("general.file_type").toInt()) : QString()},
            {"experts", experts}, {"used", used}, {"mats", mats}, {"mults", all}, {"attn", attn}, {"attnWindow", attnWindow}, {"window", window},
            {"loops", loops}, {"loopFrom", from}, {"loopTo", to}, {"loopMults", loopMults}};
}

// the header's values, and its tensors' names and sizes when list is given; false for a file that is not a model
inline bool header(const QString& path, QMap<QString, QVariant>& kv, QList<Tensor>* list) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const qint64 n = std::min<qint64>(f.size(), 256 << 20);         // the header with its word list is a few megabytes
    const uchar* p = n > 24 ? f.map(0, n) : nullptr;
    if (!p) return false;
    Reader r(p, n);
    if (r.num<quint32>() != 0x46554747 || r.num<quint32>() < 2) return false;
    const quint64 tensors = r.num<quint64>(), values = r.num<quint64>();
    if (tensors > 1000000 || values > 100000) return false;
    for (quint64 i = 0; i < values && !r.bad; ++i) {
        const QString k = r.text();
        const quint32 t = r.num<quint32>();
        kv.insert(k, t == 9 && k.endsWith(".sliding_window_pattern") ? whole(r) : value(r, t));
    }
    for (quint64 i = 0; list && i < tensors && !r.bad; ++i) {
        Tensor t{r.text(), {}};
        const quint32 dims = r.num<quint32>();
        if (dims > 8) return false;
        for (quint32 d = 0; d < dims; ++d) t.dims << double(r.num<quint64>());
        r.skip(4 + 8);                                              // its type and where it lies
        *list << t;
    }
    return !r.bad;
}

inline QJsonObject read(const QString& path) {
    QMap<QString, QVariant> kv;
    QList<Tensor> list;
    return header(path, kv, &list) ? shape(kv, list) : QJsonObject();
}

// What a model is started with: the context it was trained for and, for a looped model (Dory 2.0), how many passes per
// token its file runs, the most it allows and how it keeps its attention cache. Zero when the file does not say.
struct Facts { QString arch; int ctx = 0, loops = 0, maxLoops = 0; QString loopMode; };
inline Facts facts(const QString& path) {
    QMap<QString, QVariant> kv;
    if (!header(path, kv, nullptr)) return {};
    Facts f;
    f.arch = kv.value("general.architecture").toString();
    f.ctx = kv.value(f.arch + ".context_length").toInt();
    f.loops = kv.value(f.arch + ".num_loops").toInt();
    if (f.loops > 0) {
        f.maxLoops = kv.contains(f.arch + ".loop_conditioning.max_loops") ? kv.value(f.arch + ".loop_conditioning.max_loops").toInt() : std::max(f.loops, 4);
        f.loopMode = kv.value(f.arch + ".recurrent_kv_cache_mode").toString();
    }
    return f;
}

// the same from Ollama's /api/show: the file it names when it may be read, else the values and tensors it lists
inline QJsonObject fromOllama(const QJsonObject& show) {
    static const QRegularExpression from(R"(^FROM\s+(/\S.*)$)", QRegularExpression::MultilineOption);
    if (const auto m = from.match(show.value("modelfile").toString()); m.hasMatch())
        if (const QJsonObject s = read(m.captured(1).trimmed()); !s.isEmpty()) return s;
    const QJsonObject info = show.value("model_info").toObject();
    QMap<QString, QVariant> kv;
    for (auto i = info.begin(); i != info.end(); ++i) kv.insert(i.key(), i.value().toVariant());
    QList<Tensor> list;
    for (const auto& v : show.value("tensors").toArray()) {
        Tensor t{v.toObject().value("name").toString(), {}};
        for (const auto& d : v.toObject().value("shape").toArray()) t.dims << d.toDouble();
        list << t;
    }
    QJsonObject s = shape(kv, list);
    if (!s.isEmpty() && s.value("quant").toString().isEmpty()) s["quant"] = show.value("details").toObject().value("quantization_level");
    return s;
}

}  // namespace gguf
