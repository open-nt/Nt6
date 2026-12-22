// MIT License - see LICENSE
//
// Tests for the OpenGLES2 backend of QRhi and for swap chains: what the backend does to the binding qualifiers of GLSL
// (without OpenGL), then, on OpenGL ES and on desktop OpenGL 3.3 core where EGL offers them, a triangle with a vertex
// buffer, a uniform buffer and a sampled texture drawn into a texture and read back, texture uploads, copies and
// readbacks, buffer readbacks, a multisample render buffer resolved into a texture, and a swap chain on a window of the
// offscreen platform that is drawn to, read back and resized. The OpenGL parts are skipped where there is no OpenGL.
#include <QtGui/qguiapplication.h>
#include <QtGui/qoffscreensurface.h>
#include <QtGui/qopenglcontext.h>
#include <QtGui/qwindow.h>
#include <rhi/qrhi.h>
#include <rhi/qrhigles2.h>

#include "qrhigles2_p.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

// Under AddressSanitizer: the OpenGL drivers keep their EGL displays and dispatch tables to the end of the process (see
// test_opengl.cpp).
#if defined(__SANITIZE_ADDRESS__)
extern "C" const char *__asan_default_options();
extern "C" const char *__lsan_default_suppressions();
extern "C" const char *__asan_default_options() { return "fast_unwind_on_malloc=0"; }
extern "C" const char *__lsan_default_suppressions() {
    return "leak:libEGL_mesa\nleak:libgallium\nleak:libGLX_mesa\nleak:libEGL_nvidia\nleak:libnvidia-\n"
           "leak:libGLdispatch\nleak:libdrm\nleak:libdbus-1\nleak:libxcb\nleak:libX11\nleak:libLLVM\n";
}
#endif

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static const char vertexShader[] = R"(#version 300 es
layout(location = 0) in vec2 position;
layout(location = 1) in vec3 color;
out vec3 v_color;
void main() {
    v_color = color;
    gl_Position = vec4(position, 0.0, 1.0);
}
)";

static const char fragmentShader[] = R"(#version 300 es
precision mediump float;
in vec3 v_color;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform Block { vec4 tint; } ub;
layout(binding = 1) uniform mediump sampler2D tex;
void main() {
    fragColor = vec4(v_color, 1.0) * ub.tint * texture(tex, vec2(0.5));
}
)";

static QShader glslShader(const char *source, QShader::Stage stage) {
    QShader shader;
    shader.setStage(stage);
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(300, QShaderVersion::GlslEs)),
                     QShaderCode(QByteArray(source)));
    return shader;
}

static void testStripBindings() {
    using QtPrivate::RhiGles2::ShaderBinding;
    using QtPrivate::RhiGles2::stripBindings;
    std::vector<ShaderBinding> bindings;
    const QByteArray out = stripBindings(fragmentShader, &bindings);
    CHECK(!out.contains("binding"));
    CHECK(out.contains("layout(std140) uniform Block"));
    CHECK(out.contains("uniform mediump sampler2D tex;"));
    CHECK(out.contains("layout(location = 0) out vec4 fragColor;"));
    CHECK(bindings.size() == 2);
    if (bindings.size() == 2) {
        CHECK(bindings[0].name == "Block" && bindings[0].binding == 0 && bindings[0].block);
        CHECK(bindings[1].name == "tex" && bindings[1].binding == 1 && !bindings[1].block);
    }
    // Comments are kept as they are, and other layouts are untouched.
    bindings.clear();
    const QByteArray commented = stripBindings("// layout(binding = 3) uniform sampler2D a;\n"
                                               "/* layout(binding = 4) */ layout ( binding=0x2 , std140 ) uniform B {"
                                               " float x; };\nlayout(location=1) in vec2 p;\n",
                                               &bindings);
    CHECK(commented.contains("// layout(binding = 3) uniform sampler2D a;"));
    CHECK(commented.contains("/* layout(binding = 4) */"));
    CHECK(commented.contains("layout(std140) uniform B {"));
    CHECK(commented.contains("layout(location=1) in vec2 p;"));
    CHECK(bindings.size() == 1 && bindings[0].name == "B" && bindings[0].binding == 2 && bindings[0].block);
}

// A pixel of a readback of RGBA8, with the rows from the bottom as OpenGL has them.
static QColor pixelAt(const QRhiReadbackResult &result, int x, int y) {
    const auto *p = reinterpret_cast<const uchar *>(result.data.constData()) +
                    (static_cast<qsizetype>(y) * result.pixelSize.width() + x) * 4;
    return QColor(p[0], p[1], p[2], p[3]);
}

