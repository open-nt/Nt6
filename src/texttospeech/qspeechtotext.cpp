// MIT License - see LICENSE
#include "qspeechtotext.h"
#include "qspeechtotextengine_p.h"

#include <QtCore/qcoreapplication.h>

/*!
    \class QSpeechToText
    \inmodule NtTextToSpeech
    \since 6.5
    \brief The QSpeechToText class turns speech from the microphone into text, with a speech recognizer of the
    system.

    Call start() to listen for one utterance. While the user speaks, partialResult() gives the words heard so far
    (with the engines that can); when the user stops, result() gives the words, and the state goes back to Ready:

    \code
    auto *ears = new QSpeechToText(this);
    connect(ears, &QSpeechToText::partialResult, this, [this](const QString &words) { showDraft(words); });
    connect(ears, &QSpeechToText::result, this, [this](const QString &words) {
        if (!words.isEmpty())
            ask(words);
    });
    connect(ears, &QSpeechToText::errorOccurred, this,
            [](QSpeechToText::ErrorReason, const QString &why) { qWarning() << why; });
    ears->start();
    \endcode

    The engine notices when the speaker stops; stop() ends listening sooner and keeps what was heard, cancel() drops
    it. An empty result() means that nothing was understood.

    The engines are:

    \table
    \header \li Engine \li Platform \li Listens with
    \row \li \c android \li Android \li \c android.speech.SpeechRecognizer, the recognizer of the system (Speech
         Services by Google on most phones), offline when the phone has the language
    \row \li \c whisper \li Linux \li whisper.cpp, loaded at run time from \c libwhisper.so, with a \c ggml model
         found in \c{~/.local/share/whisper} or another \c whisper folder of the data paths; the sound is recorded
         with \c pw-record, \c parecord or \c arecord
    \endtable

    The default engine is the first of availableEngines(). \c whisper is listed when \c libwhisper.so and a model
    are found and Nt was built with \c whisper.h. Only \c android reports partial results; \c whisper works out
    the words once the speaker has stopped.

    The application needs the microphone permission (QMicrophonePermission); on Android it declares
    \c RECORD_AUDIO, for instance with \c{nt_android_add_apk(... PERMISSIONS RECORD_AUDIO)}, and asks for it with
    QCoreApplication::requestPermission() before start(). Without it, start() reports ErrorReason::Permission.

    The \c whisper engine takes these parameters, given to the constructor or to setEngine():

    \table
    \header \li Name \li Value
    \row \li \c model \li The path of the \c ggml model, instead of the one found (\c NT_WHISPER_MODEL in the
         environment does the same)
    \row \li \c recorder \li The recording program and its arguments, as one string, writing 16 kHz mono 16-bit
         raw samples on its standard output
    \row \li \c file \li A WAV file (16-bit PCM, any rate and channels) to hear instead of the microphone, for tests
    \row \li \c threads \li The number of threads that work out the words (4, or fewer on smaller machines)
    \endtable

    \differences
    Qt has no speech recognition: this class is Nt's own, shaped like QTextToSpeech. It hears one utterance at a
    time, and has no grammars, no confidence values and no alternatives.
    \enddifferences

    \sa QTextToSpeech, {Using Nt TextToSpeech}
*/

/*!
    \enum QSpeechToText::State

    \value Ready Not listening; start() may be called.
    \value Listening The microphone is open and the user may speak.
    \value Processing The user has stopped, and the words are being worked out.
    \value Error The last attempt failed; errorReason() and errorString() say why, and start() tries again.
*/

/*!
    \enum QSpeechToText::ErrorReason

    \value NoError No error.
    \value Initialization No engine could be started.
    \value Configuration The engine is missing something it needs, such as a model or a recording program.
    \value Permission The application may not use the microphone.
    \value Audio The microphone could not be opened or stopped working.
    \value Recognition The recognizer failed (on Android also: it needed the network and had none).
*/

class QSpeechToTextPrivate : public QSpeechToTextEngine::Listener {
public:
    explicit QSpeechToTextPrivate(QSpeechToText *owner) : q(owner) {}

    bool load(const QString &name, const QVariantMap &params);
    void setState(QSpeechToText::State state) {
        if (state == m_state)
            return;
        m_state = state;
        emit q->stateChanged(state);
    }
    void setText(const QString &text) {
        if (text == m_text)
            return;
        m_text = text;
        emit q->textChanged(text);
    }
    void fail(QSpeechToText::ErrorReason reason, const QString &text) {
        m_reason = reason;
        m_error = text;
        setState(QSpeechToText::Error);
        emit q->errorOccurred(reason, text);
    }

