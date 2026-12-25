// MIT License - see LICENSE
// The OpenGLES2 backend of QRhi: OpenGL ES 3.0 or later, or OpenGL 3.3 or later, through a QOpenGLContext that the
// backend makes (or imports). Commands run as they are recorded, with the context current on the window of the swap
// chain or on the fallback surface. Shaders are GLSL: the binding points that QRhiShaderResourceBinding uses are read
// from the layout(binding = N) qualifiers of uniform blocks and samplers, which are then removed from the source, since
// GLSL ES 3.00 and GLSL 3.30 do not have them, and set on the program after it is linked.
#include "qrhi_p.h"
#include "qrhigles2_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qfloat16.h>
#include <QtGui/qoffscreensurface.h>
#include <QtGui/qopengl.h>
#include <QtGui/qopenglcontext.h>
#include <QtGui/qwindow.h>
#include <rhi/qrhigles2.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#ifndef GL_R16
#define GL_R16 0x822A
#endif
// ---------------------------------------------------------------------------------------------------------------------
// The binding points of GLSL

namespace QtPrivate::RhiGles2 {

namespace {

bool isIdentChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Returns the position after the white space and comments that start at `i`.
qsizetype skipSpace(const QByteArray &s, qsizetype i) {
    const qsizetype n = s.size();
    while (i < n) {
        const char c = s.at(i);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            ++i;
        } else if (c == '/' && i + 1 < n && s.at(i + 1) == '/') {
            while (i < n && s.at(i) != '\n')
                ++i;
        } else if (c == '/' && i + 1 < n && s.at(i + 1) == '*') {
            const qsizetype end = s.indexOf("*/", i + 2);
            i = end < 0 ? n : end + 2;
        } else {
            break;
        }
    }
    return i;
}

} // namespace

QByteArray stripBindings(const QByteArray &source, std::vector<ShaderBinding> *bindings) {
    QByteArray out;
    out.reserve(source.size());
    const qsizetype n = source.size();
    qsizetype i = 0;
    while (i < n) {
        // Copy comments as they are, so that a "layout" in a comment is not read.
        if (source.at(i) == '/' && i + 1 < n && (source.at(i + 1) == '/' || source.at(i + 1) == '*')) {
            const qsizetype end = skipSpace(source, i);
            out.append(source.constData() + i, end - i);
            i = end;
            continue;
        }
        const bool wordStart = i == 0 || !isIdentChar(source.at(i - 1));
        if (!wordStart || !source.mid(i, 6).startsWith("layout") || (i + 6 < n && isIdentChar(source.at(i + 6)))) {
            out.append(source.at(i));
            ++i;
            continue;
        }
        qsizetype p = skipSpace(source, i + 6);
        if (p >= n || source.at(p) != '(') {
            out.append(source.at(i));
            ++i;
            continue;
        }
        const qsizetype close = source.indexOf(')', p);
        if (close < 0)
            break;
        // The qualifiers between the parentheses.
        const QList<QByteArray> qualifiers = source.mid(p + 1, close - p - 1).split(',');
        QList<QByteArray> kept;
        int binding = -1;
        for (const QByteArray &q : qualifiers) {
            const QByteArray t = q.trimmed();
            const qsizetype eq = t.indexOf('=');
            if (eq > 0 && t.left(eq).trimmed() == "binding") {
                bool ok = false;
                const int v = t.mid(eq + 1).trimmed().toInt(&ok, 0);
                if (ok) {
                    binding = v;
                    continue;
                }
            }
            kept.append(t);
        }
        // What the qualifier applies to: "uniform Name {" (a block) or "uniform [precision] type name".
        if (binding >= 0) {
            qsizetype q = close + 1;
            QList<QByteArray> words;
            char stop = 0;
            while (q < n) {
                q = skipSpace(source, q);
                if (q >= n)
                    break;
                const char c = source.at(q);
                if (isIdentChar(c)) {
                    const qsizetype start = q;
                    while (q < n && isIdentChar(source.at(q)))
                        ++q;
                    words.append(source.mid(start, q - start));
                } else {
                    stop = c;
                    break;
                }
            }
            if (words.contains("uniform") && !words.isEmpty()) {
                ShaderBinding b;
                b.binding = binding;
                b.block = stop == '{';
                b.name = words.last();
                if (bindings)
                    bindings->push_back(b);
            }
        }
        if (binding >= 0 && kept.isEmpty()) {
            i = close + 1; // the whole layout() goes
        } else {
            out.append("layout(");
            out.append(kept.join(", "));
            out.append(')');
            i = close + 1;
        }
    }
    return out;
}

} // namespace QtPrivate::RhiGles2

#if defined(NT_HAVE_RHI_GLES2)

#ifndef GL_RG16
#define GL_RG16 0x822C
#endif

namespace {

// The OpenGL functions that the backend calls, resolved from the context. The ones marked optional may be null.
#define NT_RHI_GL_FUNCTIONS(F)                                                                                         \
    F(void, ActiveTexture, (GLenum))                                                                                   \
    F(void, AttachShader, (GLuint, GLuint))                                                                            \
    F(void, BindBuffer, (GLenum, GLuint))                                                                              \
    F(void, BindBufferRange, (GLenum, GLuint, GLuint, GLintptr, GLsizeiptr))                                           \
    F(void, BindFramebuffer, (GLenum, GLuint))                                                                         \
    F(void, BindRenderbuffer, (GLenum, GLuint))                                                                        \
    F(void, BindSampler, (GLuint, GLuint))                                                                             \
    F(void, BindTexture, (GLenum, GLuint))                                                                             \
    F(void, BindVertexArray, (GLuint))                                                                                 \
    F(void, BlendColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                                          \
    F(void, BlendEquationSeparate, (GLenum, GLenum))                                                                   \
    F(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum))                                                       \
    F(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))             \
    F(void, BufferData, (GLenum, GLsizeiptr, const void *, GLenum))                                                    \
    F(void, BufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *))                                               \
    F(GLenum, CheckFramebufferStatus, (GLenum))                                                                        \
    F(void, Clear, (GLbitfield))                                                                                       \
    F(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                                          \
    F(void, ClearStencil, (GLint))                                                                                     \
    F(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))                                                   \
    F(void, CompileShader, (GLuint))                                                                                   \
    F(void, CopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei))                          \
    F(void, CopyTexSubImage3D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei))                   \
    F(GLuint, CreateProgram, ())                                                                                       \
    F(GLuint, CreateShader, (GLenum))                                                                                  \
    F(void, CullFace, (GLenum))                                                                                        \
    F(void, DeleteBuffers, (GLsizei, const GLuint *))                                                                  \
    F(void, DeleteFramebuffers, (GLsizei, const GLuint *))                                                             \
    F(void, DeleteProgram, (GLuint))                                                                                   \
    F(void, DeleteRenderbuffers, (GLsizei, const GLuint *))                                                            \
    F(void, DeleteSamplers, (GLsizei, const GLuint *))                                                                 \
    F(void, DeleteShader, (GLuint))                                                                                    \
    F(void, DeleteTextures, (GLsizei, const GLuint *))                                                                 \
    F(void, DeleteVertexArrays, (GLsizei, const GLuint *))                                                             \
    F(void, DepthFunc, (GLenum))                                                                                       \
    F(void, DepthMask, (GLboolean))                                                                                    \
    F(void, Disable, (GLenum))                                                                                         \
    F(void, DisableVertexAttribArray, (GLuint))                                                                        \
    F(void, DrawArrays, (GLenum, GLint, GLsizei))                                                                      \
    F(void, DrawArraysInstanced, (GLenum, GLint, GLsizei, GLsizei))                                                    \
    F(void, DrawBuffers, (GLsizei, const GLenum *))                                                                    \
    F(void, DrawElements, (GLenum, GLsizei, GLenum, const void *))                                                     \
    F(void, DrawElementsInstanced, (GLenum, GLsizei, GLenum, const void *, GLsizei))                                   \
    F(void, Enable, (GLenum))                                                                                          \
    F(void, EnableVertexAttribArray, (GLuint))                                                                         \
    F(void, Finish, ())                                                                                                \
    F(void, Flush, ())                                                                                                 \
    F(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                                                 \
    F(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                                             \
    F(void, FramebufferTextureLayer, (GLenum, GLenum, GLuint, GLint, GLint))                                           \
    F(void, FrontFace, (GLenum))                                                                                       \
    F(void, GenBuffers, (GLsizei, GLuint *))                                                                           \
    F(void, GenFramebuffers, (GLsizei, GLuint *))                                                                      \
    F(void, GenRenderbuffers, (GLsizei, GLuint *))                                                                     \
    F(void, GenSamplers, (GLsizei, GLuint *))                                                                          \
    F(void, GenTextures, (GLsizei, GLuint *))                                                                          \
    F(void, GenVertexArrays, (GLsizei, GLuint *))                                                                      \
    F(void, GenerateMipmap, (GLenum))                                                                                  \
    F(GLenum, GetError, ())                                                                                            \
    F(void, GetFloatv, (GLenum, GLfloat *))                                                                            \
    F(void, GetIntegerv, (GLenum, GLint *))                                                                            \
    F(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *))                                                 \
    F(void, GetProgramiv, (GLuint, GLenum, GLint *))                                                                   \
    F(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *))                                                  \
    F(void, GetShaderiv, (GLuint, GLenum, GLint *))                                                                    \
    F(const GLubyte *, GetString, (GLenum))                                                                            \
    F(GLuint, GetUniformBlockIndex, (GLuint, const GLchar *))                                                          \
    F(GLint, GetUniformLocation, (GLuint, const GLchar *))                                                             \
    F(void, LineWidth, (GLfloat))                                                                                      \
    F(void, LinkProgram, (GLuint))                                                                                     \
    F(void *, MapBufferRange, (GLenum, GLintptr, GLsizeiptr, GLbitfield))                                              \
    F(void, PixelStorei, (GLenum, GLint))                                                                              \
    F(void, ReadBuffer, (GLenum))                                                                                      \
    F(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *))                                      \
    F(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                                                   \
    F(void, RenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))                               \
    F(void, SamplerParameteri, (GLuint, GLenum, GLint))                                                                \
    F(void, Scissor, (GLint, GLint, GLsizei, GLsizei))                                                                 \
    F(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *))                                     \
    F(void, StencilFuncSeparate, (GLenum, GLenum, GLint, GLuint))                                                      \
    F(void, StencilMaskSeparate, (GLenum, GLuint))                                                                     \
    F(void, StencilOpSeparate, (GLenum, GLenum, GLenum, GLenum))                                                       \
    F(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *))                 \
    F(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *))        \
    F(void, TexParameteri, (GLenum, GLenum, GLint))                                                                    \
    F(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *))              \
    F(void, TexSubImage3D,                                                                                             \
      (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void *))                   \
    F(void, Uniform1i, (GLint, GLint))                                                                                 \
    F(void, UniformBlockBinding, (GLuint, GLuint, GLuint))                                                             \
    F(GLboolean, UnmapBuffer, (GLenum))                                                                                \
    F(void, UseProgram, (GLuint))                                                                                      \
    F(void, VertexAttribDivisor, (GLuint, GLuint))                                                                     \
    F(void, VertexAttribIPointer, (GLuint, GLint, GLenum, GLsizei, const void *))                                      \
    F(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *))                            \
    F(void, Viewport, (GLint, GLint, GLsizei, GLsizei))

#define NT_RHI_GL_OPTIONAL_FUNCTIONS(F)                                                                                \
    F(void, ClearDepthf, (GLfloat))                                                                                    \
    F(void, ClearDepth, (GLdouble))                                                                                    \
    F(void, DepthRangef, (GLfloat, GLfloat))                                                                           \
    F(void, DepthRange, (GLdouble, GLdouble))                                                                          \
    F(void, DrawElementsInstancedBaseVertex, (GLenum, GLsizei, GLenum, const void *, GLsizei, GLint))                  \
    F(void, PolygonMode, (GLenum, GLenum))

struct GlFunctions {
#define NT_RHI_GL_MEMBER(ret, name, args) ret(QOPENGLF_APIENTRYP name) args = nullptr;
    NT_RHI_GL_FUNCTIONS(NT_RHI_GL_MEMBER)
    NT_RHI_GL_OPTIONAL_FUNCTIONS(NT_RHI_GL_MEMBER)
#undef NT_RHI_GL_MEMBER