// The pipeline, buffers and texture of the triangle, for a render pass descriptor.
struct Triangle {
    QRhiBuffer *vbuf = nullptr;
    QRhiBuffer *ubuf = nullptr;
    QRhiTexture *tex = nullptr;
    QRhiSampler *sampler = nullptr;
    QRhiShaderResourceBindings *srb = nullptr;
    QRhiGraphicsPipeline *pipeline = nullptr;

    bool create(QRhi *rhi, QRhiRenderPassDescriptor *pass, QRhiResourceUpdateBatch *updates) {
        // x, y, r, g, b: a triangle in the middle of the target, green
        static const float vertices[] = {-0.5f, -0.5f, 0, 1, 0, 0.5f, -0.5f, 0, 1, 0, 0.0f, 0.5f, 0, 1, 0};
        vbuf = rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof(vertices));
        ubuf = rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 16);
        tex = rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1));
        sampler = rhi->newSampler(QRhiSampler::Nearest, QRhiSampler::Nearest, QRhiSampler::None,
                                  QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
        if (!vbuf->create() || !ubuf->create() || !tex->create() || !sampler->create())
            return false;
        srb = rhi->newShaderResourceBindings();
        srb->setBindings(
            {QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::FragmentStage, ubuf),
             QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, tex, sampler)});
        if (!srb->create())
            return false;
        pipeline = rhi->newGraphicsPipeline();
        pipeline->setShaderStages(
            {QRhiShaderStage(QRhiShaderStage::Vertex, glslShader(vertexShader, QShader::VertexStage)),
             QRhiShaderStage(QRhiShaderStage::Fragment, glslShader(fragmentShader, QShader::FragmentStage))});
        QRhiVertexInputLayout layout;
        const std::vector<QRhiVertexInputBinding> inputs(1, QRhiVertexInputBinding(5 * sizeof(float)));
        layout.setBindings(inputs.begin(), inputs.end());
        layout.setAttributes({QRhiVertexInputAttribute(0, 0, QRhiVertexInputAttribute::Float2, 0),
                              QRhiVertexInputAttribute(0, 1, QRhiVertexInputAttribute::Float3, 2 * sizeof(float))});
        pipeline->setVertexInputLayout(layout);
        pipeline->setShaderResourceBindings(srb);
        pipeline->setRenderPassDescriptor(pass);
        if (!pipeline->create())
            return false;
        QImage white(1, 1, QImage::Format_RGBA8888);
        white.fill(QColor(255, 255, 255, 255));
        updates->uploadStaticBuffer(vbuf, vertices);
        updates->uploadTexture(tex, white);
        const float tint[4] = {1.0f, 0.5f, 1.0f, 1.0f};
        updates->updateDynamicBuffer(ubuf, 0, 16, tint);
        return true;
    }

    void record(QRhiCommandBuffer *cb, const QSize &size) const {
        cb->setGraphicsPipeline(pipeline);
        cb->setViewport(QRhiViewport(0, 0, float(size.width()), float(size.height())));
        cb->setShaderResources();
        const QRhiCommandBuffer::VertexInput input(vbuf, 0);
        cb->setVertexInput(0, 1, &input);
        cb->draw(3);
    }

    ~Triangle() {
        delete pipeline;
        delete srb;
        delete sampler;
        delete tex;
        delete ubuf;
        delete vbuf;
    }
};

// Checks a 64 by 64 frame of the triangle on a blue clear color. The rows go up from the bottom.
static void checkTriangle(const QRhiReadbackResult &result, const QColor &background) {
    CHECK(result.pixelSize == QSize(64, 64) && result.data.size() == 64 * 64 * 4);
    if (result.data.size() != 64 * 64 * 4)
        return;
    const QColor inside = pixelAt(result, 20, 20); // low and left, in the wide part of the triangle
    CHECK(inside.red() == 0 && inside.green() >= 126 && inside.green() <= 129 && inside.blue() == 0 &&
          inside.alpha() == 255);
    const QColor apex = pixelAt(result, 32, 44); // near the apex, which points up
    CHECK(apex.green() >= 126 && apex.blue() == 0);
    CHECK(pixelAt(result, 20, 44) == background); // beside the apex
    CHECK(pixelAt(result, 2, 2) == background);
}

