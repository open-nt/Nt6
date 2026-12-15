// MIT License - see LICENSE
//
// QMediaPlayer through FFmpeg: see qmediaplayer_ffmpeg_p.h for the shape of it.
#include "qmediaplayer_ffmpeg_p.h"
#include "qvideobackend_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qiodevice.h>
#include <QtCore/qloggingcategory.h>
#include <QtCore/qpointer.h>
#include <QtCore/qsize.h>
#include <QtCore/qtimer.h>
#include <QtMultimedia/qaudioformat.h>
#include <QtMultimedia/qaudiosink.h>
#include <QtMultimedia/qmediaformat.h>
#include <QtMultimedia/qvideoframe.h>
#include <QtMultimedia/qvideoframeformat.h>
#include <QtMultimedia/qvideosink.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace QtMultimediaPrivate {

namespace {

constexpr int kMaxQueuedFrames = 6;        // decoded frames waiting for their time
constexpr std::size_t kMaxPendingPackets = 512; // compressed video packets read ahead of the audio
constexpr qint64 kRingUSecs = 500000;      // audio decoded ahead
constexpr int kPresentIntervalMs = 5;
constexpr int kIoBufferSize = 65536;

const AVRational kMicroseconds{1, 1000000};

// Which decoder plays each source.
Q_LOGGING_CATEGORY(lcMedia, "nt.multimedia")

// FFmpeg's own messages, hidden unless this category's debug output is turned on (or FFmpeg gives up).
Q_LOGGING_CATEGORY(lcFfmpeg, "nt.multimedia.ffmpeg", QtWarningMsg)

void logFromFfmpeg(void *avcl, int level, const char *format, va_list args) {
    if (level > AV_LOG_FATAL && !lcFfmpeg().isDebugEnabled())
        return;
    if (level > av_log_get_level())
        return;
    char line[1024];
    int prefix = 1;
    av_log_format_line(avcl, level, format, args, line, sizeof(line), &prefix);
    QString text = QString::fromUtf8(line).trimmed();
    if (text.isEmpty())
        return;
    if (level <= AV_LOG_FATAL)
        qCWarning(lcFfmpeg).noquote() << text;
    else
        qCDebug(lcFfmpeg).noquote() << text;
}

QString avError(int code) {
    char text[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, text, sizeof(text));
    return QString::fromUtf8(text);
}

QMediaFormat::VideoCodec videoCodecOf(AVCodecID id) {
    switch (id) {
    case AV_CODEC_ID_MPEG1VIDEO:
        return QMediaFormat::VideoCodec::MPEG1;
    case AV_CODEC_ID_MPEG2VIDEO:
        return QMediaFormat::VideoCodec::MPEG2;
    case AV_CODEC_ID_MPEG4:
        return QMediaFormat::VideoCodec::MPEG4;
    case AV_CODEC_ID_H264:
        return QMediaFormat::VideoCodec::H264;
    case AV_CODEC_ID_HEVC:
        return QMediaFormat::VideoCodec::H265;
    case AV_CODEC_ID_VP8:
        return QMediaFormat::VideoCodec::VP8;
    case AV_CODEC_ID_VP9:
        return QMediaFormat::VideoCodec::VP9;
    case AV_CODEC_ID_AV1:
        return QMediaFormat::VideoCodec::AV1;
    case AV_CODEC_ID_THEORA:
        return QMediaFormat::VideoCodec::Theora;
    case AV_CODEC_ID_WMV1:
    case AV_CODEC_ID_WMV2:
    case AV_CODEC_ID_WMV3:
        return QMediaFormat::VideoCodec::WMV;
    default:
        return QMediaFormat::VideoCodec::Unspecified;
    }
}

QMediaFormat::AudioCodec audioCodecOf(AVCodecID id) {
    switch (id) {
    case AV_CODEC_ID_MP3:
        return QMediaFormat::AudioCodec::MP3;
    case AV_CODEC_ID_AAC:
        return QMediaFormat::AudioCodec::AAC;
    case AV_CODEC_ID_AC3:
        return QMediaFormat::AudioCodec::AC3;
    case AV_CODEC_ID_EAC3:
        return QMediaFormat::AudioCodec::EAC3;
    case AV_CODEC_ID_FLAC:
        return QMediaFormat::AudioCodec::FLAC;
    case AV_CODEC_ID_TRUEHD:
        return QMediaFormat::AudioCodec::DolbyTrueHD;
    case AV_CODEC_ID_OPUS:
        return QMediaFormat::AudioCodec::Opus;
    case AV_CODEC_ID_VORBIS:
        return QMediaFormat::AudioCodec::Vorbis;
    case AV_CODEC_ID_WMAV1:
    case AV_CODEC_ID_WMAV2:
        return QMediaFormat::AudioCodec::WMA;
    case AV_CODEC_ID_ALAC:
        return QMediaFormat::AudioCodec::ALAC;
    default:
        if (id >= AV_CODEC_ID_FIRST_AUDIO && id < AV_CODEC_ID_ADPCM_IMA_QT) // the PCM codecs
            return QMediaFormat::AudioCodec::Wave;
        return QMediaFormat::AudioCodec::Unspecified;
    }
}

QMediaFormat::FileFormat fileFormatOf(const char *names) {
    const QByteArray list(names ? names : "");
    const auto has = [&list](const char *name) { return list.split(',').contains(QByteArray(name)); };
    if (has("mp4") || has("mov"))
        return QMediaFormat::MPEG4; // one demuxer reads both; MPEG-4 is what Qt reports
    if (has("webm"))
        return QMediaFormat::WebM;
    if (has("matroska"))
        return QMediaFormat::Matroska;
    if (has("avi"))
        return QMediaFormat::AVI;
    if (has("ogg"))
        return QMediaFormat::Ogg;
    if (has("asf"))
        return QMediaFormat::WMV;
    if (has("mp3"))
        return QMediaFormat::MP3;
    if (has("flac"))
        return QMediaFormat::FLAC;
    if (has("aac"))
        return QMediaFormat::AAC;
    if (has("wav"))
        return QMediaFormat::Wave;
    return QMediaFormat::UnspecifiedFormat;
}

AVSampleFormat sampleFormatOf(QAudioFormat::SampleFormat format) {
    switch (format) {
    case QAudioFormat::UInt8:
        return AV_SAMPLE_FMT_U8;
    case QAudioFormat::Int32:
        return AV_SAMPLE_FMT_S32;
    case QAudioFormat::Float:
        return AV_SAMPLE_FMT_FLT;
    default:
        return AV_SAMPLE_FMT_S16;
    }
}

// What NT_MEDIA_HWDECODE asks for: auto (the default) and vaapi try VA-API, none decodes in software.
enum class HwMode { Auto, Vaapi, None };

HwMode hwMode() {
    const QByteArray mode = qgetenv("NT_MEDIA_HWDECODE").trimmed().toLower();
    if (mode == "none" || mode == "off" || mode == "software")
        return HwMode::None;
    if (mode == "vaapi")
        return HwMode::Vaapi;
    return HwMode::Auto;
}

// NT_MEDIA_VAAPI_DEVICE, or the first DRM render node.
QString vaapiDevice() {
    QString named = QString::fromLocal8Bit(qgetenv("NT_MEDIA_VAAPI_DEVICE")).trimmed();
    if (!named.isEmpty())
        return named;
    const QStringList nodes =
        QDir(QStringLiteral("/dev/dri")).entryList({QStringLiteral("renderD*")}, QDir::System, QDir::Name);
    return nodes.isEmpty() ? QString() : QStringLiteral("/dev/dri/") + nodes.first();
}

} // namespace