    void engineListening() override {
        if (m_state != QSpeechToText::Error)
            setState(QSpeechToText::Listening);
    }
    void engineProcessing() override { setState(QSpeechToText::Processing); }
    void enginePartial(const QString &text) override {
        setText(text);
        emit q->partialResult(text);
    }
    void engineResult(const QString &text) override {
        setText(text);
        setState(QSpeechToText::Ready);
        emit q->result(text);
    }
    void engineError(QSpeechToText::ErrorReason reason, const QString &text) override { fail(reason, text); }

    QSpeechToText *q;
    std::unique_ptr<QSpeechToTextEngine> m_engine;
    QString m_name;
    QSpeechToText::State m_state = QSpeechToText::Ready;
    QSpeechToText::ErrorReason m_reason = QSpeechToText::ErrorReason::NoError;
    QString m_error;
    QString m_text;
};

bool QSpeechToTextPrivate::load(const QString &name, const QVariantMap &params) {
    if (m_engine)
        m_engine->cancel();
    m_engine.reset();
    m_name.clear();
    QString wanted = name;
    if (wanted.isEmpty() || wanted == QLatin1String("default"))
        wanted = QSpeechToTextEngine::available().value(0);
    if (!wanted.isEmpty())
        m_engine = QSpeechToTextEngine::create(wanted, params, this, q);
    if (!m_engine) {
        m_state = QSpeechToText::Ready;
        fail(QSpeechToText::ErrorReason::Initialization,
             wanted.isEmpty()
                 ? QCoreApplication::translate("QSpeechToText", "No speech recognition engine is available")
                 : QCoreApplication::translate("QSpeechToText", "Unknown speech recognition engine: %1").arg(wanted));
        return false;
    }
    m_name = wanted;
    m_reason = QSpeechToText::ErrorReason::NoError;
    m_error.clear();
    const QString setup = m_engine->setupError();
    if (!setup.isEmpty()) {
        m_state = QSpeechToText::Ready;
        fail(QSpeechToText::ErrorReason::Configuration, setup);
        return false;
    }
    setState(QSpeechToText::Ready);
    return true;
}

/*!
    Constructs an object that listens with the default engine, with the given \a parent.
*/
QSpeechToText::QSpeechToText(QObject *parent) : QSpeechToText(QString(), QVariantMap(), parent) {}

/*!
    Constructs an object that listens with \a engine, with the given \a parent.
*/
QSpeechToText::QSpeechToText(const QString &engine, QObject *parent) : QSpeechToText(engine, QVariantMap(), parent) {}

/*!
    Constructs an object that listens with \a engine, which takes \a params, with the given \a parent. An empty
    \a engine is the default one.
*/
QSpeechToText::QSpeechToText(const QString &engine, const QVariantMap &params, QObject *parent)
    : QObject(parent), d(std::make_unique<QSpeechToTextPrivate>(this)) {
    d->load(engine, params);
}

/*!
    Destroys the object; listening stops.
*/
QSpeechToText::~QSpeechToText() {
    if (d->m_engine)
        d->m_engine->cancel();
}

/*!
    Changes the engine to \a engine, which takes \a params, and returns \c true if it can listen. An empty
    \a engine is the default one. Listening stops.

    \sa availableEngines()
*/
bool QSpeechToText::setEngine(const QString &engine, const QVariantMap &params) {
    const QString before = d->m_name;
    const bool ok = d->load(engine, params);
    if (d->m_name != before)
        emit engineChanged(d->m_name);
    return ok;
}

/*!
    Returns the name of the engine that listens, such as \c whisper, or an empty string when there is none.

    \sa setEngine(), availableEngines()
*/
QString QSpeechToText::engine() const { return d->m_name; }

/*!
    Returns the engines that can be used here, best first.
*/
QStringList QSpeechToText::availableEngines() { return QSpeechToTextEngine::available(); }

/*!
    Returns whether the object is ready, listening, working out the words, or failed.

    \sa stateChanged()
*/
QSpeechToText::State QSpeechToText::state() const { return d->m_state; }

/*!
    Returns why the last attempt failed, or ErrorReason::NoError.

    \sa errorString()
*/
QSpeechToText::ErrorReason QSpeechToText::errorReason() const { return d->m_reason; }