    // Returns the name of the first function that is missing, or null when all that are needed were found.
    const char *resolve(QOpenGLContext *context) {
        const char *missing = nullptr;
#define NT_RHI_GL_RESOLVE(ret, name, args)                                                                             \
    name = reinterpret_cast<ret(QOPENGLF_APIENTRYP) args>(context->getProcAddress("gl" #name));                        \
    if (!name && !missing)                                                                                             \
        missing = "gl" #name;
        NT_RHI_GL_FUNCTIONS(NT_RHI_GL_RESOLVE)
#undef NT_RHI_GL_RESOLVE
#define NT_RHI_GL_RESOLVE_OPTIONAL(ret, name, args)                                                                    \
    name = reinterpret_cast<ret(QOPENGLF_APIENTRYP) args>(context->getProcAddress("gl" #name));
        NT_RHI_GL_OPTIONAL_FUNCTIONS(NT_RHI_GL_RESOLVE_OPTIONAL)
#undef NT_RHI_GL_RESOLVE_OPTIONAL
        return missing;
    }
};

GLsizei glSize(qsizetype v) { return static_cast<GLsizei>(v); }
GLuint glUint(int v) { return static_cast<GLuint>(v); }
GLint glInt(GLenum v) { return static_cast<GLint>(v); }

// The GL formats of a texture format: the internal format, and the format and type of its pixels in memory.
struct TextureFormat {
    GLenum internal = 0;
    GLenum format = 0;
    GLenum type = 0;
    bool depth = false;
    bool stencil = false;
};

TextureFormat textureFormat(QRhiTexture::Format format, bool srgb, bool es) {
    switch (format) {
    case QRhiTexture::RGBA8:
    case QRhiTexture::BGRA8: // stored as RGBA; the pixels are swizzled on upload and readback
        return {srgb ? GLenum(GL_SRGB8_ALPHA8) : GLenum(GL_RGBA8), GL_RGBA, GL_UNSIGNED_BYTE};
    case QRhiTexture::R8:
        return {GL_R8, GL_RED, GL_UNSIGNED_BYTE};
    case QRhiTexture::RG8:
        return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE};
    case QRhiTexture::R16:
        return es ? TextureFormat() : TextureFormat{GL_R16, GL_RED, GL_UNSIGNED_SHORT};
    case QRhiTexture::RG16:
        return es ? TextureFormat() : TextureFormat{GL_RG16, GL_RG, GL_UNSIGNED_SHORT};
    case QRhiTexture::RGBA16F:
        return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT};
    case QRhiTexture::RGBA32F:
        return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
    case QRhiTexture::R16F:
        return {GL_R16F, GL_RED, GL_HALF_FLOAT};
    case QRhiTexture::R32F:
        return {GL_R32F, GL_RED, GL_FLOAT};
    case QRhiTexture::RGB10A2:
        return {GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV};
    case QRhiTexture::D16:
        return {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, true};
    case QRhiTexture::D24:
        return {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, true};
    case QRhiTexture::D24S8:
        return {GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, true, true};
    case QRhiTexture::D32F:
        return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, true};
    case QRhiTexture::UnknownFormat:
        break;
    }
    return TextureFormat();
}

GLenum compareFunc(int op) {
    // QRhiSampler::CompareOp and QRhiGraphicsPipeline::CompareOp have the same order.
    static const GLenum funcs[] = {GL_NEVER,   GL_LESS,     GL_EQUAL,  GL_LEQUAL,
                                   GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
    return op >= 0 && op < 8 ? funcs[op] : GL_ALWAYS;
}

GLenum blendFactor(QRhiGraphicsPipeline::BlendFactor f) {
    switch (f) {
    case QRhiGraphicsPipeline::Zero:
        return GL_ZERO;
    case QRhiGraphicsPipeline::One:
        return GL_ONE;
    case QRhiGraphicsPipeline::SrcColor:
        return GL_SRC_COLOR;
    case QRhiGraphicsPipeline::OneMinusSrcColor:
        return GL_ONE_MINUS_SRC_COLOR;
    case QRhiGraphicsPipeline::DstColor:
        return GL_DST_COLOR;
    case QRhiGraphicsPipeline::OneMinusDstColor:
        return GL_ONE_MINUS_DST_COLOR;
    case QRhiGraphicsPipeline::SrcAlpha:
        return GL_SRC_ALPHA;
    case QRhiGraphicsPipeline::OneMinusSrcAlpha:
        return GL_ONE_MINUS_SRC_ALPHA;
    case QRhiGraphicsPipeline::DstAlpha:
        return GL_DST_ALPHA;
    case QRhiGraphicsPipeline::OneMinusDstAlpha:
        return GL_ONE_MINUS_DST_ALPHA;
    case QRhiGraphicsPipeline::ConstantColor:
        return GL_CONSTANT_COLOR;
    case QRhiGraphicsPipeline::OneMinusConstantColor:
        return GL_ONE_MINUS_CONSTANT_COLOR;
    case QRhiGraphicsPipeline::ConstantAlpha:
        return GL_CONSTANT_ALPHA;
    case QRhiGraphicsPipeline::OneMinusConstantAlpha:
        return GL_ONE_MINUS_CONSTANT_ALPHA;
    case QRhiGraphicsPipeline::SrcAlphaSaturate:
        return GL_SRC_ALPHA_SATURATE;
    }
    return GL_ONE;
}

GLenum blendOp(QRhiGraphicsPipeline::BlendOp op) {
    switch (op) {
    case QRhiGraphicsPipeline::Add:
        return GL_FUNC_ADD;
    case QRhiGraphicsPipeline::Subtract:
        return GL_FUNC_SUBTRACT;
    case QRhiGraphicsPipeline::ReverseSubtract:
        return GL_FUNC_REVERSE_SUBTRACT;
    case QRhiGraphicsPipeline::Min:
        return GL_MIN;
    case QRhiGraphicsPipeline::Max:
        return GL_MAX;
    }
    return GL_FUNC_ADD;
}

GLenum stencilOp(QRhiGraphicsPipeline::StencilOp op) {
    switch (op) {
    case QRhiGraphicsPipeline::StencilZero:
        return GL_ZERO;
    case QRhiGraphicsPipeline::Keep:
        return GL_KEEP;
    case QRhiGraphicsPipeline::Replace:
        return GL_REPLACE;
    case QRhiGraphicsPipeline::IncrementAndClamp:
        return GL_INCR;
    case QRhiGraphicsPipeline::DecrementAndClamp:
        return GL_DECR;
    case QRhiGraphicsPipeline::Invert:
        return GL_INVERT;
    case QRhiGraphicsPipeline::IncrementAndWrap:
        return GL_INCR_WRAP;
    case QRhiGraphicsPipeline::DecrementAndWrap:
        return GL_DECR_WRAP;
    }
    return GL_KEEP;
}

GLenum topology(QRhiGraphicsPipeline::Topology t) {
    switch (t) {
    case QRhiGraphicsPipeline::Triangles:
        return GL_TRIANGLES;
    case QRhiGraphicsPipeline::TriangleStrip:
        return GL_TRIANGLE_STRIP;
    case QRhiGraphicsPipeline::TriangleFan:
        return GL_TRIANGLE_FAN;
    case QRhiGraphicsPipeline::Lines:
        return GL_LINES;
    case QRhiGraphicsPipeline::LineStrip:
        return GL_LINE_STRIP;
    case QRhiGraphicsPipeline::Points:
        return GL_POINTS;
    }
    return GL_TRIANGLES;
}

// A vertex attribute's component count, GL type, and whether it is normalized or read as integers.
struct AttributeFormat {
    GLint size = 4;
    GLenum type = GL_FLOAT;
    bool normalized = false;
    bool integer = false;
};

AttributeFormat attributeFormat(QRhiVertexInputAttribute::Format f) {
    switch (f) {
    case QRhiVertexInputAttribute::Float4:
        return {4, GL_FLOAT};
    case QRhiVertexInputAttribute::Float3:
        return {3, GL_FLOAT};
    case QRhiVertexInputAttribute::Float2:
        return {2, GL_FLOAT};
    case QRhiVertexInputAttribute::Float:
        return {1, GL_FLOAT};
    case QRhiVertexInputAttribute::UNormByte4:
        return {4, GL_UNSIGNED_BYTE, true};
    case QRhiVertexInputAttribute::UNormByte2:
        return {2, GL_UNSIGNED_BYTE, true};
    case QRhiVertexInputAttribute::UNormByte:
        return {1, GL_UNSIGNED_BYTE, true};
    case QRhiVertexInputAttribute::UInt4:
        return {4, GL_UNSIGNED_INT, false, true};
    case QRhiVertexInputAttribute::UInt3:
        return {3, GL_UNSIGNED_INT, false, true};
    case QRhiVertexInputAttribute::UInt2:
        return {2, GL_UNSIGNED_INT, false, true};
    case QRhiVertexInputAttribute::UInt:
        return {1, GL_UNSIGNED_INT, false, true};
    case QRhiVertexInputAttribute::SInt4:
        return {4, GL_INT, false, true};
    case QRhiVertexInputAttribute::SInt3:
        return {3, GL_INT, false, true};
    case QRhiVertexInputAttribute::SInt2:
        return {2, GL_INT, false, true};
    case QRhiVertexInputAttribute::SInt:
        return {1, GL_INT, false, true};
    }
    return AttributeFormat();
}

const void *bufferOffset(quintptr offset) {
    return reinterpret_cast<const void *>(offset); // NOLINT(performance-no-int-to-ptr): GL takes offsets as pointers
}

} // namespace

namespace {

using QtPrivate::RhiGles2::ShaderBinding;

class GlesRhi;

class GlesBuffer final : public QRhiBuffer {
public:
    GlesBuffer(QRhiImplementation *rhi, Type type, UsageFlags usage, quint32 size)
        : QRhiBuffer(rhi, type, usage, size) {}
    ~GlesBuffer() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::Buffer; }
    void destroy() override;
    bool create() override;
    NativeBuffer nativeBuffer() override {
        NativeBuffer b;
        b.objects[0] = &buffer;
        b.slotCount = 1;
        return b;
    }

    GLuint buffer = 0;
};

class GlesTexture final : public QRhiTexture {
public:
    GlesTexture(QRhiImplementation *rhi, Format format, const QSize &size, int depth, int arraySize, int sampleCount,
                Flags flags)
        : QRhiTexture(rhi, format, size, depth, arraySize, sampleCount, flags) {}
    ~GlesTexture() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::Texture; }
    void destroy() override;
    bool create() override;
    NativeTexture nativeTexture() override {
        NativeTexture t;
        t.object = &texture;
        return t;
    }
    bool createFrom(NativeTexture src) override;

    bool prepare(); // sets target, levels and layers; false if the texture cannot be made
    int layerCount() const { return target == GL_TEXTURE_CUBE_MAP ? 6 : layers; }
    GLenum faceTarget(int layer) const {
        return target == GL_TEXTURE_CUBE_MAP ? GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(layer))
                                             : target;
    }
    bool isLayered() const { return target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_3D; }

    GLuint texture = 0;
    GLenum target = GL_TEXTURE_2D;
    TextureFormat glFormat;
    int levels = 1;
    int layers = 1; // the slices of a 3D texture, or the layers of an array
    bool owns = true;
};

class GlesSampler final : public QRhiSampler {
public:
    GlesSampler(QRhiImplementation *rhi, Filter mag, Filter min, Filter mip, AddressMode u, AddressMode v,
                AddressMode w)
        : QRhiSampler(rhi, mag, min, mip, u, v, w) {}
    ~GlesSampler() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::Sampler; }
    void destroy() override;
    bool create() override;

    GLuint sampler = 0;
};

class GlesRenderBuffer final : public QRhiRenderBuffer {
public:
    GlesRenderBuffer(QRhiImplementation *rhi, Type type, const QSize &size, int sampleCountWanted)
        : QRhiRenderBuffer(rhi, type, size, sampleCountWanted) {}
    ~GlesRenderBuffer() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::RenderBuffer; }
    void destroy() override;
    bool create() override;

    GLuint renderbuffer = 0;
    int samples = 1; // what the driver gave
};

