// MIT License - see LICENSE
//
// Nt Multimedia is tested against a fake backend: its output devices record what they are given
// and play it at four times real time, and its input device records a counting pattern. So the
// streams, their worker threads, the timers that feed them and the WAV decoding all run for real,
// without sound hardware. The ALSA backend is only checked to list devices without failing.
#include <QtCore>
#include <QtMultimedia>

#include "qaudiobackend_p.h"
#include "qwavedecoder_p.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

// Under AddressSanitizer the video is decoded in software: Intel's VA-API driver (iHD) frees images with delete[]
// that it allocated with malloc, which ASan reports as an alloc-dealloc mismatch in vaDestroyImage.
#if defined(__SANITIZE_ADDRESS__)
#define NT_TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define NT_TEST_ASAN 1
#endif
#endif
#ifdef NT_TEST_ASAN
static const char *const g_defaultHwDecode = "none";
#else
static const char *const g_defaultHwDecode = nullptr;
#endif

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static void spinEvents(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, [&] { loop.quit(); });
    loop.exec();
}

template <typename F> static bool waitFor(F cond, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond() && timer.elapsed() < timeoutMs)
        spinEvents(5);
    return cond();
}

using namespace QtMultimediaPrivate;

namespace {

struct FakeWorld {
    std::mutex mutex;
    QByteArray played;
    QByteArray openedId;
    QAudioFormat openedFormat;
    QString directory;
    bool failOpen = false;
    bool secondOutput = false;
    std::atomic<int> pauses{0};
    std::atomic<int> resumes{0};
    std::atomic<int> drains{0};
    std::atomic<int> drops{0};
    std::atomic<int> failAfterWrites{-1};
    bool withHeadset = false;
    bool headsetFails = false;
    int headsetApplies = 0;
    std::atomic<int> headsetStatus{0};

    QByteArray takePlayed() {
        const std::lock_guard<std::mutex> lock(mutex);
        return std::exchange(played, QByteArray());
    }
    qsizetype playedSize() {
        const std::lock_guard<std::mutex> lock(mutex);
        return played.size();
    }
};

FakeWorld *g_world = nullptr;

class FakePcm : public AudioPcm {
public:
    explicit FakePcm(const QAudioFormat &format) : m_format(format) {}

    qint64 write(const char *data, qint64 bytes) override {
        if (g_world->failAfterWrites.load() == 0)
            return -1;
        if (g_world->failAfterWrites.load() > 0)
            --g_world->failAfterWrites;
        {
            const std::lock_guard<std::mutex> lock(g_world->mutex);
            g_world->played.append(data, qsizetype(bytes));
        }
        sleepFor(bytes);
        return bytes;
    }

    qint64 read(char *data, qint64 bytes) override {
        for (qint64 i = 0; i < bytes; ++i)
            data[i] = char(m_counter++ & 0x7f);
        sleepFor(bytes);
        return bytes;
    }

    void setPaused(bool paused) override { ++(paused ? g_world->pauses : g_world->resumes); }
    void drop() override { ++g_world->drops; }
    void drain() override { ++g_world->drains; }

private:
    void sleepFor(qint64 bytes) {
        const qint64 usecs = m_format.durationForBytes(qint32(bytes)) / 4;
        std::this_thread::sleep_for(std::chrono::microseconds(std::max<qint64>(usecs, 200)));
    }

    QAudioFormat m_format;
    quint32 m_counter = 0;
};

class FakeBackend : public AudioBackend {
public:
    QList<QAudioDevice> devices(QAudioDevice::Mode mode) override {
        QList<QAudioDevice> list;
        QAudioDevicePrivate info;
        info.mode = mode;
        info.preferredFormat.setSampleRate(48000);
        info.preferredFormat.setChannelCount(2);
        info.preferredFormat.setSampleFormat(QAudioFormat::Int16);
        info.maximumSampleRate = 96000;
        if (mode == QAudioDevice::Output) {
            info.id = "fake-out";
            info.description = QStringLiteral("Fake speakers");
            info.isDefault = true;
            list.append(makeAudioDevice(info));
            if (g_world->secondOutput) {
                info.id = "fake-out-2";
                info.description = QStringLiteral("Fake headphones");
                info.isDefault = false;
                list.append(makeAudioDevice(info));
            }
        } else if (mode == QAudioDevice::Input) {
            info.id = "fake-in";
            info.description = QStringLiteral("Fake microphone");
            info.isDefault = true;
            info.sampleFormats = {QAudioFormat::Int16};
            list.append(makeAudioDevice(info));
        }
        return list;
    }

    std::unique_ptr<AudioPcm> open(const QByteArray &id, QAudioDevice::Mode, const QAudioFormat &format, qint64,
                                   QString *error) override {
        if (g_world->failOpen) {
            *error = QStringLiteral("refused");
            return nullptr;
        }
        g_world->openedId = id;
        g_world->openedFormat = format;
        return std::make_unique<FakePcm>(format);
    }

    QString deviceDirectory() const override { return g_world->directory; }

    AudioHeadsetControl *headsetControl() override { return g_world->withHeadset ? &m_headset : nullptr; }

private:
    // A codec whose gain moves in 0.5 dB steps from -10 to +40 dB, and whose sensing reports g_world->headsetStatus.
    class FakeHeadset : public AudioHeadsetControl {
    public:
        QString codecName() const override { return QStringLiteral("FAKE1"); }
        double minimumGain() const override { return -10.0; }
        double maximumGain() const override { return 40.0; }
        bool apply(const AudioHeadsetSettings &settings, QString *error) override {
            ++g_world->headsetApplies;
            if (g_world->headsetFails) {
                *error = QStringLiteral("codec gone");
                return false;
            }
            m_settings = settings;
            m_settings.gain = std::round(settings.gain * 2.0) / 2.0;
            return true;
        }
        AudioHeadsetSettings settings() const override { return m_settings; }
        int status() override { return g_world->headsetStatus.load(); }

    private:
        AudioHeadsetSettings m_settings;
    };
    FakeHeadset m_headset;
};

QAudioFormat stereo16(int rate = 8000) {
    QAudioFormat format;
    format.setSampleRate(rate);
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Int16);
    return format;
}

// count frames of stereo 16-bit samples: left counts up, right counts down.
QByteArray stereoPattern(int count) {
    QByteArray data(count * 4, Qt::Uninitialized);
    for (int i = 0; i < count; ++i) {
        const auto left = qint16(i);
        const auto right = qint16(-i);
        std::memcpy(data.data() + i * 4, &left, 2);
        std::memcpy(data.data() + i * 4 + 2, &right, 2);
    }
    return data;
}

void put16(QByteArray &b, quint16 v) { b.append(char(v & 0xff)).append(char(v >> 8)); }
void put32(QByteArray &b, quint32 v) {
    put16(b, quint16(v & 0xffff));
    put16(b, quint16(v >> 16));
}

QByteArray wavFile(quint16 tag, int channels, int rate, int bits, const QByteArray &samples, bool extraChunk = false) {
    QByteArray b("RIFF");
    put32(b, 0);
    b.append("WAVE");
    if (extraChunk) {
        b.append("LIST");
        put32(b, 3);
        b.append("abc").append('\0'); // odd size, padded
    }
    b.append("fmt ");
    put32(b, 16);
    put16(b, tag);
    put16(b, quint16(channels));
    put32(b, quint32(rate));
    put32(b, quint32(rate * channels * bits / 8));
    put16(b, quint16(channels * bits / 8));
    put16(b, quint16(bits));
    b.append("data");
    put32(b, quint32(samples.size()));
    b.append(samples);
    return b;
}

QString writeFile(const QTemporaryDir &dir, const QString &name, const QByteArray &data) {
    const QString path = dir.filePath(name);
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(data);
    return path;
}