/*!
    Returns a sentence that says why the last attempt failed, or an empty string.

    \sa errorReason()
*/
QString QSpeechToText::errorString() const { return d->m_error; }

/*!
    Returns the languages that the engine hears.
*/
QList<QLocale> QSpeechToText::availableLocales() const {
    return d->m_engine ? d->m_engine->locales() : QList<QLocale>();
}

/*!
    Returns the language that is expected; the default is the system's language when the engine hears it.

    \sa setLocale(), availableLocales()
*/
QLocale QSpeechToText::locale() const { return d->m_engine ? d->m_engine->locale() : QLocale(); }

/*!
    Sets the language that is expected to \a locale, if the engine hears it; the next start() uses it.
*/
void QSpeechToText::setLocale(const QLocale &locale) {
    if (!d->m_engine)
        return;
    const QLocale before = d->m_engine->locale();
    if (d->m_engine->setLocale(locale) && d->m_engine->locale() != before)
        emit localeChanged(d->m_engine->locale());
}

/*!
    Returns what was heard: the partial result while listening, then the result.

    \sa textChanged()
*/
QString QSpeechToText::text() const { return d->m_text; }

/*!
    Starts listening for one utterance. Nothing happens while already listening or working out the words.

    \sa stop(), cancel(), result()
*/
void QSpeechToText::start() {
    if (d->m_state == Listening || d->m_state == Processing)
        return;
    if (!d->m_engine) {
        d->fail(ErrorReason::Initialization,
                QCoreApplication::translate("QSpeechToText", "No speech recognition engine is available"));
        return;
    }
    if (const QString setup = d->m_engine->setupError(); !setup.isEmpty()) {
        d->fail(ErrorReason::Configuration, setup);
        return;
    }
    d->m_reason = ErrorReason::NoError;
    d->m_error.clear();
    d->setText(QString());
    d->setState(Listening);
    d->m_engine->start();
}

/*!
    Stops listening, and works out what was heard so far; result() follows.
*/
void QSpeechToText::stop() {
    if (d->m_state == Listening && d->m_engine)
        d->m_engine->stop();
}

/*!
    Stops listening, and drops what was heard; no result() follows.
*/
void QSpeechToText::cancel() {
    if ((d->m_state == Listening || d->m_state == Processing) && d->m_engine) {
        d->m_engine->cancel();
        d->setState(Ready);
    }
}

/*!
    \fn void QSpeechToText::engineChanged(const QString &engine)

    This signal is emitted when the engine changes to \a engine.
*/

/*!
    \fn void QSpeechToText::stateChanged(QSpeechToText::State state)

    This signal is emitted when the state changes to \a state.
*/

/*!
    \fn void QSpeechToText::errorOccurred(QSpeechToText::ErrorReason reason, const QString &errorString)

    This signal is emitted when listening fails, for \a reason, which \a errorString describes.
*/

/*!
    \fn void QSpeechToText::localeChanged(const QLocale &locale)

    This signal is emitted when the expected language changes to \a locale.
*/

/*!
    \fn void QSpeechToText::textChanged(const QString &text)

    This signal is emitted when what was heard changes to \a text.
*/

/*!
    \fn void QSpeechToText::partialResult(const QString &text)

    This signal is emitted while listening with \a text, the words heard so far, by the engines that can.
*/

/*!
    \fn void QSpeechToText::result(const QString &text)

    This signal is emitted when listening is over with \a text, the words of the utterance; \a text is empty when
    nothing was understood.
*/

QStringList QSpeechToTextEngine::available() {
    QStringList names;
#if defined(Q_OS_ANDROID)
    names << QStringLiteral("android");
#endif
#if defined(NT_STT_WHISPER)
    if (qstt_whisperAvailable())
        names << QStringLiteral("whisper");
#endif
    return names;
}

std::unique_ptr<QSpeechToTextEngine> QSpeechToTextEngine::create(const QString &name, const QVariantMap &params,
                                                                 Listener *listener, QObject *context) {
#if defined(Q_OS_ANDROID)
    if (name == QLatin1String("android"))
        return qstt_createAndroid(params, listener, context);
#endif
#if defined(NT_STT_WHISPER)
    if (name == QLatin1String("whisper"))
        return qstt_createWhisper(params, listener, context);
#endif
    Q_UNUSED(name)
    Q_UNUSED(params)
    Q_UNUSED(listener)
    Q_UNUSED(context)
    return nullptr;
}

#include "moc_qspeechtotext.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