class GlesRenderPassDescriptor final : public QRhiRenderPassDescriptor {
public:
    explicit GlesRenderPassDescriptor(QRhiImplementation *rhi) : QRhiRenderPassDescriptor(rhi) {}
    ~GlesRenderPassDescriptor() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::RenderPassDescriptor; }
    void destroy() override {}
    bool create() override { return true; }
    bool isCompatible(const QRhiRenderPassDescriptor *other) const override { return other != nullptr; }
};

class GlesTextureRenderTarget final : public QRhiTextureRenderTarget {
public:
    GlesTextureRenderTarget(QRhiImplementation *rhi, const QRhiTextureRenderTargetDescription &desc, Flags flags)
        : QRhiTextureRenderTarget(rhi, desc, flags) {}
    ~GlesTextureRenderTarget() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::TextureRenderTarget; }
    void destroy() override;
    QSize pixelSize() const override { return size; }
    float devicePixelRatio() const override { return 1.0f; }
    int sampleCount() const override { return samples; }
    QRhiRenderPassDescriptor *newCompatibleRenderPassDescriptor() override {
        return new GlesRenderPassDescriptor(m_rhiImpl);
    }
    bool create() override;

    GLuint framebuffer = 0;
    QSize size;
    int samples = 1;
    int colorCount = 0;
    bool hasDepth = false;
    bool hasStencil = false;
};

class GlesSwapChainRenderTarget final : public QRhiSwapChainRenderTarget {
public:
    GlesSwapChainRenderTarget(QRhiImplementation *rhi, QRhiSwapChain *swapChain)
        : QRhiSwapChainRenderTarget(rhi, swapChain) {}
    ~GlesSwapChainRenderTarget() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::SwapChainRenderTarget; }
    void destroy() override {}
    QSize pixelSize() const override { return swapChain()->currentPixelSize(); }
    float devicePixelRatio() const override { return dpr; }
    int sampleCount() const override { return swapChain()->sampleCount(); }

    float dpr = 1.0f;
};

class GlesSwapChain final : public QRhiSwapChain {
public:
    GlesSwapChain(QRhiImplementation *rhi, QRhiCommandBuffer *commandBuffer)
        : QRhiSwapChain(rhi), target(rhi, this), cb(commandBuffer) {
        rhi->unregisterResource(&target); // part of the swap chain
    }
    ~GlesSwapChain() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::SwapChain; }
    void destroy() override {
        created = false;
        m_currentPixelSize = QSize();
    }
    QRhiCommandBuffer *currentFrameCommandBuffer() override { return cb; }
    QRhiRenderTarget *currentFrameRenderTarget() override { return &target; }
    QSize surfacePixelSize() override {
        if (!window())
            return QSize();
        const qreal dpr = window()->devicePixelRatio() > 0 ? window()->devicePixelRatio() : 1.0;
        return QSize(qRound(window()->width() * dpr), qRound(window()->height() * dpr));
    }
    QRhiRenderPassDescriptor *newCompatibleRenderPassDescriptor() override {
        return new GlesRenderPassDescriptor(m_rhiImpl);
    }
    bool createOrResize() override {
        if (!window()) {
            qWarning("QRhiSwapChain::createOrResize: no window was set");
            return false;
        }
        if (window()->surfaceType() != QSurface::OpenGLSurface) {
            qWarning("QRhiSwapChain::createOrResize: the window's surface type is not QSurface::OpenGLSurface");
            return false;
        }
        if (!renderPassDescriptor()) {
            qWarning("QRhiSwapChain::createOrResize: no render pass descriptor was set");
            return false;
        }
        const QSize size = surfacePixelSize();
        if (size.isEmpty())
            return false;
        m_currentPixelSize = size;
        target.dpr = window()->devicePixelRatio() > 0 ? static_cast<float>(window()->devicePixelRatio()) : 1.0f;
        target.setRenderPassDescriptor(renderPassDescriptor());
        // The context takes the swap interval from the window each time it is made current on it.
        if (flags().testFlag(NoVSync) && window()->requestedFormat().swapInterval() != 0) {
            QSurfaceFormat format = window()->requestedFormat();
            format.setSwapInterval(0);
            window()->setFormat(format);
        }
        // The window's framebuffer has its own depth and stencil; the buffer is only kept at the window's size.
        if (QRhiRenderBuffer *ds = depthStencil(); ds && ds->pixelSize() != size) {
            ds->setPixelSize(size);
            ds->create();
        }
        created = true;
        return true;
    }

    GlesSwapChainRenderTarget target;
    QRhiCommandBuffer *cb;
    bool created = false;
};

class GlesShaderResourceBindings final : public QRhiShaderResourceBindings {
public:
    explicit GlesShaderResourceBindings(QRhiImplementation *rhi) : QRhiShaderResourceBindings(rhi) {}
    ~GlesShaderResourceBindings() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::ShaderResourceBindings; }
    void destroy() override {}
    bool create() override {
        for (const QRhiShaderResourceBinding &b : m_bindings) {
            switch (b.type()) {
            case QRhiShaderResourceBinding::UniformBuffer:
                if (!b.buffer()) {
                    qWarning("QRhiShaderResourceBindings: a uniform buffer binding has no buffer");
                    return false;
                }
                if (!b.buffer()->usage().testFlag(QRhiBuffer::UniformBuffer)) {
                    qWarning("QRhiShaderResourceBindings: the buffer of a uniform buffer binding lacks UniformBuffer");
                    return false;
                }
                break;
            case QRhiShaderResourceBinding::SampledTexture:
                if (!b.texture() || !b.sampler()) {
                    qWarning("QRhiShaderResourceBindings: a sampled texture binding lacks the texture or the sampler");
                    return false;
                }
                break;
            default:
                qWarning("QRhiShaderResourceBindings: the OpenGLES2 backend has uniform buffers and sampled textures "
                         "only");
                return false;
            }
        }
        return true;
    }
};

class GlesGraphicsPipeline final : public QRhiGraphicsPipeline {
public:
    explicit GlesGraphicsPipeline(QRhiImplementation *rhi) : QRhiGraphicsPipeline(rhi) {}
    ~GlesGraphicsPipeline() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::GraphicsPipeline; }
    void destroy() override;
    bool create() override;

    GLuint program = 0;
};

class GlesComputePipeline final : public QRhiComputePipeline {
public:
    explicit GlesComputePipeline(QRhiImplementation *rhi) : QRhiComputePipeline(rhi) {}
    ~GlesComputePipeline() override { destroy(); }
    QRhiResource::Type resourceType() const override { return QRhiResource::ComputePipeline; }
    void destroy() override {}
    bool create() override {
        qWarning("QRhiComputePipeline: the OpenGLES2 backend has no compute pipelines");
        return false;
    }
};

class GlesCommandBuffer final : public QRhiCommandBuffer {
public:
    explicit GlesCommandBuffer(QRhiImplementation *rhi) : QRhiCommandBuffer(rhi) {}
    ~GlesCommandBuffer() override = default;
    QRhiResource::Type resourceType() const override { return QRhiResource::CommandBuffer; }
    void destroy() override {}

    void resourceUpdate(QRhiResourceUpdateBatch *resourceUpdates) override;
    void beginPass(QRhiRenderTarget *rt, const QColor &colorClearValue,
                   const QRhiDepthStencilClearValue &depthStencilClearValue, QRhiResourceUpdateBatch *resourceUpdates,
                   BeginPassFlags flags) override;
    void endPass(QRhiResourceUpdateBatch *resourceUpdates) override;
    void setGraphicsPipeline(QRhiGraphicsPipeline *ps) override;
    void setShaderResources(QRhiShaderResourceBindings *srb, int dynamicOffsetCount,
                            const std::pair<int, quint32> *dynamicOffsets) override;
    void setVertexInput(int startBinding, int bindingCount, const VertexInput *bindings, QRhiBuffer *indexBuf,
                        quint32 indexOffset, IndexFormat indexFormat) override;
    void setViewport(const QRhiViewport &viewport) override;
    void setScissor(const QRhiScissor &scissor) override;
    void setBlendConstants(const QColor &c) override;
    void setStencilRef(quint32 refValue) override;
    void draw(quint32 vertexCount, quint32 instanceCount, quint32 firstVertex, quint32 firstInstance) override;
    void drawIndexed(quint32 indexCount, quint32 instanceCount, quint32 firstIndex, qint32 vertexOffset,
                     quint32 firstInstance) override;
    void beginComputePass(QRhiResourceUpdateBatch *resourceUpdates, BeginPassFlags) override {
        qWarning("QRhiCommandBuffer::beginComputePass: the OpenGLES2 backend has no compute");
        runUpdates(resourceUpdates);
    }
    void endComputePass(QRhiResourceUpdateBatch *resourceUpdates) override { runUpdates(resourceUpdates); }
    void setComputePipeline(QRhiComputePipeline *) override {}
    void dispatch(int, int, int) override {}

    void reset() {
        pipeline = nullptr;
        passTarget = nullptr;
        vertexInputs.clear();
        indexBuffer = nullptr;
        stencilRef = 0;
    }
    void runUpdates(QRhiResourceUpdateBatch *batch);
    GlesRhi *gles() const;
    void applyStencil();
    bool prepareDraw();

    GlesGraphicsPipeline *pipeline = nullptr;
    QRhiRenderTarget *passTarget = nullptr;
    std::vector<VertexInput> vertexInputs; // by binding
    QRhiBuffer *indexBuffer = nullptr;
    quint32 indexBufferOffset = 0;
    IndexFormat indexBufferFormat = IndexUInt16;
    quint32 stencilRef = 0;
    quint32 enabledAttributes = 0; // a bit for each location
};

class GlesRhi final : public QRhiImplementation {
public:
    explicit GlesRhi(const QRhiGles2InitParams &params, QOpenGLContext *imported)
        : requestedFormat(params.format), fallbackSurface(params.fallbackSurface), window(params.window),
          shareContext(params.shareContext), importedContext(imported) {}
    ~GlesRhi() override = default;

    bool create(QRhi::Flags flags) override;
    void destroy() override;
    QRhi::Implementation backend() const override { return QRhi::OpenGLES2; }
    QString driverInfo() const override { return info; }

    QRhiGraphicsPipeline *createGraphicsPipeline() override { return new GlesGraphicsPipeline(this); }
    QRhiComputePipeline *createComputePipeline() override { return new GlesComputePipeline(this); }
    QRhiShaderResourceBindings *createShaderResourceBindings() override { return new GlesShaderResourceBindings(this); }
    QRhiBuffer *createBuffer(QRhiBuffer::Type type, QRhiBuffer::UsageFlags usage, quint32 size) override {
        return new GlesBuffer(this, type, usage, size);
    }
    QRhiRenderBuffer *createRenderBuffer(QRhiRenderBuffer::Type type, const QSize &pixelSize,
                                         int sampleCount) override {
        return new GlesRenderBuffer(this, type, pixelSize, sampleCount);
    }
    QRhiTexture *createTexture(QRhiTexture::Format format, const QSize &pixelSize, int depth, int arraySize,
                               int sampleCount, QRhiTexture::Flags textureFlags) override {
        return new GlesTexture(this, format, pixelSize, depth, arraySize, sampleCount, textureFlags);
    }
    QRhiSampler *createSampler(QRhiSampler::Filter mag, QRhiSampler::Filter min, QRhiSampler::Filter mip,
                               QRhiSampler::AddressMode u, QRhiSampler::AddressMode v,
                               QRhiSampler::AddressMode w) override {
        return new GlesSampler(this, mag, min, mip, u, v, w);
    }
    QRhiTextureRenderTarget *createTextureRenderTarget(const QRhiTextureRenderTargetDescription &desc,
                                                       QRhiTextureRenderTarget::Flags targetFlags) override {
        return new GlesTextureRenderTarget(this, desc, targetFlags);
    }
    QRhiSwapChain *createSwapChain() override { return new GlesSwapChain(this, cb.get()); }

    QRhi::FrameOpResult beginFrame(QRhiSwapChain *swapChain, QRhi::BeginFrameFlags) override;
    QRhi::FrameOpResult endFrame(QRhiSwapChain *swapChain, QRhi::EndFrameFlags flags) override;
    QRhi::FrameOpResult beginOffscreenFrame(QRhiCommandBuffer **out, QRhi::BeginFrameFlags) override;
    QRhi::FrameOpResult endOffscreenFrame(QRhi::EndFrameFlags) override;
    QRhi::FrameOpResult finish() override {
        if (ensureContext())
            gl.Finish();
        return QRhi::FrameOpSuccess;
    }