void testFormat() {
    QAudioFormat format;
    CHECK(!format.isValid());
    CHECK(format.bytesPerFrame() == 0);
    format = stereo16(48000);
    CHECK(format.isValid());
    CHECK(format.bytesPerSample() == 2);
    CHECK(format.bytesPerFrame() == 4);
    CHECK(format.bytesForDuration(20000) == 3840);
    CHECK(format.durationForBytes(3840) == 20000);
    CHECK(format.framesForBytes(3843) == 960);
    CHECK(format.bytesForFrames(960) == 3840);
    CHECK(format.framesForDuration(1000000) == 48000);
    CHECK(format.durationForFrames(48) == 1000);
    CHECK(format.channelConfig() == QAudioFormat::ChannelConfigUnknown);
    CHECK(format.channelOffset(QAudioFormat::FrontRight) == 1);
    CHECK(format.channelOffset(QAudioFormat::LFE) == -1);

    format.setChannelConfig(QAudioFormat::ChannelConfigSurround5Dot1);
    CHECK(format.channelCount() == 6);
    CHECK(format.channelOffset(QAudioFormat::FrontLeft) == 0);
    CHECK(format.channelOffset(QAudioFormat::LFE) == 3);
    CHECK(format.channelOffset(QAudioFormat::BackRight) == 5);
    format.setChannelCount(1);
    CHECK(format.channelConfig() == QAudioFormat::ChannelConfigUnknown);
    CHECK(format.channelOffset(QAudioFormat::FrontCenter) == 0);
    constexpr auto quad = QAudioFormat::channelConfig(QAudioFormat::FrontLeft, QAudioFormat::FrontRight,
                                                      QAudioFormat::BackLeft, QAudioFormat::BackRight);
    CHECK(QAudioFormat::defaultChannelConfigForChannelCount(4) == quad);
    CHECK(QAudioFormat::defaultChannelConfigForChannelCount(2) == QAudioFormat::ChannelConfigStereo);
    CHECK(QAudioFormat::defaultChannelConfigForChannelCount(9) == QAudioFormat::ChannelConfigUnknown);

    CHECK(stereo16() == stereo16());
    CHECK(stereo16() != stereo16(44100));

    QAudioFormat f;
    f.setSampleFormat(QAudioFormat::Int16);
    const qint16 s16 = -16384;
    CHECK(f.normalizedSampleValue(&s16) == -0.5f);
    f.setSampleFormat(QAudioFormat::UInt8);
    const quint8 u8 = 192;
    CHECK(f.normalizedSampleValue(&u8) == 0.5f);
    f.setSampleFormat(QAudioFormat::Float);
    const float fl = 0.25f;
    CHECK(f.normalizedSampleValue(&fl) == 0.25f);
    f.setSampleFormat(QAudioFormat::Int32);
    const qint32 s32 = 1 << 30;
    CHECK(f.normalizedSampleValue(&s32) == 0.5f);
}

void testVolume() {
    using namespace QtAudio;
    CHECK(convertVolume(0.5f, LinearVolumeScale, LinearVolumeScale) == 0.5f);
    CHECK(std::fabs(convertVolume(0.125f, LinearVolumeScale, CubicVolumeScale) - 0.5f) < 1e-6f);
    CHECK(std::fabs(convertVolume(0.5f, CubicVolumeScale, LinearVolumeScale) - 0.125f) < 1e-6f);
    CHECK(std::fabs(convertVolume(0.1f, LinearVolumeScale, DecibelVolumeScale) + 20.0f) < 1e-4f);
    CHECK(std::fabs(convertVolume(-20.0f, DecibelVolumeScale, LinearVolumeScale) - 0.1f) < 1e-6f);
    CHECK(convertVolume(0.0f, LinearVolumeScale, DecibelVolumeScale) == -200.0f);
    const float log = convertVolume(0.3f, LinearVolumeScale, LogarithmicVolumeScale);
    CHECK(std::fabs(convertVolume(log, LogarithmicVolumeScale, LinearVolumeScale) - 0.3f) < 1e-5f);
    CHECK(convertVolume(-1.0f, LinearVolumeScale, CubicVolumeScale) == 0.0f);
    CHECK(int(QAudio::IdleState) == int(QtAudio::IdleState));
}

void testDevices() {
    const QList<QAudioDevice> outputs = QMediaDevices::audioOutputs();
    CHECK(outputs.size() == 1);
    const QAudioDevice out = QMediaDevices::defaultAudioOutput();
    CHECK(!out.isNull());
    CHECK(out.id() == "fake-out");
    CHECK(out.description() == QStringLiteral("Fake speakers"));
    CHECK(out.isDefault());
    CHECK(out.mode() == QAudioDevice::Output);
    CHECK(out == outputs.first());
    CHECK(out.preferredFormat() == stereo16(48000));
    CHECK(out.isFormatSupported(stereo16(48000)));
    CHECK(!out.isFormatSupported(stereo16(192000)));
    CHECK(!out.isFormatSupported(QAudioFormat()));
    CHECK(out.maximumSampleRate() == 96000);
    CHECK(out.supportedSampleFormats().size() == 4);
    CHECK(out.channelConfiguration() == QAudioFormat::ChannelConfigStereo);

    const QAudioDevice in = QMediaDevices::defaultAudioInput();
    CHECK(in.mode() == QAudioDevice::Input);
    CHECK(in != out);
    QAudioFormat floatFormat = stereo16();
    floatFormat.setSampleFormat(QAudioFormat::Float);
    CHECK(!in.isFormatSupported(floatFormat));

    QAudioDevice null;
    CHECK(null.isNull());
    CHECK(null.mode() == QAudioDevice::Null);
    CHECK(null.id().isEmpty());
    CHECK(null == QAudioDevice());
    CHECK(null != out);
    QAudioDevice copy = out;
    copy.swap(null);
    CHECK(null == out && copy.isNull());

    // Plugging a device in is noticed through the device directory.
    QMediaDevices devices;
    int outputChanges = 0;
    int inputChanges = 0;
    QObject::connect(&devices, &QMediaDevices::audioOutputsChanged, [&] { ++outputChanges; });
    QObject::connect(&devices, &QMediaDevices::audioInputsChanged, [&] { ++inputChanges; });
    g_world->secondOutput = true;
    QFile node(g_world->directory + QStringLiteral("/pcmC1D0p"));
    CHECK(node.open(QIODevice::WriteOnly));
    node.close();
    CHECK(waitFor([&] { return outputChanges == 1; }));
    CHECK(inputChanges == 0);
    CHECK(QMediaDevices::audioOutputs().size() == 2);
    CHECK(QMediaDevices::defaultAudioOutput().id() == "fake-out");
    g_world->secondOutput = false;
    node.remove();
    CHECK(waitFor([&] { return outputChanges == 2; }));
}

void testSinkPull() {
    g_world->takePlayed();
    const QByteArray data = stereoPattern(4000); // half a second
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);

    QAudioSink sink(stereo16());
    CHECK(!sink.isNull());
    CHECK(sink.format() == stereo16());
    CHECK(sink.state() == QtAudio::StoppedState);
    CHECK(sink.bufferSize() == stereo16().bytesForDuration(100000));
    QList<QtAudio::State> states;
    QObject::connect(&sink, &QAudioSink::stateChanged, [&](QtAudio::State s) { states.append(s); });
    sink.start(&buffer);
    CHECK(sink.state() == QtAudio::ActiveState);
    CHECK(sink.error() == QtAudio::NoError);
    CHECK(g_world->openedId == "fake-out");
    CHECK(g_world->openedFormat == stereo16());
    CHECK(waitFor([&] { return sink.state() == QtAudio::IdleState; }));
    CHECK(sink.error() == QtAudio::NoError); // the source ended, it did not underrun
    CHECK(g_world->takePlayed() == data);
    CHECK(sink.processedUSecs() == 500000);
    CHECK(sink.elapsedUSecs() > 0);
    CHECK(states == (QList<QtAudio::State>{QtAudio::ActiveState, QtAudio::IdleState}));
    const int drains = g_world->drains.load();
    sink.stop();
    CHECK(sink.state() == QtAudio::StoppedState);
    CHECK(waitFor([&] { return g_world->drains.load() == drains + 1; })); // the tail still plays
    CHECK(sink.processedUSecs() == 0);
    CHECK(sink.elapsedUSecs() == 0);

    // The volume scales the samples.
    QBuffer loud;
    loud.setData(stereoPattern(800));
    loud.open(QIODevice::ReadOnly);
    sink.setVolume(0.5);
    CHECK(sink.volume() == 0.5);
    sink.setVolume(2.0);
    CHECK(sink.volume() == 1.0);
    sink.setVolume(0.5);
    sink.start(&loud);
    CHECK(waitFor([&] { return sink.state() == QtAudio::IdleState; }));
    const QByteArray quiet = g_world->takePlayed();
    CHECK(quiet.size() == 3200);
    qint16 sample = 0;
    std::memcpy(&sample, quiet.constData() + 400 * 4, 2);
    CHECK(sample == 200);
    std::memcpy(&sample, quiet.constData() + 400 * 4 + 2, 2);
    CHECK(sample == -200);
    sink.reset();
    CHECK(sink.state() == QtAudio::StoppedState);
}