class MediaEnginePrivate;

// What the audio sink pulls from: the ring the worker fills.
class AudioRingDevice : public QIODevice {
public:
    explicit AudioRingDevice(MediaEnginePrivate *engine) : m_engine(engine) {}
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override;

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    MediaEnginePrivate *m_engine;
};

struct QueuedFrame {
    QVideoFrame frame;
    qint64 timeline = 0; // when it is shown, on the clock that runs on through loops (us)
};

// What one start() asks the worker for.
struct RunParams {
    qint64 targetUs = 0;
    int loops = 1;
    bool audio = false;
    AVSampleFormat sampleFormat = AV_SAMPLE_FMT_S16;
    int channels = 2;
    int rate = 48000;       // samples per second of media time handed to the sink
    int bytesPerFrame = 4;
};

class MediaEnginePrivate {
public:
    ~MediaEnginePrivate() {
        stop();
        avcodec_free_context(&vdec);
        avcodec_free_context(&adec);
        av_buffer_unref(&hwDevice);
        av_frame_free(&hwDownload);
        sws_freeContext(sws);
        swr_free(&swr);
        avformat_close_input(&fmt);
        if (avio) {
            av_freep(static_cast<void *>(&avio->buffer));
            avio_context_free(&avio);
        }
    }

    // ---- I/O callbacks, on whichever thread FFmpeg reads from ----
    static int readPacket(void *opaque, uint8_t *buf, int size) {
        auto *self = static_cast<MediaEnginePrivate *>(opaque);
        const qint64 n = self->device->read(reinterpret_cast<char *>(buf), size);
        return n > 0 ? int(n) : AVERROR_EOF;
    }
    static int64_t seekDevice(void *opaque, int64_t offset, int whence) {
        auto *self = static_cast<MediaEnginePrivate *>(opaque);
        QIODevice *dev = self->device;
        whence &= ~AVSEEK_FORCE;
        if (whence == AVSEEK_SIZE)
            return dev->size();
        qint64 to = offset;
        if (whence == SEEK_CUR)
            to = dev->pos() + offset;
        else if (whence == SEEK_END)
            to = dev->size() + offset;
        else if (whence != SEEK_SET)
            return -1;
        return dev->seek(to) ? to : -1;
    }
    static int interrupted(void *opaque) { return static_cast<MediaEnginePrivate *>(opaque)->stopFlag.load() ? 1 : 0; }

    // ---- the worker ----
    qint64 mediaUs(int64_t pts, AVRational base) const {
        return av_rescale_q(pts, base, kMicroseconds) - startOffsetUs;
    }

    bool frameRoom() {
        const std::lock_guard<std::mutex> lock(mutex);
        return int(frames.size()) < kMaxQueuedFrames;
    }

    // Moves what fits of pending into the ring; returns the bytes moved.
    std::size_t ringWrite(std::vector<char> &pending) {
        if (pending.empty())
            return 0;
        if (audioOff.load()) { // the sink went away: nothing reads the ring any more
            const std::size_t n = pending.size();
            pending.clear();
            return n;
        }
        const std::lock_guard<std::mutex> lock(mutex);
        const std::size_t cap = ring.size();
        std::size_t n = std::min(pending.size(), cap - ringCount);
        n -= n % std::size_t(std::max(bytesPerFrame, 1));
        for (std::size_t i = 0; i < n;) {
            const std::size_t at = (ringHead + ringCount) % cap;
            const std::size_t chunk = std::min(n - i, cap - at);
            std::memcpy(ring.data() + at, pending.data() + i, chunk);
            ringCount += chunk;
            i += chunk;
        }
        pending.erase(pending.begin(), pending.begin() + std::ptrdiff_t(n));
        return n;
    }

    qint64 ringRead(char *data, qint64 maxSize) {
        std::size_t n = 0;
        {
            const std::lock_guard<std::mutex> lock(mutex);
            const std::size_t cap = ring.size();
            n = std::min<std::size_t>(std::size_t(maxSize), ringCount);
            for (std::size_t i = 0; i < n;) {
                const std::size_t chunk = std::min(n - i, cap - ringHead);
                std::memcpy(data + i, ring.data() + ringHead, chunk);
                ringHead = (ringHead + chunk) % cap;
                ringCount -= chunk;
                i += chunk;
            }
        }
        if (n > 0)
            wake.notify_all();
        return qint64(n);
    }