static void testDraw(QRhi *rhi) {
    const QSize size(64, 64);
    QRhiTexture *color =
        rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource);
    CHECK(color->create());
    QRhiTextureRenderTarget *target =
        rhi->newTextureRenderTarget(QRhiTextureRenderTargetDescription(QRhiColorAttachment(color)));
    QRhiRenderPassDescriptor *pass = target->newCompatibleRenderPassDescriptor();
    CHECK(pass->create());
    target->setRenderPassDescriptor(pass);
    CHECK(target->create() && target->pixelSize() == size);

    QRhiResourceUpdateBatch *updates = rhi->nextResourceUpdateBatch();
    auto triangle = std::make_unique<Triangle>();
    CHECK(triangle->create(rhi, pass, updates));

    QRhiReadbackResult result;
    bool completed = false;
    result.completed = [&completed] { completed = true; };
    QRhiCommandBuffer *cb = nullptr;
    CHECK(rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
    CHECK(rhi->isRecordingFrame());
    cb->beginPass(target, QColor(0, 0, 255, 255), QRhiDepthStencilClearValue(), updates);
    triangle->record(cb, size);
    QRhiResourceUpdateBatch *readback = rhi->nextResourceUpdateBatch();
    readback->readBackTexture(QRhiReadbackDescription(color), &result);
    cb->endPass(readback);
    CHECK(rhi->endOffscreenFrame() == QRhi::FrameOpSuccess);
    CHECK(!rhi->isRecordingFrame());
    CHECK(completed);
    checkTriangle(result, QColor(0, 0, 255, 255));

    triangle.reset();
    delete target;
    delete pass;
    delete color;
}

static void testTexturesAndBuffers(QRhi *rhi) {
    // An upload of BGRA8, read back with the bytes in the same order, and a copy of a part into another texture.
    QRhiTexture *bgra = rhi->newTexture(QRhiTexture::BGRA8, QSize(4, 4), 1, QRhiTexture::UsedAsTransferSource);
    QRhiTexture *rgba =
        rhi->newTexture(QRhiTexture::RGBA8, QSize(8, 8), 1,
                        QRhiTexture::UsedAsTransferSource | QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips);
    CHECK(bgra->create() && rgba->create());
    QByteArray pixels(4 * 4 * 4, '\0');
    for (int i = 0; i < 16; ++i) {
        pixels[i * 4 + 0] = static_cast<char>(10 + i); // B
        pixels[i * 4 + 1] = static_cast<char>(100);    // G
        pixels[i * 4 + 2] = static_cast<char>(200);    // R
        pixels[i * 4 + 3] = static_cast<char>(255);
    }
    QImage red(8, 8, QImage::Format_RGBA8888);
    red.fill(QColor(255, 0, 0, 255));

    QRhiTextureSubresourceUploadDescription raw(pixels.constData(), quint32(pixels.size()));
    raw.setSourceSize(QSize(4, 4));
    QRhiResourceUpdateBatch *updates = rhi->nextResourceUpdateBatch();
    updates->uploadTexture(bgra, QRhiTextureUploadDescription(QRhiTextureUploadEntry(0, 0, raw)));
    updates->uploadTexture(rgba, red);
    updates->generateMips(rgba);
    QRhiTextureCopyDescription copy;
    copy.setPixelSize(QSize(2, 2));
    copy.setDestinationTopLeft(QPoint(1, 1));
    updates->copyTexture(rgba, bgra, copy); // the formats are stored alike, so the copy keeps the colors' order

    QRhiReadbackResult bgraBack, rgbaBack, mipBack, bufferBack;
    updates->readBackTexture(QRhiReadbackDescription(bgra), &bgraBack);
    updates->readBackTexture(QRhiReadbackDescription(rgba), &rgbaBack);
    QRhiReadbackDescription mip(rgba);
    mip.setLevel(2);
    updates->readBackTexture(mip, &mipBack);

    QRhiBuffer *buffer = rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 64);
    CHECK(buffer->create());
    const quint32 values[4] = {1, 2, 3, 0xdeadbeef};
    updates->updateDynamicBuffer(buffer, 16, sizeof(values), values);
    updates->readBackBuffer(buffer, 16, sizeof(values), &bufferBack);

    QRhiCommandBuffer *cb = nullptr;
    CHECK(rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
    cb->resourceUpdate(updates);
    CHECK(rhi->endOffscreenFrame() == QRhi::FrameOpSuccess);

    CHECK(bgraBack.data == pixels && bgraBack.format == QRhiTexture::BGRA8);
    CHECK(rgbaBack.pixelSize == QSize(8, 8) && rgbaBack.data.size() == 8 * 8 * 4);
    if (rgbaBack.data.size() == 8 * 8 * 4) {
        CHECK(pixelAt(rgbaBack, 0, 0) == QColor(255, 0, 0, 255));
        CHECK(pixelAt(rgbaBack, 1, 1) == QColor(200, 100, 10, 255)); // the first pixel of the BGRA texture
        CHECK(pixelAt(rgbaBack, 2, 2) == QColor(200, 100, 15, 255)); // its pixel (1, 1)
        CHECK(pixelAt(rgbaBack, 3, 3) == QColor(255, 0, 0, 255));
    }
    CHECK(mipBack.pixelSize == QSize(2, 2) && mipBack.data.size() == 2 * 2 * 4);
    if (mipBack.data.size() == 16)
        CHECK(pixelAt(mipBack, 1, 1) == QColor(255, 0, 0, 255));
    CHECK(bufferBack.data.size() == sizeof(values) && std::memcmp(bufferBack.data.constData(), values, 16) == 0);

    delete buffer;
    delete rgba;
    delete bgra;
}