void testSinkPush() {
    g_world->takePlayed();
    QAudioSink sink(QMediaDevices::defaultAudioOutput(), stereo16());
    sink.setBufferSize(1000); // rounded down to whole frames
    QIODevice *io = sink.start();
    CHECK(io);
    CHECK(io->isWritable());
    CHECK(sink.bufferSize() == 1000);
    CHECK(sink.state() == QtAudio::IdleState);
    CHECK(sink.bytesFree() == 1000);
    const QByteArray data = stereoPattern(2000);
    qsizetype written = 0;
    CHECK(io->write(data.constData(), 3) == 0); // less than a frame
    while (written < data.size()) {
        const qint64 n = io->write(data.constData() + written, data.size() - written);
        CHECK(n % 4 == 0);
        written += qsizetype(n);
        if (written < data.size())
            spinEvents(2);
        CHECK(sink.state() == QtAudio::ActiveState);
    }
    CHECK(waitFor([&] { return sink.state() == QtAudio::IdleState; }));
    CHECK(sink.error() == QtAudio::UnderrunError);
    CHECK(g_world->takePlayed() == data);
    CHECK(io->write(data.constData(), 400) == 400);
    CHECK(sink.state() == QtAudio::ActiveState);
    sink.stop();
    CHECK(sink.bytesFree() == 0);
}

void testSinkSuspendAndErrors() {
    g_world->takePlayed();
    QBuffer buffer;
    buffer.setData(stereoPattern(8000));
    buffer.open(QIODevice::ReadOnly);
    QAudioSink sink(stereo16());
    sink.start(&buffer);
    CHECK(waitFor([&] { return g_world->playedSize() > 0; }));
    const int pauses = g_world->pauses.load();
    sink.suspend();
    CHECK(sink.state() == QtAudio::SuspendedState);
    CHECK(waitFor([&] { return g_world->pauses.load() == pauses + 1; }));
    spinEvents(30);
    const qsizetype held = g_world->playedSize();
    spinEvents(60);
    CHECK(g_world->playedSize() == held); // nothing plays while suspended
    sink.resume();
    CHECK(sink.state() == QtAudio::ActiveState);
    CHECK(waitFor([&] { return g_world->resumes.load() > 0; }));
    CHECK(waitFor([&] { return sink.state() == QtAudio::IdleState; }));
    CHECK(g_world->takePlayed().size() == 32000);
    const int drops = g_world->drops.load();
    sink.reset();
    CHECK(g_world->drops.load() == drops + 1);

    // A device that cannot be opened.
    g_world->failOpen = true;
    buffer.seek(0);
    sink.start(&buffer);
    CHECK(sink.state() == QtAudio::StoppedState);
    CHECK(sink.error() == QtAudio::OpenError);
    CHECK(sink.start() == nullptr);
    g_world->failOpen = false;

    // A null device, an invalid format, a source that is not readable.
    QAudioSink nowhere(QAudioDevice(), stereo16());
    CHECK(nowhere.isNull());
    nowhere.start(&buffer);
    CHECK(nowhere.error() == QtAudio::OpenError);
    QAudioSink noFormat;
    noFormat.start(&buffer);
    CHECK(noFormat.error() == QtAudio::OpenError);
    QBuffer closed;
    sink.start(&closed);
    CHECK(sink.error() == QtAudio::OpenError);

    // A device that fails while playing.
    g_world->failAfterWrites = 2;
    buffer.seek(0);
    sink.start(&buffer);
    CHECK(waitFor([&] { return sink.state() == QtAudio::StoppedState; }));
    CHECK(sink.error() == QtAudio::IOError);
    g_world->failAfterWrites = -1;
    g_world->takePlayed();
}

void testSource() {
    QAudioFormat mono;
    mono.setSampleRate(8000);
    mono.setChannelCount(1);
    mono.setSampleFormat(QAudioFormat::Int16);

    // Pull mode: recorded samples go into the buffer.
    QBuffer recording;
    recording.open(QIODevice::WriteOnly);
    QAudioSource source(mono);
    CHECK(!source.isNull());
    CHECK(source.format() == mono);
    source.start(&recording);
    CHECK(source.state() == QtAudio::ActiveState);
    CHECK(g_world->openedId == "fake-in");
    CHECK(waitFor([&] { return recording.data().size() >= 2000; }));
    source.stop();
    CHECK(source.state() == QtAudio::StoppedState);
    const QByteArray got = recording.data();
    bool counting = got.size() >= 2000;
    for (qsizetype i = 0; counting && i < got.size(); ++i)
        counting = got.at(i) == char(i & 0x7f);
    CHECK(counting);
    CHECK(source.processedUSecs() == 0);

    // Push mode: readyRead() reports samples.
    QIODevice *io = source.start();
    CHECK(io && io->isReadable());
    QByteArray pushed;
    QObject::connect(io, &QIODevice::readyRead, [&] { pushed += io->readAll(); });
    CHECK(waitFor([&] { return pushed.size() >= 2000; }));
    CHECK(pushed.at(5) == char(5));
    CHECK(source.processedUSecs() > 0);
    CHECK(source.elapsedUSecs() > 0);
    source.suspend();
    CHECK(source.state() == QtAudio::SuspendedState);
    source.resume();
    CHECK(source.state() == QtAudio::ActiveState);
    source.setVolume(0.5);
    CHECK(source.volume() == 0.5);
    source.reset();
    source.stop();
    CHECK(source.bytesAvailable() == 0);

    QAudioSource none(QAudioDevice(), mono);
    QBuffer sinkBuffer;
    sinkBuffer.open(QIODevice::WriteOnly);
    none.start(&sinkBuffer);
    CHECK(none.error() == QtAudio::OpenError);
}

void testWave(const QTemporaryDir &dir) {
    // 24-bit samples become 32-bit; an odd-sized chunk before "fmt " is skipped.
    QByteArray samples;
    for (int i = 0; i < 4; ++i) {
        const qint32 v = (i - 2) * 1000;
        samples.append(char(v & 0xff)).append(char((v >> 8) & 0xff)).append(char((v >> 16) & 0xff));
    }
    QBuffer device;
    device.setData(wavFile(1, 1, 22050, 24, samples, true));
    device.open(QIODevice::ReadOnly);
    WaveInfo info;
    QString error;
    CHECK(parseWave(&device, &info, &error));
    CHECK(info.format.sampleFormat() == QAudioFormat::Int32);
    CHECK(info.format.sampleRate() == 22050);
    CHECK(info.frames == 4);
    WaveReader reader(&device, info);
    QByteArray out(16, '\0');
    CHECK(reader.read(out.data(), 16) == 16);
    qint32 v = 0;
    std::memcpy(&v, out.constData(), 4);
    CHECK(v == -2000 * 256);
    std::memcpy(&v, out.constData() + 12, 4);
    CHECK(v == 1000 * 256);
    CHECK(reader.atEnd());

    QBuffer bad;
    bad.setData(QByteArray("RIFF\0\0\0\0AVI ", 12));
    bad.open(QIODevice::ReadOnly);
    CHECK(!parseWave(&bad, &info, &error));
    QBuffer compressed;
    compressed.setData(wavFile(2, 1, 8000, 4, QByteArray(10, '\0')));
    compressed.open(QIODevice::ReadOnly);
    CHECK(!parseWave(&compressed, &info, &error));
    CHECK(!error.isEmpty());
    (void)dir;
}