    qint64 ringAvailable() {
        const std::lock_guard<std::mutex> lock(mutex);
        return qint64(ringCount);
    }

    void seekTo(qint64 targetUs) {
        if (seekable) {
            const int64_t ts = targetUs + startOffsetUs;
            if (av_seek_frame(fmt, -1, ts, AVSEEK_FLAG_BACKWARD) < 0)
                avformat_seek_file(fmt, -1, INT64_MIN, ts, ts, 0);
        }
        if (vdec)
            avcodec_flush_buffers(vdec);
        if (adec)
            avcodec_flush_buffers(adec);
    }

    QVideoFrame convert(const AVFrame *frame, qint64 ptsUs, qint64 durUs) {
        const int w = frame->width;
        const int h = frame->height;
        if (w <= 0 || h <= 0)
            return QVideoFrame();
        const int cw = (w + 1) / 2;
        const int ch = (h + 1) / 2;
        QByteArray data(qsizetype(w) * h + 2 * qsizetype(cw) * ch, Qt::Uninitialized);
        uint8_t *dst[3] = {reinterpret_cast<uint8_t *>(data.data()), nullptr, nullptr};
        dst[1] = dst[0] + qsizetype(w) * h;
        dst[2] = dst[1] + qsizetype(cw) * ch;
        const int dstStride[3] = {w, cw, cw};
        const auto pf = AVPixelFormat(frame->format);
        if (pf == AV_PIX_FMT_NV12) { // what VA-API surfaces download as
            QByteArray nv12(qsizetype(w) * h + qsizetype(cw) * 2 * ch, Qt::Uninitialized);
            auto *y = reinterpret_cast<uint8_t *>(nv12.data());
            uint8_t *uv = y + qsizetype(w) * h;
            for (int row = 0; row < h; ++row)
                std::memcpy(y + qsizetype(row) * w, frame->data[0] + qsizetype(row) * frame->linesize[0],
                            std::size_t(w));
            for (int row = 0; row < ch; ++row)
                std::memcpy(uv + qsizetype(row) * cw * 2, frame->data[1] + qsizetype(row) * frame->linesize[1],
                            std::size_t(cw) * 2);
            QVideoFrameFormat format(QSize(w, h), QVideoFrameFormat::Format_NV12);
            format.setColorRange(frame->color_range == AVCOL_RANGE_JPEG ? QVideoFrameFormat::ColorRange_Full
                                                                        : QVideoFrameFormat::ColorRange_Video);
            format.setColorSpace(frame->colorspace == AVCOL_SPC_BT709 ? QVideoFrameFormat::ColorSpace_BT709
                                                                      : QVideoFrameFormat::ColorSpace_BT601);
            format.setStreamFrameRate(frameRate);
            QVideoFrame out = makeVideoFrame(format, nv12);
            out.setStartTime(ptsUs);
            out.setEndTime(ptsUs + durUs);
            return out;
        }
        if (pf == AV_PIX_FMT_YUV420P || pf == AV_PIX_FMT_YUVJ420P) {
            for (int p = 0; p < 3; ++p) {
                const int rows = p == 0 ? h : ch;
                const int bytes = p == 0 ? w : cw;
                for (int y = 0; y < rows; ++y)
                    std::memcpy(dst[p] + qsizetype(y) * dstStride[p], frame->data[p] + qsizetype(y) * frame->linesize[p],
                                std::size_t(bytes));
            }
        } else {
            sws = sws_getCachedContext(sws, w, h, pf, w, h, AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr,
                                       nullptr);
            if (!sws)
                return QVideoFrame();
            sws_scale(sws, frame->data, frame->linesize, 0, h, dst, dstStride);
        }
        QVideoFrameFormat format(QSize(w, h), QVideoFrameFormat::Format_YUV420P);
        format.setColorRange(pf == AV_PIX_FMT_YUVJ420P || frame->color_range == AVCOL_RANGE_JPEG
                                 ? QVideoFrameFormat::ColorRange_Full
                                 : QVideoFrameFormat::ColorRange_Video);
        format.setColorSpace(frame->colorspace == AVCOL_SPC_BT709 ? QVideoFrameFormat::ColorSpace_BT709
                                                                  : QVideoFrameFormat::ColorSpace_BT601);
        format.setStreamFrameRate(frameRate);
        QVideoFrame out = makeVideoFrame(format, data);
        out.setStartTime(ptsUs);
        out.setEndTime(ptsUs + durUs);
        return out;
    }

    struct LoopState {
        bool eof = false;
        bool videoFlushed = false;
        bool videoDone = false;
        bool audioFlushed = false;
        bool firstAudio = true;
        bool padded = false;
        qint64 dropSamples = 0;  // audio before the start still to drop
        qint64 audioSamples = 0; // audio handed on in this loop, in samples of params.rate
        qint64 lastVideoEnd = 0; // media time
        int lateDrops = 0;
        // After a switch from VA-API to software, what was already handed on is decoded again but not shown.
        qint64 lastVideoPtsUs = INT64_MIN;
        qint64 videoSkipUntilUs = INT64_MIN;
        int64_t lastAudioPts = AV_NOPTS_VALUE;
        int64_t audioSkipPts = AV_NOPTS_VALUE;
    };

