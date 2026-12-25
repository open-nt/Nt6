// MIT License - see LICENSE
#include "qimagecodecs_p.h"

// JPEG on Windows, where there is no libjpeg to link: the Windows Imaging Component (WIC), which is part of every
// supported version of Windows, decodes and encodes. A build that does have libjpeg uses that (qimagejpeg.cpp).
#if defined(NT_HAVE_WIC_JPEG) && !defined(NT_HAVE_JPEG)

#include <windows.h>

#include <objbase.h>
#include <ocidl.h>
#include <wincodec.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace NtImageCodecs {

namespace {

// WIC is reached through COM, which each thread that uses it must have started. Any thread may load an image, so COM
// is started here for the length of one call, and stopped again only if this call is what started it: a thread that
// already runs COM in the other threading model (RPC_E_CHANGED_MODE) keeps its own, which WIC works in as well.
class ComSession {
public:
    ComSession() {
        const HRESULT hr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        m_started = SUCCEEDED(hr); // S_FALSE too: it counts and must be balanced
        m_usable = m_started || hr == RPC_E_CHANGED_MODE;
    }
    ~ComSession() {
        if (m_started)
            ::CoUninitialize();
    }
    ComSession(const ComSession &) = delete;
    ComSession &operator=(const ComSession &) = delete;
    bool usable() const { return m_usable; }

private:
    bool m_started = false;
    bool m_usable = false;
};

// Releases a COM interface when it goes out of scope. Declared after the ComSession, so released before COM stops.
template <typename T> class Ref {
public:
    Ref() = default;
    ~Ref() {
        if (m_p)
            m_p->Release();
    }
    Ref(const Ref &) = delete;
    Ref &operator=(const Ref &) = delete;
    T **out() { return &m_p; }
    T *get() const { return m_p; }
    T *operator->() const { return m_p; }
    explicit operator bool() const { return m_p != nullptr; }

private:
    T *m_p = nullptr;
};

bool createFactory(Ref<IWICImagingFactory> *factory) {
    return SUCCEEDED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                        reinterpret_cast<void **>(factory->out())));
}

QImage decode(const uchar *data, std::size_t size) {
    if (size == 0 || size > 0xffffffffu)
        return QImage();
    Ref<IWICImagingFactory> factory;
    if (!createFactory(&factory))
        return QImage();
    Ref<IWICStream> stream;
    if (FAILED(factory->CreateStream(stream.out())) ||
        FAILED(stream->InitializeFromMemory(const_cast<BYTE *>(data), static_cast<DWORD>(size))))
        return QImage();
    // The JPEG decoder by name, not whichever codec claims the data: only JPEG is promised here.
    Ref<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoder(GUID_ContainerFormatJpeg, nullptr, decoder.out())) ||
        FAILED(decoder->Initialize(stream.get(), WICDecodeMetadataCacheOnDemand)))
        return QImage();
    Ref<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.out())))
        return QImage();
    UINT w = 0;
    UINT h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 0x7fffffffu || h > 0x7fffffffu || w > kMaxPixels / h)
        return QImage();
    // Gray, YCbCr and CMYK files all come out as blue, green, red and a byte to spare: the layout of Format_RGB32.
    Ref<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(converter.out())) ||
        FAILED(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)))
        return QImage();
    QImage image(static_cast<int>(w), static_cast<int>(h), QImage::Format_RGB32);
    if (image.isNull())
        return QImage();
    const auto stride = static_cast<UINT>(image.bytesPerLine());
    // Row by row: the size of the whole buffer need not fit the 32 bits that CopyPixels() takes.
    for (UINT y = 0; y < h; ++y) {
        const WICRect row = {0, static_cast<INT>(y), static_cast<INT>(w), 1};
        uchar *line = image.scanLine(static_cast<int>(y));
        if (FAILED(converter->CopyPixels(&row, stride, stride, line)))
            return QImage();
        // A JPEG is opaque, whatever the converter left in the spare byte.
        QRgb *pixels = reinterpret_cast<QRgb *>(line);
        for (UINT x = 0; x < w; ++x)
            pixels[x] |= 0xff000000u;
    }
    return image;
}

