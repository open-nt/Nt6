// MIT License - see LICENSE
#include "qimagecodecs_p.h"

#ifdef NT_HAVE_JPEG

#include <algorithm>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <jpeglib.h>

namespace NtImageCodecs {

namespace {

// libjpeg reports errors by calling error_exit, which must not return. It jumps back with longjmp, so the
// code between setjmp and the jump holds no object with a destructor.
struct ErrorManager {
    jpeg_error_mgr base;
    std::jmp_buf jump;
};

void onError(j_common_ptr cinfo) { std::longjmp(reinterpret_cast<ErrorManager *>(cinfo->err)->jump, 1); }

void onMessage(j_common_ptr, int) {}

bool decode(const uchar *data, std::size_t size, QImage *result) {
    jpeg_decompress_struct cinfo;
    ErrorManager error;
    cinfo.err = jpeg_std_error(&error.base);
    error.base.error_exit = onError;
    error.base.emit_message = onMessage;
    if (setjmp(error.jump)) { // NOLINT(cert-err52-cpp): libjpeg reports errors this way
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, data, static_cast<unsigned long>(size));
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    const bool cmyk = cinfo.jpeg_color_space == JCS_CMYK || cinfo.jpeg_color_space == JCS_YCCK;
    cinfo.out_color_space = cmyk ? JCS_CMYK : JCS_RGB;
    if (cinfo.image_width == 0 || cinfo.image_height == 0 || cinfo.image_width > 0x7fffffffu ||
        cinfo.image_height > 0x7fffffffu || cinfo.image_width > kMaxPixels / cinfo.image_height) {
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    jpeg_start_decompress(&cinfo);
    const int components = cinfo.output_components;
    *result = QImage(static_cast<int>(cinfo.output_width), static_cast<int>(cinfo.output_height), QImage::Format_RGB32);
    if (result->isNull() || (components != 3 && components != 4)) {
        *result = QImage();
        jpeg_abort_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        return false;
    }
    // Adobe files store CMYK inverted.
    const bool inverted = cinfo.saw_Adobe_marker != 0;
    // The row buffer belongs to libjpeg's memory manager, which frees it with the decompressor.
    JSAMPARRAY buffer = (*cinfo.mem->alloc_sarray)(reinterpret_cast<j_common_ptr>(&cinfo), JPOOL_IMAGE,
                                                   cinfo.output_width * static_cast<JDIMENSION>(components), 1);
    JSAMPROW rowPointer[1] = {buffer[0]};
    while (cinfo.output_scanline < cinfo.output_height) {
        const int y = static_cast<int>(cinfo.output_scanline);
        QRgb *line = reinterpret_cast<QRgb *>(result->scanLine(y));
        jpeg_read_scanlines(&cinfo, rowPointer, 1);
        const uchar *src = buffer[0];
        for (JDIMENSION x = 0; x < cinfo.output_width; ++x) {
            if (components == 3) {
                line[x] = qRgb(src[x * 3], src[x * 3 + 1], src[x * 3 + 2]);
            } else {
                int c = src[x * 4];
                int m = src[x * 4 + 1];
                int ye = src[x * 4 + 2];
                int k = src[x * 4 + 3];
                if (!inverted) {
                    c = 255 - c;
                    m = 255 - m;
                    ye = 255 - ye;
                    k = 255 - k;
                }
                line[x] = qRgb(c * k / 255, m * k / 255, ye * k / 255);
            }
        }
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    return true;
}

bool encode(const QImage &image, int quality, unsigned char **buffer, unsigned long *length) {
    jpeg_compress_struct cinfo;
    ErrorManager error;
    cinfo.err = jpeg_std_error(&error.base);
    error.base.error_exit = onError;
    error.base.emit_message = onMessage;
    if (setjmp(error.jump)) { // NOLINT(cert-err52-cpp): libjpeg reports errors this way
        jpeg_destroy_compress(&cinfo);
        return false;
    }
    jpeg_create_compress(&cinfo);
    jpeg_mem_dest(&cinfo, buffer, length);
    cinfo.image_width = static_cast<JDIMENSION>(image.width());
    cinfo.image_height = static_cast<JDIMENSION>(image.height());
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);
    jpeg_start_compress(&cinfo, TRUE);
    JSAMPARRAY row =
        (*cinfo.mem->alloc_sarray)(reinterpret_cast<j_common_ptr>(&cinfo), JPOOL_IMAGE, cinfo.image_width * 3, 1);
    while (cinfo.next_scanline < cinfo.image_height) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(static_cast<int>(cinfo.next_scanline)));
        for (JDIMENSION x = 0; x < cinfo.image_width; ++x) {
            QRgb px = line[x];
            if (image.format() == QImage::Format_ARGB32_Premultiplied)
                px = qUnpremultiply(px);
            row[0][x * 3] = static_cast<JSAMPLE>(qRed(px));
            row[0][x * 3 + 1] = static_cast<JSAMPLE>(qGreen(px));
            row[0][x * 3 + 2] = static_cast<JSAMPLE>(qBlue(px));
        }
        jpeg_write_scanlines(&cinfo, row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    return true;
}

} // namespace

QImage readJpeg(const uchar *data, std::size_t size) {
    QImage image;
    if (!decode(data, size, &image))
        return QImage();
    return image;
}

bool writeJpeg(const QImage &image, QByteArray *out, int quality) {
    if (image.isNull())
        return false;
    unsigned char *buffer = nullptr;
    unsigned long length = 0;
    const bool ok = encode(image, quality < 0 ? 75 : std::min(quality, 100), &buffer, &length);
    if (ok)
        *out = QByteArray(reinterpret_cast<const char *>(buffer), static_cast<qsizetype>(length));
    std::free(buffer);
    return ok;
}

bool canReadJpeg() { return true; }

} // namespace NtImageCodecs

#elif defined(__ANDROID__) // NT_HAVE_JPEG

// Android has no libjpeg for applications, but its NDK image decoder (AImageDecoder, in libjnigraphics, from
// Android 11) reads JPEG. It is looked up when first needed, so Nt still starts on older versions, without JPEG.
// The declarations below are the NDK's documented C interface (<android/imagedecoder.h>), declared here because
// that header hides the functions when the minimum API level is below 30.

#include <cstdint>
#include <dlfcn.h>

namespace NtImageCodecs {

namespace {

struct AndroidDecoder;
struct AndroidHeaderInfo;

struct ImageDecoderApi {
    int (*createFromBuffer)(const void *, std::size_t, AndroidDecoder **) = nullptr;
    const AndroidHeaderInfo *(*headerInfo)(const AndroidDecoder *) = nullptr;
    std::int32_t (*width)(const AndroidHeaderInfo *) = nullptr;
    std::int32_t (*height)(const AndroidHeaderInfo *) = nullptr;
    int (*setFormat)(AndroidDecoder *, std::int32_t) = nullptr;
    std::size_t (*minimumStride)(AndroidDecoder *) = nullptr;
    int (*decodeImage)(AndroidDecoder *, void *, std::size_t, std::size_t) = nullptr;
    void (*destroy)(AndroidDecoder *) = nullptr;
    bool ok = false;
};

constexpr int kDecoderSuccess = 0;    // ANDROID_IMAGE_DECODER_SUCCESS
constexpr std::int32_t kRgba8888 = 1; // ANDROID_BITMAP_FORMAT_RGBA_8888

template <typename T> bool resolve(void *library, const char *name, T *out) {
    *out = reinterpret_cast<T>(dlsym(library, name));
    return *out != nullptr;
}

const ImageDecoderApi &api() {
    static const ImageDecoderApi loaded = [] {
        ImageDecoderApi a;
        void *library = dlopen("libjnigraphics.so", RTLD_NOW | RTLD_LOCAL);
        if (!library)
            return a;
        a.ok = resolve(library, "AImageDecoder_createFromBuffer", &a.createFromBuffer) &&
               resolve(library, "AImageDecoder_getHeaderInfo", &a.headerInfo) &&
               resolve(library, "AImageDecoderHeaderInfo_getWidth", &a.width) &&
               resolve(library, "AImageDecoderHeaderInfo_getHeight", &a.height) &&
               resolve(library, "AImageDecoder_setAndroidBitmapFormat", &a.setFormat) &&
               resolve(library, "AImageDecoder_getMinimumStride", &a.minimumStride) &&
               resolve(library, "AImageDecoder_decodeImage", &a.decodeImage) &&
               resolve(library, "AImageDecoder_delete", &a.destroy);
        return a; // the library stays loaded for the life of the process
    }();
    return loaded;
}

} // namespace

QImage readJpeg(const uchar *data, std::size_t size) {
    const ImageDecoderApi &a = api();
    AndroidDecoder *decoder = nullptr;
    if (!a.ok || a.createFromBuffer(data, size, &decoder) != kDecoderSuccess || !decoder)
        return QImage();
    QImage result;
    const AndroidHeaderInfo *info = a.headerInfo(decoder);
    const std::int32_t w = info ? a.width(info) : 0;
    const std::int32_t h = info ? a.height(info) : 0;
    if (w > 0 && h > 0 && static_cast<std::size_t>(w) <= kMaxPixels / static_cast<std::size_t>(h) &&
        a.setFormat(decoder, kRgba8888) == kDecoderSuccess) {
        const std::size_t stride = a.minimumStride(decoder);
        QByteArray pixels(static_cast<int>(stride * static_cast<std::size_t>(h)), Qt::Uninitialized);
        if (a.decodeImage(decoder, pixels.data(), stride, static_cast<std::size_t>(pixels.size())) == kDecoderSuccess) {
            // RGBA bytes to 0xffRRGGBB; a JPEG is opaque.
            result = QImage(w, h, QImage::Format_RGB32);
            for (int y = 0; y < h && !result.isNull(); ++y) {
                const auto *src =
                    reinterpret_cast<const uchar *>(pixels.constData()) + static_cast<std::size_t>(y) * stride;
                QRgb *line = reinterpret_cast<QRgb *>(result.scanLine(y));
                for (int x = 0; x < w; ++x)
                    line[x] = qRgb(src[x * 4], src[x * 4 + 1], src[x * 4 + 2]);
            }
        }
    }
    a.destroy(decoder);
    return result;
}

bool writeJpeg(const QImage &, QByteArray *, int) { return false; }

bool canReadJpeg() { return api().ok; }

} // namespace NtImageCodecs

#elif !defined(NT_HAVE_WIC_JPEG) // Windows without libjpeg uses WIC: qimagejpeg_wic.cpp

namespace NtImageCodecs {

QImage readJpeg(const uchar *, std::size_t) { return QImage(); }
bool writeJpeg(const QImage &, QByteArray *, int) { return false; }
bool canReadJpeg() { return false; }

} // namespace NtImageCodecs

#endif
