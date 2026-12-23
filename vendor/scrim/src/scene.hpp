// scene.hpp — a living wallpaper: a folder with scene.json, one fragment shader and, when it wants them, pictures.
//
//   { "name": "Low town", "author": "…", "licence": "…", "preset": "GHOST",
//     "size": [640, 360],     the scene's own coordinates
//     "pixel": true,          drawn at exactly that size and enlarged to whole pixels; false: drawn at the screen's size
//     "fps": 12, "shader": "scene.frag", "still": "still.png",
//     "layers": [ { "file": "hare.svg", "at": [600, 0, 720, 1080] } ] }      up to eight, .svg or .png
//
// The shader is GLSL ES 3.00 without its first lines: it writes `color` for the point `p` (the scene's coordinates, y
// downwards) at the time `t` in seconds. A layer is read with at(layer0, rect0, p); docs in README.md.
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QStandardPaths>
#include <QSvgRenderer>

#include <algorithm>
#include <cmath>
#include <vector>

namespace scene {

struct Layer { QString file; QRectF at; };

struct Scene {
    QString folder, name, author, licence, preset, trouble;
    QSize size{640, 360};
    bool pixel = true;
    int fps = 12;
    QString shader, still;
    QByteArray code;                                                  // the shader itself, when no file has it (a plain picture)
    std::vector<Layer> layers;
    bool ok() const { return trouble.isEmpty(); }
};

inline bool isScene(const QString& folder) { return QFileInfo(folder + "/scene.json").isFile(); }

inline Scene load(const QString& folder) {
    Scene s;
    s.folder = QDir(folder).absolutePath();
    QFile f(s.folder + "/scene.json");
    if (!f.open(QIODevice::ReadOnly) || f.size() > 65536) { s.trouble = "no scene.json here"; return s; }
    QJsonParseError err;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll(), &err).object();
    if (err.error != QJsonParseError::NoError) { s.trouble = "scene.json: " + err.errorString(); return s; }
    s.name = o["name"].toString(QFileInfo(s.folder).fileName()), s.author = o["author"].toString(), s.licence = o["licence"].toString(), s.preset = o["preset"].toString();
    const QJsonArray size = o["size"].toArray();
    if (size.size() == 2) s.size = {size[0].toInt(), size[1].toInt()};
    if (s.size.width() < 16 || s.size.height() < 16 || s.size.width() > 7680 || s.size.height() > 4320) { s.trouble = "scene.json: a size between 16 and 7680 x 4320"; return s; }
    s.pixel = o["pixel"].toBool(true), s.fps = std::clamp(o["fps"].toInt(12), 1, 60);
    // only files of the scene's own folder
    auto own = [&](const QString& name) { const QString n = QFileInfo(name).fileName(); return n.isEmpty() || n != name ? QString() : s.folder + "/" + n; };
    s.shader = own(o["shader"].toString("scene.frag")), s.still = own(o["still"].toString("still.png"));
    for (const QJsonValue& v : o["layers"].toArray()) {
        const QJsonArray a = v["at"].toArray();
        const QString file = own(v["file"].toString());
        if (file.isEmpty() || a.size() != 4 || s.layers.size() >= 8) { s.trouble = "scene.json: a layer needs a file of this folder and four numbers, and there may be eight"; return s; }
        s.layers.push_back({file, QRectF(a[0].toDouble(), a[1].toDouble(), a[2].toDouble(), a[3].toDouble())});
    }
    if (!QFileInfo(s.shader).isFile()) s.trouble = "the shader is not there";
    return s;
}