    QList<int> supportedSampleCounts() const override {
        QList<int> counts = {1};
        for (int s = 2; s <= maxSamples; s *= 2)
            counts.append(s);
        return counts;
    }
    int ubufAlignment() const override { return uniformAlignment; }
    bool isYUpInFramebuffer() const override { return true; }
    bool isYUpInNDC() const override { return true; }
    bool isClipDepthZeroToOne() const override { return false; }
    QMatrix4x4 clipSpaceCorrMatrix() const override { return QMatrix4x4(); }
    bool isTextureFormatSupported(QRhiTexture::Format format, QRhiTexture::Flags textureFlags) const override {
        return textureFormat(format, textureFlags.testFlag(QRhiTexture::sRGB), es).internal != 0;
    }
    bool isFeatureSupported(QRhi::Feature feature) const override;
    int resourceLimit(QRhi::ResourceLimit limit) const override;
    const QRhiNativeHandles *nativeHandles() override { return &handles; }
    bool isDeviceLost() const override { return false; }
    void releaseCachedResources() override {}
    int currentFrameSlot() const override { return 0; }

    void executeUpdates(QRhiCommandBuffer *cb, QRhiResourceUpdateBatch *batch) override;

    // Makes the context current on `surface`, or, when it is null, on any surface if the context is not current.
    bool ensureContext(QSurface *surface = nullptr);
    // The framebuffer that a pass on `rt` draws to.
    GLuint framebufferOf(QRhiRenderTarget *rt) const;
    // Reads `size` pixels of the bound read framebuffer into the layout of `format`; empty if it cannot.
    QByteArray readPixels(const QSize &size, QRhiTexture::Format format);
    GLuint scratchFramebuffer(int index); // framebuffers for copies and readbacks
    QByteArray pickShaderSource(const QShader &shader) const;
    GLuint compileShader(GLenum stage, const QByteArray &source);

    QSurfaceFormat requestedFormat;
    QSurface *fallbackSurface;
    QWindow *window;
    QOpenGLContext *shareContext;
    QOpenGLContext *importedContext;
    std::unique_ptr<QOffscreenSurface> ownedFallback;
    std::unique_ptr<QOpenGLContext> ownedContext;
    QOpenGLContext *ctx = nullptr;
    GlFunctions gl;
    QRhiGles2NativeHandles handles;
    QString info;
    bool es = true;
    int glVersion = 0; // major * 10 + minor
    int maxSamples = 1;
    int uniformAlignment = 256;
    int maxTextureSize = 2048;
    int maxColorAttachments = 4;
    int maxArrayLayers = 256;
    int maxUniformBlockSize = 16384;
    int maxVertexAttributes = 16;
    int maxVaryings = 15;
    bool wideLines = false;
    bool primitiveRestart = false;
    GLuint vao = 0;
    GLuint scratch[2] = {0, 0};

    std::unique_ptr<GlesCommandBuffer> cb;
    bool inFrame = false;
    GlesSwapChain *frameSwapChain = nullptr;
    std::vector<QRhiReadbackResult *> completedReadbacks; // their callbacks run at the end of the frame
};

GlesRhi *gl(QRhiImplementation *impl) { return static_cast<GlesRhi *>(impl); }

GlesRhi *GlesCommandBuffer::gles() const { return gl(m_rhiImpl); }

// ---------------------------------------------------------------------------------------------------------------------
// The QRhi

bool GlesRhi::create(QRhi::Flags) {
    if (importedContext) {
        ctx = importedContext;
    } else {
        ownedContext = std::make_unique<QOpenGLContext>();
        ownedContext->setFormat(requestedFormat);
        ownedContext->setShareContext(shareContext);
        if (!ownedContext->create()) {
            qWarning("QRhi: the OpenGL context could not be made");
            return false;
        }
        ctx = ownedContext.get();
    }
    if (!fallbackSurface && !window) {
        ownedFallback.reset(QRhiGles2InitParams::newFallbackSurface(ctx->format()));
        fallbackSurface = ownedFallback.get();
    }
    if (!ensureContext()) {
        qWarning("QRhi: the OpenGL context could not be made current");
        return false;
    }
    if (const char *missing = gl.resolve(ctx)) {
        qWarning("QRhi: the OpenGL function %s is missing", missing);
        return false;
    }
    es = ctx->isOpenGLES();
    const QSurfaceFormat actual = ctx->format();
    glVersion = actual.majorVersion() * 10 + actual.minorVersion();
    if ((es && glVersion < 30) || (!es && glVersion < 33)) {
        qWarning("QRhi: the OpenGLES2 backend needs OpenGL ES 3.0 or OpenGL 3.3; the context has %d.%d",
                 actual.majorVersion(), actual.minorVersion());
        return false;
    }
    const auto str = [this](GLenum name) {
        const GLubyte *s = gl.GetString(name);
        return s ? QString::fromLatin1(reinterpret_cast<const char *>(s)) : QString();
    };
    info = str(GL_RENDERER) + QStringLiteral(" (") + str(GL_VERSION) + QLatin1Char(')');

    const auto integer = [this](GLenum name, int fallback) {
        GLint v = 0;
        gl.GetIntegerv(name, &v);
        return v > 0 ? int(v) : fallback;
    };
    maxSamples = integer(GL_MAX_SAMPLES, 1);
    uniformAlignment = integer(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, 256);
    maxTextureSize = integer(GL_MAX_TEXTURE_SIZE, 2048);
    maxColorAttachments = integer(GL_MAX_COLOR_ATTACHMENTS, 4);
    maxArrayLayers = integer(GL_MAX_ARRAY_TEXTURE_LAYERS, 256);
    maxUniformBlockSize = integer(GL_MAX_UNIFORM_BLOCK_SIZE, 16384);
    maxVertexAttributes = std::min(32, integer(GL_MAX_VERTEX_ATTRIBS, 16));
    maxVaryings = es ? integer(GL_MAX_VARYING_VECTORS, 15) : integer(GL_MAX_VERTEX_OUTPUT_COMPONENTS, 64) / 4;
    GLfloat lineRange[2] = {1.0f, 1.0f};
    gl.GetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, lineRange);
    wideLines = lineRange[1] > 1.0f;
    while (gl.GetError() != GL_NO_ERROR) {
    }

    gl.GenVertexArrays(1, &vao);
    gl.BindVertexArray(vao);
    primitiveRestart = es || glVersion >= 43;
    if (primitiveRestart)
        gl.Enable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
    if (!es)
        gl.Enable(GL_PROGRAM_POINT_SIZE);
    handles.context = ctx;

    cb = std::make_unique<GlesCommandBuffer>(this);
    unregisterResource(cb.get()); // the command buffer belongs to the backend, not to the application
    return true;
}

void GlesRhi::destroy() {
    cb.reset();
    if (ctx && ensureContext()) {
        if (vao)
            gl.DeleteVertexArrays(1, &vao);
        if (scratch[0] || scratch[1])
            gl.DeleteFramebuffers(2, scratch);
        ctx->doneCurrent();
    }
    vao = 0;
    scratch[0] = scratch[1] = 0;
    ownedContext.reset();
    ctx = nullptr;
    ownedFallback.reset();
}

bool GlesRhi::ensureContext(QSurface *surface) {
    if (!ctx)
        return false;
    if (!surface) {
        if (QOpenGLContext::currentContext() == ctx)
            return true;
        surface = fallbackSurface ? fallbackSurface : static_cast<QSurface *>(window);
        if (!surface)
            return false;
    } else if (QOpenGLContext::currentContext() == ctx && ctx->surface() == surface) {
        return true;
    }
    if (!ctx->makeCurrent(surface))
        return false;
    if (vao)
        gl.BindVertexArray(vao);
    return true;
}

GLuint GlesRhi::framebufferOf(QRhiRenderTarget *rt) const {
    if (rt->resourceType() == QRhiResource::SwapChainRenderTarget)
        return ctx->defaultFramebufferObject();
    return static_cast<GlesTextureRenderTarget *>(rt)->framebuffer;
}

GLuint GlesRhi::scratchFramebuffer(int index) {
    if (!scratch[index])
        gl.GenFramebuffers(1, &scratch[index]);
    return scratch[index];
}

QRhi::FrameOpResult GlesRhi::beginFrame(QRhiSwapChain *swapChain, QRhi::BeginFrameFlags) {
    auto *sc = static_cast<GlesSwapChain *>(swapChain);
    if (!sc->created) {
        qWarning("QRhi::beginFrame: the swap chain was not created");
        return QRhi::FrameOpError;
    }
    if (sc->surfacePixelSize() != sc->currentPixelSize())
        return QRhi::FrameOpSwapChainOutOfDate;
    if (inFrame) {
        qWarning("QRhi::beginFrame: a frame is already in progress");
        return QRhi::FrameOpError;
    }
    // Made current again even when it already is: where a window draws into a framebuffer object of the context, that
    // is when the framebuffer object takes the window's new size.
    if (!ctx->makeCurrent(sc->window())) {
        qWarning("QRhi::beginFrame: the OpenGL context could not be made current on the window");
        return QRhi::FrameOpError;
    }
    gl.BindVertexArray(vao);
    inFrame = true;
    frameSwapChain = sc;
    cb->reset();
    return QRhi::FrameOpSuccess;
}

QRhi::FrameOpResult GlesRhi::endFrame(QRhiSwapChain *swapChain, QRhi::EndFrameFlags flags) {
    auto *sc = static_cast<GlesSwapChain *>(swapChain);
    if (!inFrame || frameSwapChain != sc) {
        qWarning("QRhi::endFrame: no frame of this swap chain is in progress");
        return QRhi::FrameOpError;
    }
    if (flags.testFlag(QRhi::SkipPresent))
        gl.Flush();
    else
        ctx->swapBuffers(sc->window());
    inFrame = false;
    frameSwapChain = nullptr;
    cb->reset();
    const std::vector<QRhiReadbackResult *> done = std::move(completedReadbacks);
    completedReadbacks.clear();
    for (QRhiReadbackResult *r : done) {
        if (r->completed)
            r->completed();
    }
    return QRhi::FrameOpSuccess;
}

QRhi::FrameOpResult GlesRhi::beginOffscreenFrame(QRhiCommandBuffer **out, QRhi::BeginFrameFlags) {
    if (inFrame) {
        qWarning("QRhi::beginOffscreenFrame: a frame is already in progress");
        return QRhi::FrameOpError;
    }
    if (!ensureContext()) {
        qWarning("QRhi::beginOffscreenFrame: the OpenGL context could not be made current");
        return QRhi::FrameOpError;
    }
    inFrame = true;
    cb->reset();
    *out = cb.get();
    return QRhi::FrameOpSuccess;
}

QRhi::FrameOpResult GlesRhi::endOffscreenFrame(QRhi::EndFrameFlags) {
    if (!inFrame || frameSwapChain) {
        qWarning("QRhi::endOffscreenFrame: no offscreen frame is in progress");
        return QRhi::FrameOpError;
    }
    gl.Finish();
    inFrame = false;
    cb->reset();
    const std::vector<QRhiReadbackResult *> done = std::move(completedReadbacks);
    completedReadbacks.clear();
    for (QRhiReadbackResult *r : done) {
        if (r->completed)
            r->completed();
    }
    return QRhi::FrameOpSuccess;
}

bool GlesRhi::isFeatureSupported(QRhi::Feature feature) const {
    switch (feature) {
    case QRhi::MultisampleRenderBuffer:
    case QRhi::Instancing:
    case QRhi::CustomInstanceStepRate:
    case QRhi::NonDynamicUniformBuffers:
    case QRhi::NonFourAlignedEffectiveIndexBufferOffset:
    case QRhi::NPOTTextureRepeat:
    case QRhi::RedOrAlpha8IsRed:
    case QRhi::ElementIndexUint:
    case QRhi::VertexShaderPointSize:
    case QRhi::TriangleFanTopology:
    case QRhi::ReadBackNonUniformBuffer:
    case QRhi::ReadBackNonBaseMipLevel:
    case QRhi::TexelFetch:
    case QRhi::RenderToNonBaseMipLevel:
    case QRhi::IntAttributes:
    case QRhi::ScreenSpaceDerivatives:
    case QRhi::ImageDataStride:
    case QRhi::ThreeDimensionalTextures:
    case QRhi::RenderTo3DTextureSlice:
    case QRhi::TextureArrays:
    case QRhi::ThreeDimensionalTextureMipmaps:
        return true;
    case QRhi::PrimitiveRestart:
        return primitiveRestart;
    case QRhi::WideLines:
        return wideLines;
    case QRhi::BaseVertex:
        return gl.DrawElementsInstancedBaseVertex != nullptr;
    case QRhi::NonFillPolygonMode:
        return !es && gl.PolygonMode != nullptr;
    default:
        return false;
    }
}