    // Returns false if a VA-API frame cannot be downloaded.
    bool handleVideo(const AVFrame *decoded, qint64 loopOffset, qint64 targetUs, LoopState &s) {
        const AVStream *st = fmt->streams[vIndex];
        const bool hardware = hwPixFmt != AV_PIX_FMT_NONE && decoded->format == hwPixFmt;
        if (!decoderLogged) {
            decoderLogged = true;
            qCInfo(lcMedia).noquote() << QStringLiteral("%1: video decoder %2, %3")
                                             .arg(sourceName, QString::fromLatin1(vdec->codec->name),
                                                  hardware ? QStringLiteral("VA-API on %1").arg(hwDeviceName)
                                                           : QStringLiteral("software"));
        }
        const AVFrame *frame = decoded;
        if (hardware) {
            if (!hwDownload)
                hwDownload = av_frame_alloc();
            av_frame_unref(hwDownload);
            if (!hwDownload || av_hwframe_transfer_data(hwDownload, decoded, 0) < 0 ||
                av_frame_copy_props(hwDownload, decoded) < 0)
                return false;
            frame = hwDownload;
        }
        const int64_t pts = frame->best_effort_timestamp != AV_NOPTS_VALUE ? frame->best_effort_timestamp : frame->pts;
        qint64 durUs = frame->duration > 0 ? av_rescale_q(frame->duration, st->time_base, kMicroseconds) : 0;
        if (durUs <= 0)
            durUs = frameRate > 0 ? qint64(1000000.0 / frameRate) : 40000;
        const qint64 ptsUs = pts != AV_NOPTS_VALUE ? mediaUs(pts, st->time_base) : s.lastVideoEnd;
        s.lastVideoEnd = std::max(s.lastVideoEnd, ptsUs + durUs);
        if (ptsUs + durUs <= targetUs) // before where playback starts: decoded only to reach it
            return true;
        if (ptsUs <= s.videoSkipUntilUs) // handed on before the decoder was replaced
            return true;
        s.lastVideoPtsUs = ptsUs;
        const qint64 timeline = loopOffset + ptsUs;
        // Too late to be shown: skip the conversion, but never drop so many in a row that nothing shows.
        if (timeline + durUs < clockUs.load() && s.lateDrops < 4) {
            ++s.lateDrops;
            return true;
        }
        s.lateDrops = 0;
        QVideoFrame out = convert(frame, ptsUs, durUs);
        if (frame == hwDownload)
            av_frame_unref(hwDownload);
        if (!out.isValid())
            return true;
        const std::lock_guard<std::mutex> lock(mutex);
        frames.push_back({std::move(out), timeline});
        lastTimelineEnd = std::max(lastTimelineEnd, timeline + durUs);
        return true;
    }

    // ---- decoders ----
    static AVPixelFormat pickFormat(AVCodecContext *ctx, const AVPixelFormat *formats) {
        auto *self = static_cast<MediaEnginePrivate *>(ctx->opaque);
        for (const AVPixelFormat *f = formats; *f != AV_PIX_FMT_NONE; ++f)
            if (*f == self->hwPixFmt)
                return *f;
        // VA-API is not offered for this stream (or could not start): decode in software.
        self->hwActive = false;
        for (const AVPixelFormat *f = formats; *f != AV_PIX_FMT_NONE; ++f) {
            const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(*f);
            if (desc && !(desc->flags & AV_PIX_FMT_FLAG_HWACCEL))
                return *f;
        }
        return AV_PIX_FMT_NONE;
    }

