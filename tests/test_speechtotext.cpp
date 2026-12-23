// MIT License - see LICENSE
//
// Tests for QSpeechToText: errors for a missing engine, model or microphone, the states, and the whisper engine on
// sound from a recording program and from a WAV file. The parts that need whisper.cpp (libwhisper.so and a ggml
// model) or espeak-ng, which speaks the sentence that whisper must hear, are skipped when they are missing.

#include <QtCore>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <QtTextToSpeech>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

template <typename F> bool waitFor(F condition, int msecs = 30000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > msecs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return true;
}

void testUnknownEngine() {
    QSpeechToText ears(QStringLiteral("no-such-engine"));
    CHECK(ears.state() == QSpeechToText::Error);
    CHECK(ears.errorReason() == QSpeechToText::ErrorReason::Initialization);
    CHECK(ears.errorString().contains(QLatin1String("no-such-engine")));
    CHECK(ears.engine().isEmpty());
    CHECK(ears.availableLocales().isEmpty());
    QSignalSpy errors(&ears, &QSpeechToText::errorOccurred);
    ears.start();
    CHECK(errors.size() == 1);
    CHECK(ears.state() == QSpeechToText::Error);
    CHECK(!ears.setEngine(QStringLiteral("still-not-one")));
}

bool whisperListed() { return QSpeechToText::availableEngines().contains(QLatin1String("whisper")); }

void testMissingModel(const QString &dir) {
    QSpeechToText ears(QStringLiteral("whisper"), {{QStringLiteral("model"), dir + QStringLiteral("/none.bin")}});
    if (ears.engine().isEmpty() && ears.errorReason() == QSpeechToText::ErrorReason::Initialization)
        return; // built without whisper.h
    CHECK(ears.engine() == QLatin1String("whisper"));
    CHECK(ears.state() == QSpeechToText::Error);
    CHECK(ears.errorReason() == QSpeechToText::ErrorReason::Configuration);
    QSignalSpy errors(&ears, &QSpeechToText::errorOccurred);
    ears.start();
    CHECK(errors.size() == 1);
    CHECK(ears.state() == QSpeechToText::Error);
}

void testNoMicrophone() {
    QSpeechToText ears(QStringLiteral("whisper"),
                       {{QStringLiteral("recorder"), QStringLiteral("/nonexistent/recorder --raw")}});
    QSignalSpy errors(&ears, &QSpeechToText::errorOccurred);
    QSignalSpy states(&ears, &QSpeechToText::stateChanged);
    ears.start();
    CHECK(ears.state() == QSpeechToText::Listening);
    CHECK(waitFor([&] { return errors.size() == 1; }, 5000));
    CHECK(ears.state() == QSpeechToText::Error);
    CHECK(ears.errorReason() == QSpeechToText::ErrorReason::Audio);
}

// Quiet from a "recorder" that then stops: nothing is heard, and whisper (which makes words up from silence) is not
// asked.
void testSilence() {
    QSpeechToText ears(QStringLiteral("whisper"),
                       {{QStringLiteral("recorder"), QStringLiteral("head -c 64000 /dev/zero")}});
    CHECK(ears.state() == QSpeechToText::Ready);
    CHECK(ears.availableLocales().contains(QLocale(QLocale::English)));
    QSignalSpy results(&ears, &QSpeechToText::result);
    QSignalSpy states(&ears, &QSpeechToText::stateChanged);
    ears.start();
    CHECK(ears.state() == QSpeechToText::Listening);
    CHECK(waitFor([&] { return results.size() == 1 || ears.state() == QSpeechToText::Error; }));
    if (ears.state() == QSpeechToText::Error)
        std::printf("silence: %s\n", qPrintable(ears.errorString()));
    CHECK(results.size() == 1 && results.at(0).at(0).toString().isEmpty());
    CHECK(ears.state() == QSpeechToText::Ready);
    bool processed = false;
    for (const QList<QVariant> &s : states)
        processed = processed || s.at(0).value<QSpeechToText::State>() == QSpeechToText::Processing;
    CHECK(!processed);
}

// The samples of a 16-bit mono WAV file at 16 kHz (resampled linearly), as raw little-endian bytes.
QByteArray rawSamples(const QString &wav) {
    QFile f(wav);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QByteArray data = f.readAll();
    const qsizetype fmt = data.indexOf("fmt ");
    const qsizetype at = data.indexOf("data");
    if (fmt < 0 || at < 0)
        return {};
    const auto u16 = [&data](qsizetype i) { return int(quint8(data.at(i))) | int(quint8(data.at(i + 1))) << 8; };
    const int rate = u16(fmt + 12) | u16(fmt + 14) << 16;
    const QByteArray pcm = data.mid(at + 8);
    const qsizetype in = pcm.size() / 2;
    const auto sample = [&pcm](qsizetype i) {
        return double(qint16(quint16(quint8(pcm.at(i * 2)) | quint8(pcm.at(i * 2 + 1)) << 8)));
    };
    QByteArray out;
    const double step = double(rate) / 16000.0;
    for (double pos = 0; qsizetype(pos) + 1 < in; pos += step) {
        const auto j = qsizetype(pos);
        const double v = sample(j) + (sample(j + 1) - sample(j)) * (pos - double(j));
        const auto s16 = quint16(qint16(v));
        out.append(char(s16 & 0xff)).append(char(s16 >> 8));
    }
    return out;
}

