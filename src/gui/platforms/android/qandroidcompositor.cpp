// MIT License - see LICENSE
#include "qandroidintegration_p.h"

#include "qegl_p.h"

#include <QtCore/qdebug.h>
#include <QtGui/qopengl.h>
#include <QtGui/qopenglcontext.h>

#include <android/native_window.h>

#include <algorithm>
#include <type_traits>
#include <vector>

namespace egl = QtPrivate::Egl;
using QtAndroid::Glue;

// The OpenGL ES 2 functions the compositor uses, looked up through EGL as the rest of Nt does.
struct QAndroidCompositor::Functions {
    void(QOPENGLF_APIENTRYP ActiveTexture)(GLenum);
    void(QOPENGLF_APIENTRYP AttachShader)(GLuint, GLuint);
    void(QOPENGLF_APIENTRYP BindAttribLocation)(GLuint, GLuint, const char *);
    void(QOPENGLF_APIENTRYP BindBuffer)(GLenum, GLuint);
    void(QOPENGLF_APIENTRYP BindFramebuffer)(GLenum, GLuint);
    void(QOPENGLF_APIENTRYP BindTexture)(GLenum, GLuint);
    void(QOPENGLF_APIENTRYP BlendFunc)(GLenum, GLenum);
    void(QOPENGLF_APIENTRYP BufferData)(GLenum, GLsizeiptr, const void *, GLenum);
    void(QOPENGLF_APIENTRYP Clear)(GLbitfield);
    void(QOPENGLF_APIENTRYP ClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
    void(QOPENGLF_APIENTRYP CompileShader)(GLuint);
    GLuint(QOPENGLF_APIENTRYP CreateProgram)();
    GLuint(QOPENGLF_APIENTRYP CreateShader)(GLenum);
    void(QOPENGLF_APIENTRYP DeleteShader)(GLuint);
    void(QOPENGLF_APIENTRYP DeleteTextures)(GLsizei, const GLuint *);
    void(QOPENGLF_APIENTRYP Disable)(GLenum);
    void(QOPENGLF_APIENTRYP DrawArrays)(GLenum, GLint, GLsizei);
    void(QOPENGLF_APIENTRYP Enable)(GLenum);
    void(QOPENGLF_APIENTRYP EnableVertexAttribArray)(GLuint);
    void(QOPENGLF_APIENTRYP GenBuffers)(GLsizei, GLuint *);
    void(QOPENGLF_APIENTRYP GenTextures)(GLsizei, GLuint *);
    void(QOPENGLF_APIENTRYP GetProgramiv)(GLuint, GLenum, GLint *);
    void(QOPENGLF_APIENTRYP GetShaderiv)(GLuint, GLenum, GLint *);
    void(QOPENGLF_APIENTRYP GetShaderInfoLog)(GLuint, GLsizei, GLsizei *, char *);
    GLint(QOPENGLF_APIENTRYP GetUniformLocation)(GLuint, const char *);
    void(QOPENGLF_APIENTRYP LinkProgram)(GLuint);
    void(QOPENGLF_APIENTRYP PixelStorei)(GLenum, GLint);
    void(QOPENGLF_APIENTRYP Scissor)(GLint, GLint, GLsizei, GLsizei);
    void(QOPENGLF_APIENTRYP ShaderSource)(GLuint, GLsizei, const char *const *, const GLint *);
    void(QOPENGLF_APIENTRYP TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
    void(QOPENGLF_APIENTRYP TexParameteri)(GLenum, GLenum, GLint);
    void(QOPENGLF_APIENTRYP TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
    void(QOPENGLF_APIENTRYP Uniform1f)(GLint, GLfloat);
    void(QOPENGLF_APIENTRYP Uniform1i)(GLint, GLint);
    void(QOPENGLF_APIENTRYP Uniform2f)(GLint, GLfloat, GLfloat);
    void(QOPENGLF_APIENTRYP Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
    void(QOPENGLF_APIENTRYP UseProgram)(GLuint);
    void(QOPENGLF_APIENTRYP VertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
    void(QOPENGLF_APIENTRYP Viewport)(GLint, GLint, GLsizei, GLsizei);

    // The uniforms of the program.
    GLint rect = -1, viewport = -1, size = -1, color = -1, solid = -1, flipY = -1, swapRB = -1, radius = -1,
          squareBottom = -1, squareLeft = -1, texture = -1;

    bool resolve(const egl::Display &d) {
        bool all = true;
        const auto get = [&](auto &fn, const char *name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>( // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
                d.procAddress(name, false));
            all = all && fn;
        };
        get(ActiveTexture, "glActiveTexture");
        get(AttachShader, "glAttachShader");
        get(BindAttribLocation, "glBindAttribLocation");
        get(BindBuffer, "glBindBuffer");
        get(BindFramebuffer, "glBindFramebuffer");
        get(BindTexture, "glBindTexture");
        get(BlendFunc, "glBlendFunc");
        get(BufferData, "glBufferData");
        get(Clear, "glClear");
        get(ClearColor, "glClearColor");
        get(CompileShader, "glCompileShader");
        get(CreateProgram, "glCreateProgram");
        get(CreateShader, "glCreateShader");
        get(DeleteShader, "glDeleteShader");
        get(DeleteTextures, "glDeleteTextures");
        get(Disable, "glDisable");
        get(DrawArrays, "glDrawArrays");
        get(Enable, "glEnable");
        get(EnableVertexAttribArray, "glEnableVertexAttribArray");
        get(GenBuffers, "glGenBuffers");
        get(GenTextures, "glGenTextures");
        get(GetProgramiv, "glGetProgramiv");
        get(GetShaderiv, "glGetShaderiv");
        get(GetShaderInfoLog, "glGetShaderInfoLog");
        get(GetUniformLocation, "glGetUniformLocation");
        get(LinkProgram, "glLinkProgram");
        get(PixelStorei, "glPixelStorei");
        get(Scissor, "glScissor");
        get(ShaderSource, "glShaderSource");
        get(TexImage2D, "glTexImage2D");
        get(TexParameteri, "glTexParameteri");
        get(TexSubImage2D, "glTexSubImage2D");
        get(Uniform1f, "glUniform1f");
        get(Uniform1i, "glUniform1i");
        get(Uniform2f, "glUniform2f");
        get(Uniform4f, "glUniform4f");
        get(UseProgram, "glUseProgram");
        get(VertexAttribPointer, "glVertexAttribPointer");
        get(Viewport, "glViewport");
        return all;
    }
};

namespace {

// A unit square, drawn over `rect` (x, y, width, height in pixels of the buffer, from the top left). `local` is the
// position in the layer's frame, in its pixels, at the centre of each pixel.
const char *const kVertexShader = R"(
attribute vec2 corner;
uniform vec4 rect;
uniform vec2 viewport;
varying vec2 local;
void main() {
    vec2 at = rect.xy + corner * rect.zw;
    gl_Position = vec4(at.x / viewport.x * 2.0 - 1.0, 1.0 - at.y / viewport.y * 2.0, 0.0, 1.0);
    local = corner * rect.zw;
}
)";

// A layer's frame, without its alpha (a window is opaque, over black), cut by its rounded corners as cornerCoverage()
// cuts it in software; or a solid color (the scrim). Premultiplied, blended with (ONE, ONE_MINUS_SRC_ALPHA).
// High precision where there is: positions go past 1024 pixels, which medium precision may not tell apart.
const char *const kFragmentShader = R"(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
uniform sampler2D frame;
uniform vec2 size;
uniform vec4 color;
uniform int solid;
uniform int flipY;
uniform int swapRB;
uniform float radius;
uniform int squareBottom;
uniform int squareLeft;
varying vec2 local;
void main() {
    if (solid != 0) {
        gl_FragColor = color;
        return;
    }
    vec2 uv = local / size;
    if (flipY != 0)
        uv.y = 1.0 - uv.y;
    vec4 c = texture2D(frame, uv);
    if (swapRB != 0)
        c = c.bgra;
    float covered = 1.0;
    if (radius > 0.0) {
        float dy = radius - (squareBottom != 0 ? local.y : min(local.y, size.y - local.y));
        float fromRight = size.x - local.x;
        float dx = radius - (squareLeft != 0 ? fromRight : min(local.x, fromRight));
        if (dx > 0.0 && dy > 0.0)
            covered = clamp(radius - length(vec2(dx, dy)) + 0.5, 0.0, 1.0);
    }
    gl_FragColor = vec4(c.rgb, 1.0) * covered;
}
)";

// The compositor makes its own context current; the context that Nt had current is made current again after it.
class RestoreCurrent {
public:
    RestoreCurrent() : m_context(QOpenGLContext::currentContext()) {}
    ~RestoreCurrent() {
        if (m_context && m_context->surface())
            m_context->makeCurrent(m_context->surface());
    }
    RestoreCurrent(const RestoreCurrent &) = delete;
    RestoreCurrent &operator=(const RestoreCurrent &) = delete;

private:
    QOpenGLContext *m_context;
};

} // namespace

QAndroidCompositor &QAndroidCompositor::instance() {
    static QAndroidCompositor *compositor = new QAndroidCompositor; // the native window may outlive static objects
    return *compositor;
}

QAndroidCompositor::~QAndroidCompositor() = default;

void *QAndroidCompositor::context() {
    if (!m_context && !m_failed)
        initialize();
    return m_context;
}

// Makes the context, on a config of 8-bit RGB that can draw into windows, with OpenGL ES 2.
bool QAndroidCompositor::initialize() {
    const egl::Display &d = egl::display();
    if (!d.display) {
        m_failed = true;
        return false;
    }
    egl::EGLint count = 0;
    d.egl->GetConfigs(d.display, nullptr, 0, &count);
    std::vector<egl::EGLConfig> configs(static_cast<std::size_t>(std::max(0, count)));
    if (count > 0)
        d.egl->GetConfigs(d.display, configs.data(), count, &count);
    const auto attrib = [&](egl::EGLConfig c, egl::EGLint name) {
        egl::EGLint value = 0;
        d.egl->GetConfigAttrib(d.display, c, name, &value);
        return value;
    };
    for (egl::EGLConfig c : configs) {
        if (!(attrib(c, egl::SURFACE_TYPE) & egl::WINDOW_BIT) || !(attrib(c, egl::RENDERABLE_TYPE) & egl::OPENGL_ES2_BIT))
            continue;
        if (attrib(c, egl::RED_SIZE) != 8 || attrib(c, egl::GREEN_SIZE) != 8 || attrib(c, egl::BLUE_SIZE) != 8)
            continue;
        if (attrib(c, egl::SAMPLES) > 0)
            continue;
        // The fewest extra bits: no depth or stencil, which the frame does not need.
        if (!m_config || attrib(c, egl::DEPTH_SIZE) + attrib(c, egl::STENCIL_SIZE) <
                             attrib(m_config, egl::DEPTH_SIZE) + attrib(m_config, egl::STENCIL_SIZE))
            m_config = c;
    }
    if (!m_config) {
        qWarning("Nt GUI (android): no EGL config for the compositor; OpenGL windows are read back");
        m_failed = true;
        return false;
    }
    m_display = d.display;
    const egl::EGLint attribs[] = {egl::CONTEXT_MAJOR_VERSION, 2, egl::NONE};
    d.egl->BindAPI(egl::OPENGL_ES_API);
    m_context = d.egl->CreateContext(d.display, m_config, nullptr, attribs);
    if (!m_context) {
        qWarning("Nt GUI (android): cannot make the compositor's context (%s)", qPrintable(egl::lastError(d)));
        m_failed = true;
        return false;
    }
    m_gl = std::make_unique<Functions>();
    if (!m_gl->resolve(d)) {
        qWarning("Nt GUI (android): OpenGL ES 2 functions are missing; OpenGL windows are read back");
        m_failed = true;
        return false;
    }
    return true;
}

// The EGL window surface on `native`, made the first time and again when the activity has a new native window.
// The program and the square are made when the context is first current.
bool QAndroidCompositor::ensureSurface(ANativeWindow *native) {
    const egl::Display &d = egl::display();
    if (m_surface && m_native == native)
        return true;
    if (native == m_refused)
        return false; // asked once: the frames of this native window are made in software
    releaseSurface();
    egl::EGLint visual = 0;
    d.egl->GetConfigAttrib(d.display, m_config, egl::NATIVE_VISUAL_ID, &visual);
    ANativeWindow_setBuffersGeometry(native, 0, 0, visual);
    const egl::EGLint attribs[] = {egl::NONE};
    m_surface = d.egl->CreateWindowSurface(d.display, m_config, native, attribs);
    if (!m_surface) {
        // The native window was locked for the CPU before (a software frame), and EGL cannot connect to it.
        qWarning("Nt GUI (android): cannot make the compositor's window surface (%s); OpenGL windows are read back",
                 qPrintable(egl::lastError(d)));
        m_refused = native;
        return false;
    }
    m_native = native;
    if (!d.egl->MakeCurrent(d.display, m_surface, m_surface, m_context))
        return false;
    if (m_program)
        return true;
    Functions &gl = *m_gl;
    const auto compile = [&](GLenum type, const char *source) {
        const GLuint shader = gl.CreateShader(type);
        gl.ShaderSource(shader, 1, &source, nullptr);
        gl.CompileShader(shader);
        GLint ok = 0;
        gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512] = {};
            gl.GetShaderInfoLog(shader, sizeof log, nullptr, log);
            qWarning("Nt GUI (android): the compositor's shader does not compile: %s", log);
        }
        return shader;
    };
    const GLuint vs = compile(GL_VERTEX_SHADER, kVertexShader);
    const GLuint fs = compile(GL_FRAGMENT_SHADER, kFragmentShader);
    m_program = gl.CreateProgram();
    gl.AttachShader(m_program, vs);
    gl.AttachShader(m_program, fs);
    gl.BindAttribLocation(m_program, 0, "corner");
    gl.LinkProgram(m_program);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    GLint linked = 0;
    gl.GetProgramiv(m_program, GL_LINK_STATUS, &linked);
    if (!linked) {
        qWarning("Nt GUI (android): the compositor's program does not link; OpenGL windows are read back");
        m_failed = true;
        releaseSurface();
        return false;
    }
    gl.rect = gl.GetUniformLocation(m_program, "rect");
    gl.viewport = gl.GetUniformLocation(m_program, "viewport");
    gl.size = gl.GetUniformLocation(m_program, "size");
    gl.color = gl.GetUniformLocation(m_program, "color");
    gl.solid = gl.GetUniformLocation(m_program, "solid");
    gl.flipY = gl.GetUniformLocation(m_program, "flipY");
    gl.swapRB = gl.GetUniformLocation(m_program, "swapRB");
    gl.radius = gl.GetUniformLocation(m_program, "radius");
    gl.squareBottom = gl.GetUniformLocation(m_program, "squareBottom");
    gl.squareLeft = gl.GetUniformLocation(m_program, "squareLeft");
    gl.texture = gl.GetUniformLocation(m_program, "frame");
    const GLfloat square[] = {0, 0, 1, 0, 0, 1, 1, 1};
    gl.GenBuffers(1, &m_quad);
    gl.BindBuffer(GL_ARRAY_BUFFER, m_quad);
    gl.BufferData(GL_ARRAY_BUFFER, sizeof square, square, GL_STATIC_DRAW);
    return true;
}

// Called too when the activity's native window is destroyed: a new one may have the address of the old one.
void QAndroidCompositor::releaseSurface() {
    m_refused = nullptr;
    if (!m_surface)
        return;
    const egl::Display &d = egl::display();
    // The compositor's context keeps its objects (the program, uploaded images) without a surface.
    d.egl->MakeCurrent(d.display, nullptr, nullptr, nullptr);
    d.egl->DestroySurface(d.display, m_surface);
    m_surface = nullptr;
    m_native = nullptr;
}

void QAndroidCompositor::forget(const QWindow *window) {
    const auto it = m_uploaded.find(window);
    if (it == m_uploaded.end())
        return;
    // Deleted when the context is next current; a texture name of a context that is not current cannot be freed.
    if (m_surface && m_gl) {
        const RestoreCurrent restore;
        const egl::Display &d = egl::display();
        if (d.egl->MakeCurrent(d.display, m_surface, m_surface, m_context))
            m_gl->DeleteTextures(1, &it->second.texture);
    }
    m_uploaded.erase(it);
}

// The texture of a window's image, uploaded again when the image changed. The image is ARGB32 premultiplied, whose
// bytes are B, G, R, A: uploaded as RGBA, its red and blue are swapped when it is drawn.
unsigned QAndroidCompositor::imageTexture(const QWindow *window, const QImage &image) {
    Functions &gl = *m_gl;
    Uploaded &u = m_uploaded[window];
    const bool fresh = u.texture == 0;
    if (fresh) {
        gl.GenTextures(1, &u.texture);
        gl.BindTexture(GL_TEXTURE_2D, u.texture);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        gl.BindTexture(GL_TEXTURE_2D, u.texture);
    }
    // QImage::cacheKey() changes whenever the image is painted into.
    if (!fresh && u.size == image.size() && u.cacheKey == image.cacheKey())
        return u.texture;
    const QImage pixels = image.bytesPerLine() == image.width() * 4 ? image : image.copy();
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (u.size != image.size())
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image.width(), image.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                      pixels.constBits());
    else
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, image.width(), image.height(), GL_RGBA, GL_UNSIGNED_BYTE,
                         pixels.constBits());
    u.size = image.size();
    u.cacheKey = image.cacheKey();
    return u.texture;
}

