// MIT License - see LICENSE
//
// Overview page about QRhi in Nt for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-rhi.html
    \title Using Nt QRhi
    \ingroup guides
    \brief How to draw and compute on the GPU with QRhi, over Vulkan and OpenGL, offscreen and in a window, and how to
    make shaders for it.

    QRhi is the rendering hardware interface of Nt GUI: buffers, textures, pipelines and render passes that look the same
    on every backend. The application makes resources, records a frame, and reads the result back. The Null backend, which
    keeps the bytes of its buffers and textures and clears render targets, runs the same program without a GPU; the Vulkan
    backend runs it on a Vulkan device, Mesa's lavapipe included, and the OpenGLES2 backend on OpenGL ES 3.0 or OpenGL 3.3
    and later, through a QOpenGLContext.

    \section1 Shaders

    QRhi reads QShader objects. \c ntsb compiles GLSL with \c glslc (from shaderc, in the Vulkan SDK or the \c glslc package)
    and packs the SPIR-V into a \c .nsb file:

    \code
    ntsb -o color.vert.nsb color.vert
    ntsb -o color.frag.nsb color.frag
    \endcode

    \code
    QShader vertex = QShader::fromSerialized(readFile(":/shaders/color.vert.nsb"));
    \endcode

    The OpenGLES2 backend reads GLSL instead of SPIR-V: GLSL ES 3.00 for OpenGL ES, and desktop GLSL, or the same GLSL ES
    3.00 source, for OpenGL. Write the binding points as for Vulkan, with \c{layout(binding = N)} on the uniform blocks
    and the samplers; the backend takes them out of the source, since GLSL ES 3.00 does not have them, and binds block
    \c N to the uniform buffer of binding \c N and the sampler to texture unit \c N:

    \code
    QShader fragment;
    fragment.setStage(QShader::FragmentStage);
    fragment.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(300, QShaderVersion::GlslEs)),
                       QShaderCode(R"(#version 300 es
    precision mediump float;
    in vec3 v_color;
    layout(location = 0) out vec4 fragColor;
    layout(std140, binding = 0) uniform Block { vec4 tint; } ub;
    layout(binding = 1) uniform sampler2D tex;
    void main() { fragColor = vec4(v_color, 1.0) * ub.tint * texture(tex, vec2(0.5)); }
    )"));
    \endcode

    A QShader can hold the SPIR-V and the GLSL of a stage side by side, so the same pipeline runs on both backends.

    \section1 A Frame

    Make a QRhi, a texture to draw into, and a render target with its render pass descriptor. A pipeline is made for the
    render pass descriptor and a set of shader resource bindings; the vertex data goes in a buffer:

    \code
    QVulkanInstance instance;
    instance.create();
    QRhiVulkanInitParams params;
    params.inst = &instance;
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::Vulkan, &params));

    QRhiTexture *color = rhi->newTexture(QRhiTexture::RGBA8, QSize(256, 256), 1,
                                         QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource);
    color->create();
    QRhiTextureRenderTarget *target = rhi->newTextureRenderTarget(QRhiTextureRenderTargetDescription(QRhiColorAttachment(color)));
    QRhiRenderPassDescriptor *pass = target->newCompatibleRenderPassDescriptor();
    pass->create();
    target->setRenderPassDescriptor(pass);
    target->create();

    QRhiCommandBuffer *cb = nullptr;
    rhi->beginOffscreenFrame(&cb);
    cb->beginPass(target, Qt::black, {1.0f, 0}, updates);
    cb->setGraphicsPipeline(pipeline);
    cb->setViewport(QRhiViewport(0, 0, 256, 256));
    cb->setShaderResources();
    const QRhiCommandBuffer::VertexInput input(vertexBuffer, 0);
    cb->setVertexInput(0, 1, &input);
    cb->draw(3);
    cb->endPass(readBack);
    rhi->endOffscreenFrame();
    \endcode

    Uploads, copies and read backs go in a QRhiResourceUpdateBatch that is given to \c beginPass() or \c endPass(). A
    projection matrix made for OpenGL is multiplied with QRhi::clipSpaceCorrMatrix() to work on every backend.

    \section1 Drawing in a Window

    A QRhiSwapChain shows the frames in a QWindow. With the OpenGLES2 backend the window needs the surface type
    QSurface::OpenGLSurface:

    \code
    window->setSurfaceType(QSurface::OpenGLSurface);
    QRhiGles2InitParams params;
    params.fallbackSurface = QRhiGles2InitParams::newFallbackSurface();
    params.window = window;
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::OpenGLES2, &params));

    QRhiSwapChain *sc = rhi->newSwapChain();
    sc->setWindow(window);
    QRhiRenderPassDescriptor *pass = sc->newCompatibleRenderPassDescriptor();
    sc->setRenderPassDescriptor(pass);
    sc->createOrResize();

    // for each frame:
    if (rhi->beginFrame(sc) == QRhi::FrameOpSwapChainOutOfDate) {
        sc->createOrResize(); // the window was resized
        rhi->beginFrame(sc);
    }
    QRhiCommandBuffer *cb = sc->currentFrameCommandBuffer();
    cb->beginPass(sc->currentFrameRenderTarget(), Qt::black, {1.0f, 0});
    // ... the draws ...
    cb->endPass();
    rhi->endFrame(sc);
    \endcode

    \section1 What Nt Has

    The frames are synchronous. The Null, Vulkan and OpenGLES2 backends exist; swap chains work with OpenGLES2 and Null,
    and not yet with Vulkan. OpenGLES2 has no compute, storage buffers or images, multisample textures (use a
    multisample QRhiRenderBuffer with a resolve texture) or per-target blending. Each class lists its differences from
    Qt; see QRhi.
*/