// The sentence from a "recorder", with quiet before and after: the level detector finds where it starts and ends.
void testRecordedSentence(const QString &dir, const QString &wav) {
    const QByteArray speech = rawSamples(wav);
    CHECK(!speech.isEmpty());
    const QByteArray quiet(16000 * 2, '\0'); // a second
    const QString raw = dir + QStringLiteral("/sentence.raw");
    QFile f(raw);
    CHECK(f.open(QIODevice::WriteOnly));
    f.write(quiet + speech + quiet + quiet);
    f.close();
    // The recorder keeps running after its sound, as a microphone would: the engine must stop by itself.
    QSpeechToText ears(QStringLiteral("whisper"),
                       {{QStringLiteral("recorder"), QStringLiteral("sh -c \"cat '%1'; sleep 20\"").arg(raw)}});
    QSignalSpy results(&ears, &QSpeechToText::result);
    QElapsedTimer timer;
    timer.start();
    ears.start();
    CHECK(waitFor([&] { return results.size() == 1; }, 60000));
    CHECK(timer.elapsed() < 15000);
    std::printf("whisper heard from the recorder: \"%s\"\n", qPrintable(ears.text()));
    CHECK(ears.text().toLower().contains(QLatin1String("engine")));
}

// The sentence as a WAV file, spoken by espeak-ng, or by Piper with the first voice in ~/.local/share/piper; false
// when neither is there.
bool speakSentence(const QString &wav) {
    const QString sentence = QStringLiteral("The engine light is on.");
    if (const QString espeak = QStandardPaths::findExecutable(QStringLiteral("espeak-ng")); !espeak.isEmpty()) {
        QProcess speak;
        speak.start(espeak, {QStringLiteral("-v"), QStringLiteral("en-gb"), QStringLiteral("-s"), QStringLiteral("140"),
                             QStringLiteral("-w"), wav, sentence});
        return speak.waitForFinished(20000) && speak.exitCode() == 0;
    }
    const QString piper = QStandardPaths::findExecutable(QStringLiteral("piper"));
    const QDir voices(QDir::home().filePath(QStringLiteral(".local/share/piper")));
    const QStringList models = voices.entryList({QStringLiteral("en_*.onnx")}, QDir::Files, QDir::Name);
    if (piper.isEmpty() || models.isEmpty())
        return false;
    QProcess speak;
    speak.start(piper,
                {QStringLiteral("--model"), voices.filePath(models.first()), QStringLiteral("--output_file"), wav});
    speak.write(sentence.toUtf8() + '\n');
    speak.closeWriteChannel();
    return speak.waitForFinished(60000) && speak.exitCode() == 0 && QFileInfo(wav).size() > 1000;
}

// A spoken sentence, heard from its WAV file.
void testSentence(const QString &dir) {
    const QString wav = dir + QStringLiteral("/sentence.wav");
    if (!speakSentence(wav)) {
        std::printf("SKIP the whisper sentence: neither espeak-ng nor Piper with a voice is installed\n");
        return;
    }

    QSpeechToText ears(QStringLiteral("whisper"), {{QStringLiteral("file"), wav}});
    QSignalSpy results(&ears, &QSpeechToText::result);
    QSignalSpy texts(&ears, &QSpeechToText::textChanged);
    ears.start();
    CHECK(waitFor([&] { return results.size() == 1; }, 60000));
    const QString heard = ears.text().toLower();
    std::printf("whisper heard: \"%s\"\n", qPrintable(ears.text()));
    CHECK(heard.contains(QLatin1String("engine")));
    CHECK(heard.contains(QLatin1String("light")));
    CHECK(texts.size() == 1);
    CHECK(ears.state() == QSpeechToText::Ready);

    // Cancelled while the words are worked out: nothing is reported.
    results.clear();
    ears.start();
    CHECK(waitFor([&] { return ears.state() == QSpeechToText::Processing; }, 5000));
    ears.cancel();
    CHECK(ears.state() == QSpeechToText::Ready);
    QTest::qWait(1500);
    CHECK(results.isEmpty());

    // A file that is not a WAV file.
    const QString bad = dir + QStringLiteral("/bad.wav");
    QFile f(bad);
    CHECK(f.open(QIODevice::WriteOnly));
    f.write("not a wave");
    f.close();
    testRecordedSentence(dir, wav);

    QSpeechToText broken(QStringLiteral("whisper"), {{QStringLiteral("file"), bad}});
    QSignalSpy errors(&broken, &QSpeechToText::errorOccurred);
    broken.start();
    CHECK(waitFor([&] { return errors.size() == 1; }, 5000));
    CHECK(broken.errorReason() == QSpeechToText::ErrorReason::Audio);
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());

    testUnknownEngine();
    testMissingModel(dir.path());
    if (whisperListed()) {
        testNoMicrophone();
        testSilence();
        testSentence(dir.path());
    } else {
        std::printf("SKIP the whisper engine: libwhisper.so or a model is missing, or Nt was built without "
                    "whisper.h\n");
    }

    if (g_failures == 0)
        std::printf("All Nt SpeechToText tests passed.\n");
    return g_failures == 0 ? 0 : 1;
}