void testSoundEffect(const QTemporaryDir &dir) {
    g_world->takePlayed();
    const QByteArray pcm = stereoPattern(800); // 100 ms
    const QString path = writeFile(dir, QStringLiteral("click.wav"), wavFile(1, 2, 8000, 16, pcm));
    QSoundEffect effect;
    CHECK(effect.status() == QSoundEffect::Null);
    CHECK(QSoundEffect::supportedMimeTypes().contains(QStringLiteral("audio/x-wav")));
    QList<QSoundEffect::Status> statuses;
    int loaded = 0;
    QObject::connect(&effect, &QSoundEffect::statusChanged, [&] { statuses.append(effect.status()); });
    QObject::connect(&effect, &QSoundEffect::loadedChanged, [&] { ++loaded; });
    effect.setSource(QUrl::fromLocalFile(path));
    CHECK(effect.source() == QUrl::fromLocalFile(path));
    CHECK(statuses == (QList<QSoundEffect::Status>{QSoundEffect::Loading, QSoundEffect::Ready}));
    CHECK(effect.isLoaded() && loaded == 1);
    CHECK(effect.audioDevice().id() == "fake-out");

    int playingChanges = 0;
    QObject::connect(&effect, &QSoundEffect::playingChanged, [&] { ++playingChanges; });
    effect.play();
    CHECK(effect.isPlaying());
    CHECK(effect.loopsRemaining() == 1);
    CHECK(waitFor([&] { return !effect.isPlaying(); }));
    CHECK(playingChanges == 2);
    CHECK(effect.loopsRemaining() == 0);
    CHECK(g_world->takePlayed() == pcm);

    // Three loops, counted down.
    QList<int> remaining;
    QObject::connect(&effect, &QSoundEffect::loopsRemainingChanged, [&] { remaining.append(effect.loopsRemaining()); });
    effect.setLoopCount(3);
    CHECK(effect.loopCount() == 3);
    effect.setVolume(0.5f);
    CHECK(effect.volume() == 0.5f);
    effect.play();
    CHECK(waitFor([&] { return !effect.isPlaying(); }));
    CHECK(remaining == (QList<int>{3, 2, 1, 0}));
    const QByteArray three = g_world->takePlayed();
    CHECK(three.size() == pcm.size() * 3);
    qint16 sample = 0;
    std::memcpy(&sample, three.constData() + 600 * 4, 2);
    CHECK(sample == 300); // half volume

    // Infinite, until stop(); muted.
    effect.setLoopCount(QSoundEffect::Infinite);
    effect.setMuted(true);
    CHECK(effect.isMuted());
    effect.play();
    spinEvents(150);
    CHECK(effect.isPlaying());
    CHECK(effect.loopsRemaining() == QSoundEffect::Infinite);
    effect.stop();
    CHECK(!effect.isPlaying());
    CHECK(effect.loopsRemaining() == 0);
    const QByteArray silent = g_world->takePlayed();
    CHECK(silent.size() > pcm.size());
    CHECK(silent.count('\0') == silent.size());

    effect.setLoopCount(0);
    CHECK(effect.loopCount() == 1);
    effect.setLoopCount(-5);
    CHECK(effect.loopCount() == 1);

    // Errors, and unloading.
    effect.setSource(QUrl::fromLocalFile(dir.filePath(QStringLiteral("missing.wav"))));
    CHECK(effect.status() == QSoundEffect::Error);
    CHECK(!effect.isLoaded());
    effect.play();
    CHECK(!effect.isPlaying());
    effect.setSource(QUrl(QStringLiteral("https://example.com/a.wav")));
    CHECK(effect.status() == QSoundEffect::Error);
    effect.setSource(QUrl::fromLocalFile(writeFile(dir, QStringLiteral("empty.wav"), wavFile(1, 1, 8000, 16, {}))));
    CHECK(effect.status() == QSoundEffect::Error);
    effect.setSource(QUrl());
    CHECK(effect.status() == QSoundEffect::Null);

    // No output device: nothing plays.
    QSoundEffect nowhere(QAudioDevice{});
    nowhere.setSource(QUrl::fromLocalFile(path));
    nowhere.play();
    CHECK(!nowhere.isPlaying());
}

void testPlayer(const QTemporaryDir &dir) {
    g_world->takePlayed();
    const QByteArray pcm = stereoPattern(4000); // 500 ms
    const QString path = writeFile(dir, QStringLiteral("song.wav"), wavFile(1, 2, 8000, 16, pcm));

    QMediaPlayer player;
    CHECK(player.mediaStatus() == QMediaPlayer::NoMedia);
    CHECK(player.isAvailable());
    QAudioOutput output;
    CHECK(output.device().id() == "fake-out");
    player.setAudioOutput(&output);
    CHECK(player.audioOutput() == &output);

    QList<QMediaPlayer::MediaStatus> statuses;
    QObject::connect(&player, &QMediaPlayer::mediaStatusChanged,
                     [&](QMediaPlayer::MediaStatus s) { statuses.append(s); });
    qint64 lastPosition = -1;
    int positionChanges = 0;
    QObject::connect(&player, &QMediaPlayer::positionChanged, [&](qint64 p) {
        lastPosition = p;
        ++positionChanges;
    });
    player.setSource(QUrl::fromLocalFile(path));
    CHECK(statuses == (QList<QMediaPlayer::MediaStatus>{QMediaPlayer::LoadingMedia, QMediaPlayer::LoadedMedia}));
    CHECK(player.duration() == 500);
    CHECK(player.hasAudio() && !player.hasVideo());
    CHECK(player.isSeekable());
    CHECK(player.bufferProgress() == 1.0f);
    CHECK(player.error() == QMediaPlayer::NoError);

    player.play();
    CHECK(player.playbackState() == QMediaPlayer::PlayingState);
    CHECK(player.isPlaying());
    CHECK(player.mediaStatus() == QMediaPlayer::BufferedMedia);
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(player.playbackState() == QMediaPlayer::StoppedState);
    CHECK(player.position() == 500 && lastPosition == 500);
    CHECK(positionChanges >= 2);
    CHECK(g_world->takePlayed() == pcm);

    // Play again from the start; pause and resume; seek.
    output.setVolume(0.5f);
    player.play();
    CHECK(waitFor([&] { return player.position() >= 100; }));
    player.pause();
    CHECK(player.playbackState() == QMediaPlayer::PausedState);
    const qint64 pausedAt = player.position();
    spinEvents(80);
    CHECK(player.position() == pausedAt);
    player.setPosition(400);
    CHECK(player.position() == 400);
    CHECK(player.playbackState() == QMediaPlayer::PausedState);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    const QByteArray tail = g_world->takePlayed();
    // The last 100 ms, at half volume, end the stream.
    qint16 sample = 0;
    std::memcpy(&sample, tail.constData() + tail.size() - 4, 2);
    CHECK(sample == qint16(std::lround(3999 * 0.5)));

    // Two loops.
    player.setLoops(2);
    CHECK(player.loops() == 2);
    output.setVolume(1.0f);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(g_world->takePlayed() == pcm + pcm);
    player.setLoops(1);

    // stop() goes back to the beginning.
    player.play();
    spinEvents(50);
    player.stop();
    CHECK(player.position() == 0);
    CHECK(player.playbackState() == QMediaPlayer::StoppedState);
    CHECK(player.mediaStatus() == QMediaPlayer::LoadedMedia);
    g_world->takePlayed();

    // Without an output the position still moves, in real time.
    player.setAudioOutput(nullptr);
    player.setPosition(350);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }, 2000));
    CHECK(player.position() == 500);
    CHECK(g_world->playedSize() == 0);

    // From a device.
    QBuffer buffer;
    buffer.setData(wavFile(3, 1, 8000, 32, QByteArray(8000 * 4, '\0')));
    buffer.open(QIODevice::ReadOnly);
    player.setSourceDevice(&buffer, QUrl(QStringLiteral("memory:tone")));
    CHECK(player.sourceDevice() == &buffer);
    CHECK(player.source() == QUrl(QStringLiteral("memory:tone")));
    CHECK(player.duration() == 1000);

    // Errors.
    QList<QMediaPlayer::Error> errors;
    QObject::connect(&player, &QMediaPlayer::errorOccurred,
                     [&](QMediaPlayer::Error e, const QString &) { errors.append(e); });
    player.setSource(QUrl::fromLocalFile(dir.filePath(QStringLiteral("missing.wav"))));
    CHECK(player.mediaStatus() == QMediaPlayer::InvalidMedia);
    CHECK(player.error() == QMediaPlayer::ResourceError);
    const QString notWav = writeFile(dir, QStringLiteral("song.mp3"), QByteArray("ID3 not a wav file"));
    player.setSource(QUrl::fromLocalFile(notWav));
    CHECK(player.error() == QMediaPlayer::FormatError);
    CHECK(!player.errorString().isEmpty());
    CHECK(errors == (QList<QMediaPlayer::Error>{QMediaPlayer::ResourceError, QMediaPlayer::FormatError}));
    player.play();
    CHECK(player.playbackState() == QMediaPlayer::StoppedState);
    // An empty file ends as soon as it starts, from the event loop.
    const QString empty = writeFile(dir, QStringLiteral("empty.wav"), wavFile(1, 2, 8000, 16, QByteArray()));
    player.setAudioOutput(&output);
    player.setSource(QUrl::fromLocalFile(empty));
    CHECK(player.mediaStatus() == QMediaPlayer::LoadedMedia);
    CHECK(player.duration() == 0);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(player.playbackState() == QMediaPlayer::StoppedState);
    player.setAudioOutput(nullptr);

    player.setSource(QUrl());
    CHECK(player.mediaStatus() == QMediaPlayer::NoMedia);
    CHECK(player.duration() == 0);

    player.setPlaybackRate(2.0);
    CHECK(player.playbackRate() == 2.0);
    QObject video;
    player.setVideoOutput(&video);
    CHECK(player.videoOutput() == &video);

    // The output goes away while playing.
    auto *temporary = new QAudioOutput;
    player.setSource(QUrl::fromLocalFile(path));
    player.setAudioOutput(temporary);
    player.play();
    spinEvents(30);
    delete temporary;
    CHECK(player.audioOutput() == nullptr);
    CHECK(player.isPlaying());
    player.stop();
    g_world->takePlayed();
}

