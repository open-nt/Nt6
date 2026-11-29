// MIT License - see LICENSE
//
// The "android" engine: android.speech.tts.TextToSpeech, through the NtTts class of org.nt.NtActivity, which passes
// what the engine does to nativeTtsEvent() below. Events come on threads of Android and are handed to the thread of
// the QTextToSpeech with a queued call; engines are found by a number, so that an event that comes after an engine
// was destroyed finds nothing. Each utterance has an id of its own, so that the events of a stopped one are ignored.

#include "qtexttospeechengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qcoreapplication_platform.h>
#include <QtCore/qhash.h>
#include <QtCore/qjnienvironment.h>
#include <QtCore/qjniobject.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpointer.h>

#include <jni.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace {

constexpr const char *kActivityClass = "org/nt/NtActivity";

class AndroidEngine;

struct Engines {
    QMutex mutex;
    QHash<jlong, std::pair<QPointer<QObject>, AndroidEngine *>> byId;
    jlong nextId = 1;
    bool nativesRegistered = false;
};

Engines &engines() {
    static Engines e;
    return e;
}

// "en-US", "es-419" or "cmn-Hans-CN" to a locale; the C locale for a language that QLocale does not know.
QLocale localeFor(const QString &tag) {
    const QStringList parts = tag.split(u'-');
    QString name = parts.value(0).toLower();
    if (name.isEmpty())
        return QLocale::c();
    for (qsizetype i = 1; i < parts.size(); ++i) {
        if (parts.at(i).size() == 2) {
            name += u'_' + parts.at(i).toUpper();
            break;
        }
    }
    return QLocale(name);
}

bool registerNatives();

class AndroidEngine : public QTextToSpeechEngine {
public:
    AndroidEngine(Listener *listener, QObject *context) : QTextToSpeechEngine(listener) {
        Engines &e = engines();
        {
            const QMutexLocker locker(&e.mutex);
            m_id = e.nextId++;
            e.byId.insert(m_id, {QPointer<QObject>(context), this});
        }
        const QJniObject activity(QNativeInterface::QAndroidApplication::context());
        if (activity.isValid() && registerNatives())
            m_tts = activity.callObjectMethod("createNtTts", "(J)Ljava/lang/Object;", m_id);
        QJniEnvironment env;
        env.checkAndClearExceptions();
        if (!m_tts.isValid())
            listener->engineError(
                QTextToSpeech::ErrorReason::Initialization,
                QCoreApplication::translate("QTextToSpeech", "Text to speech needs the activity org.nt.NtActivity"));
    }
    ~AndroidEngine() override {
        {
            Engines &e = engines();
            const QMutexLocker locker(&e.mutex);
            e.byId.remove(m_id);
        }
        if (m_tts.isValid())
            m_tts.callMethod<void>("shutdown", "()V");
    }
    AndroidEngine(const AndroidEngine &) = delete;
    AndroidEngine &operator=(const AndroidEngine &) = delete;

    bool isReady() const override { return m_ready; }
    QTextToSpeech::Capabilities capabilities() const override {
        return QTextToSpeech::Capability::Speak | QTextToSpeech::Capability::WordByWordProgress;
    }
    QList<QVoice> voices() const override { return m_voices; }
    QLocale locale() const override { return m_locale; }
    QVoice voice() const override { return m_voice; }

    bool setLocale(const QLocale &locale) override {
        if (!m_ready) {
            // Kept until the engine is ready.
            m_pendingVoice.clear();
            m_pendingLocale = locale;
            m_locale = locale;
            return true;
        }
        const QVoice *network = nullptr;
        for (const QVoice &v : std::as_const(m_voices)) {
            if (v.locale() != locale)
                continue;
            if (!m_networkVoices.contains(v.name()))
                return setVoice(v);
            if (!network)
                network = &v;
        }
        if (network)
            return setVoice(*network);
        return false;
    }
    bool setVoice(const QVoice &voice) override {
        const QString name = QtPrivate::voiceData(voice).toString();
        if (!m_ready) {
            m_pendingVoice = name;
            m_voice = voice;
            m_locale = voice.locale();
            return !name.isEmpty();
        }
        const qsizetype i = indexOf(name);
        if (i < 0 || !m_tts.callMethod<jboolean>("setVoice", "(Ljava/lang/String;)Z",
                                                 QJniObject::fromString(name).object<jstring>()))
            return false;
        m_voice = m_voices.at(i);
        m_locale = m_voice.locale();
        return true;
    }

    double rate() const override { return m_rate; }
    double pitch() const override { return m_pitch; }
    double volume() const override { return m_volume; }
    bool setRate(double rate) override {
        m_rate = rate;
        return true;
    }
    bool setPitch(double pitch) override {
        m_pitch = pitch;
        return true;
    }
    bool setVolume(double volume) override {
        m_volume = volume;
        return true;
    }

    void speak(const QString &text) override {
        if (!m_ready)
            return;
        m_utterance = QString::number(++m_utterances);
        // The rate and pitch are factors of the normal ones there: -1 to 1 becomes half to twice. The float
        // arguments go through the variable arguments as doubles, as C promotes them and JNI reads them.
        const QJniObject string = QJniObject::fromString(text);
        const QJniObject utterance = QJniObject::fromString(m_utterance);
        const jboolean ok =
            m_tts.callMethod<jboolean>("speak", "(Ljava/lang/String;Ljava/lang/String;FFF)Z", string.object<jstring>(),
                                       utterance.object<jstring>(), std::exp2(m_rate), std::exp2(m_pitch), m_volume);
        if (!ok) {
            m_utterance.clear();
            listener()->engineError(QTextToSpeech::ErrorReason::Input,
                                    QCoreApplication::translate("QTextToSpeech", "The engine refused the text"));
        }
    }