bool QAndroidCompositor::compose(const QAndroidScreen *screen) {
    if (m_failed || !context())
        return false;
    ANativeWindow *native = Glue::instance().window();
    if (!native)
        return true; // nothing to show it in until the activity has a window again
    const RestoreCurrent restore;
    if (!ensureSurface(native))
        return false;
    const egl::Display &d = egl::display();
    d.egl->BindAPI(egl::OPENGL_ES_API);
    if (!d.egl->MakeCurrent(d.display, m_surface, m_surface, m_context))
        return false;
    m_started = true;
    egl::EGLint width = 0, height = 0;
    d.egl->QuerySurface(d.display, m_surface, egl::WIDTH, &width);
    d.egl->QuerySurface(d.display, m_surface, egl::HEIGHT, &height);
    Functions &gl = *m_gl;
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.Viewport(0, 0, width, height);
    gl.Disable(GL_SCISSOR_TEST);
    // Black where the window that fills the screen is not: under the system bars.
    gl.ClearColor(0, 0, 0, 1);
    gl.Clear(GL_COLOR_BUFFER_BIT);

    const QAndroidBackingStore::Frame f = QAndroidBackingStore::frame(screen);
    if (!f.windows.empty()) {
        const std::vector<QtAndroidPrivate::Layer> layers =
            QtAndroidPrivate::layoutLayers(QSize(width, height), f.origin, f.floor, f.slid, f.layout);
        gl.UseProgram(m_program);
        gl.BindBuffer(GL_ARRAY_BUFFER, m_quad);
        gl.EnableVertexAttribArray(0);
        gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        gl.Uniform2f(gl.viewport, static_cast<GLfloat>(width), static_cast<GLfloat>(height));
        gl.Uniform1i(gl.texture, 0);
        gl.ActiveTexture(GL_TEXTURE0);
        gl.Enable(GL_BLEND);
        gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl.Enable(GL_SCISSOR_TEST);
        // Rectangles from the top left, as the layout has them; OpenGL counts rows from the bottom.
        const auto scissor = [&](const QRect &r) { gl.Scissor(r.x(), height - r.y() - r.height(), r.width(), r.height()); };
        const auto draw = [&](const QRect &r) {
            gl.Uniform4f(gl.rect, static_cast<GLfloat>(r.x()), static_cast<GLfloat>(r.y()),
                         static_cast<GLfloat>(r.width()), static_cast<GLfloat>(r.height()));
            gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        };
        for (std::size_t i = 0; i < layers.size(); ++i) {
            const QtAndroidPrivate::Layer &layer = layers[i];
            const QAndroidBackingStore::FrameWindow &w = f.windows[i];
            GLuint texture = 0;
            bool flip = false;
            if (w.texture) {
                texture = w.texture; // rendered by OpenGL: its first row is at the bottom
                flip = true;
            } else if (!w.image.isNull()) {
                texture = imageTexture(w.window->window(), w.image);
            }
            if (!texture)
                continue;
            if (layer.scrim > 0 && !layer.scrimRect.isEmpty()) {
                scissor(layer.scrimRect);
                gl.Uniform1i(gl.solid, 1);
                gl.Uniform4f(gl.color, 0, 0, 0, static_cast<GLfloat>(layer.scrim));
                draw(layer.scrimRect);
            }
            if (!layer.visible())
                continue;
            scissor(QRect(layer.at + QPoint(layer.left, layer.first),
                          QSize(layer.right - layer.left, layer.last - layer.first)));
            gl.BindTexture(GL_TEXTURE_2D, texture);
            gl.Uniform1i(gl.solid, 0);
            gl.Uniform1i(gl.flipY, flip ? 1 : 0);
            gl.Uniform1i(gl.swapRB, w.texture ? 0 : 1);
            gl.Uniform2f(gl.size, static_cast<GLfloat>(layer.image.width()), static_cast<GLfloat>(layer.image.height()));
            gl.Uniform1f(gl.radius, static_cast<GLfloat>(layer.radius));
            gl.Uniform1i(gl.squareBottom, layer.squareBottom ? 1 : 0);
            gl.Uniform1i(gl.squareLeft, layer.squareLeft ? 1 : 0);
            draw(QRect(layer.at, layer.image));
        }
        gl.Disable(GL_SCISSOR_TEST);
        gl.Disable(GL_BLEND);
    }
    d.egl->SwapBuffers(d.display, m_surface);
    return true;
}