void testAudioOutput() {
    QAudioOutput output;
    int volumeChanges = 0;
    int mutedChanges = 0;
    int deviceChanges = 0;
    QObject::connect(&output, &QAudioOutput::volumeChanged, [&](float) { ++volumeChanges; });
    QObject::connect(&output, &QAudioOutput::mutedChanged, [&](bool) { ++mutedChanges; });
    QObject::connect(&output, &QAudioOutput::deviceChanged, [&] { ++deviceChanges; });
    CHECK(output.volume() == 1.0f);
    output.setVolume(1.5f);
    CHECK(output.volume() == 1.0f && volumeChanges == 0);
    output.setVolume(0.25f);
    CHECK(output.volume() == 0.25f && volumeChanges == 1);
    output.setMuted(true);
    output.setMuted(true);
    CHECK(output.isMuted() && mutedChanges == 1);
    g_world->secondOutput = true;
    output.setDevice(QMediaDevices::audioOutputs().at(1));
    CHECK(output.device().id() == "fake-out-2" && deviceChanges == 1);
    output.setDevice(QAudioDevice());
    CHECK(output.device().id() == "fake-out" && deviceChanges == 2);
    g_world->secondOutput = false;
}

void testPlaybackRate(const QTemporaryDir &dir) {
    g_world->takePlayed();
    const QByteArray pcm = stereoPattern(4000); // 500 ms
    const QString path = writeFile(dir, QStringLiteral("rate.wav"), wavFile(1, 2, 8000, 16, pcm));
    QMediaPlayer player;
    QAudioOutput output;
    player.setAudioOutput(&output);
    player.setSource(QUrl::fromLocalFile(path));

    // Twice as fast: half as many frames, every other one of the source.
    QList<qreal> rates;
    QObject::connect(&player, &QMediaPlayer::playbackRateChanged, [&](qreal r) { rates.append(r); });
    player.setPlaybackRate(2.0);
    CHECK(player.playbackRate() == 2.0);
    QElapsedTimer clock;
    clock.start();
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(player.position() == 500);
    const QByteArray fast = g_world->takePlayed();
    CHECK(std::abs(fast.size() / 4 - 2000) <= 2);
    qint16 left = 0;
    std::memcpy(&left, fast.constData() + 100 * 4, 2);
    CHECK(left == 200);
    std::memcpy(&left, fast.constData() + 100 * 4 + 2, 2);
    CHECK(left == -200);

    // Half speed: twice as many frames, interpolated between those of the source.
    player.setPlaybackRate(0.5);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    const QByteArray slow = g_world->takePlayed();
    CHECK(std::abs(slow.size() / 4 - 8000) <= 4);
    std::memcpy(&left, slow.constData() + 201 * 4, 2);
    CHECK(left == 100 || left == 101); // halfway between frames 100 and 101

    // Changing the rate while playing goes on from the same position.
    player.setPlaybackRate(1.0);
    player.play();
    CHECK(waitFor([&] { return player.position() >= 100; }));
    player.setPlaybackRate(4.0);
    CHECK(player.isPlaying());
    CHECK(player.position() >= 100 && player.position() < 400);
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(rates == (QList<qreal>{2.0, 0.5, 1.0, 4.0}));

    // Without an output, the clock runs at the rate too.
    player.setAudioOutput(nullptr);
    player.setPlaybackRate(8.0);
    clock.restart();
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(clock.elapsed() < 400);
    player.setPlaybackRate(-1.0); // stored, played at 0.125
    CHECK(player.playbackRate() == -1.0);
    g_world->takePlayed();
}

#ifdef NT_HAVE_FFMPEG
// Makes a 2 s, 320x240 clip at 25 frames a second with a 440 Hz tone, with the ffmpeg program: H.264 and AAC in
// MP4, or MPEG-4 part 2 where there is no H.264 encoder. Returns an empty string without the program.
QString makeClip(const QTemporaryDir &dir) {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        return QString();
    const QString path = dir.filePath(QStringLiteral("clip.mp4"));
    for (const char *codec : {"libx264", "mpeg4"}) {
        const int code = QProcess::execute(
            ffmpeg, {QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
                     QStringLiteral("lavfi"), QStringLiteral("-i"),
                     QStringLiteral("testsrc=size=320x240:rate=25:duration=2"), QStringLiteral("-f"),
                     QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=frequency=440:duration=2"),
                     QStringLiteral("-c:v"), QString::fromLatin1(codec), QStringLiteral("-pix_fmt"),
                     QStringLiteral("yuv420p"), QStringLiteral("-c:a"), QStringLiteral("aac"), path});
        if (code == 0 && QFileInfo(path).size() > 0)
            return path;
    }
    return QString();
}
#endif

