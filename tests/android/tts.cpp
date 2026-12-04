// MIT License - see LICENSE
//
// QTextToSpeech with the android engine on a device: install the APK, start it and read logcat (tag Nt). It speaks
// a few sentences aloud, checks the words, the queue and pause/resume, ends with "TTS tests: PASSED" or
// "TTS tests: FAILED", and then quits.
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QTextToSpeech>
#include <QThread>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            qWarning("FAIL %s:%d  %s", __FILE__, __LINE__, #cond);                                                     \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

template <typename F> static bool waitFor(F condition, int msecs) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > msecs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    return true;
}

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QElapsedTimer clock;
    clock.start();

    QTextToSpeech speech;
    CHECK(QTextToSpeech::availableEngines() == QStringList({QStringLiteral("android")}));
    CHECK(speech.engine() == QLatin1String("android"));
    CHECK(speech.state() == QTextToSpeech::Ready);
    // The engine starts in the background: its voices come when it is ready.
    CHECK(waitFor([&] { return !speech.findVoices().isEmpty() || speech.state() == QTextToSpeech::Error; }, 15000));
    qInfo("TTS ready after %lld ms: %lld voices, %lld locales, locale %s, voice %s, error '%s'", clock.elapsed(),
          speech.findVoices().size(), speech.availableLocales().size(), qPrintable(speech.locale().name()),
          qPrintable(speech.voice().name()), qPrintable(speech.errorString()));
    CHECK(!speech.voice().name().isEmpty());
    CHECK(speech.availableVoices().contains(speech.voice()));
    CHECK(speech.engineCapabilities().testFlag(QTextToSpeech::Capability::WordByWordProgress));

    const QLocale british(QLocale::English, QLocale::UnitedKingdom);
    if (speech.availableLocales().contains(british)) {
        speech.setLocale(british);
        CHECK(speech.locale() == british);
        CHECK(speech.voice().locale() == british);
    }

    QStringList words;
    QList<qsizetype> started;
    QObject::connect(&speech, &QTextToSpeech::sayingWord, &speech,
                     [&](const QString &word, qsizetype id, qsizetype start, qsizetype length) {
                         qInfo("TTS %lld ms word [%lld] %s (%lld, %lld)", clock.elapsed(), id, qPrintable(word), start,
                               length);
                         words << word;
                     });
    QObject::connect(&speech, &QTextToSpeech::aboutToSynthesize, &speech, [&](qsizetype id) { started << id; });
    QObject::connect(
        &speech, &QTextToSpeech::errorOccurred, &speech,
        [](QTextToSpeech::ErrorReason, const QString &text) { qWarning("TTS error: %s", qPrintable(text)); });

    // A queue of two.
    speech.setVolume(0.4);
    const qsizetype first = speech.enqueue(QStringLiteral("Nt text to speech on Android."));
    const qsizetype second = speech.enqueue(QStringLiteral("This is the second sentence."));
    CHECK(speech.state() == QTextToSpeech::Speaking);
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }, 20000));
    CHECK(started == QList<qsizetype>({first, second}));
    qInfo("TTS words: %s", qPrintable(words.join(u' ')));
    CHECK(words.contains(QStringLiteral("Android")) && words.contains(QStringLiteral("second")));

    // Pause after a few words, and resume from the last one.
    words.clear();
    speech.say(QStringLiteral("One two three four five six seven eight nine ten."));
    CHECK(waitFor([&] { return words.size() >= 3; }, 10000));
    speech.pause();
    CHECK(speech.state() == QTextToSpeech::Paused);
    const qsizetype heard = words.size();
    QThread::msleep(800);
    QCoreApplication::processEvents();
    CHECK(words.size() == heard); // nothing while paused
    speech.resume();
    CHECK(speech.state() == QTextToSpeech::Speaking);
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }, 20000));
    CHECK(words.contains(QStringLiteral("ten")));

    // stop() at once.
    speech.say(QStringLiteral("This sentence is stopped before it ends, so its last words are never heard."));
    CHECK(waitFor([&] { return words.contains(QStringLiteral("sentence")); }, 10000));
    speech.stop();
    CHECK(speech.state() == QTextToSpeech::Ready);
    QThread::msleep(500);
    QCoreApplication::processEvents();
    CHECK(!words.contains(QStringLiteral("heard")));

    qInfo("TTS tests: %s", g_failures ? "FAILED" : "PASSED");
    return g_failures ? 1 : 0;
}