    // Opens the video decoder, with VA-API if tryHardware, NT_MEDIA_HWDECODE allows it and it can be set up.
    AVCodecContext *openVideoDecoder(int index, bool tryHardware) {
        const AVStream *st = fmt->streams[index];
        const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
        if (!codec)
            return nullptr;
        AVCodecContext *ctx = avcodec_alloc_context3(codec);
        if (!ctx)
            return nullptr;
        avcodec_parameters_to_context(ctx, st->codecpar);
        ctx->pkt_timebase = st->time_base;
        ctx->thread_count = 0; // as many as FFmpeg thinks fit
        hwActive = false;
        hwPixFmt = AV_PIX_FMT_NONE;
#ifdef Q_OS_LINUX
        if (tryHardware && hwMode() != HwMode::None) {
            AVPixelFormat format = AV_PIX_FMT_NONE;
            for (int i = 0; const AVCodecHWConfig *config = avcodec_get_hw_config(codec, i); ++i) {
                if (config->device_type == AV_HWDEVICE_TYPE_VAAPI &&
                    (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) {
                    format = config->pix_fmt;
                    break;
                }
            }
            if (format != AV_PIX_FMT_NONE && !hwDevice && !hwDeviceTried) {
                hwDeviceTried = true;
                hwDeviceName = vaapiDevice();
                if (!hwDeviceName.isEmpty() &&
                    av_hwdevice_ctx_create(&hwDevice, AV_HWDEVICE_TYPE_VAAPI, hwDeviceName.toLocal8Bit().constData(),
                                           nullptr, 0) < 0)
                    hwDevice = nullptr;
            }
            if (format != AV_PIX_FMT_NONE && hwDevice) {
                ctx->hw_device_ctx = av_buffer_ref(hwDevice);
                ctx->opaque = this;
                ctx->get_format = &MediaEnginePrivate::pickFormat;
                hwPixFmt = format;
                hwActive = true;
            } else if (hwMode() == HwMode::Vaapi) {
                qCWarning(lcMedia).noquote() << QStringLiteral("%1: VA-API is not available for %2; decoding in software")
                                                    .arg(sourceName, QString::fromLatin1(codec->name));
            }
        }
#else
        Q_UNUSED(tryHardware);
#endif
        if (avcodec_open2(ctx, codec, nullptr) < 0) {
            avcodec_free_context(&ctx);
            if (hwPixFmt != AV_PIX_FMT_NONE)
                return openVideoDecoder(index, false);
            return nullptr;
        }
        return ctx;
    }

    // VA-API failed while playing: goes on in software from the last frame handed on.
    void fallBackToSoftware(LoopState &s, std::deque<AVPacket *> &pendingVideo, qint64 targetUs) {
        const QString message = QStringLiteral("%1: VA-API decoding failed; decoding in software").arg(sourceName);
        if (hwMode() == HwMode::Vaapi)
            qCWarning(lcMedia).noquote() << message;
        else
            qCInfo(lcMedia).noquote() << message;
        avcodec_free_context(&vdec);
        vdec = openVideoDecoder(vIndex, false);
        for (AVPacket *vp : pendingVideo)
            av_packet_free(&vp);
        pendingVideo.clear();
        if (!vdec) {
            s.videoDone = true;
            return;
        }
        s.videoSkipUntilUs = s.lastVideoPtsUs;
        s.audioSkipPts = s.lastAudioPts;
        if (seekable) {
            const qint64 from = std::max(s.lastVideoPtsUs, targetUs);
            const AVStream *st = fmt->streams[vIndex];
            av_seek_frame(fmt, vIndex, av_rescale_q(from + startOffsetUs, kMicroseconds, st->time_base),
                          AVSEEK_FLAG_BACKWARD);
        }
        s.eof = false;
        s.videoFlushed = false;
        s.videoDone = false;
    }

    void appendSilence(std::vector<char> &pending, const RunParams &p, qint64 samples) {
        if (samples <= 0)
            return;
        pending.insert(pending.end(), std::size_t(samples * p.bytesPerFrame),
                       p.sampleFormat == AV_SAMPLE_FMT_U8 ? char(0x80) : char(0));
    }

    void handleAudio(const AVFrame *frame, const RunParams &p, qint64 targetUs, LoopState &s,
                     std::vector<char> &pending) {
        if (!swr) {
            AVChannelLayout outLayout;
            av_channel_layout_default(&outLayout, p.channels);
            const int r = swr_alloc_set_opts2(&swr, &outLayout, p.sampleFormat, p.rate, &frame->ch_layout,
                                              AVSampleFormat(frame->format), frame->sample_rate, 0, nullptr);
            av_channel_layout_uninit(&outLayout);
            if (r < 0 || swr_init(swr) < 0) {
                swr_free(&swr);
                return;
            }
        }
        if (s.firstAudio) {
            s.firstAudio = false;
            const AVStream *st = fmt->streams[aIndex];
            const int64_t pts =
                frame->best_effort_timestamp != AV_NOPTS_VALUE ? frame->best_effort_timestamp : frame->pts;
            if (pts != AV_NOPTS_VALUE) {
                const qint64 gap = mediaUs(pts, st->time_base) - targetUs;
                if (gap > 0) { // the audio starts after the video: keep them together with silence
                    const qint64 samples = gap * p.rate / 1000000;
                    appendSilence(pending, p, samples);
                    s.audioSamples += samples;
                } else {
                    s.dropSamples = -gap * p.rate / 1000000;
                }
            }
        }
        const int room = swr_get_out_samples(swr, frame->nb_samples);
        if (room <= 0)
            return;
        std::vector<char> out(std::size_t(room) * std::size_t(p.bytesPerFrame));
        auto *outPtr = reinterpret_cast<uint8_t *>(out.data());
        const int n = swr_convert(swr, &outPtr, room, frame->extended_data,
                                  frame->nb_samples);
        if (n <= 0)
            return;
        qint64 skip = std::min<qint64>(s.dropSamples, n);
        s.dropSamples -= skip;
        const qint64 keep = n - skip;
        if (keep <= 0)
            return;
        const auto from = out.begin() + std::ptrdiff_t(skip * p.bytesPerFrame);
        pending.insert(pending.end(), from, from + std::ptrdiff_t(keep * p.bytesPerFrame));
        s.audioSamples += keep;
    }

    // Sends pkt (nullptr to drain) to the audio decoder and hands on what comes out.
    void decodeAudio(const AVPacket *pkt, const RunParams &p, qint64 targetUs, LoopState &s,
                     std::vector<char> &pending, AVFrame *frame) {
        if (avcodec_send_packet(adec, pkt) < 0 && pkt)
            return;
        while (avcodec_receive_frame(adec, frame) == 0) {
            handleAudio(frame, p, targetUs, s, pending);
            av_frame_unref(frame);
        }
    }

    void run(RunParams p) {
        AVPacket *pkt = av_packet_alloc();
        AVFrame *frame = av_frame_alloc();
        std::deque<AVPacket *> pendingVideo;
        std::vector<char> pendingAudio;
        swr_free(&swr); // the output rate follows the playback rate of this run
        qint64 targetUs = p.targetUs;
        qint64 loopOffset = 0;
        int loopsLeft = p.loops;
        LoopState s;
        s.videoDone = !vdec;
        s.lastVideoEnd = targetUs;
        seekTo(targetUs);
        const bool audio = p.audio && adec;
        while (!stopFlag.load()) {
            bool progressed = ringWrite(pendingAudio) > 0;

            // Decode video while there is room for the frames.
            while (vdec && !s.videoDone && !stopFlag.load() && frameRoom()) {
                const int r = avcodec_receive_frame(vdec, frame);
                if (r == 0) {
                    const bool shown = handleVideo(frame, loopOffset, targetUs, s);
                    av_frame_unref(frame);
                    if (!shown)
                        fallBackToSoftware(s, pendingVideo, targetUs);
                    progressed = true;
                    continue;
                }
                if (r == AVERROR(EAGAIN)) {
                    if (!pendingVideo.empty()) {
                        AVPacket *vp = pendingVideo.front();
                        pendingVideo.pop_front();
                        const int sent = avcodec_send_packet(vdec, vp); // a damaged packet is skipped in software
                        av_packet_free(&vp);
                        if (sent < 0 && sent != AVERROR(EAGAIN) && hwActive.load())
                            fallBackToSoftware(s, pendingVideo, targetUs);
                        progressed = true;
                        continue;
                    }
                    if (s.eof && !s.videoFlushed) {
                        avcodec_send_packet(vdec, nullptr);
                        s.videoFlushed = true;
                        progressed = true;
                        continue;
                    }
                    break;
                }
                if (r != AVERROR_EOF && hwActive.load()) {
                    fallBackToSoftware(s, pendingVideo, targetUs);
                    continue;
                }
                s.videoDone = true; // drained, or the decoder failed
            }

            // Read on, unless audio is waiting for the ring or the video is far ahead. While no frame is waiting
            // to be shown, read on anyway: a paused player stops taking audio, and still has to find a frame.
            bool videoStarved = false;
            if (vdec && !s.videoDone && pendingVideo.empty()) {
                const std::lock_guard<std::mutex> lock(mutex);
                videoStarved = frames.empty();
            }
            if (!s.eof && (pendingAudio.empty() || videoStarved) && pendingVideo.size() < kMaxPendingPackets) {
                const int r = av_read_frame(fmt, pkt);
                if (r < 0) {
                    s.eof = true;
                } else {
                    if (pkt->stream_index == vIndex && vdec)
                        pendingVideo.push_back(av_packet_clone(pkt));
                    else if (pkt->stream_index == aIndex && audio) {
                        if (s.audioSkipPts == AV_NOPTS_VALUE || pkt->pts == AV_NOPTS_VALUE || pkt->pts > s.audioSkipPts) {
                            s.audioSkipPts = AV_NOPTS_VALUE;
                            s.lastAudioPts = pkt->pts;
                            decodeAudio(pkt, p, targetUs, s, pendingAudio, frame);
                        }
                    }
                    av_packet_unref(pkt);
                }
                continue;
            }
            if (s.eof && audio && !s.audioFlushed) {
                decodeAudio(nullptr, p, targetUs, s, pendingAudio, frame);
                s.audioFlushed = true;
                continue;
            }
            if (s.eof && (s.videoDone || !vdec) && pendingVideo.empty()) {
                const qint64 audioEnd = targetUs + s.audioSamples * 1000000 / std::max(p.rate, 1);
                const qint64 loopEnd = std::max(vdec ? s.lastVideoEnd : 0, audio ? audioEnd : 0);
                if (!s.padded) { // the audio runs to the end of the video, so the clock does too
                    s.padded = true;
                    if (audio)
                        appendSilence(pendingAudio, p, (loopEnd - audioEnd) * p.rate / 1000000);
                    {
                        const std::lock_guard<std::mutex> lock(mutex);
                        lastTimelineEnd = std::max(lastTimelineEnd, loopOffset + loopEnd);
                    }
                    continue;
                }
                if (!pendingAudio.empty()) {
                    if (!progressed)
                        waitForRoom();
                    continue;
                }
                if (loopsLeft == 1 || !seekable || loopEnd <= 0)
                    break;
                if (loopsLeft > 0)
                    --loopsLeft;
                loopOffset += loopEnd;
                {
                    const std::lock_guard<std::mutex> lock(mutex);
                    boundaries.push_back(loopOffset);
                }
                targetUs = 0;
                s = LoopState();
                s.videoDone = !vdec;
                seekTo(0);
                continue;
            }
            if (!progressed)
                waitForRoom();
        }
        for (AVPacket *vp : pendingVideo)
            av_packet_free(&vp);
        av_frame_free(&frame);
        av_packet_free(&pkt);
        const std::lock_guard<std::mutex> lock(mutex);
        workerDone = true;
    }

    void waitForRoom() {
        // Woken when a frame is shown or the sink reads, or after 10 ms at most.
        std::unique_lock<std::mutex> lock(mutex);
        if (!stopFlag.load())
            wake.wait_for(lock, std::chrono::milliseconds(10));
    }

    // ---- the player's thread ----
    qint64 clockNow() const {
        if (sink)
            return startUs + qint64(double(sink->processedUSecs()) * outRate / std::max(params.rate, 1));
        const qint64 ms = wallAccumulated + (wallRunning ? wall.elapsed() : 0);
        return startUs + qint64(double(ms) * 1000.0 * rate);
    }

    // Plays on with the wall clock from where the audio got to.
    void dropAudio() {
        const qint64 now = clockNow();
        audioOff = true;
        sink->reset();
        sink.reset();
        ringDevice.reset();
        startUs = now;
        wallAccumulated = 0;
        wallRunning = !paused;
        wall.start();
        wake.notify_all();
    }

    void present() {
        if (sink && sink->state() == QtAudio::StoppedState && sink->error() != QtAudio::NoError)
            dropAudio();
        if (paused && frameShown)
            return;
        const qint64 now = clockNow();
        clockUs.store(now);
        QVideoFrame show;
        bool have = false;
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (paused) {
                if (!frames.empty()) {
                    show = std::move(frames.front().frame);
                    frames.pop_front();
                    have = true;
                }
            } else {
                while (!frames.empty() && frames.front().timeline <= now) {
                    show = std::move(frames.front().frame); // the late ones before it are dropped
                    frames.pop_front();
                    have = true;
                }
            }
        }
        if (!have)
            return;
        wake.notify_all();
        frameShown = true;
        if (videoSink)
            videoSink->setVideoFrame(show);
    }

