// MIT License - see LICENSE
//
// The "whisper" engine: whisper.cpp (github.com/ggml-org/whisper.cpp, MIT), loaded at run time with dlopen
// (libwhisper.so.1), so that Nt neither links it nor needs it to run; whisper.h, found when Nt is built, gives the
// types. The sound comes from a recording program (pw-record, parecord or arecord) as 16 kHz mono 16-bit samples on
// its standard output. A simple level detector notices the speaker start and stop; then the samples go to
// whisper_full() on a thread of their own, and the text comes back to the thread of the QSpeechToText. Whisper works
// on whole utterances, so there are no partial results. The model is loaded once, on the first utterance.

#include "qspeechtotextengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpointer.h>
#include <QtCore/qprocess.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qthread.h>
#include <QtCore/qtimer.h>

#include <whisper.h>

#include <dlfcn.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <utility>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

constexpr int kRate = 16000;        // what whisper hears
constexpr int kFrame = kRate / 50;  // 20 ms, for the level detector
constexpr int kStartFrames = 3;     // this much sound above the threshold is speech
constexpr int kEndSilenceMs = 1000; // the speaker has stopped after this much quiet
constexpr int kNoSpeechMs = 8000;   // nothing said in this time: nothing heard
constexpr int kMaxMs = 30000;       // one utterance is at most this long
constexpr double kMinLevel = 350.0; // the threshold never goes below this (of 32768)

struct Whisper {
    void *library = nullptr;
    decltype(&whisper_context_default_params) contextDefaults = nullptr;
    decltype(&whisper_init_from_file_with_params) init = nullptr;
    decltype(&whisper_free) free = nullptr;
    decltype(&whisper_full_default_params) fullDefaults = nullptr;
    decltype(&whisper_full) full = nullptr;
    decltype(&whisper_full_n_segments) segments = nullptr;
    decltype(&whisper_full_get_segment_text) segmentText = nullptr;
    decltype(&whisper_is_multilingual) multilingual = nullptr;
    decltype(&whisper_lang_max_id) langMax = nullptr;
    decltype(&whisper_lang_str) langStr = nullptr;
    decltype(&whisper_log_set) logSet = nullptr;
    bool ok = false;
};