int GlesRhi::resourceLimit(QRhi::ResourceLimit limit) const {
    switch (limit) {
    case QRhi::TextureSizeMin:
        return 1;
    case QRhi::TextureSizeMax:
        return maxTextureSize;
    case QRhi::MaxColorAttachments:
        return maxColorAttachments;
    case QRhi::FramesInFlight:
    case QRhi::MaxAsyncReadbackFrames:
        return 1;
    case QRhi::MaxThreadGroupsPerDimension:
    case QRhi::MaxThreadsPerThreadGroup:
    case QRhi::MaxThreadGroupX:
    case QRhi::MaxThreadGroupY:
    case QRhi::MaxThreadGroupZ:
        return 0;
    case QRhi::TextureArraySizeMax:
        return maxArrayLayers;
    case QRhi::MaxUniformBufferRange:
        return maxUniformBlockSize;
    case QRhi::MaxVertexInputs:
        return maxVertexAttributes;
    case QRhi::MaxVertexOutputs:
        return maxVaryings;
    }
    return 0;
}

// Picks the GLSL of `shader` for the context: GLSL ES for OpenGL ES, desktop GLSL for OpenGL, the newest version that
// the context takes. A GLSL ES 3.00 shader also runs on desktop OpenGL 3.3, as GLSL 3.30.
QByteArray GlesRhi::pickShaderSource(const QShader &shader) const {
    const int glslVersion = es ? 300 + (glVersion - 30) * 10 : (glVersion >= 33 ? glVersion * 10 : 330);
    QShaderKey best;
    bool found = false;
    QShaderKey esFallback;
    bool haveEsFallback = false;
    for (const QShaderKey &key : shader.availableShaders()) {
        if (key.source() != QShader::GlslShader || key.sourceVariant() != QShader::StandardShader)
            continue;
        const bool keyEs = key.sourceVersion().flags().testFlag(QShaderVersion::GlslEs);
        const int v = key.sourceVersion().version();
        if (!es && keyEs && v == 300) {
            esFallback = key;
            haveEsFallback = true;
        }
        if (keyEs != es || v > glslVersion)
            continue;
        if (!found || v > best.sourceVersion().version()) {
            best = key;
            found = true;
        }
    }
    if (found)
        return shader.shader(best).shader();
    if (haveEsFallback) {
        QByteArray code = shader.shader(esFallback).shader();
        const qsizetype at = code.indexOf("#version");
        const qsizetype end = at < 0 ? -1 : code.indexOf('\n', at);
        if (at >= 0 && end > at)
            code.replace(at, end - at, "#version 330 core");
        return code;
    }
    return QByteArray();
}

GLuint GlesRhi::compileShader(GLenum stage, const QByteArray &source) {
    const GLuint shader = gl.CreateShader(stage);
    const GLchar *text = source.constData();
    const GLint length = static_cast<GLint>(source.size());
    gl.ShaderSource(shader, 1, &text, &length);
    gl.CompileShader(shader);
    GLint ok = 0;
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint logLength = 0;
        gl.GetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
        QByteArray log(std::max(1, int(logLength)), '\0');
        gl.GetShaderInfoLog(shader, glSize(log.size()), nullptr, log.data());
        qWarning("QRhiGraphicsPipeline: a shader does not compile: %s", log.constData());
        gl.DeleteShader(shader);
        return 0;
    }
    return shader;
}

QByteArray GlesRhi::readPixels(const QSize &size, QRhiTexture::Format format) {
    const int w = size.width(), h = size.height();
    const std::size_t count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
    switch (format) {
    case QRhiTexture::RGBA8:
    case QRhiTexture::BGRA8:
    case QRhiTexture::R8:
    case QRhiTexture::RG8: {
        std::vector<uchar> rgba(count * 4u);
        gl.ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        const int channels = format == QRhiTexture::R8 ? 1 : format == QRhiTexture::RG8 ? 2 : 4;
        QByteArray out(static_cast<qsizetype>(count) * channels, '\0');
        auto *dst = reinterpret_cast<uchar *>(out.data());
        for (std::size_t i = 0; i < count; ++i) {
            const uchar *p = rgba.data() + i * 4u;
            uchar *to = dst + i * static_cast<std::size_t>(channels);
            if (format == QRhiTexture::BGRA8) {
                to[0] = p[2];
                to[1] = p[1];
                to[2] = p[0];
                to[3] = p[3];
            } else {
                std::memcpy(to, p, static_cast<std::size_t>(channels));
            }
        }
        return out;
    }
    case QRhiTexture::RGBA32F:
    case QRhiTexture::R32F:
    case QRhiTexture::RGBA16F:
    case QRhiTexture::R16F: {
        std::vector<float> rgba(count * 4u);
        gl.ReadPixels(0, 0, w, h, GL_RGBA, GL_FLOAT, rgba.data());
        const bool single = format == QRhiTexture::R32F || format == QRhiTexture::R16F;
        const bool half = format == QRhiTexture::RGBA16F || format == QRhiTexture::R16F;
        const std::size_t channels = single ? 1u : 4u;
        QByteArray out(static_cast<qsizetype>(count * channels * (half ? 2u : 4u)), '\0');
        for (std::size_t i = 0; i < count; ++i) {
            for (std::size_t c = 0; c < channels; ++c) {
                const float v = rgba[i * 4u + c];
                if (half) {
                    const qfloat16 hv(v);
                    std::memcpy(out.data() + (i * channels + c) * 2u, &hv, 2);
                } else {
                    std::memcpy(out.data() + (i * channels + c) * 4u, &v, 4);
                }
            }
        }
        return out;
    }
    default:
        return QByteArray();
    }
}

void GlesRhi::executeUpdates(QRhiCommandBuffer *, QRhiResourceUpdateBatch *batch) {
    QRhiResourceUpdateBatchPrivate *d = batchPrivate(batch);
    for (const QRhiResourceUpdateBatchPrivate::BufferOp &op : d->bufferOps) {
        auto *buf = static_cast<GlesBuffer *>(op.buf);
        if (!buf->buffer) {
            qWarning("QRhiResourceUpdateBatch: the buffer was not created");
            continue;
        }
        gl.BindBuffer(GL_COPY_WRITE_BUFFER, buf->buffer);
        if (op.type == QRhiResourceUpdateBatchPrivate::BufferOp::Read) {
            const void *p =
                gl.MapBufferRange(GL_COPY_WRITE_BUFFER, GLintptr(op.offset), GLsizeiptr(op.size), GL_MAP_READ_BIT);
            if (p) {
                op.result->data = QByteArray(static_cast<const char *>(p), static_cast<qsizetype>(op.size));
                gl.UnmapBuffer(GL_COPY_WRITE_BUFFER);
            } else {
                qWarning("QRhiResourceUpdateBatch::readBackBuffer: the buffer could not be mapped");
                op.result->data.clear();
            }
            completedReadbacks.push_back(op.result);
        } else {
            gl.BufferSubData(GL_COPY_WRITE_BUFFER, GLintptr(op.offset), GLsizeiptr(op.size), op.data.constData());
        }
    }
    for (const QRhiResourceUpdateBatchPrivate::TextureOp &op : d->textureOps) {
        switch (op.type) {
        case QRhiResourceUpdateBatchPrivate::TextureOp::Upload: {
            auto *tex = static_cast<GlesTexture *>(op.dst);
            if (!tex->texture) {
                qWarning("QRhiResourceUpdateBatch::uploadTexture: the texture was not created");
                break;
            }
            if (tex->glFormat.depth) {
                qWarning("QRhiResourceUpdateBatch::uploadTexture: depth textures cannot be uploaded");
                break;
            }
            gl.BindTexture(tex->target, tex->texture);
            gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
            for (const QRhiTextureUploadEntry &entry : op.upload.entries()) {
                if (entry.level() < 0 || entry.level() >= tex->levels || entry.layer() < 0 ||
                    entry.layer() >= tex->layerCount()) {
                    qWarning("QRhiResourceUpdateBatch::uploadTexture: no such layer or level");
                    continue;
                }
                const QSize levelSize = QRhiImplementation::levelSize(tex->pixelSize(), entry.level());
                const int bpp = QRhiImplementation::bytesPerPixel(tex->format());
                const QRhiTextureSubresourceUploadDescription &desc = entry.description();
                // Raw data that needs no change is read where it is; an image, or BGRA bytes to reorder, is copied.
                const bool convert = !desc.image().isNull() || tex->format() == QRhiTexture::BGRA8;
                QSize size = desc.sourceSize();
                QByteArray converted;
                if (convert)
                    converted = pixelsForUpload(desc, tex->format(), &size);
                const QByteArray &pixels = convert ? converted : desc.data();
                const QPoint at = desc.destinationTopLeft();
                if (!size.isValid() || pixels.size() < static_cast<qsizetype>(size.width()) * size.height() * bpp ||
                    at.x() < 0 || at.y() < 0 || at.x() + size.width() > levelSize.width() ||
                    at.y() + size.height() > levelSize.height()) {
                    qWarning("QRhiResourceUpdateBatch::uploadTexture: the pixels do not fit");
                    continue;
                }
                if (tex->format() == QRhiTexture::BGRA8) {
                    for (qsizetype p = 0; p + 4 <= converted.size(); p += 4)
                        std::swap(converted[p], converted[p + 2]);
                }
                if (tex->isLayered())
                    gl.TexSubImage3D(tex->target, entry.level(), at.x(), at.y(), entry.layer(), size.width(),
                                     size.height(), 1, tex->glFormat.format, tex->glFormat.type, pixels.constData());
                else
                    gl.TexSubImage2D(tex->faceTarget(entry.layer()), entry.level(), at.x(), at.y(), size.width(),
                                     size.height(), tex->glFormat.format, tex->glFormat.type, pixels.constData());
            }
            gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
            break;
        }
        case QRhiResourceUpdateBatchPrivate::TextureOp::Copy: {
            auto *dst = static_cast<GlesTexture *>(op.dst);
            auto *src = static_cast<GlesTexture *>(op.src);
            if (!dst->texture || !src->texture || src->glFormat.depth) {
                qWarning("QRhiResourceUpdateBatch::copyTexture: a texture was not created, or is a depth texture");
                break;
            }
            const QSize fromSize = QRhiImplementation::levelSize(src->pixelSize(), op.copy.sourceLevel());
            const QSize toSize = QRhiImplementation::levelSize(dst->pixelSize(), op.copy.destinationLevel());
            const QSize size = op.copy.pixelSize().isValid() ? op.copy.pixelSize() : fromSize;
            const QPoint a = op.copy.sourceTopLeft(), b = op.copy.destinationTopLeft();
            if (a.x() + size.width() > fromSize.width() || a.y() + size.height() > fromSize.height() ||
                b.x() + size.width() > toSize.width() || b.y() + size.height() > toSize.height()) {
                qWarning("QRhiResourceUpdateBatch::copyTexture: the rectangle does not fit");
                break;
            }
            gl.BindFramebuffer(GL_READ_FRAMEBUFFER, scratchFramebuffer(0));
            if (src->isLayered())
                gl.FramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, src->texture,
                                           op.copy.sourceLevel(), op.copy.sourceLayer());
            else
                gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                        src->faceTarget(op.copy.sourceLayer()), src->texture, op.copy.sourceLevel());
            gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
            gl.BindTexture(dst->target, dst->texture);
            if (dst->isLayered())
                gl.CopyTexSubImage3D(dst->target, op.copy.destinationLevel(), b.x(), b.y(), op.copy.destinationLayer(),
                                     a.x(), a.y(), size.width(), size.height());
            else
                gl.CopyTexSubImage2D(dst->faceTarget(op.copy.destinationLayer()), op.copy.destinationLevel(), b.x(),
                                     b.y(), a.x(), a.y(), size.width(), size.height());
            gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
            gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            break;
        }
        case QRhiResourceUpdateBatchPrivate::TextureOp::Read: {
            if (!op.read.texture()) {
                if (!frameSwapChain || !frameSwapChain->flags().testFlag(QRhiSwapChain::UsedAsTransferSource)) {
                    qWarning("QRhiResourceUpdateBatch::readBackTexture: no texture, and no swap chain that is a "
                             "transfer source");
                    break;
                }
                gl.BindFramebuffer(GL_READ_FRAMEBUFFER, ctx->defaultFramebufferObject());
                op.result->format = QRhiTexture::RGBA8;
                op.result->pixelSize = frameSwapChain->currentPixelSize();
                op.result->data = readPixels(op.result->pixelSize, QRhiTexture::RGBA8);
                gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                completedReadbacks.push_back(op.result);
                break;
            }
            auto *tex = static_cast<GlesTexture *>(op.read.texture());
            if (!tex->texture || op.read.level() < 0 || op.read.level() >= tex->levels || op.read.layer() < 0 ||
                op.read.layer() >= tex->layerCount()) {
                qWarning("QRhiResourceUpdateBatch::readBackTexture: the texture was not created, or no such layer "
                         "or level");
                break;
            }
            const QSize size = QRhiImplementation::levelSize(tex->pixelSize(), op.read.level());
            gl.BindFramebuffer(GL_READ_FRAMEBUFFER, scratchFramebuffer(0));
            if (tex->isLayered())
                gl.FramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tex->texture, op.read.level(),
                                           op.read.layer());
            else
                gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tex->faceTarget(op.read.layer()),
                                        tex->texture, op.read.level());
            gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
            QByteArray data = readPixels(size, tex->format());
            gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
            gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
            if (data.isEmpty()) {
                qWarning("QRhiResourceUpdateBatch::readBackTexture: the format cannot be read back");
                break;
            }
            op.result->format = tex->format();
            op.result->pixelSize = size;
            op.result->data = std::move(data);
            completedReadbacks.push_back(op.result);
            break;
        }
        case QRhiResourceUpdateBatchPrivate::TextureOp::GenMips: {
            auto *tex = static_cast<GlesTexture *>(op.dst);
            if (!tex->texture)
                break;
            gl.BindTexture(tex->target, tex->texture);
            gl.GenerateMipmap(tex->target);
            break;
        }
        }
    }
    d->clear();
}