    void stop() {
        timer.reset();
        stopFlag = true;
        wake.notify_all();
        if (worker.joinable())
            worker.join();
        if (sink) {
            sink->reset();
            sink.reset();
        }
        ringDevice.reset();
        running = false;
    }

    // Opened source
    QIODevice *device = nullptr;
    AVIOContext *avio = nullptr;
    AVFormatContext *fmt = nullptr;
    AVCodecContext *vdec = nullptr;
    AVCodecContext *adec = nullptr;
    SwsContext *sws = nullptr;
    SwrContext *swr = nullptr;
    AVBufferRef *hwDevice = nullptr; // the VA-API device, opened once per source
    AVFrame *hwDownload = nullptr;
    QString hwDeviceName;
    QString sourceName;
    QMediaMetaData meta;
    qint64 startOffsetUs = 0;
    qint64 durationUs = 0;
    double frameRate = 0.0;
    AVPixelFormat hwPixFmt = AV_PIX_FMT_NONE;
    int vIndex = -1;
    int aIndex = -1;
    std::atomic<bool> hwActive{false}; // the decoder is set up for VA-API, and FFmpeg has not refused it
    bool hwDeviceTried = false;
    bool decoderLogged = false;
    bool seekable = false;

    // Shared with the worker, under mutex
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<QueuedFrame> frames;
    std::vector<char> ring;
    std::vector<qint64> boundaries; // where each loop starts on the timeline
    std::thread worker;
    std::size_t ringHead = 0;
    std::size_t ringCount = 0;
    qint64 lastTimelineEnd = 0;
    std::atomic<qint64> clockUs{0};
    int bytesPerFrame = 4;
    bool workerDone = true;
    std::atomic<bool> stopFlag{false};
    std::atomic<bool> audioOff{false};