static void testMultisample(QRhi *rhi) {
    const QList<int> counts = rhi->supportedSampleCounts();
    if (!counts.contains(4))
        return;
    const QSize size(16, 16);
    QRhiRenderBuffer *msaa = rhi->newRenderBuffer(QRhiRenderBuffer::Color, size, 4);
    QRhiTexture *resolve =
        rhi->newTexture(QRhiTexture::RGBA8, size, 1, QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource);
    QRhiRenderBuffer *depth = rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 4);
    CHECK(msaa->create() && resolve->create() && depth->create());
    QRhiColorAttachment attachment(msaa);
    attachment.setResolveTexture(resolve);
    QRhiTextureRenderTargetDescription desc(attachment);
    desc.setDepthStencilBuffer(depth);
    QRhiTextureRenderTarget *target = rhi->newTextureRenderTarget(desc);
    QRhiRenderPassDescriptor *pass = target->newCompatibleRenderPassDescriptor();
    target->setRenderPassDescriptor(pass);
    CHECK(target->create() && target->sampleCount() == 4);
    QRhiReadbackResult result;
    QRhiCommandBuffer *cb = nullptr;
    CHECK(rhi->beginOffscreenFrame(&cb) == QRhi::FrameOpSuccess);
    cb->beginPass(target, QColor(10, 20, 30, 255), QRhiDepthStencilClearValue());
    QRhiResourceUpdateBatch *readback = rhi->nextResourceUpdateBatch();
    readback->readBackTexture(QRhiReadbackDescription(resolve), &result);
    cb->endPass(readback);
    CHECK(rhi->endOffscreenFrame() == QRhi::FrameOpSuccess);
    CHECK(result.data.size() == 16 * 16 * 4);
    if (result.data.size() == 16 * 16 * 4)
        CHECK(pixelAt(result, 8, 8) == QColor(10, 20, 30, 255));
    delete target;
    delete pass;
    delete depth;
    delete resolve;
    delete msaa;
}