// where scenes live: beside the program (a checkout, ZORIA), the system's folders, your own
inline QStringList folders(const QString& programDir) {
    QStringList roots{programDir + "/../scenes", programDir + "/../vendor/scrim/scenes", programDir + "/scenes"};
    if (const QString e = qEnvironmentVariable("SCRIM_SCENES"); !e.isEmpty()) roots = QStringList{e};
    for (const QString& d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) roots << d + "/scrim/scenes";
    QStringList out, names;
    for (const QString& r : roots)
        for (const QFileInfo& i : QDir(r).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (isScene(i.filePath()) && !names.contains(i.fileName())) names << i.fileName(), out << i.canonicalFilePath();
    return out;
}

// the drawing itself, in whatever OpenGL ES 3 context is current
class Painter {
public:
    ~Painter() { }                                                    // the context goes with the program or with drop()
    QString trouble;

    bool take(const Scene& s, QSize screen) {
        GLuint fresh = 0;
        QFile f(s.shader);
        if (!s.ok()) { trouble = s.trouble; return false; }
        if (s.code.isEmpty() && (!f.open(QIODevice::ReadOnly) || f.size() > (1 << 20))) { trouble = "the shader cannot be read"; return false; }
        QByteArray head = "#version 300 es\nprecision highp float;\nprecision highp int;\nin vec2 p;\nout vec4 color;\nuniform float t;\nuniform vec2 size;\nuniform vec2 screen;\n";
        for (int i = 0; i < 8; ++i) head += "uniform sampler2D layer" + QByteArray::number(i) + ";\nuniform vec4 rect" + QByteArray::number(i) + ";\n";
        // how fast the picture runs is asked before the edge is: asked inside, Mesa takes a wrong size of it along the edges
        head += "vec4 at(sampler2D s, vec4 r, vec2 q) { vec2 u = (q - r.xy) / r.zw, x = dFdx(u), y = dFdy(u); return u.x < 0. || u.y < 0. || u.x > 1. || u.y > 1. ? vec4(0) : textureGrad(s, u, x, y); }\n#line 1\n";
        const char* vert = "#version 300 es\nout vec2 p;\nuniform vec4 view;\nvoid main() { vec2 c = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); p = view.xy + vec2(c.x, 1. - c.y) * view.zw; gl_Position = vec4(c * 2. - 1., 0, 1); }\n";
        fresh = program(vert, head + (s.code.isEmpty() ? f.readAll() : s.code));
        if (!fresh) return false;
        if (!m_blit) m_blit = program(vert, "#version 300 es\nprecision highp float;\nin vec2 p;\nout vec4 color;\nuniform sampler2D pic;\nuniform vec2 size;\nuniform float zoom;\n"
            // whole pixels, with only the seam between two of them softened when the screen is no exact multiple
            "void main() { vec2 q = p, f = floor(q) + .5, d = clamp((fract(q) - .5) * zoom, -.5, .5); vec2 e = floor(q + .5); vec2 w = clamp((q - e) * zoom, -.5, .5); color = vec4(texture(pic, vec2((e.x + w.x) / size.x, 1. - (e.y + w.y) / size.y)).rgb, 1); }\n");
        if (m_program) glDeleteProgram(m_program);
        m_program = fresh, m_scene = s;
        if (!m_vao) glGenVertexArrays(1, &m_vao);
        if (!m_layers.empty()) glDeleteTextures(GLsizei(m_layers.size()), m_layers.data());
        m_layers.clear();
        const double zoom = s.pixel ? 1 : std::max(double(screen.width()) / s.size.width(), double(screen.height()) / s.size.height());
        for (const Layer& l : s.layers) m_layers.push_back(texture(l, zoom));
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (m_target) glDeleteFramebuffers(1, &m_target), glDeleteTextures(1, &m_small), m_target = m_small = 0;
        if (s.pixel) {
            glGenTextures(1, &m_small), glBindTexture(GL_TEXTURE_2D, m_small);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, s.size.width(), s.size.height());
            for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_LINEAR);
            for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE);
            glGenFramebuffers(1, &m_target), glBindFramebuffer(GL_FRAMEBUFFER, m_target);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_small, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }
        trouble.clear();
        return true;
    }

    // one frame at `seconds` into framebuffer `into` of the given size; the scene covers it, the middle stays the middle
    void frame(double seconds, QSize screen, GLuint into) {
        if (!m_program) return;
        const double w = m_scene.size.width(), h = m_scene.size.height(), zoom = std::max(screen.width() / w, screen.height() / h);
        const double vw = screen.width() / zoom, vh = screen.height() / zoom, vx = (w - vw) / 2, vy = (h - vh) / 2;
        glBindVertexArray(m_vao);
        glDisable(GL_BLEND), glDisable(GL_DEPTH_TEST), glDisable(GL_SCISSOR_TEST), glDisable(GL_CULL_FACE);
        glBindFramebuffer(GL_FRAMEBUFFER, m_scene.pixel ? m_target : into);
        glUseProgram(m_program);
        if (m_scene.pixel) glViewport(0, 0, GLsizei(w), GLsizei(h)), glUniform4f(at(m_program, "view"), 0, 0, float(w), float(h));
        else glViewport(0, 0, screen.width(), screen.height()), glUniform4f(at(m_program, "view"), float(vx), float(vy), float(vw), float(vh));
        glUniform1f(at(m_program, "t"), float(std::fmod(seconds, 3600.0)));
        glUniform2f(at(m_program, "size"), float(w), float(h));
        glUniform2f(at(m_program, "screen"), float(screen.width()), float(screen.height()));
        for (size_t i = 0; i < m_layers.size(); ++i) {
            const QByteArray n = QByteArray::number(int(i));
            const QRectF r = m_scene.layers[i].at;
            glActiveTexture(GLenum(GL_TEXTURE0 + i)), glBindTexture(GL_TEXTURE_2D, m_layers[i]);
            glUniform1i(at(m_program, "layer" + n), GLint(i)), glUniform4f(at(m_program, "rect" + n), float(r.x()), float(r.y()), float(r.width()), float(r.height()));
        }
        glDrawArrays(GL_TRIANGLES, 0, 3);
        if (!m_scene.pixel) return;
        glBindFramebuffer(GL_FRAMEBUFFER, into);
        glViewport(0, 0, screen.width(), screen.height());
        glUseProgram(m_blit);
        glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, m_small);
        glUniform4f(at(m_blit, "view"), float(vx), float(vy), float(vw), float(vh));
        glUniform1i(at(m_blit, "pic"), 0), glUniform2f(at(m_blit, "size"), float(w), float(h)), glUniform1f(at(m_blit, "zoom"), float(std::max(1.0, zoom)));
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    const Scene& now() const { return m_scene; }