bool encode(const QImage &image, int quality, QByteArray *out) {
    Ref<IWICImagingFactory> factory;
    if (!createFactory(&factory))
        return false;
    // The file is written to memory that the stream owns and grows.
    Ref<IStream> stream;
    if (FAILED(::CreateStreamOnHGlobal(nullptr, TRUE, stream.out())))
        return false;
    Ref<IWICBitmapEncoder> encoder;
    if (FAILED(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, encoder.out())) ||
        FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache)))
        return false;
    Ref<IWICBitmapFrameEncode> frame;
    Ref<IPropertyBag2> options;
    if (FAILED(encoder->CreateNewFrame(frame.out(), options.out())))
        return false;
    if (options) {
        // "ImageQuality" runs from 0 to 1 where QImage::save() counts from 0 to 100.
        PROPBAG2 option = {};
        option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT value;
        ::VariantInit(&value);
        value.vt = VT_R4;
        value.fltVal = static_cast<FLOAT>(quality) / 100.0f;
        if (FAILED(options->Write(1, &option, &value)))
            return false;
    }
    const auto w = static_cast<UINT>(image.width());
    const auto h = static_cast<UINT>(image.height());
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (FAILED(frame->Initialize(options.get())) || FAILED(frame->SetSize(w, h)) ||
        FAILED(frame->SetPixelFormat(&format)) || !IsEqualGUID(format, GUID_WICPixelFormat24bppBGR))
        return false;
    // The transparency is dropped, as JPEG has none; a premultiplied image gets its colors back first.
    const bool premultiplied = image.format() == QImage::Format_ARGB32_Premultiplied;
    const UINT stride = (w * 3 + 3) & ~3u;
    std::vector<BYTE> row(stride);
    for (UINT y = 0; y < h; ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(static_cast<int>(y)));
        for (UINT x = 0; x < w; ++x) {
            const QRgb px = premultiplied ? qUnpremultiply(line[x]) : line[x];
            row[x * 3] = static_cast<BYTE>(qBlue(px));
            row[x * 3 + 1] = static_cast<BYTE>(qGreen(px));
            row[x * 3 + 2] = static_cast<BYTE>(qRed(px));
        }
        if (FAILED(frame->WritePixels(1, stride, stride, row.data())))
            return false;
    }
    if (FAILED(frame->Commit()) || FAILED(encoder->Commit()))
        return false;
    STATSTG stat = {};
    const LARGE_INTEGER start = {};
    if (FAILED(stream->Stat(&stat, STATFLAG_NONAME)) || stat.cbSize.QuadPart <= 0 ||
        stat.cbSize.QuadPart > 0x7fffffff || FAILED(stream->Seek(start, STREAM_SEEK_SET, nullptr)))
        return false;
    QByteArray bytes(static_cast<qsizetype>(stat.cbSize.QuadPart), Qt::Uninitialized);
    ULONG got = 0;
    if (FAILED(stream->Read(bytes.data(), static_cast<ULONG>(bytes.size()), &got)) ||
        got != static_cast<ULONG>(bytes.size()))
        return false;
    *out = bytes;
    return true;
}

} // namespace

QImage readJpeg(const uchar *data, std::size_t size) {
    const ComSession com;
    return com.usable() ? decode(data, size) : QImage();
}

bool writeJpeg(const QImage &image, QByteArray *out, int quality) {
    // The caller hands over one of the ARGB formats (see encode() in qimageio.cpp).
    if (image.isNull() || !out || image.width() > 65535 || image.height() > 65535) // the limit of the JPEG format
        return false;
    const ComSession com;
    // The default is that of the libjpeg writer, so that a file is about as large on every platform.
    return com.usable() && encode(image, quality < 0 ? 75 : std::min(quality, 100), out);
}

bool canReadJpeg() { return true; }

} // namespace NtImageCodecs

#endif // NT_HAVE_WIC_JPEG && !NT_HAVE_JPEG