// ---------------------------------------------------------------------------------------------------------------------
// Resources

void GlesBuffer::destroy() {
    if (!buffer)
        return;
    if (m_rhiImpl && gl(m_rhiImpl)->ensureContext())
        gl(m_rhiImpl)->gl.DeleteBuffers(1, &buffer);
    buffer = 0;
}

bool GlesBuffer::create() {
    destroy();
    if (size() == 0) {
        qWarning("QRhiBuffer: the size is 0");
        return false;
    }
    if (usage().testFlag(StorageBuffer)) {
        qWarning("QRhiBuffer: the OpenGLES2 backend has no storage buffers");
        return false;
    }
    GlesRhi *r = gl(m_rhiImpl);
    if (!r->ensureContext())
        return false;
    r->gl.GenBuffers(1, &buffer);
    r->gl.BindBuffer(GL_COPY_WRITE_BUFFER, buffer);
    r->gl.BufferData(GL_COPY_WRITE_BUFFER, GLsizeiptr(size()), nullptr,
                     type() == Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    r->gl.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    return true;
}

bool GlesTexture::prepare() {
    if (pixelSize().isEmpty()) {
        qWarning("QRhiTexture: the size is empty");
        return false;
    }
    if (sampleCount() > 1) {
        qWarning("QRhiTexture: the OpenGLES2 backend has no multisample textures; use a QRhiRenderBuffer");
        return false;
    }
    if (flags().testFlag(OneDimensional) || flags().testFlag(UsedWithLoadStore)) {
        qWarning("QRhiTexture: the OpenGLES2 backend has no 1D textures and no image load and store");
        return false;
    }
    GlesRhi *r = gl(m_rhiImpl);
    glFormat = textureFormat(format(), flags().testFlag(sRGB), r->es);
    if (!glFormat.internal) {
        qWarning("QRhiTexture: the format is not supported by the OpenGLES2 backend");
        return false;
    }
    if (flags().testFlag(CubeMap)) {
        target = GL_TEXTURE_CUBE_MAP;
        layers = 6;
    } else if (flags().testFlag(ThreeDimensional) || depth() > 1) {
        target = GL_TEXTURE_3D;
        layers = std::max(1, depth());
    } else if (flags().testFlag(TextureArray)) {
        target = GL_TEXTURE_2D_ARRAY;
        layers = std::max(1, arraySize());
    } else {
        target = GL_TEXTURE_2D;
        layers = 1;
    }
    levels = flags().testFlag(MipMapped) ? QRhi::mipLevelsForSize(pixelSize()) : 1;
    return true;
}

void GlesTexture::destroy() {
    if (!texture)
        return;
    if (owns && m_rhiImpl && gl(m_rhiImpl)->ensureContext())
        gl(m_rhiImpl)->gl.DeleteTextures(1, &texture);
    texture = 0;
}

bool GlesTexture::create() {
    destroy();
    if (!prepare())
        return false;
    GlesRhi *r = gl(m_rhiImpl);
    if (!r->ensureContext())
        return false;
    for (int i = 0; i < 16 && r->gl.GetError() != GL_NO_ERROR; ++i) {
        // errors of earlier calls are not this texture's
    }
    r->gl.GenTextures(1, &texture);
    owns = true;
    r->gl.BindTexture(target, texture);
    for (int level = 0; level < levels; ++level) {
        const QSize s = QRhiImplementation::levelSize(pixelSize(), level);
        if (target == GL_TEXTURE_3D) {
            const int d = std::max(1, layers >> level);
            r->gl.TexImage3D(target, level, glInt(glFormat.internal), s.width(), s.height(), d, 0, glFormat.format,
                             glFormat.type, nullptr);
        } else if (target == GL_TEXTURE_2D_ARRAY) {
            r->gl.TexImage3D(target, level, glInt(glFormat.internal), s.width(), s.height(), layers, 0, glFormat.format,
                             glFormat.type, nullptr);
        } else {
            for (int face = 0; face < layerCount(); ++face)
                r->gl.TexImage2D(faceTarget(face), level, glInt(glFormat.internal), s.width(), s.height(), 0,
                                 glFormat.format, glFormat.type, nullptr);
        }
    }
    r->gl.TexParameteri(target, GL_TEXTURE_MAX_LEVEL, levels - 1);
    r->gl.TexParameteri(target, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    r->gl.BindTexture(target, 0);
    if (r->gl.GetError() != GL_NO_ERROR) {
        qWarning("QRhiTexture: the OpenGL texture could not be made");
        destroy();
        return false;
    }
    return true;
}

bool GlesTexture::createFrom(NativeTexture src) {
    destroy();
    if (!src.object || !prepare())
        return false;
    texture = *static_cast<const GLuint *>(src.object);
    owns = false;
    return texture != 0;
}

void GlesSampler::destroy() {
    if (!sampler)
        return;
    if (m_rhiImpl && gl(m_rhiImpl)->ensureContext())
        gl(m_rhiImpl)->gl.DeleteSamplers(1, &sampler);
    sampler = 0;
}

bool GlesSampler::create() {
    destroy();
    GlesRhi *r = gl(m_rhiImpl);
    if (!r->ensureContext())
        return false;
    r->gl.GenSamplers(1, &sampler);
    const auto wrap = [](AddressMode m) {
        return m == Repeat ? GL_REPEAT : m == Mirror ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE;
    };
    GLenum minGl = minFilter() == Nearest ? GL_NEAREST : GL_LINEAR;
    if (mipmapMode() == Nearest)
        minGl = minGl == GL_NEAREST ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_NEAREST;
    else if (mipmapMode() == Linear)
        minGl = minGl == GL_NEAREST ? GL_NEAREST_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_LINEAR;
    r->gl.SamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, glInt(minGl));
    r->gl.SamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, magFilter() == Nearest ? GL_NEAREST : GL_LINEAR);
    r->gl.SamplerParameteri(sampler, GL_TEXTURE_WRAP_S, wrap(addressU()));
    r->gl.SamplerParameteri(sampler, GL_TEXTURE_WRAP_T, wrap(addressV()));
    r->gl.SamplerParameteri(sampler, GL_TEXTURE_WRAP_R, wrap(addressW()));
    if (textureCompareOp() != Never) {
        r->gl.SamplerParameteri(sampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        r->gl.SamplerParameteri(sampler, GL_TEXTURE_COMPARE_FUNC, glInt(compareFunc(textureCompareOp())));
    }
    return true;
}

void GlesRenderBuffer::destroy() {
    if (!renderbuffer)
        return;
    if (m_rhiImpl && gl(m_rhiImpl)->ensureContext())
        gl(m_rhiImpl)->gl.DeleteRenderbuffers(1, &renderbuffer);
    renderbuffer = 0;
}

bool GlesRenderBuffer::create() {
    destroy();
    if (pixelSize().isEmpty())
        return false;
    GlesRhi *r = gl(m_rhiImpl);
    if (!r->ensureContext())
        return false;
    r->gl.GenRenderbuffers(1, &renderbuffer);
    r->gl.BindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
    const GLenum internal = type() == DepthStencil ? GL_DEPTH24_STENCIL8 : GL_RGBA8;
    samples = std::clamp(sampleCount(), 1, r->maxSamples);
    if (samples > 1)
        r->gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, internal, pixelSize().width(),
                                             pixelSize().height());
    else
        r->gl.RenderbufferStorage(GL_RENDERBUFFER, internal, pixelSize().width(), pixelSize().height());
    r->gl.BindRenderbuffer(GL_RENDERBUFFER, 0);
    return true;
}

void GlesTextureRenderTarget::destroy() {
    if (!framebuffer)
        return;
    if (m_rhiImpl && gl(m_rhiImpl)->ensureContext())
        gl(m_rhiImpl)->gl.DeleteFramebuffers(1, &framebuffer);
    framebuffer = 0;
}

bool GlesTextureRenderTarget::create() {
    destroy();
    const QRhiTextureRenderTargetDescription desc = description();
    if (desc.colorAttachmentCount() == 0 && !desc.depthStencilBuffer() && !desc.depthTexture()) {
        qWarning("QRhiTextureRenderTarget: there are no attachments");
        return false;
    }
    if (!renderPassDescriptor()) {
        qWarning("QRhiTextureRenderTarget: no render pass descriptor was set");
        return false;
    }
    GlesRhi *r = gl(m_rhiImpl);
    if (desc.colorAttachmentCount() > r->maxColorAttachments) {
        qWarning("QRhiTextureRenderTarget: too many color attachments");
        return false;
    }
    if (!r->ensureContext())
        return false;
    r->gl.GenFramebuffers(1, &framebuffer);
    r->gl.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    size = QSize();
    samples = 1;
    std::vector<GLenum> drawBuffers;
    bool ok = true;
    for (qsizetype i = 0; i < desc.colorAttachmentCount() && ok; ++i) {
        const QRhiColorAttachment *att = desc.colorAttachmentAt(i);
        const GLenum point = GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i);
        QSize s;
        if (auto *tex = static_cast<GlesTexture *>(att->texture())) {
            if (!tex->flags().testFlag(QRhiTexture::RenderTarget) || !tex->texture) {
                qWarning("QRhiTextureRenderTarget: a color texture lacks the RenderTarget flag or was not created");
                ok = false;
                break;
            }
            if (tex->isLayered())
                r->gl.FramebufferTextureLayer(GL_FRAMEBUFFER, point, tex->texture, att->level(), att->layer());
            else
                r->gl.FramebufferTexture2D(GL_FRAMEBUFFER, point, tex->faceTarget(att->layer()), tex->texture,
                                           att->level());
            s = QRhiImplementation::levelSize(tex->pixelSize(), att->level());
        } else if (auto *rb = static_cast<GlesRenderBuffer *>(att->renderBuffer())) {
            r->gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, point, GL_RENDERBUFFER, rb->renderbuffer);
            s = rb->pixelSize();
            samples = rb->samples;
        } else {
            qWarning("QRhiTextureRenderTarget: a color attachment has neither texture nor render buffer");
            ok = false;
            break;
        }
        if (size.isValid() && size != s) {
            qWarning("QRhiTextureRenderTarget: the attachments differ in size");
            ok = false;
            break;
        }
        size = s;
        drawBuffers.push_back(point);
    }
    hasDepth = hasStencil = false;
    if (ok && desc.depthStencilBuffer()) {
        auto *rb = static_cast<GlesRenderBuffer *>(desc.depthStencilBuffer());
        r->gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rb->renderbuffer);
        hasDepth = hasStencil = true;
        if (!size.isValid())
            size = rb->pixelSize();
    } else if (ok && desc.depthTexture()) {
        auto *tex = static_cast<GlesTexture *>(desc.depthTexture());
        if (!tex->glFormat.depth) {
            qWarning("QRhiTextureRenderTarget: the depth texture has no depth format");
            ok = false;
        } else {
            r->gl.FramebufferTexture2D(GL_FRAMEBUFFER,
                                       tex->glFormat.stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT,
                                       GL_TEXTURE_2D, tex->texture, 0);
            hasDepth = true;
            hasStencil = tex->glFormat.stencil;
            if (!size.isValid())
                size = tex->pixelSize();
        }
    }
    if (ok) {
        if (drawBuffers.empty()) {
            const GLenum none = GL_NONE;
            r->gl.DrawBuffers(1, &none);
            r->gl.ReadBuffer(GL_NONE);
        } else {
            r->gl.DrawBuffers(glSize(qsizetype(drawBuffers.size())), drawBuffers.data());
        }
        if (r->gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            qWarning("QRhiTextureRenderTarget: the OpenGL framebuffer is not complete");
            ok = false;
        }
    }
    colorCount = static_cast<int>(drawBuffers.size());
    r->gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok)
        destroy();
    return ok;
}