private:
    static GLint at(GLuint p, const QByteArray& n) { return glGetUniformLocation(p, n.constData()); }
    GLuint program(const QByteArray& vert, const QByteArray& frag) {
        const GLuint p = glCreateProgram();
        for (const auto& [kind, text] : {std::pair{GLenum(GL_VERTEX_SHADER), vert}, std::pair{GLenum(GL_FRAGMENT_SHADER), frag}}) {
            const GLuint s = glCreateShader(kind);
            const char* c = text.constData();
            glShaderSource(s, 1, &c, nullptr), glCompileShader(s);
            GLint ok = 0;
            glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
            if (!ok) { char log[2048] = {}; glGetShaderInfoLog(s, sizeof log, nullptr, log); trouble = QString::fromUtf8(log).trimmed(); glDeleteShader(s), glDeleteProgram(p); return 0; }
            glAttachShader(p, s), glDeleteShader(s);
        }
        glLinkProgram(p);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { char log[2048] = {}; glGetProgramInfoLog(p, sizeof log, nullptr, log); trouble = QString::fromUtf8(log).trimmed(); glDeleteProgram(p); return 0; }
        return p;
    }
    static GLuint texture(const Layer& l, double zoom) {
        QImage img;
        GLint most = 4096;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
        if (l.file.endsWith(".svg")) {
            const QSize want(std::min<int>(most, int(std::ceil(l.at.width() * zoom))), std::min<int>(most, int(std::ceil(l.at.height() * zoom))));
            img = QImage(want.expandedTo({1, 1}), QImage::Format_RGBA8888_Premultiplied);
            img.fill(Qt::transparent);
            QPainter q(&img);
            QSvgRenderer(l.file).render(&q);
        } else {
            QImageReader r(l.file);
            r.setAutoTransform(true);
            const QSize full = r.size();                              // a photo of a camera's size is read at the screen's
            const QSize want(int(std::ceil(l.at.width() * zoom)), int(std::ceil(l.at.height() * zoom)));
            if (full.isValid() && !(r.transformation() & QImageIOHandler::TransformationRotate90) && want.width() < full.width() && want.width() > 0) r.setScaledSize(full.scaled(want, Qt::KeepAspectRatioByExpanding));
            img = r.read().convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        }
        if (img.isNull()) img = QImage(1, 1, QImage::Format_RGBA8888_Premultiplied), img.fill(Qt::transparent);
        if (img.width() > most || img.height() > most) img = img.scaled(most, most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        GLuint id = 0;
        glGenTextures(1, &id), glBindTexture(GL_TEXTURE_2D, id);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width(), img.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, img.constBits());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, k, GL_CLAMP_TO_EDGE);
        glGenerateMipmap(GL_TEXTURE_2D);
        return id;
    }
    Scene m_scene;
    GLuint m_program = 0, m_blit = 0, m_vao = 0, m_target = 0, m_small = 0;
    std::vector<GLuint> m_layers;
};

