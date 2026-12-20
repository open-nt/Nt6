// MIT License - see LICENSE
#include "qimagecodecs_p.h"

#include <cstring>

namespace NtImageCodecs {

// "RIFF", the size, then "WEBP".
bool probeWebp(const uchar *data, std::size_t size) {
    return size >= 12 && std::memcmp(data, "RIFF", 4) == 0 && std::memcmp(data + 8, "WEBP", 4) == 0;
}

} // namespace NtImageCodecs

#ifdef NT_HAVE_WEBP

// WebP is read and written with libwebp, which is loaded when first needed: programs do not link it, and read and
// write WebP wherever the system has it (libwebp.so.7, and libwebpdemux.so.2 for animations). The headers give the
// types and the versions of the interface.

#include <dlfcn.h>
#include <webp/decode.h>
#include <webp/demux.h>
#include <webp/encode.h>

#include <cstdlib>
#include <mutex>

namespace NtImageCodecs {

namespace {

struct WebpApi {
    bool ok = false;
    bool demux = false;
    int (*getInfo)(const uint8_t *, size_t, int *, int *) = nullptr;
    uint8_t *(*decodeRgba)(const uint8_t *, size_t, int *, int *) = nullptr;
    size_t (*encodeRgba)(const uint8_t *, int, int, int, float, uint8_t **) = nullptr;
    size_t (*encodeLosslessRgba)(const uint8_t *, int, int, int, uint8_t **) = nullptr;
    void (*release)(void *) = nullptr;
    int (*animOptionsInit)(WebPAnimDecoderOptions *, int) = nullptr;
    WebPAnimDecoder *(*animNew)(const WebPData *, const WebPAnimDecoderOptions *, int) = nullptr;
    int (*animInfo)(const WebPAnimDecoder *, WebPAnimInfo *) = nullptr;
    int (*animHasMore)(const WebPAnimDecoder *) = nullptr;
    int (*animNext)(WebPAnimDecoder *, uint8_t **, int *) = nullptr;
    void (*animDelete)(WebPAnimDecoder *) = nullptr;
};

// Opens the first of `names` that loads.
void *openLibrary(std::initializer_list<const char *> names) {
    for (const char *name : names) {
        if (void *handle = dlopen(name, RTLD_NOW | RTLD_LOCAL))
            return handle;
    }
    return nullptr;
}

template <typename F> void resolve(void *handle, const char *name, F *function) {
    *function = reinterpret_cast<F>(dlsym(handle, name)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
}

// libwebp's functions, loaded once.
const WebpApi &api() {
    static WebpApi a;
    static std::once_flag once;
    std::call_once(once, [] {
#ifdef __APPLE__
        void *webp = openLibrary({"libwebp.7.dylib", "libwebp.dylib"});
#else
        void *webp = openLibrary({"libwebp.so.7", "libwebp.so"});
#endif
        if (!webp)
            return;
        resolve(webp, "WebPGetInfo", &a.getInfo);
        resolve(webp, "WebPDecodeRGBA", &a.decodeRgba);
        resolve(webp, "WebPEncodeRGBA", &a.encodeRgba);
        resolve(webp, "WebPEncodeLosslessRGBA", &a.encodeLosslessRgba);
        resolve(webp, "WebPFree", &a.release);
        if (!a.release)
            a.release = std::free; // libwebp before 0.6 allocates with malloc
        a.ok = a.getInfo && a.decodeRgba && a.encodeRgba && a.encodeLosslessRgba;
#ifdef __APPLE__
        void *demux = openLibrary({"libwebpdemux.2.dylib", "libwebpdemux.dylib"});
#else
        void *demux = openLibrary({"libwebpdemux.so.2", "libwebpdemux.so"});
#endif
        if (!demux)
            return;
        resolve(demux, "WebPAnimDecoderOptionsInitInternal", &a.animOptionsInit);
        resolve(demux, "WebPAnimDecoderNewInternal", &a.animNew);
        resolve(demux, "WebPAnimDecoderGetInfo", &a.animInfo);
        resolve(demux, "WebPAnimDecoderHasMoreFrames", &a.animHasMore);
        resolve(demux, "WebPAnimDecoderGetNext", &a.animNext);
        resolve(demux, "WebPAnimDecoderDelete", &a.animDelete);
        a.demux = a.animOptionsInit && a.animNew && a.animInfo && a.animHasMore && a.animNext && a.animDelete;
    });
    return a;
}

// The image of `width` x `height` RGBA pixels at `rgba`: Format_RGB32 if every pixel is opaque, else Format_ARGB32.
QImage fromRgba(const uint8_t *rgba, int width, int height) {
    bool opaque = true;
    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    for (std::size_t i = 0; i < count && opaque; ++i)
        opaque = rgba[i * 4 + 3] == 0xff;
    QImage image(width, height, opaque ? QImage::Format_RGB32 : QImage::Format_ARGB32);
    if (image.isNull())
        return image;
    for (int y = 0; y < height; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        const uint8_t *src = rgba + static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4;
        for (int x = 0; x < width; ++x, src += 4)
            line[x] = qRgba(src[0], src[1], src[2], src[3]);
    }
    return image;
}

} // namespace

// Whether libwebp could be loaded.
bool canReadWebp() { return api().ok; }

// Reads a still WebP image, or the first frame of an animated one.
QImage readWebp(const uchar *data, std::size_t size) {
    const WebpApi &a = api();
    if (!a.ok || !probeWebp(data, size))
        return QImage();
    int width = 0;
    int height = 0;
    if (!a.getInfo(data, size, &width, &height) || !sizeAllowed(width, height))
        return QImage();
    if (uint8_t *rgba = a.decodeRgba(data, size, &width, &height)) {
        QImage image = fromRgba(rgba, width, height);
        a.release(rgba);
        return image;
    }
    // WebPDecode does not read animations.
    QList<Frame> frames;
    int loopCount = 0;
    return readWebpFrames(data, size, &frames, &loopCount) ? frames.constFirst().image : QImage();
}

// Reads every frame of a WebP file, composited on its canvas as libwebp's animation decoder does.
bool readWebpFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount) {
    const WebpApi &a = api();
    frames->clear();
    *loopCount = 0;
    if (!a.ok || !probeWebp(data, size))
        return false;
    if (!a.demux) {
        // One image, at least.
        const QImage image = readWebp(data, size);
        if (image.isNull())
            return false;
        frames->append(Frame{image, 0});
        return true;
    }
    WebPAnimDecoderOptions options;
    if (!a.animOptionsInit(&options, WEBP_DEMUX_ABI_VERSION))
        return false;
    options.color_mode = MODE_RGBA;
    options.use_threads = 0;
    const WebPData webpData{data, size};
    WebPAnimDecoder *decoder = a.animNew(&webpData, &options, WEBP_DEMUX_ABI_VERSION);
    if (!decoder)
        return false;
    WebPAnimInfo info;
    bool ok = a.animInfo(decoder, &info) && sizeAllowed(info.canvas_width, info.canvas_height);
    int previous = 0;
    while (ok && a.animHasMore(decoder)) {
        uint8_t *rgba = nullptr;
        int timestamp = 0;
        if (!a.animNext(decoder, &rgba, &timestamp)) {
            ok = false;
            break;
        }
        // The decoder owns the buffer, which holds the whole canvas.
        frames->append(Frame{fromRgba(rgba, static_cast<int>(info.canvas_width), static_cast<int>(info.canvas_height)),
                             timestamp - previous});
        previous = timestamp;
    }
    a.animDelete(decoder);
    if (!ok || frames->isEmpty()) {
        frames->clear();
        return false;
    }
    // WebP counts 0 as forever; one frame is a still image.
    *loopCount = frames->size() == 1 ? 0 : (info.loop_count == 0 ? -1 : static_cast<int>(info.loop_count));
    return true;
}

// Writes a still WebP image: lossless at quality 100, else lossy at `quality` (75 by default).
bool writeWebp(const QImage &image, QByteArray *out, int quality) {
    const WebpApi &a = api();
    if (!a.ok)
        return false;
    const int width = image.width();
    const int height = image.height();
    QByteArray rgba(static_cast<qsizetype>(width) * height * 4, Qt::Uninitialized);
    auto *dst = reinterpret_cast<uint8_t *>(rgba.data());
    for (int y = 0; y < height; ++y) {
        const QImage::Format format = image.format();
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < width; ++x, dst += 4) {
            QRgb px = line[x];
            if (format == QImage::Format_ARGB32_Premultiplied)
                px = qUnpremultiply(px);
            else if (format == QImage::Format_RGB32)
                px |= 0xff000000u;
            dst[0] = static_cast<uint8_t>(qRed(px));
            dst[1] = static_cast<uint8_t>(qGreen(px));
            dst[2] = static_cast<uint8_t>(qBlue(px));
            dst[3] = static_cast<uint8_t>(qAlpha(px));
        }
    }
    const auto *src = reinterpret_cast<const uint8_t *>(rgba.constData());
    uint8_t *encoded = nullptr;
    const size_t bytes = quality >= 100
                             ? a.encodeLosslessRgba(src, width, height, width * 4, &encoded)
                             : a.encodeRgba(src, width, height, width * 4,
                                            static_cast<float>(quality < 0 ? 75 : quality), &encoded);
    if (bytes == 0 || !encoded) {
        if (encoded)
            a.release(encoded);
        return false;
    }
    out->append(reinterpret_cast<const char *>(encoded), static_cast<qsizetype>(bytes));
    a.release(encoded);
    return true;
}

} // namespace NtImageCodecs

#else // NT_HAVE_WEBP

namespace NtImageCodecs {

bool canReadWebp() { return false; }
QImage readWebp(const uchar *, std::size_t) { return QImage(); }
bool readWebpFrames(const uchar *, std::size_t, QList<Frame> *frames, int *loopCount) {
    frames->clear();
    *loopCount = 0;
    return false;
}
bool writeWebp(const QImage &, QByteArray *, int) { return false; }

} // namespace NtImageCodecs

#endif // NT_HAVE_WEBP