void GlesGraphicsPipeline::destroy() {
    if (!program)
        return;
    if (m_rhiImpl && gl(m_rhiImpl)->ensureContext())
        gl(m_rhiImpl)->gl.DeleteProgram(program);
    program = 0;
}

bool GlesGraphicsPipeline::create() {
    destroy();
    if (shaderStageCount() == 0 || !shaderResourceBindings() || !renderPassDescriptor()) {
        qWarning("QRhiGraphicsPipeline: shader stages, bindings and a render pass descriptor are needed");
        return false;
    }
    GlesRhi *r = gl(m_rhiImpl);
    if (!r->ensureContext())
        return false;
    std::vector<ShaderBinding> bindings;
    std::vector<GLuint> shaders;
    bool ok = true;
    bool haveVertex = false, haveFragment = false;
    for (qsizetype i = 0; i < shaderStageCount(); ++i) {
        const QRhiShaderStage *stage = shaderStageAt(i);
        GLenum type = 0;
        if (stage->type() == QRhiShaderStage::Vertex) {
            type = GL_VERTEX_SHADER;
            haveVertex = true;
        } else if (stage->type() == QRhiShaderStage::Fragment) {
            type = GL_FRAGMENT_SHADER;
            haveFragment = true;
        } else {
            qWarning("QRhiGraphicsPipeline: the OpenGLES2 backend has vertex and fragment shaders only");
            ok = false;
            break;
        }
        const QByteArray source = r->pickShaderSource(stage->shader());
        if (source.isEmpty()) {
            qWarning("QRhiGraphicsPipeline: a shader has no GLSL for %s %d.%d", r->es ? "OpenGL ES" : "OpenGL",
                     r->glVersion / 10, r->glVersion % 10);
            ok = false;
            break;
        }
        const GLuint shader = r->compileShader(type, QtPrivate::RhiGles2::stripBindings(source, &bindings));
        if (!shader) {
            ok = false;
            break;
        }
        shaders.push_back(shader);
    }
    if (ok && (!haveVertex || !haveFragment)) {
        qWarning("QRhiGraphicsPipeline: a vertex and a fragment shader are needed");
        ok = false;
    }
    if (ok) {
        program = r->gl.CreateProgram();
        for (GLuint shader : shaders)
            r->gl.AttachShader(program, shader);
        r->gl.LinkProgram(program);
        GLint linked = 0;
        r->gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
            GLint logLength = 0;
            r->gl.GetProgramiv(program, GL_INFO_LOG_LENGTH, &logLength);
            QByteArray log(std::max(1, int(logLength)), '\0');
            r->gl.GetProgramInfoLog(program, glSize(log.size()), nullptr, log.data());
            qWarning("QRhiGraphicsPipeline: the program does not link: %s", log.constData());
            ok = false;
        }
    }
    for (GLuint shader : shaders)
        r->gl.DeleteShader(shader);
    if (!ok) {
        destroy();
        return false;
    }
    // The binding points: a uniform block is bound to the uniform buffer binding of the same number, and a sampler
    // reads the texture unit of the same number.
    r->gl.UseProgram(program);
    for (const ShaderBinding &b : bindings) {
        if (b.block) {
            const GLuint index = r->gl.GetUniformBlockIndex(program, b.name.constData());
            if (index != GL_INVALID_INDEX)
                r->gl.UniformBlockBinding(program, index, glUint(b.binding));
        } else {
            const GLint location = r->gl.GetUniformLocation(program, b.name.constData());
            if (location >= 0)
                r->gl.Uniform1i(location, b.binding);
        }
    }
    r->gl.UseProgram(0);
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// The command buffer: the commands run as they are recorded.

void GlesCommandBuffer::runUpdates(QRhiResourceUpdateBatch *batch) {
    if (!batch)
        return;
    m_rhiImpl->executeUpdates(this, batch);
    m_rhiImpl->releaseBatch(batch);
}

void GlesCommandBuffer::resourceUpdate(QRhiResourceUpdateBatch *resourceUpdates) {
    if (passTarget)
        qWarning("QRhiCommandBuffer::resourceUpdate: inside a pass");
    runUpdates(resourceUpdates);
}

void GlesCommandBuffer::beginPass(QRhiRenderTarget *rt, const QColor &colorClearValue,
                                  const QRhiDepthStencilClearValue &depthStencilClearValue,
                                  QRhiResourceUpdateBatch *resourceUpdates, BeginPassFlags) {
    GlesRhi *r = gles();
    if (!r->inFrame || passTarget) {
        qWarning("QRhiCommandBuffer::beginPass: not in a frame, or a pass is already in progress");
        return;
    }
    runUpdates(resourceUpdates);
    if (!rt) {
        qWarning("QRhiCommandBuffer::beginPass: no render target");
        return;
    }
    bool clearColor = true, clearDepthStencil = true, depth = true, stencil = true;
    if (rt->resourceType() == QRhiResource::TextureRenderTarget) {
        auto *target = static_cast<GlesTextureRenderTarget *>(rt);
        if (!target->framebuffer) {
            qWarning("QRhiCommandBuffer::beginPass: the render target was not created");
            return;
        }
        clearColor =
            target->colorCount > 0 && !target->flags().testFlag(QRhiTextureRenderTarget::PreserveColorContents);
        clearDepthStencil = !target->flags().testFlag(QRhiTextureRenderTarget::PreserveDepthStencilContents);
        depth = target->hasDepth;
        stencil = target->hasStencil;
    } else if (rt->resourceType() == QRhiResource::SwapChainRenderTarget) {
        auto *sc = static_cast<GlesSwapChain *>(static_cast<GlesSwapChainRenderTarget *>(rt)->swapChain());
        if (sc != r->frameSwapChain) {
            qWarning("QRhiCommandBuffer::beginPass: the swap chain is not the one of the frame");
            return;
        }
    } else {
        qWarning("QRhiCommandBuffer::beginPass: not a render target");
        return;
    }
    passTarget = rt;
    pipeline = nullptr;
    GlFunctions &f = r->gl;
    f.BindFramebuffer(GL_FRAMEBUFFER, r->framebufferOf(rt));
    const QSize size = rt->pixelSize();
    f.Viewport(0, 0, size.width(), size.height());
    f.Disable(GL_SCISSOR_TEST);
    GLbitfield mask = 0;
    if (clearColor) {
        f.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        f.ClearColor(static_cast<GLfloat>(colorClearValue.redF()), static_cast<GLfloat>(colorClearValue.greenF()),
                     static_cast<GLfloat>(colorClearValue.blueF()), static_cast<GLfloat>(colorClearValue.alphaF()));
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if (clearDepthStencil && depth) {
        f.DepthMask(GL_TRUE);
        if (f.ClearDepthf)
            f.ClearDepthf(depthStencilClearValue.depthClearValue());
        else if (f.ClearDepth)
            f.ClearDepth(double(depthStencilClearValue.depthClearValue()));
        mask |= GL_DEPTH_BUFFER_BIT;
    }
    if (clearDepthStencil && stencil) {
        f.StencilMaskSeparate(GL_FRONT_AND_BACK, 0xFF);
        f.ClearStencil(static_cast<GLint>(depthStencilClearValue.stencilClearValue()));
        mask |= GL_STENCIL_BUFFER_BIT;
    }
    if (mask)
        f.Clear(mask);
}

void GlesCommandBuffer::endPass(QRhiResourceUpdateBatch *resourceUpdates) {
    GlesRhi *r = gles();
    if (!passTarget) {
        qWarning("QRhiCommandBuffer::endPass: no pass is in progress");
        runUpdates(resourceUpdates);
        return;
    }
    // Multisample color attachments are resolved into their resolve textures.
    if (passTarget->resourceType() == QRhiResource::TextureRenderTarget) {
        auto *target = static_cast<GlesTextureRenderTarget *>(passTarget);
        const QRhiTextureRenderTargetDescription desc = target->description();
        for (qsizetype i = 0; i < desc.colorAttachmentCount(); ++i) {
            const QRhiColorAttachment *att = desc.colorAttachmentAt(i);
            auto *resolve = static_cast<GlesTexture *>(att->resolveTexture());
            if (!resolve || !resolve->texture)
                continue;
            const QSize size = target->pixelSize();
            r->gl.BindFramebuffer(GL_READ_FRAMEBUFFER, target->framebuffer);
            r->gl.ReadBuffer(GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i));
            r->gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, r->scratchFramebuffer(1));
            r->gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, resolve->faceTarget(0),
                                       resolve->texture, 0);
            const GLenum attachment0 = GL_COLOR_ATTACHMENT0;
            r->gl.DrawBuffers(1, &attachment0);
            r->gl.BlitFramebuffer(0, 0, size.width(), size.height(), 0, 0, size.width(), size.height(),
                                  GL_COLOR_BUFFER_BIT, GL_NEAREST);
            r->gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        }
    }
    r->gl.BindFramebuffer(GL_FRAMEBUFFER, r->framebufferOf(passTarget));
    passTarget = nullptr;
    pipeline = nullptr;
    runUpdates(resourceUpdates);
}

