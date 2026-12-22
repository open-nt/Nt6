// MIT License - see LICENSE
#pragma once

#include <QtGui/qsurfaceformat.h>
#include <rhi/qrhi.h>

class QOffscreenSurface;
class QOpenGLContext;
class QSurface;
class QWindow;

/*!
    \class QRhiGles2InitParams
    \brief The QRhiGles2InitParams struct is the parameters that QRhi::create() takes for the OpenGLES2 backend.

    The backend makes its own QOpenGLContext with \c format, sharing with \c shareContext if set. Between frames it makes
    the context current on \c fallbackSurface, so that resources can be made at any time:

    \code
    QRhiGles2InitParams params;
    params.fallbackSurface = QRhiGles2InitParams::newFallbackSurface();
    params.window = window;
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::OpenGLES2, &params));
    \endcode

    The backend needs OpenGL ES 3.0 or OpenGL 3.3 or later. Its shaders are GLSL (QShader::GlslShader): GLSL ES for an
    OpenGL ES context and desktop GLSL for OpenGL, where a GLSL ES 3.00 source also runs, as GLSL 3.30. The
    \c{layout(binding = N)} qualifiers of uniform blocks and samplers are taken out of the source and applied after
    linking: binding \c N is the uniform buffer binding point \c N and the texture unit \c N. Readbacks keep the rows
    in OpenGL's order, from the bottom, as QRhi::isYUpInFramebuffer() says.

    \differences
    When \c fallbackSurface is \c nullptr the backend makes and owns a QOffscreenSurface itself; Qt requires one.
    Shaders are not translated from SPIR-V: a QShader needs a GLSL variant. OpenGL ES 2.0, compute, storage buffers,
    images, multisample textures, 1D textures, separate texture and sampler bindings, per-target blending and a first
    instance other than 0 are not supported. Commands run as they are recorded rather than at the end of the frame.
    \enddifferences

    \sa QRhi, QRhiGles2NativeHandles
*/
struct QRhiGles2InitParams : public QRhiInitParams {
    /*! The format of the context; QSurfaceFormat::defaultFormat() unless set. */
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    /*! The surface that the context is made current on outside of the frames of a swap chain. */
    QSurface *fallbackSurface = nullptr;
    /*! A window that the QRhi will draw to, if known; used as the surface when there is no fallback surface. */
    QWindow *window = nullptr;
    /*! A context to share textures and buffers with, or \c nullptr. */
    QOpenGLContext *shareContext = nullptr;

    static QOffscreenSurface *newFallbackSurface(const QSurfaceFormat &format = QSurfaceFormat::defaultFormat());
};

/*!
    \class QRhiGles2NativeHandles
    \brief The QRhiGles2NativeHandles struct holds the OpenGL context that a QRhi uses, or that is imported into it.

    Passed to QRhi::create() as \c importDevice, the context, which must be created already, is used instead of a new
    one, and is not deleted with the QRhi.

    \sa QRhi::nativeHandles()
*/
struct QRhiGles2NativeHandles : public QRhiNativeHandles {
    /*! The context. */
    QOpenGLContext *context = nullptr;
};