static void testSwapChain(QRhi *rhi, const QSurfaceFormat &format) {
    QWindow window;
    window.setSurfaceType(QSurface::OpenGLSurface);
    window.setFormat(format);
    window.resize(64, 64);
    window.create();

    QRhiSwapChain *sc = rhi->newSwapChain();
    sc->setWindow(&window);
    sc->setFlags(QRhiSwapChain::UsedAsTransferSource);
    CHECK(sc->isFormatSupported(QRhiSwapChain::SDR) && !sc->isFormatSupported(QRhiSwapChain::HDR10));
    QRhiRenderPassDescriptor *pass = sc->newCompatibleRenderPassDescriptor();
    sc->setRenderPassDescriptor(pass);
    CHECK(sc->createOrResize());
    CHECK(sc->currentPixelSize() == QSize(64, 64) && sc->surfacePixelSize() == QSize(64, 64));

    QRhiResourceUpdateBatch *updates = rhi->nextResourceUpdateBatch();
    auto triangle = std::make_unique<Triangle>();
    CHECK(triangle->create(rhi, pass, updates));

    QRhiReadbackResult result;
    CHECK(rhi->beginFrame(sc) == QRhi::FrameOpSuccess);
    CHECK(rhi->beginFrame(sc) == QRhi::FrameOpError); // one frame at a time
    QRhiCommandBuffer *cb = sc->currentFrameCommandBuffer();
    QRhiRenderTarget *rt = sc->currentFrameRenderTarget();
    CHECK(cb && rt && rt->resourceType() == QRhiResource::SwapChainRenderTarget && rt->pixelSize() == QSize(64, 64));
    CHECK(sc->currentFrameRenderTarget(QRhiSwapChain::LeftBuffer) == rt);
    cb->beginPass(rt, QColor(0, 0, 255, 255), QRhiDepthStencilClearValue(), updates);
    triangle->record(cb, rt->pixelSize());
    QRhiResourceUpdateBatch *readback = rhi->nextResourceUpdateBatch();
    readback->readBackTexture(QRhiReadbackDescription(), &result); // the current buffer of the swap chain
    cb->endPass(readback);
    CHECK(rhi->endFrame(sc) == QRhi::FrameOpSuccess);
    checkTriangle(result, QColor(0, 0, 255, 255));

    // A resized window makes the frame out of date until the swap chain is resized.
    window.resize(80, 40);
    CHECK(rhi->beginFrame(sc) == QRhi::FrameOpSwapChainOutOfDate);
    CHECK(sc->createOrResize() && sc->currentPixelSize() == QSize(80, 40));
    QRhiReadbackResult resized;
    CHECK(rhi->beginFrame(sc) == QRhi::FrameOpSuccess);
    cb = sc->currentFrameCommandBuffer();
    cb->beginPass(sc->currentFrameRenderTarget(), QColor(255, 255, 0, 255), QRhiDepthStencilClearValue());
    readback = rhi->nextResourceUpdateBatch();
    readback->readBackTexture(QRhiReadbackDescription(), &resized);
    cb->endPass(readback);
    CHECK(rhi->endFrame(sc, QRhi::SkipPresent) == QRhi::FrameOpSuccess);
    CHECK(resized.pixelSize == QSize(80, 40) && resized.data.size() == 80 * 40 * 4);
    if (resized.data.size() == 80 * 40 * 4)
        CHECK(pixelAt(resized, 79, 39) == QColor(255, 255, 0, 255));

    // Offscreen frames still work between the frames of the swap chain.
    QRhiCommandBuffer *offscreen = nullptr;
    CHECK(rhi->beginOffscreenFrame(&offscreen) == QRhi::FrameOpSuccess);
    CHECK(rhi->endOffscreenFrame() == QRhi::FrameOpSuccess);

    triangle.reset();
    delete sc;
    delete pass;
}

static void testBackend(const char *name, const QSurfaceFormat &format) {
    QRhiGles2InitParams params;
    params.format = format;
    std::unique_ptr<QOffscreenSurface> fallback(QRhiGles2InitParams::newFallbackSurface(format));
    params.fallbackSurface = fallback.get();
    std::unique_ptr<QRhi> rhi(QRhi::create(QRhi::OpenGLES2, &params));
    if (!rhi) {
        std::printf("rhi gles2 (%s): skipped, no OpenGL context\n", name);
        return;
    }
    std::printf("rhi gles2 (%s): %s\n", name, qPrintable(rhi->driverInfoString()));
    CHECK(rhi->backend() == QRhi::OpenGLES2 && rhi->backendName() == QLatin1String("OpenGL"));
    CHECK(rhi->isYUpInFramebuffer() && rhi->isYUpInNDC() && !rhi->isClipDepthZeroToOne());
    CHECK(rhi->clipSpaceCorrMatrix().isIdentity());
    CHECK(!rhi->isFeatureSupported(QRhi::Compute) && rhi->isFeatureSupported(QRhi::Instancing));
    CHECK(rhi->ubufAlignment() > 0 && rhi->resourceLimit(QRhi::TextureSizeMax) >= 2048);
    const auto *handles = static_cast<const QRhiGles2NativeHandles *>(rhi->nativeHandles());
    CHECK(handles && handles->context && handles->context->isValid());
    testDraw(rhi.get());
    testTexturesAndBuffers(rhi.get());
    testMultisample(rhi.get());
    testSwapChain(rhi.get(), format);
    CHECK(rhi->totalResourceCount() == 0);
    rhi.reset();
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    testStripBindings();

    QSurfaceFormat es;
    es.setRenderableType(QSurfaceFormat::OpenGLES);
    es.setVersion(3, 0);
    testBackend("OpenGL ES", es);
    QSurfaceFormat core;
    core.setRenderableType(QSurfaceFormat::OpenGL);
    core.setVersion(3, 3);
    core.setProfile(QSurfaceFormat::CoreProfile);
    testBackend("OpenGL 3.3 core", core);

    std::printf("rhi gles2: %s\n", g_failures ? "FAILED" : "all checks passed");
    return g_failures ? 1 : 0;
}