template <typename T> bool resolve(void *library, T &function, const char *name) {
    function = reinterpret_cast<T>(dlsym(library, name)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    return function != nullptr;
}

void quiet(enum ggml_log_level, const char *, void *) {}

const Whisper &whisper() {
    static const Whisper w = [] {
        Whisper l;
        l.library = dlopen("libwhisper.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!l.library)
            l.library = dlopen("libwhisper.so", RTLD_NOW | RTLD_LOCAL);
        if (!l.library)
            return l;
        l.ok =
            resolve(l.library, l.contextDefaults, "whisper_context_default_params") &&
            resolve(l.library, l.init, "whisper_init_from_file_with_params") &&
            resolve(l.library, l.free, "whisper_free") &&
            resolve(l.library, l.fullDefaults, "whisper_full_default_params") &&
            resolve(l.library, l.full, "whisper_full") && resolve(l.library, l.segments, "whisper_full_n_segments") &&
            resolve(l.library, l.segmentText, "whisper_full_get_segment_text") &&
            resolve(l.library, l.multilingual, "whisper_is_multilingual") &&
            resolve(l.library, l.langMax, "whisper_lang_max_id") && resolve(l.library, l.langStr, "whisper_lang_str");
        if (l.ok && resolve(l.library, l.logSet, "whisper_log_set"))
            l.logSet(&quiet, nullptr); // whisper.cpp writes a lot to stderr otherwise
        return l;
    }();
    return w;
}

QStringList modelDirs() {
    QStringList dirs;
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        dirs << QDir(d).filePath(QStringLiteral("whisper"));
    return dirs;
}

// The ggml model to use: the one asked for, or the best one found for the language. English-only models (".en")
// are preferred for English, and base is preferred to the others: it is quick on a CPU and good enough for
// questions; then small, tiny, medium and large.
QString findModel(const QVariantMap &params, const QLocale &locale) {
    QString given = params.value(QStringLiteral("model")).toString();
    if (given.isEmpty())
        given = qEnvironmentVariable("NT_WHISPER_MODEL");
    if (!given.isEmpty())
        return QFileInfo::exists(given) ? given : QString();
    const bool english = locale.language() == QLocale::English;
    static const QStringList sizes = {QStringLiteral("base"), QStringLiteral("small"), QStringLiteral("tiny"),
                                      QStringLiteral("medium"), QStringLiteral("large")};
    QString best;
    int bestScore = -1;
    for (const QString &dir : modelDirs()) {
        const QStringList files = QDir(dir).entryList({QStringLiteral("ggml-*.bin")}, QDir::Files, QDir::Name);
        for (const QString &file : files) {
            const QString name = file.mid(5, file.size() - 9); // "base.en", "small", "large-v3-q5_0"
            const bool englishOnly = name.contains(QLatin1String(".en"));
            if (englishOnly && !english)
                continue;
            qsizetype size = sizes.size();
            for (qsizetype i = 0; i < sizes.size(); ++i) {
                if (name.startsWith(sizes.at(i))) {
                    size = i;
                    break;
                }
            }
            const int score = int(sizes.size() - size) * 2 + (englishOnly == english ? 1 : 0);
            if (score > bestScore) {
                bestScore = score;
                best = QDir(dir).filePath(file);
            }
        }
    }
    return best;
}

// The recording program: the one given, or the first of PipeWire's, PulseAudio's and ALSA's that is installed.
QStringList findRecorder(const QVariantMap &params) {
    const QString given = params.value(QStringLiteral("recorder")).toString();
    if (!given.isEmpty())
        return QProcess::splitCommand(given);
    if (const QString p = QStandardPaths::findExecutable(QStringLiteral("pw-record")); !p.isEmpty())
        return {p,
                QStringLiteral("--rate"),
                QStringLiteral("16000"),
                QStringLiteral("--channels"),
                QStringLiteral("1"),
                QStringLiteral("--format"),
                QStringLiteral("s16"),
                QStringLiteral("-")};
    if (const QString p = QStandardPaths::findExecutable(QStringLiteral("parecord")); !p.isEmpty())
        return {p, QStringLiteral("--raw"), QStringLiteral("--rate=16000"), QStringLiteral("--channels=1"),
                QStringLiteral("--format=s16le")};
    if (const QString p = QStandardPaths::findExecutable(QStringLiteral("arecord")); !p.isEmpty())
        return {p,
                QStringLiteral("-q"),
                QStringLiteral("-t"),
                QStringLiteral("raw"),
                QStringLiteral("-f"),
                QStringLiteral("S16_LE"),
                QStringLiteral("-r"),
                QStringLiteral("16000"),
                QStringLiteral("-c"),
                QStringLiteral("1")};
    return {};
}

quint32 le32(const QByteArray &data, qsizetype at) {
    return quint32(quint8(data.at(at))) | quint32(quint8(data.at(at + 1))) << 8 |
           quint32(quint8(data.at(at + 2))) << 16 | quint32(quint8(data.at(at + 3))) << 24;
}

quint16 le16(const QByteArray &data, qsizetype at) {
    return quint16(quint16(quint8(data.at(at))) | quint16(quint8(data.at(at + 1))) << 8);
}

// A 16-bit PCM WAV file as 16 kHz mono samples from -1 to 1, or nothing.
std::vector<float> readWav(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray data = file.readAll();
    if (data.size() < 44 || !data.startsWith("RIFF") || data.mid(8, 4) != "WAVE")
        return {};
    int channels = 0;
    int rate = 0;
    int bits = 0;
    QByteArray pcm;
    for (qsizetype at = 12; at + 8 <= data.size();) {
        const QByteArray id = data.mid(at, 4);
        const qsizetype size = qsizetype(le32(data, at + 4));
        const qsizetype body = at + 8;
        if (id == "fmt " && size >= 16 && body + 16 <= data.size()) {
            if (le16(data, body) != 1) // PCM
                return {};
            channels = le16(data, body + 2);
            rate = int(le32(data, body + 4));
            bits = le16(data, body + 14);
        } else if (id == "data") {
            pcm = data.mid(body, std::min(size, data.size() - body));
        }
        at = body + size + (size & 1);
    }
    if (channels < 1 || rate < 1000 || bits != 16 || pcm.isEmpty())
        return {};
    const qsizetype frames = pcm.size() / (2 * channels);
    std::vector<float> mono(std::size_t(frames), 0.0f);
    for (qsizetype i = 0; i < frames; ++i) {
        float sum = 0;
        for (int c = 0; c < channels; ++c)
            sum += float(qint16(le16(pcm, (i * channels + c) * 2))) / 32768.0f;
        mono[std::size_t(i)] = sum / float(channels);
    }
    if (rate == kRate)
        return mono;
    // Linear resampling is enough for speech.
    const double step = double(rate) / kRate;
    const auto count = std::size_t(double(frames) / step);
    std::vector<float> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double pos = double(i) * step;
        const auto j = std::size_t(pos);
        const double t = pos - double(j);
        const float a = mono[j];
        const float b = j + 1 < mono.size() ? mono[j + 1] : a;
        out[i] = a + (b - a) * float(t);
    }
    return out;
}

// The words, without whisper's marks for sounds that are not speech ("[BLANK_AUDIO]", "(wind blowing)").
QString cleanText(const QString &raw) {
    QString text = raw;
    static const QRegularExpression marks(QStringLiteral("\\[[^\\]]*\\]|\\([^)]*\\)|\\*[^*]*\\*"));
    text.remove(marks);
    return text.simplified();
}

// What the engine and its worker thread share: the model, loaded once, and the flag that stops whisper_full().
// The worker holds it too, so it outlives an engine that is destroyed while the words are worked out.
struct WhisperShared {
    QMutex mutex;
    whisper_context *context = nullptr;
    std::atomic_bool abort{false};
    WhisperShared() = default;
    WhisperShared(const WhisperShared &) = delete;
    WhisperShared &operator=(const WhisperShared &) = delete;
    ~WhisperShared() {
        if (context && whisper().free)
            whisper().free(context);
    }
};

class WhisperEngine : public QSpeechToTextEngine {
public:
    WhisperEngine(const QVariantMap &params, Listener *listener)
        : QSpeechToTextEngine(listener), m_params(params), m_recorder(findRecorder(params)),
          m_file(params.value(QStringLiteral("file")).toString()) {
        const QLocale system;
        m_locale = system.language() == QLocale::C ? QLocale(QLocale::English) : system;
        m_model = findModel(params, m_locale);
        if (!m_model.isEmpty() && QFileInfo(m_model).fileName().contains(QLatin1String(".en")))
            m_locale = QLocale(QLocale::English);
        const int ideal = std::max(1, QThread::idealThreadCount());
        m_threads = params.value(QStringLiteral("threads"), std::min(4, ideal)).toInt();
    }

    ~WhisperEngine() override {
        cancelNow();
        waitForWorker();
    }

    QString setupError() const override {
        if (!whisper().ok)
            return QCoreApplication::translate("QSpeechToText", "whisper.cpp (libwhisper.so) was not found");
        if (m_model.isEmpty())
            return QCoreApplication::translate("QSpeechToText", "No whisper model (ggml-*.bin) was found in %1")
                .arg(modelDirs().join(QLatin1String(", ")));
        if (m_file.isEmpty() && m_recorder.isEmpty())
            return QCoreApplication::translate("QSpeechToText",
                                               "No recording program (pw-record, parecord or arecord) was found");
        return {};
    }

    QList<QLocale> locales() const override {
        if (m_model.isEmpty() || QFileInfo(m_model).fileName().contains(QLatin1String(".en")) || !whisper().ok)
            return {QLocale(QLocale::English)};
        QList<QLocale> out;
        for (int id = 0; id <= whisper().langMax(); ++id) {
            const QLocale l(QString::fromLatin1(whisper().langStr(id)));
            if (l.language() != QLocale::C && !out.contains(QLocale(l.language())))
                out << QLocale(l.language());
        }
        return out;
    }

    QLocale locale() const override { return m_locale; }

    bool setLocale(const QLocale &locale) override {
        const QLocale language(locale.language());
        if (!locales().contains(language))
            return false;
        m_locale = locale;
        return true;
    }

    void start() override {
        cancel();
        waitForWorker();
        m_samples.clear();
        m_detected = 0;
        m_pending.clear();
        m_heardSpeech = false;
        m_loudFrames = 0;
        m_quietMs = 0;
        m_elapsedMs = 0;
        m_floor = 0;
        m_floorFrames = 0;
        const quint64 generation = ++m_generation;
        if (!m_file.isEmpty()) {
            // A file instead of the microphone: listening and stopping at once.
            QTimer::singleShot(0, &m_receiver, [this, generation] {
                if (generation != m_generation)
                    return;
                const std::vector<float> samples = readWav(m_file);
                listener()->engineListening();
                if (samples.empty()) {
                    listener()->engineError(
                        QSpeechToText::ErrorReason::Audio,
                        QCoreApplication::translate("QSpeechToText", "Cannot read %1 as a WAV file").arg(m_file));
                    return;
                }
                recognize(samples);
            });
            return;
        }
        m_process = new QProcess;
        QProcess *process = m_process;
        QObject::connect(process, &QProcess::started, &m_receiver, [this, generation] {
            if (generation == m_generation)
                listener()->engineListening();
        });
        QObject::connect(process, &QProcess::readyReadStandardOutput, &m_receiver, [this, process, generation] {
            if (generation == m_generation && process == m_process)
                onSamples(process->readAllStandardOutput());
        });
        QObject::connect(
            process, &QProcess::errorOccurred, &m_receiver, [this, process, generation](QProcess::ProcessError error) {
                if (generation != m_generation || process != m_process)
                    return;
                if (error == QProcess::FailedToStart || error == QProcess::Crashed) {
                    dropProcess();
                    listener()->engineError(QSpeechToText::ErrorReason::Audio,
                                            QCoreApplication::translate("QSpeechToText", "The microphone could not be "
                                                                                         "opened (%1)")
                                                .arg(QFileInfo(m_recorder.value(0)).fileName()));
                }
            });
        QObject::connect(
            process, &QProcess::finished, &m_receiver, [this, process, generation](int code, QProcess::ExitStatus) {
                if (generation != m_generation || process != m_process)
                    return;
                // The recorder ended by itself: no microphone, or it was taken away, or (in tests) its sound was over.
                onSamples(process->readAllStandardOutput());
                if (generation != m_generation || process != m_process)
                    return;
                if (!m_samples.empty() && code == 0) {
                    finishRecording(true);
                    return;
                }
                const QString why = QString::fromLocal8Bit(process->readAllStandardError()).trimmed();
                dropProcess();
                listener()->engineError(
                    QSpeechToText::ErrorReason::Audio,
                    why.isEmpty() ? QCoreApplication::translate("QSpeechToText", "The microphone stopped") : why);
            });
        process->start(m_recorder.first(), m_recorder.mid(1));
    }

    void stop() override {
        if (m_process)
            finishRecording(true);
    }

    void cancel() override { cancelNow(); }

private:
    void cancelNow() {
        ++m_generation;
        dropProcess();
        m_shared->abort.store(true);
    }

    // The recorder's bytes: samples, the level detector, and the end of the utterance.
    void onSamples(const QByteArray &bytes) {
        m_pending.append(bytes);
        const qsizetype count = m_pending.size() / 2;
        for (qsizetype i = 0; i < count; ++i)
            m_samples.push_back(float(qint16(le16(m_pending, i * 2))) / 32768.0f);
        m_pending.remove(0, count * 2);
        while (m_samples.size() - m_detected >= std::size_t(kFrame)) {
            double sum = 0;
            for (std::size_t i = m_detected; i < m_detected + kFrame; ++i)
                sum += double(m_samples[i]) * double(m_samples[i]);
            m_detected += kFrame;
            frame(std::sqrt(sum / kFrame) * 32768.0);
            if (!m_process)
                return;
        }
    }

    void frame(double level) {
        constexpr int frameMs = 1000 * kFrame / kRate;
        m_elapsedMs += frameMs;
        // The first quarter second gives the room's noise.
        if (m_floorFrames < 12) {
            m_floor = (m_floor * m_floorFrames + level) / (m_floorFrames + 1);
            ++m_floorFrames;
            return;
        }
        const double threshold = std::max(kMinLevel, m_floor * 3.0);
        if (level > threshold) {
            ++m_loudFrames;
            m_quietMs = 0;
            if (m_loudFrames >= kStartFrames)
                m_heardSpeech = true;
        } else {
            m_loudFrames = 0;
            m_quietMs += frameMs;
            if (!m_heardSpeech)
                m_floor = m_floor * 0.95 + level * 0.05;
        }
        if ((m_heardSpeech && m_quietMs >= kEndSilenceMs) || m_elapsedMs >= kMaxMs)
            finishRecording(true);
        else if (!m_heardSpeech && m_elapsedMs >= kNoSpeechMs)
            finishRecording(false);
    }

    void finishRecording(bool recognizeIt) {
        if (!m_process)
            return;
        if (QProcess *p = m_process; p->bytesAvailable() > 0)
            onSamples(p->readAllStandardOutput());
        dropProcess();
        // Whisper makes words up from silence ("you", "Thank you."): only sound with speech in it goes to it.
        if (!recognizeIt || !m_heardSpeech || m_samples.size() < std::size_t(kRate / 4)) {
            const quint64 generation = m_generation;
            QTimer::singleShot(0, &m_receiver, [this, generation] {
                if (generation == m_generation)
                    listener()->engineResult(QString());
            });
            return;
        }
        recognize(m_samples);
    }

    void dropProcess() {
        if (!m_process)
            return;
        QProcess *p = m_process;
        m_process = nullptr;
        QObject::disconnect(p, nullptr, &m_receiver, nullptr);
        p->kill();
        p->waitForFinished(1000);
        p->deleteLater();
    }

    void recognize(std::vector<float> samples) {
        listener()->engineProcessing();
        waitForWorker();
        m_shared->abort.store(false);
        const quint64 generation = m_generation;
        QPointer<QObject> receiver(&m_receiver);
        const QString language = QLocale(m_locale.language()).name().section(u'_', 0, 0);
        const std::shared_ptr<WhisperShared> shared = m_shared;
        const QByteArray model = QFile::encodeName(m_model);
        const QString modelName = m_model;
        const int threads = std::max(1, m_threads);
        m_worker = QThread::create([shared, model, modelName, threads, language, samples = std::move(samples), receiver,
                                    generation, this] {
            const auto [text, error] = transcribe(*shared, model, modelName, threads, language, samples);
            if (!receiver)
                return;
            QMetaObject::invokeMethod(
                receiver.data(), [this, generation, text = text, error = error] { deliver(generation, text, error); },
                Qt::QueuedConnection);
        });
        m_worker->start();
    }

    // On the worker thread: the words of samples, or why there are none.
    static std::pair<QString, QString> transcribe(WhisperShared &shared, const QByteArray &model,
                                                  const QString &modelName, int threads, const QString &language,
                                                  const std::vector<float> &samples) {
        const Whisper &w = whisper();
        if (!w.ok)
            return {{}, QCoreApplication::translate("QSpeechToText", "whisper.cpp (libwhisper.so) was not found")};
        const QMutexLocker locker(&shared.mutex);
        if (!shared.context)
            shared.context = w.init(model.constData(), w.contextDefaults());
        if (!shared.context)
            return {
                {},
                QCoreApplication::translate("QSpeechToText", "The whisper model %1 cannot be loaded").arg(modelName)};
        whisper_full_params params = w.fullDefaults(WHISPER_SAMPLING_GREEDY);
        params.n_threads = threads;
        params.print_progress = false;
        params.print_realtime = false;
        params.print_special = false;
        params.print_timestamps = false;
        params.no_timestamps = true;
        params.no_context = true;
        params.suppress_blank = true;
        const QByteArray lang = language.toLatin1();
        params.language = w.multilingual(shared.context) ? lang.constData() : "en";
        params.abort_callback = [](void *flag) { return static_cast<std::atomic_bool *>(flag)->load(); };
        params.abort_callback_user_data = &shared.abort;
        if (w.full(shared.context, params, samples.data(), int(samples.size())) != 0) {
            if (shared.abort.load())
                return {};
            return {{}, QCoreApplication::translate("QSpeechToText", "whisper.cpp could not work out the words")};
        }
        QString text;
        const int n = w.segments(shared.context);
        for (int i = 0; i < n; ++i)
            text += QString::fromUtf8(w.segmentText(shared.context, i));
        return {cleanText(text), {}};
    }

    // Back on the thread of the QSpeechToText.
    void deliver(quint64 generation, const QString &text, const QString &error) {
        if (generation != m_generation)
            return;
        if (error.isEmpty())
            listener()->engineResult(text);
        else
            listener()->engineError(QSpeechToText::ErrorReason::Recognition, error);
    }

    void waitForWorker() {
        if (!m_worker)
            return;
        m_worker->wait();
        delete m_worker;
        m_worker = nullptr;
    }

    QVariantMap m_params;
    QStringList m_recorder;
    QString m_file;
    QString m_model;
    QLocale m_locale;
    int m_threads = 1;

    QObject m_receiver; // the context of the engine's connections and calls
    QProcess *m_process = nullptr;
    QByteArray m_pending; // an odd byte between reads
    std::vector<float> m_samples;
    std::size_t m_detected = 0;
    bool m_heardSpeech = false;
    int m_loudFrames = 0;
    int m_quietMs = 0;
    int m_elapsedMs = 0;
    double m_floor = 0;
    int m_floorFrames = 0;
    quint64 m_generation = 0;

    QThread *m_worker = nullptr;
    std::shared_ptr<WhisperShared> m_shared = std::make_shared<WhisperShared>();
};

} // namespace

bool qstt_whisperAvailable() { return whisper().ok && !findModel(QVariantMap(), QLocale()).isEmpty(); }

std::unique_ptr<QSpeechToTextEngine> qstt_createWhisper(const QVariantMap &params,
                                                        QSpeechToTextEngine::Listener *listener, QObject *) {
    return std::make_unique<WhisperEngine>(params, listener);
}