    // The player's thread
    RunParams params;
    std::unique_ptr<QTimer> timer;
    std::unique_ptr<QAudioSink> sink;
    std::unique_ptr<AudioRingDevice> ringDevice;
    QPointer<QVideoSink> videoSink;
    QElapsedTimer wall;
    qint64 wallAccumulated = 0;
    qint64 startUs = 0;
    double rate = 1.0;
    int outRate = 48000;
    bool wallRunning = false;
    bool paused = false;
    bool frameShown = false;
    bool running = false;
};

qint64 AudioRingDevice::bytesAvailable() const { return m_engine->ringAvailable() + QIODevice::bytesAvailable(); }

qint64 AudioRingDevice::readData(char *data, qint64 maxSize) { return m_engine->ringRead(data, maxSize); }

MediaEngine::MediaEngine() : d(std::make_unique<MediaEnginePrivate>()) {}

MediaEngine::~MediaEngine() = default;

std::unique_ptr<MediaEngine> MediaEngine::open(QIODevice *device, const QString &name, QString *error) {
    // Formats are found from the content: a name can make FFmpeg take a text file for video. It names the source
    // in the log.
    static std::once_flag logOnce;
    std::call_once(logOnce, [] { av_log_set_callback(&logFromFfmpeg); });
    std::unique_ptr<MediaEngine> engine(new MediaEngine);
    MediaEnginePrivate *d = engine->d.get();
    d->device = device;
    d->sourceName = name.isEmpty() ? QStringLiteral("media") : name;
    d->seekable = !device->isSequential();
    auto *buffer = static_cast<unsigned char *>(av_malloc(kIoBufferSize));
    d->avio = avio_alloc_context(buffer, kIoBufferSize, 0, d, &MediaEnginePrivate::readPacket, nullptr,
                                 d->seekable ? &MediaEnginePrivate::seekDevice : nullptr);
    if (!d->avio) {
        av_free(buffer);
        *error = QStringLiteral("out of memory");
        return nullptr;
    }
    d->avio->seekable = d->seekable ? AVIO_SEEKABLE_NORMAL : 0;
    d->fmt = avformat_alloc_context();
    d->fmt->pb = d->avio;
    d->fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    d->fmt->interrupt_callback.callback = &MediaEnginePrivate::interrupted;
    d->fmt->interrupt_callback.opaque = d;
    int r = avformat_open_input(&d->fmt, nullptr, nullptr, nullptr);
    if (r < 0) { // d->fmt is freed
        *error = QStringLiteral("not a media file the player can read (%1)").arg(avError(r));
        return nullptr;
    }
    r = avformat_find_stream_info(d->fmt, nullptr);
    if (r < 0) {
        *error = QStringLiteral("the media cannot be read (%1)").arg(avError(r));
        return nullptr;
    }
    const auto openDecoder = [d](int index) -> AVCodecContext * {
        if (index < 0)
            return nullptr;
        const AVStream *st = d->fmt->streams[index];
        const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
        if (!codec)
            return nullptr;
        AVCodecContext *ctx = avcodec_alloc_context3(codec);
        if (!ctx)
            return nullptr;
        avcodec_parameters_to_context(ctx, st->codecpar);
        ctx->pkt_timebase = st->time_base;
        ctx->thread_count = 0; // as many as FFmpeg thinks fit
        if (avcodec_open2(ctx, codec, nullptr) < 0) {
            avcodec_free_context(&ctx);
            return nullptr;
        }
        return ctx;
    };
    int v = av_find_best_stream(d->fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (v >= 0 && (d->fmt->streams[v]->disposition & AV_DISPOSITION_ATTACHED_PIC))
        v = -1; // cover art, not video
    const int a = av_find_best_stream(d->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    d->vdec = v >= 0 ? d->openVideoDecoder(v, true) : nullptr;
    d->adec = openDecoder(a);
    d->vIndex = d->vdec ? v : -1;
    d->aIndex = d->adec ? a : -1;
    if (!d->vdec && !d->adec) {
        *error = QStringLiteral("the media has no audio or video the player can decode");
        return nullptr;
    }
    d->startOffsetUs = d->fmt->start_time != AV_NOPTS_VALUE ? d->fmt->start_time : 0;
    if (d->fmt->duration != AV_NOPTS_VALUE && d->fmt->duration > 0) {
        d->durationUs = d->fmt->duration;
    } else {
        for (int index : {d->vIndex, d->aIndex}) {
            if (index >= 0 && d->fmt->streams[index]->duration != AV_NOPTS_VALUE)
                d->durationUs = std::max<qint64>(d->durationUs, av_rescale_q(d->fmt->streams[index]->duration,
                                                                              d->fmt->streams[index]->time_base,
                                                                              kMicroseconds));
        }
    }

    QMediaMetaData &m = d->meta;
    if (const AVDictionaryEntry *title = av_dict_get(d->fmt->metadata, "title", nullptr, 0))
        m.insert(QMediaMetaData::Title, QString::fromUtf8(title->value));
    if (const AVDictionaryEntry *artist = av_dict_get(d->fmt->metadata, "artist", nullptr, 0))
        m.insert(QMediaMetaData::ContributingArtist, QString::fromUtf8(artist->value));
    if (const AVDictionaryEntry *comment = av_dict_get(d->fmt->metadata, "comment", nullptr, 0))
        m.insert(QMediaMetaData::Comment, QString::fromUtf8(comment->value));
    m.insert(QMediaMetaData::Duration, d->durationUs / 1000);
    m.insert(QMediaMetaData::FileFormat, QVariant::fromValue(fileFormatOf(d->fmt->iformat->name)));
    if (d->vdec) {
        const AVStream *st = d->fmt->streams[d->vIndex];
        const AVRational fr = st->avg_frame_rate.num > 0 ? st->avg_frame_rate : st->r_frame_rate;
        d->frameRate = fr.num > 0 && fr.den > 0 ? av_q2d(fr) : 0.0;
        m.insert(QMediaMetaData::VideoCodec, QVariant::fromValue(videoCodecOf(st->codecpar->codec_id)));
        m.insert(QMediaMetaData::Resolution, QSize(st->codecpar->width, st->codecpar->height));
        if (d->frameRate > 0)
            m.insert(QMediaMetaData::VideoFrameRate, d->frameRate);
        if (st->codecpar->bit_rate > 0)
            m.insert(QMediaMetaData::VideoBitRate, int(st->codecpar->bit_rate));
    }
    if (d->adec) {
        const AVStream *st = d->fmt->streams[d->aIndex];
        m.insert(QMediaMetaData::AudioCodec, QVariant::fromValue(audioCodecOf(st->codecpar->codec_id)));
        if (st->codecpar->bit_rate > 0)
            m.insert(QMediaMetaData::AudioBitRate, int(st->codecpar->bit_rate));
    }
    return engine;
}

qint64 MediaEngine::durationMs() const { return d->durationUs / 1000; }
bool MediaEngine::hasVideo() const { return d->vIndex >= 0; }
bool MediaEngine::hasAudio() const { return d->adec != nullptr; }
bool MediaEngine::isSeekable() const { return d->seekable; }
QMediaMetaData MediaEngine::metaData() const { return d->meta; }
bool MediaEngine::isRunning() const { return d->running; }

void MediaEngine::start(qint64 ms, int loops, double rate, const QAudioDevice &audioDevice, qreal volume,
                        QObject *context) {
    d->stop();
    d->rate = rate;
    d->startUs = std::clamp<qint64>(ms, 0, std::max<qint64>(durationMs(), 0)) * 1000;
    d->paused = false;
    d->frameShown = false;
    d->stopFlag = false;
    d->audioOff = false;
    d->clockUs = d->startUs;
    d->frames.clear();
    d->ringHead = d->ringCount = 0;
    d->boundaries.assign(1, 0);
    d->lastTimelineEnd = d->startUs;
    d->workerDone = false;

    RunParams p;
    p.targetUs = d->startUs;
    p.loops = loops;
    p.audio = d->adec && !audioDevice.isNull();
    if (p.audio) {
        QAudioFormat format = audioDevice.preferredFormat();
        if (format.sampleRate() <= 0)
            format.setSampleRate(48000);
        if (format.channelCount() <= 0)
            format.setChannelCount(2);
        if (format.sampleFormat() == QAudioFormat::Unknown)
            format.setSampleFormat(QAudioFormat::Int16);
        format.setChannelCount(std::min(format.channelCount(), 8));
        d->outRate = format.sampleRate();
        p.sampleFormat = sampleFormatOf(format.sampleFormat());
        p.channels = format.channelCount();
        p.rate = std::max(1000, int(std::lround(d->outRate / rate)));
        p.bytesPerFrame = format.bytesPerFrame();
        d->bytesPerFrame = p.bytesPerFrame;
        std::size_t bytes = std::size_t(format.bytesForDuration(kRingUSecs));
        bytes -= bytes % std::size_t(p.bytesPerFrame);
        d->ring.assign(std::max<std::size_t>(bytes, std::size_t(p.bytesPerFrame) * 1024), 0);
        d->ringDevice = std::make_unique<AudioRingDevice>(d.get());
        d->ringDevice->open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        d->sink = std::make_unique<QAudioSink>(audioDevice, format);
        d->sink->setVolume(volume);
        d->sink->start(d->ringDevice.get());
        if (d->sink->state() == QtAudio::StoppedState) { // no sound, but the picture still plays
            d->sink.reset();
            d->ringDevice.reset();
            p.audio = false;
        }
    }
    d->params = p;
    d->wallAccumulated = 0;
    d->wallRunning = true;
    d->wall.start();
    d->running = true;
    d->worker = std::thread([dp = d.get(), p] { dp->run(p); });
    d->timer = std::make_unique<QTimer>();
    d->timer->setTimerType(Qt::PreciseTimer);
    d->timer->setInterval(kPresentIntervalMs);
    QObject::connect(d->timer.get(), &QTimer::timeout, context, [dp = d.get()] { dp->present(); });
    d->timer->start();
}

void MediaEngine::stop() { d->stop(); }

void MediaEngine::pause() {
    if (!d->running || d->paused)
        return;
    d->paused = true;
    if (d->sink) {
        d->sink->suspend();
    } else if (d->wallRunning) {
        d->wallAccumulated += d->wall.elapsed();
        d->wallRunning = false;
    }
}

void MediaEngine::resume() {
    if (!d->running || !d->paused)
        return;
    d->paused = false;
    if (d->sink) {
        d->sink->resume();
    } else {
        d->wall.start();
        d->wallRunning = true;
    }
}

bool MediaEngine::atEnd() const {
    if (!d->running)
        return false;
    {
        const std::lock_guard<std::mutex> lock(d->mutex);
        if (!d->workerDone || !d->frames.empty())
            return false;
        if (d->sink)
            return d->ringCount == 0 && d->sink->state() == QtAudio::IdleState;
    }
    return d->clockNow() >= d->lastTimelineEnd;
}

qint64 MediaEngine::position() const {
    if (!d->running)
        return 0;
    const qint64 now = d->clockNow();
    qint64 offset = 0;
    {
        const std::lock_guard<std::mutex> lock(d->mutex);
        for (qint64 b : d->boundaries)
            if (b <= now)
                offset = std::max(offset, b);
    }
    return std::clamp<qint64>((now - offset) / 1000, 0, durationMs());
}

void MediaEngine::setVolume(qreal volume) {
    if (d->sink)
        d->sink->setVolume(volume);
}

void MediaEngine::setVideoSink(QVideoSink *sink) { d->videoSink = sink; }

} // namespace QtMultimediaPrivate