// The FFmpeg backend: video into a sink, compressed audio through the fake output at four times real time.
void testFfmpegPlayer(const QTemporaryDir &dir) {
#ifndef NT_HAVE_FFMPEG
    Q_UNUSED(dir);
    std::printf("SKIP FFmpeg player tests: Nt was built without FFmpeg\n");
#else
    const QString clip = makeClip(dir);
    if (clip.isEmpty()) {
        std::printf("SKIP FFmpeg player tests: the ffmpeg program is not there to make a test clip\n");
        return;
    }
    g_world->takePlayed();
    QMediaPlayer player;
    QAudioOutput output;
    player.setAudioOutput(&output);
    QVideoSink sink;
    player.setVideoSink(&sink);
    CHECK(player.videoSink() == &sink);
    // The pictures; the empty frame the player sends when it stops or reaches the end (which clears a VideoOutput,
    // as Qt does) is counted apart.
    QList<qint64> starts;
    QSize frameSize;
    QVideoFrame lastFrame;
    int cleared = 0;
    QObject::connect(&sink, &QVideoSink::videoFrameChanged, [&](const QVideoFrame &frame) {
        if (!frame.isValid()) {
            ++cleared;
            return;
        }
        starts.append(frame.startTime());
        frameSize = frame.size();
        lastFrame = frame;
    });
    QList<QMediaPlayer::MediaStatus> statuses;
    QObject::connect(&player, &QMediaPlayer::mediaStatusChanged,
                     [&](QMediaPlayer::MediaStatus s) { statuses.append(s); });
    int videoChanges = 0;
    QObject::connect(&player, &QMediaPlayer::hasVideoChanged, [&](bool) { ++videoChanges; });

    // Loads.
    player.setSource(QUrl::fromLocalFile(clip));
    CHECK(statuses == (QList<QMediaPlayer::MediaStatus>{QMediaPlayer::LoadingMedia, QMediaPlayer::LoadedMedia}));
    CHECK(player.error() == QMediaPlayer::NoError);
    CHECK(std::abs(player.duration() - 2000) <= 100);
    CHECK(player.hasVideo() && player.hasAudio());
    CHECK(videoChanges == 1);
    CHECK(player.isSeekable());
    const QMediaMetaData meta = player.metaData();
    CHECK(meta.value(QMediaMetaData::Resolution).toSize() == QSize(320, 240));
    CHECK(meta.value(QMediaMetaData::FileFormat).value<QMediaFormat::FileFormat>() == QMediaFormat::MPEG4);
    const auto codec = meta.value(QMediaMetaData::VideoCodec).value<QMediaFormat::VideoCodec>();
    CHECK(codec == QMediaFormat::VideoCodec::H264 || codec == QMediaFormat::VideoCodec::MPEG4);
    CHECK(meta.value(QMediaMetaData::AudioCodec).value<QMediaFormat::AudioCodec>() == QMediaFormat::AudioCodec::AAC);

    // Plays to the end, with frames in order and sound on the output.
    player.play();
    CHECK(player.mediaStatus() == QMediaPlayer::BufferedMedia);
    CHECK(waitFor([&] { return player.position() > 0; }));
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(player.playbackState() == QMediaPlayer::StoppedState);
    CHECK(player.position() == player.duration());
    CHECK(starts.size() >= 5);
    CHECK(frameSize == QSize(320, 240));
    CHECK(cleared == 1 && !sink.videoFrame().isValid()); // the end cleared the output
    CHECK(std::is_sorted(starts.begin(), starts.end()));
    CHECK(!starts.isEmpty() && starts.first() < 100000 && starts.last() >= 1800000);
    // 2 s of 48 kHz stereo 16-bit, give or take the encoder's padding.
    CHECK(std::abs(g_world->takePlayed().size() - 2 * 48000 * 4) <= 48000 * 4 / 10);
    const QImage picture = lastFrame.toImage();
    CHECK(picture.size() == QSize(320, 240));

    // Two loops: the times go back to the start once.
    starts.clear();
    player.setLoops(2);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    int wraps = 0;
    for (qsizetype i = 1; i < starts.size(); ++i)
        wraps += starts[i] < starts[i - 1] ? 1 : 0;
    CHECK(wraps == 1);
    CHECK(std::abs(g_world->takePlayed().size() - 4 * 48000 * 4) <= 48000 * 4 / 5);
    player.setLoops(QMediaPlayer::Once);

    // Seeking while playing: the next frame is from where it went.
    player.play();
    CHECK(waitFor([&] { return !starts.isEmpty() && player.position() > 100; }));
    player.setPosition(1000);
    starts.clear();
    CHECK(waitFor([&] { return !starts.isEmpty(); }));
    CHECK(!starts.isEmpty() && starts.first() >= 960000);
    CHECK(player.position() >= 1000);

    // Pausing holds the position; a seek while paused shows the frame there.
    player.pause();
    CHECK(player.playbackState() == QMediaPlayer::PausedState);
    const qint64 pausedAt = player.position();
    spinEvents(80);
    CHECK(player.position() == pausedAt);
    starts.clear();
    player.setPosition(400);
    CHECK(waitFor([&] { return !starts.isEmpty(); }));
    CHECK(!starts.isEmpty() && starts.first() >= 360000 && starts.first() < 500000);
    CHECK(player.position() == 400);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));

    // Without an audio output the clock is the wall clock.
    player.setAudioOutput(nullptr);
    player.setPosition(1600);
    QElapsedTimer wall;
    wall.start();
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(wall.elapsed() >= 300);
    player.setAudioOutput(&output);
    g_world->takePlayed();

    // From a buffer.
    QFile file(clip);
    CHECK(file.open(QIODevice::ReadOnly));
    QBuffer buffer;
    buffer.setData(file.readAll());
    buffer.open(QIODevice::ReadOnly);
    player.setSourceDevice(&buffer, QUrl(QStringLiteral("memory:clip")));
    CHECK(player.mediaStatus() == QMediaPlayer::LoadedMedia);
    CHECK(player.hasVideo());
    starts.clear();
    player.setPosition(1500);
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(!starts.isEmpty() && starts.first() >= 1460000);

    // Not media.
    QList<QMediaPlayer::Error> errors;
    QObject::connect(&player, &QMediaPlayer::errorOccurred,
                     [&](QMediaPlayer::Error e, const QString &) { errors.append(e); });
    const QString text = writeFile(dir, QStringLiteral("notes.txt"), QByteArray("these are not moving pictures\n"));
    player.setSource(QUrl::fromLocalFile(text));
    CHECK(player.mediaStatus() == QMediaPlayer::InvalidMedia);
    CHECK(player.error() == QMediaPlayer::FormatError);
    CHECK(errors == QList<QMediaPlayer::Error>{QMediaPlayer::FormatError});
    CHECK(!player.hasVideo() && videoChanges == 4); // on, off, on (buffer), off

    // Destroying the sink, then the player, while playing.
    {
        auto *transient = new QVideoSink;
        auto *p = new QMediaPlayer;
        p->setAudioOutput(&output);
        p->setVideoOutput(transient);
        p->setSource(QUrl::fromLocalFile(clip));
        p->play();
        CHECK(waitFor([&] { return p->position() > 50; }));
        delete transient;
        spinEvents(50);
        CHECK(p->videoSink() == nullptr);
        CHECK(p->isPlaying());
        delete p;
    }
    spinEvents(20);
    g_world->takePlayed();
#endif
}

#ifdef NT_HAVE_FFMPEG
std::mutex g_logMutex;
QStringList g_mediaLog;
QtMessageHandler g_previousHandler = nullptr;

