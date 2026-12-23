// MIT License - see LICENSE
//
// The "android" engine of QSpeechToText: android.speech.SpeechRecognizer, through the NtStt class of
// org.nt.NtActivity, which passes what the recognizer does to nativeSttEvent() below. Events come on the main thread
// of Android and are handed to the thread of the QSpeechToText with a queued call; engines are found by a number, so
// that an event that comes after an engine was destroyed finds nothing. Each start() has a generation, so that the
// late events of a cancelled utterance are ignored.

#include "qspeechtotextengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qcoreapplication_platform.h>
#include <QtCore/qhash.h>
#include <QtCore/qjnienvironment.h>
#include <QtCore/qjniobject.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpointer.h>

#include <jni.h>

namespace {

constexpr const char *kActivityClass = "org/nt/NtActivity";

// SpeechRecognizer's error codes.
constexpr int kErrorNetworkTimeout = 1;
constexpr int kErrorNetwork = 2;
constexpr int kErrorAudio = 3;
constexpr int kErrorServer = 4;
constexpr int kErrorBusy = 8;
constexpr int kErrorPermissions = 9;
constexpr int kErrorLanguageNotSupported = 12;
constexpr int kErrorLanguageUnavailable = 13;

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

bool registerNatives();

class AndroidEngine : public QSpeechToTextEngine {
public:
    AndroidEngine(Listener *listener, QObject *context) : QSpeechToTextEngine(listener) {
        Engines &e = engines();
        {
            const QMutexLocker locker(&e.mutex);
            m_id = e.nextId++;
            e.byId.insert(m_id, {QPointer<QObject>(context), this});
        }
        const QJniObject activity(QNativeInterface::QAndroidApplication::context());
        if (activity.isValid() && registerNatives()) {
            m_available = activity.callMethod<jboolean>("ntSpeechRecognitionAvailable", "()Z");
            m_stt = activity.callObjectMethod("createNtStt", "(J)Ljava/lang/Object;", m_id);
        }
        QJniEnvironment env;
        env.checkAndClearExceptions();
        const QLocale system;
        m_locale = system.language() == QLocale::C ? QLocale(QLocale::English) : system;
    }
    ~AndroidEngine() override {
        {
            Engines &e = engines();
            const QMutexLocker locker(&e.mutex);
            e.byId.remove(m_id);
        }
        if (m_stt.isValid())
            m_stt.callMethod<void>("destroy", "()V");
    }
    AndroidEngine(const AndroidEngine &) = delete;
    AndroidEngine &operator=(const AndroidEngine &) = delete;

    QString setupError() const override {
        if (!m_stt.isValid())
            return QCoreApplication::translate("QSpeechToText",
                                               "Speech recognition needs the activity org.nt.NtActivity");
        if (!m_available)
            return QCoreApplication::translate("QSpeechToText", "This device has no speech recognizer");
        return {};
    }

    // Android does not list the languages of its recognizer without asking it in the background: the one chosen is
    // offered, and any other is tried.
    QList<QLocale> locales() const override { return {m_locale}; }
    QLocale locale() const override { return m_locale; }
    bool setLocale(const QLocale &locale) override {
        if (locale.language() == QLocale::C)
            return false;
        m_locale = locale;
        return true;
    }

    void start() override {
        ++m_generation;
        m_listening = true;
        const QString tag = m_locale.bcp47Name();
        m_stt.callMethod<void>("setLanguage", "(Ljava/lang/String;)V", QJniObject::fromString(tag).object<jstring>());
        m_stt.callMethod<void>("start", "()V");
    }
    void stop() override { m_stt.callMethod<void>("stop", "()V"); }
    void cancel() override {
        ++m_generation;
        m_listening = false;
        m_stt.callMethod<void>("cancel", "()V");
    }

    quint64 generation() const { return m_generation; }

    void event(quint64 generation, int kind, const QString &text, int code) {
        if (generation != m_generation || !m_listening)
            return;
        switch (kind) {
        case 0:
            listener()->engineListening();
            break;
        case 1:
            listener()->engineProcessing();
            break;
        case 2:
            listener()->enginePartial(text);
            break;
        case 3:
            m_listening = false;
            listener()->engineResult(text);
            break;
        default:
            m_listening = false;
            listener()->engineError(reasonFor(code), describe(code, text));
            break;
        }
    }

private:
    static QSpeechToText::ErrorReason reasonFor(int code) {
        if (code == kErrorPermissions)
            return QSpeechToText::ErrorReason::Permission;
        if (code == kErrorAudio)
            return QSpeechToText::ErrorReason::Audio;
        return QSpeechToText::ErrorReason::Recognition;
    }

    static QString describe(int code, const QString &text) {
        switch (code) {
        case kErrorPermissions:
            return QCoreApplication::translate("QSpeechToText", "The application may not use the microphone");
        case kErrorAudio:
            return QCoreApplication::translate("QSpeechToText", "The microphone could not be used");
        case kErrorNetwork:
        case kErrorNetworkTimeout:
        case kErrorServer:
            return QCoreApplication::translate("QSpeechToText", "The speech recognizer needs the network");
        case kErrorBusy:
            return QCoreApplication::translate("QSpeechToText", "The speech recognizer is busy");
        case kErrorLanguageNotSupported:
        case kErrorLanguageUnavailable:
            return QCoreApplication::translate("QSpeechToText", "The speech recognizer does not have this language");
        default:
            return text.isEmpty()
                       ? QCoreApplication::translate("QSpeechToText", "The speech recognizer failed (error %1)")
                             .arg(code)
                       : text;
        }
    }

    jlong m_id = 0;
    QJniObject m_stt;
    bool m_available = false;
    bool m_listening = false;
    QLocale m_locale;
    quint64 m_generation = 0;
};

// Called by NtStt on the main thread of Android.
void nativeSttEvent(JNIEnv *, jclass, jlong id, jint kind, jstring text, jint code) {
    QPointer<QObject> context;
    quint64 generation = 0;
    {
        Engines &e = engines();
        const QMutexLocker locker(&e.mutex);
        const auto found = e.byId.value(id);
        context = found.first;
        if (found.second)
            generation = found.second->generation();
    }
    if (!context)
        return;
    const QString words = text ? QJniObject(text).toString() : QString();
    QMetaObject::invokeMethod(
        context.data(),
        [id, generation, kind, words, code] {
            AndroidEngine *engine = nullptr;
            {
                Engines &e = engines();
                const QMutexLocker locker(&e.mutex);
                engine = e.byId.value(id).second;
            }
            if (engine)
                engine->event(generation, int(kind), words, int(code));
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
        {"nativeSttEvent", "(JILjava/lang/String;I)V", reinterpret_cast<void *>(&nativeSttEvent)}};
    // A plain NativeActivity (packaged without a JDK) has no org.nt.NtActivity to ask.
    if (!env.findClass(kActivityClass) || !env.registerNativeMethods(kActivityClass, methods, 1))
        return false;
    const QMutexLocker locker(&e.mutex);
    e.nativesRegistered = true;
    return true;
}

} // namespace

std::unique_ptr<QSpeechToTextEngine> qstt_createAndroid(const QVariantMap &, QSpeechToTextEngine::Listener *listener,
                                                        QObject *context) {
    return std::make_unique<AndroidEngine>(listener, context);
}