void GlesCommandBuffer::setGraphicsPipeline(QRhiGraphicsPipeline *ps) {
    if (!passTarget) {
        qWarning("QRhiCommandBuffer::setGraphicsPipeline: not in a pass");
        return;
    }
    auto *p = static_cast<GlesGraphicsPipeline *>(ps);
    if (!p || !p->program) {
        qWarning("QRhiCommandBuffer::setGraphicsPipeline: the pipeline was not created");
        pipeline = nullptr;
        return;
    }
    pipeline = p;
    GlFunctions &f = gles()->gl;
    f.UseProgram(p->program);
    if (p->cullMode() == QRhiGraphicsPipeline::None) {
        f.Disable(GL_CULL_FACE);
    } else {
        f.Enable(GL_CULL_FACE);
        f.CullFace(p->cullMode() == QRhiGraphicsPipeline::Front ? GL_FRONT : GL_BACK);
    }
    f.FrontFace(p->frontFace() == QRhiGraphicsPipeline::CCW ? GL_CCW : GL_CW);
    // OpenGL ES 3.0 has one blend state for all color attachments: the first one's.
    const QRhiGraphicsPipeline::TargetBlend blend =
        p->targetBlendCount() > 0 ? *p->targetBlendAt(0) : QRhiGraphicsPipeline::TargetBlend();
    if (blend.enable) {
        f.Enable(GL_BLEND);
        f.BlendFuncSeparate(blendFactor(blend.srcColor), blendFactor(blend.dstColor), blendFactor(blend.srcAlpha),
                            blendFactor(blend.dstAlpha));
        f.BlendEquationSeparate(blendOp(blend.opColor), blendOp(blend.opAlpha));
    } else {
        f.Disable(GL_BLEND);
    }
    f.ColorMask(blend.colorWrite.testFlag(QRhiGraphicsPipeline::R) ? GL_TRUE : GL_FALSE,
                blend.colorWrite.testFlag(QRhiGraphicsPipeline::G) ? GL_TRUE : GL_FALSE,
                blend.colorWrite.testFlag(QRhiGraphicsPipeline::B) ? GL_TRUE : GL_FALSE,
                blend.colorWrite.testFlag(QRhiGraphicsPipeline::A) ? GL_TRUE : GL_FALSE);
    if (p->hasDepthTest()) {
        f.Enable(GL_DEPTH_TEST);
        f.DepthFunc(compareFunc(p->depthOp()));
    } else {
        f.Disable(GL_DEPTH_TEST);
    }
    f.DepthMask(p->hasDepthWrite() ? GL_TRUE : GL_FALSE);
    if (p->hasStencilTest()) {
        f.Enable(GL_STENCIL_TEST);
        const QRhiGraphicsPipeline::StencilOpState front = p->stencilFront(), back = p->stencilBack();
        f.StencilOpSeparate(GL_FRONT, stencilOp(front.failOp), stencilOp(front.depthFailOp), stencilOp(front.passOp));
        f.StencilOpSeparate(GL_BACK, stencilOp(back.failOp), stencilOp(back.depthFailOp), stencilOp(back.passOp));
        f.StencilMaskSeparate(GL_FRONT_AND_BACK, p->stencilWriteMask());
        applyStencil();
    } else {
        f.Disable(GL_STENCIL_TEST);
    }
    if (p->flags().testFlag(QRhiGraphicsPipeline::UsesScissor))
        f.Enable(GL_SCISSOR_TEST);
    else
        f.Disable(GL_SCISSOR_TEST);
    if (f.PolygonMode && !gles()->es)
        f.PolygonMode(GL_FRONT_AND_BACK, p->polygonMode() == QRhiGraphicsPipeline::Line ? GL_LINE : GL_FILL);
    if (p->topology() == QRhiGraphicsPipeline::Lines || p->topology() == QRhiGraphicsPipeline::LineStrip)
        f.LineWidth(gles()->wideLines ? p->lineWidth() : 1.0f);
}

void GlesCommandBuffer::applyStencil() {
    if (!pipeline || !pipeline->hasStencilTest())
        return;
    GlFunctions &f = gles()->gl;
    const GLint ref = static_cast<GLint>(stencilRef);
    f.StencilFuncSeparate(GL_FRONT, compareFunc(pipeline->stencilFront().compareOp), ref, pipeline->stencilReadMask());
    f.StencilFuncSeparate(GL_BACK, compareFunc(pipeline->stencilBack().compareOp), ref, pipeline->stencilReadMask());
}

void GlesCommandBuffer::setShaderResources(QRhiShaderResourceBindings *srb, int dynamicOffsetCount,
                                           const std::pair<int, quint32> *dynamicOffsets) {
    if (!pipeline) {
        qWarning("QRhiCommandBuffer::setShaderResources: no pipeline is set");
        return;
    }
    if (!srb)
        srb = pipeline->shaderResourceBindings();
    else if (!srb->isLayoutCompatible(pipeline->shaderResourceBindings()))
        qWarning("QRhiCommandBuffer::setShaderResources: the bindings do not match the pipeline");
    GlFunctions &f = gles()->gl;
    for (qsizetype i = 0; i < srb->bindingCount(); ++i) {
        const QRhiShaderResourceBinding *b = srb->bindingAt(i);
        if (b->type() == QRhiShaderResourceBinding::UniformBuffer) {
            auto *buf = static_cast<GlesBuffer *>(b->buffer());
            quint32 offset = b->bufferOffset();
            for (int d = 0; d < dynamicOffsetCount; ++d) {
                if (dynamicOffsets[d].first == b->binding())
                    offset = dynamicOffsets[d].second;
            }
            const quint32 size = b->bufferSize() ? b->bufferSize() : buf->size() - offset;
            f.BindBufferRange(GL_UNIFORM_BUFFER, glUint(b->binding()), buf->buffer, GLintptr(offset), GLsizeiptr(size));
        } else if (b->type() == QRhiShaderResourceBinding::SampledTexture) {
            auto *tex = static_cast<GlesTexture *>(b->texture());
            auto *sampler = static_cast<GlesSampler *>(b->sampler());
            f.ActiveTexture(GL_TEXTURE0 + glUint(b->binding()));
            f.BindTexture(tex->target, tex->texture);
            f.BindSampler(glUint(b->binding()), sampler->sampler);
        }
    }
    f.ActiveTexture(GL_TEXTURE0);
}

void GlesCommandBuffer::setVertexInput(int startBinding, int bindingCount, const VertexInput *bindings,
                                       QRhiBuffer *indexBuf, quint32 indexOffset, IndexFormat indexFormat) {
    if (startBinding < 0 || bindingCount < 0)
        return;
    const std::size_t end = static_cast<std::size_t>(startBinding) + static_cast<std::size_t>(bindingCount);
    if (vertexInputs.size() < end)
        vertexInputs.resize(end, VertexInput(nullptr, 0));
    for (int i = 0; i < bindingCount; ++i)
        vertexInputs[static_cast<std::size_t>(startBinding) + static_cast<std::size_t>(i)] = bindings[i];
    if (indexBuf) {
        indexBuffer = indexBuf;
        indexBufferOffset = indexOffset;
        indexBufferFormat = indexFormat;
    }
}

// Points the vertex attributes of the pipeline at the vertex buffers.
bool GlesCommandBuffer::prepareDraw() {
    if (!passTarget || !pipeline) {
        qWarning("QRhiCommandBuffer::draw: no pass or no pipeline");
        return false;
    }
    GlesRhi *r = gles();
    GlFunctions &f = r->gl;
    quint32 used = 0;
    const QRhiVertexInputLayout layout = pipeline->vertexInputLayout();
    for (const QRhiVertexInputAttribute &attr : layout.attributes()) {
        const auto binding = static_cast<std::size_t>(attr.binding());
        if (binding >= layout.bindings().size() || binding >= vertexInputs.size() || !vertexInputs[binding].first) {
            qWarning("QRhiCommandBuffer::draw: no vertex buffer for the binding %d", attr.binding());
            return false;
        }
        if (attr.location() < 0 || attr.location() >= r->maxVertexAttributes)
            continue;
        const QRhiVertexInputBinding &in = layout.bindings()[binding];
        const auto *buf = static_cast<const GlesBuffer *>(vertexInputs[binding].first);
        const AttributeFormat fmt = attributeFormat(attr.format());
        const GLuint location = glUint(attr.location());
        f.BindBuffer(GL_ARRAY_BUFFER, buf->buffer);
        const void *offset = bufferOffset(quintptr(vertexInputs[binding].second) + attr.offset());
        if (fmt.integer)
            f.VertexAttribIPointer(location, fmt.size, fmt.type, static_cast<GLsizei>(in.stride()), offset);
        else
            f.VertexAttribPointer(location, fmt.size, fmt.type, fmt.normalized ? GL_TRUE : GL_FALSE,
                                  static_cast<GLsizei>(in.stride()), offset);
        f.VertexAttribDivisor(location, in.classification() == QRhiVertexInputBinding::PerInstance
                                            ? std::max<quint32>(1, in.instanceStepRate())
                                            : 0);
        f.EnableVertexAttribArray(location);
        used |= 1u << location;
    }
    for (GLuint location = 0; location < 32; ++location) {
        if ((enabledAttributes & (1u << location)) && !(used & (1u << location)))
            f.DisableVertexAttribArray(location);
    }
    enabledAttributes = used;
    return true;
}

void GlesCommandBuffer::setViewport(const QRhiViewport &viewport) {
    const std::array<float, 4> v = viewport.viewport();
    GlFunctions &f = gles()->gl;
    const auto px = [](float x) { return static_cast<GLint>(std::lround(x)); };
    f.Viewport(px(v[0]), px(v[1]), px(v[2]), px(v[3]));
    if (f.DepthRangef)
        f.DepthRangef(viewport.minDepth(), viewport.maxDepth());
    else if (f.DepthRange)
        f.DepthRange(double(viewport.minDepth()), double(viewport.maxDepth()));
}

void GlesCommandBuffer::setScissor(const QRhiScissor &scissor) {
    const std::array<int, 4> s = scissor.scissor();
    gles()->gl.Scissor(s[0], s[1], s[2], s[3]);
}

void GlesCommandBuffer::setBlendConstants(const QColor &c) {
    gles()->gl.BlendColor(static_cast<GLfloat>(c.redF()), static_cast<GLfloat>(c.greenF()),
                          static_cast<GLfloat>(c.blueF()), static_cast<GLfloat>(c.alphaF()));
}

void GlesCommandBuffer::setStencilRef(quint32 refValue) {
    stencilRef = refValue;
    applyStencil();
}

void GlesCommandBuffer::draw(quint32 vertexCount, quint32 instanceCount, quint32 firstVertex, quint32 firstInstance) {
    if (!prepareDraw())
        return;
    if (firstInstance != 0)
        qWarning("QRhiCommandBuffer::draw: the OpenGLES2 backend has no first instance; drawing from 0");
    GlFunctions &f = gles()->gl;
    const GLenum mode = topology(pipeline->topology());
    if (instanceCount > 1)
        f.DrawArraysInstanced(mode, static_cast<GLint>(firstVertex), static_cast<GLsizei>(vertexCount),
                              static_cast<GLsizei>(instanceCount));
    else
        f.DrawArrays(mode, static_cast<GLint>(firstVertex), static_cast<GLsizei>(vertexCount));
}

void GlesCommandBuffer::drawIndexed(quint32 indexCount, quint32 instanceCount, quint32 firstIndex, qint32 vertexOffset,
                                    quint32 firstInstance) {
    if (!prepareDraw())
        return;
    if (!indexBuffer) {
        qWarning("QRhiCommandBuffer::drawIndexed: no index buffer");
        return;
    }
    if (firstInstance != 0)
        qWarning("QRhiCommandBuffer::drawIndexed: the OpenGLES2 backend has no first instance; drawing from 0");
    GlFunctions &f = gles()->gl;
    const GLenum mode = topology(pipeline->topology());
    const GLenum type = indexBufferFormat == IndexUInt16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
    const quintptr indexSize = indexBufferFormat == IndexUInt16 ? 2 : 4;
    f.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, static_cast<GlesBuffer *>(indexBuffer)->buffer);
    const void *offset = bufferOffset(quintptr(indexBufferOffset) + quintptr(firstIndex) * indexSize);
    const auto count = static_cast<GLsizei>(indexCount);
    const auto instances = static_cast<GLsizei>(std::max<quint32>(1, instanceCount));
    if (vertexOffset != 0) {
        if (!f.DrawElementsInstancedBaseVertex) {
            qWarning("QRhiCommandBuffer::drawIndexed: the context has no base vertex");
            return;
        }
        f.DrawElementsInstancedBaseVertex(mode, count, type, offset, instances, vertexOffset);
    } else if (instanceCount > 1) {
        f.DrawElementsInstanced(mode, count, type, offset, instances);
    } else {
        f.DrawElements(mode, count, type, offset);
    }
}

} // namespace

QRhiImplementation *createGles2Rhi(QRhiInitParams *params, QRhiNativeHandles *importDevice) {
    static const QRhiGles2InitParams defaults;
    const auto *p = params ? static_cast<const QRhiGles2InitParams *>(params) : &defaults;
    QOpenGLContext *imported = importDevice ? static_cast<QRhiGles2NativeHandles *>(importDevice)->context : nullptr;
    if (imported && !imported->isValid()) {
        qWarning("QRhi: the imported OpenGL context was not created");
        return nullptr;
    }
    return new GlesRhi(*p, imported);
}

#endif // NT_HAVE_RHI_GLES2

/*!
    Returns a new offscreen surface with the \a format, created, for QRhiGles2InitParams::fallbackSurface. The caller
    owns it, and deletes it after the QRhi.
*/
QOffscreenSurface *QRhiGles2InitParams::newFallbackSurface(const QSurfaceFormat &format) {
    auto *surface = new QOffscreenSurface;
    surface->setFormat(format);
    surface->create();
    return surface;
}