// a scene drawn with no window at all: stills, the preview in SCRIM's window, the tests
class Studio {
public:
    Painter painter;
    QString trouble;
    explicit Studio(QSize size) : m_size(size) {
        m_display = quietCard();
        if (m_display == EGL_NO_DISPLAY) { trouble = "no OpenGL here"; return; }
        const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE}, ver[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        EGLConfig cfg = nullptr;
        EGLint n = 0;
        eglChooseConfig(m_display, want, &cfg, 1, &n);
        const EGLenum before = eglQueryAPI();
        eglBindAPI(EGL_OPENGL_ES_API);
        m_context = eglCreateContext(m_display, n ? cfg : nullptr, EGL_NO_CONTEXT, ver);
        eglBindAPI(before);
        if (m_context == EGL_NO_CONTEXT) { trouble = "no OpenGL ES 3 here"; return; }
        Here here(*this);
        glGenRenderbuffers(1, &m_store), glBindRenderbuffer(GL_RENDERBUFFER, m_store);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size.width(), size.height());
        glGenFramebuffers(1, &m_target), glBindFramebuffer(GL_FRAMEBUFFER, m_target);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_store);
    }
    Studio(const Studio&) = delete;
    Studio& operator=(const Studio&) = delete;
    ~Studio() { if (m_context != EGL_NO_CONTEXT) eglDestroyContext(m_display, m_context); }      // the display is the program's: another Studio may use it
    bool take(const Scene& s) {
        if (!trouble.isEmpty()) return false;
        Here here(*this);
        return painter.take(s, m_size);
    }
    QImage at(double seconds) {
        if (!trouble.isEmpty()) return {};
        Here here(*this);
        painter.frame(seconds, m_size, m_target);
        QImage img(m_size, QImage::Format_RGBA8888);
        glBindFramebuffer(GL_FRAMEBUFFER, m_target);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, m_size.width(), m_size.height(), GL_RGBA, GL_UNSIGNED_BYTE, img.bits());
        return img.flipped(Qt::Vertical).convertToFormat(QImage::Format_RGB32);
    }
private:
    // a laptop with two cards: the one that is awake anyway (Mesa's), not the big one, which would be woken for a thumbnail
    static EGLDisplay quietCard() {
        auto platform = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        auto devices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(eglGetProcAddress("eglQueryDevicesEXT"));
        if (!platform) return EGL_NO_DISPLAY;
        EGLDisplay other = EGL_NO_DISPLAY;
        EGLDeviceEXT all[16];
        EGLint n = 0;
        if (devices && devices(16, all, &n))
            for (EGLint i = 0; i < n; ++i) {
                const EGLDisplay d = platform(EGL_PLATFORM_DEVICE_EXT, all[i], nullptr);
                if (d == EGL_NO_DISPLAY || !eglInitialize(d, nullptr, nullptr)) continue;
                if (QByteArray(eglQueryString(d, EGL_VENDOR)).contains("Mesa")) return d;
                if (other == EGL_NO_DISPLAY) other = d;
            }
        if (other != EGL_NO_DISPLAY) return other;
        const EGLDisplay d = platform(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
        return d != EGL_NO_DISPLAY && eglInitialize(d, nullptr, nullptr) ? d : EGL_NO_DISPLAY;
    }
    struct Here {                                                     // the context of whoever called is given back
        EGLDisplay d; EGLContext c; EGLSurface r, w; EGLDisplay own; EGLenum api;
        explicit Here(Studio& s) : d(eglGetCurrentDisplay()), c(eglGetCurrentContext()), r(eglGetCurrentSurface(EGL_READ)), w(eglGetCurrentSurface(EGL_DRAW)), own(s.m_display), api(eglQueryAPI()) {
            eglBindAPI(EGL_OPENGL_ES_API), eglMakeCurrent(s.m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, s.m_context);
        }
        ~Here() { eglMakeCurrent(own, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); eglBindAPI(api); if (c != EGL_NO_CONTEXT) eglMakeCurrent(d, w, r, c); }
    };
    QSize m_size;
    EGLDisplay m_display = EGL_NO_DISPLAY;
    EGLContext m_context = EGL_NO_CONTEXT;
    GLuint m_target = 0, m_store = 0;
};

}  // namespace scene