void captureMediaLog(QtMsgType type, const QMessageLogContext &context, const QString &message) {
    if (context.category && std::strcmp(context.category, "nt.multimedia") == 0) {
        const std::lock_guard<std::mutex> lock(g_logMutex);
        g_mediaLog.append(message);
    }
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

// Plays the clip with NT_MEDIA_HWDECODE set to mode; returns the decoder log line, the frames' pixel formats in
// frameFormats.
QString playWithDecoder(const QString &clip, const char *mode, QList<QVideoFrameFormat::PixelFormat> *frameFormats) {
    qputenv("NT_MEDIA_HWDECODE", mode);
    {
        const std::lock_guard<std::mutex> lock(g_logMutex);
        g_mediaLog.clear();
    }
    QMediaPlayer player;
    QAudioOutput output;
    player.setAudioOutput(&output);
    QVideoSink sink;
    player.setVideoSink(&sink);
    QList<qint64> starts;
    bool sized = true;
    QObject::connect(&sink, &QVideoSink::videoFrameChanged, [&](const QVideoFrame &frame) {
        if (!frame.isValid())
            return; // the end clears the output
        starts.append(frame.startTime());
        frameFormats->append(frame.pixelFormat());
        sized = sized && frame.size() == QSize(320, 240);
    });
    player.setSource(QUrl::fromLocalFile(clip));
    player.play();
    CHECK(waitFor([&] { return player.mediaStatus() == QMediaPlayer::EndOfMedia; }));
    CHECK(starts.size() >= 5);
    CHECK(sized);
    CHECK(std::is_sorted(starts.begin(), starts.end()));
    CHECK(!starts.isEmpty() && starts.last() >= 1800000);
    if (g_defaultHwDecode)
        qputenv("NT_MEDIA_HWDECODE", g_defaultHwDecode);
    else
        qunsetenv("NT_MEDIA_HWDECODE");
    g_world->takePlayed();
    const std::lock_guard<std::mutex> lock(g_logMutex);
    for (const QString &line : g_mediaLog)
        if (line.contains(QStringLiteral("video decoder")))
            return line;
    return QString();
}
#endif

// Software decoding when asked for, and VA-API where the machine has it.
void testFfmpegDecoders(const QTemporaryDir &dir) {
#ifndef NT_HAVE_FFMPEG
    Q_UNUSED(dir);
#else
    const QString clip = QFileInfo::exists(dir.filePath(QStringLiteral("clip.mp4")))
                             ? dir.filePath(QStringLiteral("clip.mp4"))
                             : makeClip(dir);
    if (clip.isEmpty()) {
        std::printf("SKIP FFmpeg decoder tests: the ffmpeg program is not there to make a test clip\n");
        return;
    }
    g_previousHandler = qInstallMessageHandler(captureMediaLog);

    QList<QVideoFrameFormat::PixelFormat> formats;
    const QString software = playWithDecoder(clip, "none", &formats);
    CHECK(software.endsWith(QStringLiteral(", software")));
    CHECK(!formats.isEmpty() && !formats.contains(QVideoFrameFormat::Format_NV12));

    if (g_defaultHwDecode) {
        std::printf("SKIP VA-API decoding: the VA-API driver is not clean under AddressSanitizer\n");
    } else if (QDir(QStringLiteral("/dev/dri")).entryList({QStringLiteral("renderD*")}, QDir::System).isEmpty()) {
        std::printf("SKIP VA-API decoding: no DRM render node\n");
    } else {
        formats.clear();
        const QString hardware = playWithDecoder(clip, "vaapi", &formats);
        if (!hardware.contains(QStringLiteral("VA-API on"))) {
            std::printf("SKIP VA-API decoding: the device cannot decode the clip (%s)\n", qPrintable(hardware));
        } else {
            std::printf("%s\n", qPrintable(hardware));
            CHECK(!formats.isEmpty() && formats.count(QVideoFrameFormat::Format_NV12) == formats.size());
        }
    }
    qInstallMessageHandler(g_previousHandler);
#endif
}

void testMetaData(const QTemporaryDir &dir) {
    // A LIST/INFO chunk before the samples.
    QByteArray info("INFO");
    auto tag = [&info](const char *id, const QByteArray &text) {
        info.append(id);
        put32(info, quint32(text.size() + 1));
        info.append(text).append('\0');
        if ((text.size() + 1) % 2)
            info.append('\0');
    };
    tag("INAM", "Morning briefing");
    tag("IART", "The Crew");
    tag("ICRD", "2026-11-13");
    tag("ITRK", "7");
    tag("ICMT", "odd");
    QByteArray file = wavFile(1, 1, 8000, 16, QByteArray(1600, '\0'));
    QByteArray list("LIST");
    put32(list, quint32(info.size()));
    file.insert(36, list + info);
    const QString path = writeFile(dir, QStringLiteral("tagged.wav"), file);

    QMediaPlayer player;
    int changes = 0;
    QObject::connect(&player, &QMediaPlayer::metaDataChanged, [&] { ++changes; });
    CHECK(player.metaData().isEmpty());
    player.setSource(QUrl::fromLocalFile(path));
    CHECK(changes == 1);
    CHECK(player.duration() == 100);
    const QMediaMetaData meta = player.metaData();
    CHECK(meta.value(QMediaMetaData::Title).toString() == QStringLiteral("Morning briefing"));
    CHECK(meta.stringValue(QMediaMetaData::ContributingArtist) == QStringLiteral("The Crew"));
    CHECK(meta.value(QMediaMetaData::Date).toDate() == QDate(2026, 11, 13));
    CHECK(meta.stringValue(QMediaMetaData::Date) == QStringLiteral("2026-11-13"));
    CHECK(meta.value(QMediaMetaData::TrackNumber).toInt() == 7);
    CHECK(meta.value(QMediaMetaData::Comment).toString() == QStringLiteral("odd"));
    CHECK(meta.value(QMediaMetaData::Duration).toLongLong() == 100);
    CHECK(meta.value(QMediaMetaData::FileFormat).value<QMediaFormat::FileFormat>() == QMediaFormat::Wave);
    CHECK(meta.stringValue(QMediaMetaData::FileFormat) == QStringLiteral("Wave"));
    CHECK(meta.stringValue(QMediaMetaData::AudioCodec) == QStringLiteral("Wave"));
    CHECK(meta.value(QMediaMetaData::AudioBitRate).toInt() == 128000);
    CHECK(!meta.keys().contains(QMediaMetaData::Genre));
    player.setSource(QUrl());
    CHECK(changes == 2 && player.metaData().isEmpty());

    QMediaMetaData m;
    CHECK(m.isEmpty());
    m[QMediaMetaData::Genre] = QStringLiteral("News");
    m.insert(QMediaMetaData::Title, QStringLiteral("x"));
    CHECK(m.keys() == (QList<QMediaMetaData::Key>{QMediaMetaData::Title, QMediaMetaData::Genre}));
    QMediaMetaData copy = m;
    CHECK(copy == m);
    copy.remove(QMediaMetaData::Genre);
    CHECK(copy != m);
    m.clear();
    CHECK(m.isEmpty() && !m.value(QMediaMetaData::Title).isValid());
    CHECK(QMediaMetaData::metaDataKeyToString(QMediaMetaData::AlbumTitle) == QStringLiteral("Album title"));
}

void testMonitor() {
    g_world->takePlayed();
    QMediaCaptureSession session;
    QAudioInput input;
    QAudioOutput output;
    session.setAudioInput(&input);
    spinEvents(50);
    CHECK(g_world->playedSize() == 0); // no output yet
    session.setAudioOutput(&output);
    CHECK(session.audioOutput() == &output);
    CHECK(waitFor([&] { return g_world->playedSize() >= 2000; }));
    // The input's counting pattern reaches the output.
    const QByteArray heard = g_world->takePlayed();
    bool counting = true;
    for (qsizetype i = 1; counting && i < heard.size(); ++i)
        counting = heard.at(i) == char((heard.at(i - 1) + 1) & 0x7f) || heard.at(i) == 0;
    CHECK(counting);
    output.setMuted(true);
    spinEvents(80);
    g_world->takePlayed();
    CHECK(waitFor([&] { return g_world->playedSize() >= 400; }));
    const QByteArray muted = g_world->takePlayed();
    CHECK(muted.count('\0') == muted.size());
    session.setAudioOutput(nullptr);
    spinEvents(50);
    g_world->takePlayed();
    spinEvents(80);
    CHECK(g_world->playedSize() == 0);
    // An input that goes away stops the monitor.
    auto *temporary = new QAudioOutput;
    session.setAudioOutput(temporary);
    CHECK(waitFor([&] { return g_world->playedSize() > 0; }));
    delete temporary;
    CHECK(session.audioOutput() == nullptr);
    spinEvents(50);
    g_world->takePlayed();
    spinEvents(50);
    CHECK(g_world->playedSize() == 0);
}

void testSplitGain() {
    // The closest sum wins; of equally close pairs, the least boost.
    const std::vector<double> boost{0, 10, 20, 30};
    std::vector<double> capture;
    for (int i = 0; i <= 63; ++i)
        capture.push_back(-17.25 + 0.75 * i);
    std::size_t b = 99;
    std::size_t c = 99;
    CHECK(splitGain(boost, capture, 0.0, &b, &c) == 0.0);
    CHECK(b == 0 && c == 23);
    CHECK(splitGain(boost, capture, 36.0, &b, &c) == 36.0);
    CHECK(b == 3 && c == 31); // 30 dB of boost and 6 dB of capture: exact, where less boost misses by 0.25 dB
    CHECK(splitGain(boost, capture, 100.0, &b, &c) == 60.0);
    CHECK(b == 3 && c == 63);
    CHECK(splitGain(boost, capture, -40.0, &b, &c) == -17.25);
    CHECK(splitGain(boost, capture, 1.1, &b, &c) == 1.0); // 10 dB of boost and -9 dB of capture
    CHECK(b == 1 && c == 11);
    // A missing stage is one step of 0 dB.
    CHECK(splitGain({}, capture, 3.0, &b, &c) == 3.0);
    CHECK(b == 0);
    CHECK(splitGain({}, {}, 5.0, &b, &c) == 0.0);
    // The WM8962: PGA from -23.25 dB in 0.75 dB steps, then a boost of 0 to 30 dB in uneven steps.
    std::vector<double> pga;
    for (int i = 0; i <= 63; ++i)
        pga.push_back(-23.25 + 0.75 * i);
    CHECK(splitGain({0, 6, 13, 18, 20, 24, 27, 30}, pga, 54.0, &b, &c) == 54.0);
    CHECK(b == 7 && c == 63);
    CHECK(splitGain({0, 6, 13, 18, 20, 24, 27, 30}, pga, 24.0, &b, &c) == 24.0);
    CHECK(b == 0);
}

void testHeadset() {
    {
        // Without a codec that can be controlled, the settings are only stored.
        g_world->withHeadset = false;
        QAudioHeadset headset;
        CHECK(!headset.isAvailable());
        CHECK(headset.codecName().isEmpty());
        CHECK(headset.pollInterval() == 0);
        headset.setMicrophoneImpedance(150);
        CHECK(headset.microphoneImpedance() == 150);
        CHECK(headset.microphoneBias() == QAudioHeadset::BiasOff);
        CHECK(!headset.isMicrophoneConnected());
    }

    g_world->withHeadset = true;
    g_world->headsetApplies = 0;
    QAudioHeadset headset;
    CHECK(headset.isAvailable());
    CHECK(headset.codecName() == QStringLiteral("FAKE1"));
    CHECK(headset.microphoneBias() == QAudioHeadset::BiasHigh);
    CHECK(headset.microphoneChannel() == QAudioHeadset::RightChannel);
    CHECK(headset.microphoneInput() == 3);
    CHECK(headset.minimumMicrophoneGain() == -10.0f && headset.maximumMicrophoneGain() == 40.0f);
    CHECK(headset.pollInterval() == 100);

    int impedanceSignals = 0;
    int biasSignals = 0;
    QList<float> gains;
    QObject::connect(&headset, &QAudioHeadset::microphoneImpedanceChanged, [&](int) { ++impedanceSignals; });
    QObject::connect(&headset, &QAudioHeadset::microphoneBiasChanged,
                     [&](QAudioHeadset::MicrophoneBias) { ++biasSignals; });
    QObject::connect(&headset, &QAudioHeadset::microphoneGainChanged, [&](float gain) { gains.append(gain); });

    // A dynamic microphone: no bias and more gain; an electret one: bias and less.
    headset.setMicrophoneImpedance(150);
    CHECK(headset.microphoneImpedance() == 150);
    CHECK(headset.microphoneBias() == QAudioHeadset::BiasOff);
    CHECK(headset.microphoneGain() == 36.0f);
    CHECK(impedanceSignals == 1 && biasSignals == 1 && gains == QList<float>{36.0f});
    headset.setMicrophoneImpedance(2200);
    CHECK(headset.microphoneBias() == QAudioHeadset::BiasHigh);
    CHECK(headset.microphoneGain() == 24.0f);
    CHECK(impedanceSignals == 2 && biasSignals == 2);
    // Zero keeps the bias and gain.
    headset.setMicrophoneImpedance(0);
    CHECK(headset.microphoneImpedance() == 0 && headset.microphoneGain() == 24.0f);

    // The gain is clamped to the codec's range and rounded to its step; setting the same again emits nothing.
    headset.setMicrophoneGain(80.0f);
    CHECK(headset.microphoneGain() == 40.0f);
    headset.setMicrophoneGain(12.3f);
    CHECK(headset.microphoneGain() == 12.5f);
    const qsizetype gainSignals = gains.size();
    headset.setMicrophoneGain(12.5f);
    CHECK(gains.size() == gainSignals);

    headset.setMicrophoneBias(QAudioHeadset::BiasLow);
    CHECK(headset.microphoneBias() == QAudioHeadset::BiasLow);
    headset.setMicrophoneChannel(QAudioHeadset::LeftChannel);
    CHECK(headset.microphoneChannel() == QAudioHeadset::LeftChannel);
    headset.setMicrophoneInput(1);
    CHECK(headset.microphoneInput() == 1);
    const int applies = g_world->headsetApplies;
    headset.setMicrophoneInput(5); // not a pin
    CHECK(headset.microphoneInput() == 1 && g_world->headsetApplies == applies);

    // Settings belong to the codec: a second object sees them.
    {
        QAudioHeadset other;
        CHECK(other.microphoneInput() == 1 && other.microphoneBias() == QAudioHeadset::BiasLow);
    }

    // What the codec senses is polled.
    QList<bool> connected;
    QList<bool> pressed;
    QObject::connect(&headset, &QAudioHeadset::microphoneConnectedChanged, [&](bool on) { connected.append(on); });
    QObject::connect(&headset, &QAudioHeadset::buttonPressedChanged, [&](bool on) { pressed.append(on); });
    headset.setPollInterval(10);
    CHECK(headset.pollInterval() == 10);
    g_world->headsetStatus = AudioHeadsetControl::MicrophonePresent;
    CHECK(waitFor([&] { return headset.isMicrophoneConnected(); }));
    g_world->headsetStatus = AudioHeadsetControl::MicrophonePresent | AudioHeadsetControl::ButtonPressed;
    CHECK(waitFor([&] { return headset.isButtonPressed(); }));
    g_world->headsetStatus = AudioHeadsetControl::MicrophonePresent;
    CHECK(waitFor([&] { return !headset.isButtonPressed(); }));
    // A button without a microphone is not a button.
    g_world->headsetStatus = AudioHeadsetControl::ButtonPressed;
    CHECK(waitFor([&] { return !headset.isMicrophoneConnected(); }));
    CHECK(!headset.isButtonPressed());
    CHECK((connected == QList<bool>{true, false}));
    CHECK((pressed == QList<bool>{true, false}));
    headset.setPollInterval(0);
    CHECK(headset.pollInterval() == 0);
    g_world->headsetStatus = AudioHeadsetControl::MicrophonePresent;
    spinEvents(50);
    CHECK(!headset.isMicrophoneConnected());

    // A codec that cannot be reached keeps the old settings and reports the error.
    int errors = 0;
    QObject::connect(&headset, &QAudioHeadset::errorOccurred, [&] { ++errors; });
    g_world->headsetFails = true;
    headset.setMicrophoneGain(3.0f);
    CHECK(errors == 1);
    CHECK(headset.errorString() == QStringLiteral("codec gone"));
    CHECK(headset.microphoneGain() == 12.5f);
    g_world->headsetFails = false;
    g_world->headsetStatus = 0;
    g_world->withHeadset = false;
}

void testAlsa() {
    // The real backend lists devices, or none where ALSA is missing, without failing.
    auto alsa = createPlatformAudioBackend();
    const QList<QAudioDevice> outputs = alsa->devices(QAudioDevice::Output);
    for (const QAudioDevice &device : outputs)
        CHECK(device.mode() == QAudioDevice::Output && !device.id().isEmpty());
    CHECK(outputs.isEmpty() || outputs.first().isDefault());
    CHECK(alsa->devices(QAudioDevice::Null).isEmpty());
    // The headset control of the real mixer, if a card has one: only read, so the machine's settings stay as they are.
    if (AudioHeadsetControl *headset = alsa->headsetControl()) {
        CHECK(headset->minimumGain() <= headset->maximumGain());
        const AudioHeadsetSettings settings = headset->settings();
        CHECK(settings.gain >= headset->minimumGain() - 0.01 && settings.gain <= headset->maximumGain() + 0.01);
        CHECK(settings.input >= 1 && settings.input <= 4);
        const int status = headset->status();
        CHECK(status == -1 ||
              (status & ~(AudioHeadsetControl::MicrophonePresent | AudioHeadsetControl::ButtonPressed)) == 0);
        std::printf("ALSA headset control: %s, %.2f to %.2f dB, now %.2f dB, status %d\n",
                    qPrintable(headset->codecName()), headset->minimumGain(), headset->maximumGain(), settings.gain,
                    status);
    }
}

} // namespace

int main(int argc, char **argv) {
    if (g_defaultHwDecode)
        qputenv("NT_MEDIA_HWDECODE", g_defaultHwDecode);
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    FakeWorld world;
    world.directory = dir.filePath(QStringLiteral("snd"));
    QDir().mkpath(world.directory);
    g_world = &world;
    testAlsa();
    setAudioBackend(std::make_unique<FakeBackend>());

    testFormat();
    testVolume();
    testDevices();
    testSinkPull();
    testSinkPush();
    testSinkSuspendAndErrors();
    testSource();
    testSplitGain();
    testHeadset();
    testWave(dir);
    testSoundEffect(dir);
    testAudioOutput();
    testPlayer(dir);
    testPlaybackRate(dir);
    testMetaData(dir);
    testFfmpegPlayer(dir);
    testFfmpegDecoders(dir);
    testMonitor();

    spinEvents(50); // let detached drains finish
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all multimedia tests passed\n");
    return 0;
}