    void stop() override {
        m_utterance.clear();
        if (m_ready)
            m_tts.callMethod<void>("stop", "()V");
    }

    // An event of NtTts, on the thread of the QTextToSpeech.
    void event(int kind, const QString &utterance, int start, int end) {
        switch (kind) {
        case 0:
            ready();
            break;
        case 1:
            listener()->engineError(
                QTextToSpeech::ErrorReason::Initialization,
                QCoreApplication::translate("QTextToSpeech", "The text-to-speech engine failed to start (status %1)")
                    .arg(start));
            break;
        case 2:
            if (!m_utterance.isEmpty() && utterance == m_utterance)
                listener()->engineWord(start, end - start);
            break;
        case 3:
            if (!m_utterance.isEmpty() && utterance == m_utterance) {
                m_utterance.clear();
                listener()->engineFinished();
            }
            break;
        case 4:
            if (!m_utterance.isEmpty() && utterance == m_utterance) {
                m_utterance.clear();
                // TextToSpeech.ERROR_SYNTHESIS (-3) and ERROR_INVALID_REQUEST (-8) are about the text.
                const bool input = start == -3 || start == -8;
                listener()->engineError(
                    input ? QTextToSpeech::ErrorReason::Input : QTextToSpeech::ErrorReason::Playback,
                    QCoreApplication::translate("QTextToSpeech", "The text-to-speech engine failed (error %1)")
                        .arg(start));
            }
            break;
        default:
            break;
        }
    }

private:
    qsizetype indexOf(const QString &name) const {
        for (qsizetype i = 0; i < m_voices.size(); ++i) {
            if (m_voices.at(i).name() == name)
                return i;
        }
        return -1;
    }

    void ready() {
        if (m_ready)
            return;
        m_ready = true;
        const QString lines = m_tts.callObjectMethod("voices", "()Ljava/lang/String;").toString();
        for (const QString &line : lines.split(u'\n', Qt::SkipEmptyParts)) {
            const QStringList fields = line.split(u'\t');
            const QLocale locale = localeFor(fields.value(1));
            if (fields.size() < 3 || locale.language() == QLocale::C)
                continue;
            m_voices.append(QtPrivate::makeVoice(fields.at(0), locale, QVoice::Unknown, QVoice::Other, fields.at(0)));
            if (fields.at(2) == QLatin1String("network"))
                m_networkVoices.append(fields.at(0));
        }
        std::sort(m_voices.begin(), m_voices.end(),
                  [](const QVoice &a, const QVoice &b) { return a.name() < b.name(); });

        // What was asked before the engine was ready, or else what the engine speaks with.
        bool chosen = false;
        if (!m_pendingVoice.isEmpty()) {
            const qsizetype i = indexOf(m_pendingVoice);
            chosen = i >= 0 && setVoice(m_voices.at(i));
        } else if (m_pendingLocale) {
            chosen = setLocale(*m_pendingLocale);
        }
        if (!chosen) {
            const qsizetype i = indexOf(m_tts.callObjectMethod("voice", "()Ljava/lang/String;").toString());
            if (i >= 0) {
                m_voice = m_voices.at(i);
                m_locale = m_voice.locale();
            } else {
                m_voice = QVoice();
                m_locale = QLocale();
            }
        }
        m_pendingVoice.clear();
        m_pendingLocale.reset();
        listener()->engineReady();
    }

    jlong m_id = 0;
    QJniObject m_tts;
    bool m_ready = false;
    QList<QVoice> m_voices;
    QStringList m_networkVoices;
    QLocale m_locale;
    QVoice m_voice;
    QString m_pendingVoice;
    std::optional<QLocale> m_pendingLocale;
    double m_rate = 0.0;
    double m_pitch = 0.0;
    double m_volume = 1.0;
    QString m_utterance; // the id of the utterance being spoken, or empty
    quint64 m_utterances = 0;
};

// Called by NtTts on threads of Android.
void nativeTtsEvent(JNIEnv *, jclass, jlong id, jint kind, jstring utterance, jint start, jint end) {
    QPointer<QObject> context;
    {
        Engines &e = engines();
        const QMutexLocker locker(&e.mutex);
        context = e.byId.value(id).first;
    }
    if (!context)
        return;
    const QString name = utterance ? QJniObject(utterance).toString() : QString();
    QMetaObject::invokeMethod(
        context.data(),
        [id, kind, name, start, end] {
            AndroidEngine *engine = nullptr;
            {
                Engines &e = engines();
                const QMutexLocker locker(&e.mutex);
                engine = e.byId.value(id).second;
            }
            if (engine)
                engine->event(kind, name, start, end);
        },
        Qt::QueuedConnection);
}

bool registerNatives() {
    Engines &e = engines();
    {
        const QMutexLocker locker(&e.mutex);
        if (e.nativesRegistered)
            return true;
    }
    QJniEnvironment env;
    const JNINativeMethod methods[] = {
        {"nativeTtsEvent", "(JILjava/lang/String;II)V", reinterpret_cast<void *>(&nativeTtsEvent)}};
    // A plain NativeActivity (packaged without a JDK) has no org.nt.NtActivity to ask.
    if (!env.findClass(kActivityClass) || !env.registerNativeMethods(kActivityClass, methods, 1))
        return false;
    const QMutexLocker locker(&e.mutex);
    e.nativesRegistered = true;
    return true;
}

} // namespace

std::unique_ptr<QTextToSpeechEngine> qtts_createAndroid(const QVariantMap &, QTextToSpeechEngine::Listener *listener,
                                                        QObject *context) {
    return std::make_unique<AndroidEngine>(listener, context);
}
