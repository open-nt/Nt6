// MIT License - see LICENSE
#include "qtexttospeech.h"
#include "qtexttospeechengine_p.h"

#include <QtCore/qtextboundaryfinder.h>

#include <algorithm>

/*!
    \module NtTextToSpeech
    \title Nt TextToSpeech C++ Classes
    \brief Speech from text, with the speech engine of the system.
    \cmaketarget Nt::TextToSpeech

    Nt TextToSpeech is Qt TextToSpeech: QTextToSpeech speaks text and reports its progress, and
    QVoice describes the voices. The engines are Android's, speech-dispatcher and Piper on Linux.
    QSpeechToText, Nt's own, hears speech with Android's recognizer or whisper.cpp on Linux.
    It depends on Nt Core, and on Linux on Nt Network.

    See \l{Using Nt TextToSpeech} for an introduction.
*/

/*!
    \class QTextToSpeech
    \inmodule NtTextToSpeech
    \since 6.1
    \brief The QTextToSpeech class speaks text with the speech engine of the system.

    Give QTextToSpeech text with say(), or queue several pieces with enqueue(); it speaks them in
    turn and reports its progress with stateChanged(), aboutToSynthesize() and, word by word,
    sayingWord():

    \code
    auto *speech = new QTextToSpeech(this);
    connect(speech, &QTextToSpeech::sayingWord, this,
            [](const QString &word, qsizetype id, qsizetype start, qsizetype length) {
                qDebug() << id << word << start << length;
            });
    speech->setLocale(QLocale(QLocale::English, QLocale::UnitedKingdom));
    speech->setRate(0.2);
    speech->say(QStringLiteral("Contact. Two vehicles at the north gate."));
    \endcode

    The engines are:

    \table
    \header \li Engine \li Platform \li Speaks with
    \row \li \c android \li Android \li \c android.speech.tts.TextToSpeech, the engine chosen in the
         system settings (Speech Services by Google on most phones)
    \row \li \c speechd \li Linux \li speech-dispatcher, through its socket; Nt starts the daemon with
         \c{speech-dispatcher --spawn} when it is not running, as the client library does
    \row \li \c piper \li Linux \li Piper, a neural synthesizer, run as a process with the voices
         found in \c{~/.local/share/piper} and the other places listed in
         \l{Using Nt TextToSpeech}, played with \c pw-play, \c paplay or \c aplay
    \row \li \c flite \li Linux \li CMU Flite, loaded at run time from \c libflite.so.1, with its
         voice libraries and \c .flitevox voices, played in the same way
    \endtable

    The default engine is the first of availableEngines(); \c piper is listed when the \c piper
    program is found, and \c flite when \c libflite.so.1 and a voice are. The \c android,
    \c speechd and \c flite engines report each word as it is spoken; \c piper reports none. Pausing works the same way with all of them: pause() stops the engine,
    and resume() speaks the rest of the utterance from the last word that was reported, or with
    \c piper from the start of the sentence.

    The \c piper and \c flite engines take parameters: \c piper, the program (a name or a path);
    \c voices, a directory or a list of directories of voices to search first; and \c player, a
    program that plays the WAV file it is given:

    \code
    QTextToSpeech speech(QStringLiteral("piper"),
                         {{QStringLiteral("voices"), QStringLiteral("/opt/voices")}});
    \endcode

    On Android the engine starts in the background: until it is ready, availableVoices() is empty,
    and text given to say() waits; localeChanged() and voiceChanged() report what the engine chose
    when it is ready. The APKs built by Nt declare that they look for the text-to-speech service of
    the system, which Android 11 and later require. The speechd engine finds the daemon at the
    address in \c SPEECHD_ADDRESS (\c{unix_socket:<path>}) or at its default place in
    \c XDG_RUNTIME_DIR.

    \differences
    There is no synthesize(): the engines speak, they do not hand out audio, so the capability
    QTextToSpeech::Capability::Synthesize is never reported. BoundaryHint::Word and
    BoundaryHint::Sentence act as BoundaryHint::Immediate; BoundaryHint::Utterance finishes the
    utterance that is being spoken. The speechd engine lists the voices of the output module that
    speech-dispatcher uses by default and does not take \c inet_socket addresses. The piper engine
    has no pitch, so setPitch() changes nothing there, and a new voice or rate starts Piper again,
    which loads the voice anew. The flite engine speaks English only, as Flite's voices do. Only the
    piper and flite engines take parameters. There are no engine
    plugins and no QML type. There is no engine on Windows or macOS yet.
    \enddifferences

    \sa QVoice, {Using Nt TextToSpeech}
*/

/*!
    \enum QTextToSpeech::State
    What the speech is doing.

    \value Ready Nothing is being spoken; text can be given.
    \value Speaking Text is being spoken, or waits for the engine.
    \value Paused Speaking was paused with pause(); resume() continues it.
    \value Error The engine failed; errorReason() and errorString() say why.
    \omitvalue Synthesizing
*/

/*!
    \enum QTextToSpeech::ErrorReason
    Why the speech failed.

    \value NoError Nothing failed.
    \value Initialization The engine could not be started, or there is none.
    \value Configuration A setting was not taken by the engine.
    \value Input The engine could not speak the text.
    \value Playback The engine stopped working while it spoke, for example because the speech
           daemon went away.
*/

/*!
    \enum QTextToSpeech::BoundaryHint
    Where stop() and pause() take effect.

    \value Default As soon as possible.
    \value Immediate At once.
    \value Word As Immediate.
    \value Sentence As Immediate.
    \value Utterance When the utterance being spoken is finished.
*/

/*!
    \enum QTextToSpeech::Capability
    What the engine can do.

    \value None Nothing.
    \value Speak It speaks text.
    \value PauseResume It pauses and resumes. Every engine of Nt can, since QTextToSpeech does it.
    \value WordByWordProgress It reports each word with sayingWord(). The \c piper engine does not.
    \value Synthesize It hands out audio. No engine of Nt does.
*/

namespace {

struct Utterance {
    qsizetype id = -1;
    QString text;
};

bool hasSpeech(const QString &text) {
    return std::any_of(text.cbegin(), text.cend(), [](QChar c) { return !c.isSpace(); });
}

} // namespace

class QTextToSpeechPrivate : public QTextToSpeechEngine::Listener {
public:
    explicit QTextToSpeechPrivate(QTextToSpeech *owner) : q(owner) {}

    // Runs f, then announces whatever changed of the locale and the voice since they were last announced.
    template <typename F> bool changing(F f) {
        const bool ok = f();
        const QLocale newLocale = locale();
        const QVoice newVoice = voice();
        const bool localeChanged = newLocale != announcedLocale;
        const bool voiceChanged = newVoice != announcedVoice;
        announcedLocale = newLocale;
        announcedVoice = newVoice;
        if (localeChanged)
            emit q->localeChanged(newLocale);
        if (voiceChanged)
            emit q->voiceChanged(newVoice);
        return ok;
    }

    QLocale locale() const { return engine ? engine->locale() : QLocale(); }
    QVoice voice() const { return engine ? engine->voice() : QVoice(); }
    bool ready() const { return engine && engine->isReady(); }

    void setState(QTextToSpeech::State s) {
        if (state == s)
            return;
        state = s;
        emit q->stateChanged(s);
    }

    void fail(QTextToSpeech::ErrorReason reason, const QString &text) {
        queue.clear();
        current = Utterance();
        pauseAfterUtterance = false;
        errorReason = reason;
        errorString = text;
        emit q->errorOccurred(reason, text);
        setState(QTextToSpeech::Error);
    }

    void startNext() {
        if (queue.isEmpty()) {
            current = Utterance();
            setState(QTextToSpeech::Ready);
            return;
        }
        current = queue.takeFirst();
        const qsizetype id = current.id;
        base = 0;
        lastWord = 0;
        emit q->aboutToSynthesize(id);
        if (current.id != id)
            return; // stopped by a slot
        errorReason = QTextToSpeech::ErrorReason::NoError;
        errorString.clear();
        setState(QTextToSpeech::Speaking);
        if (current.id == id && ready())
            engine->speak(current.text);
    }

    void engineReady() override {
        // The locale and the voice that the engine chose; the rate, pitch and volume set before were kept by it.
        changing([] { return true; });
        if (current.id >= 0 && state == QTextToSpeech::Speaking)
            engine->speak(current.text.mid(base));
    }

    void engineWord(qsizetype start, qsizetype length) override {
        if (current.id < 0 || state != QTextToSpeech::Speaking)
            return;
        const qsizetype from = std::clamp<qsizetype>(base + start, 0, current.text.size());
        const qsizetype size = std::clamp<qsizetype>(length, 0, current.text.size() - from);
        lastWord = from;
        emit q->sayingWord(current.text.mid(from, size), current.id, from, size);
    }

    void engineMark(qsizetype start) override {
        if (current.id >= 0 && state == QTextToSpeech::Speaking)
            lastWord = std::clamp<qsizetype>(base + start, 0, current.text.size());
    }

    void engineFinished() override {
        if (current.id < 0 || state != QTextToSpeech::Speaking)
            return;
        current = Utterance();
        if (pauseAfterUtterance) {
            pauseAfterUtterance = false;
            setState(QTextToSpeech::Paused);
            return;
        }
        startNext();
    }

    void engineError(QTextToSpeech::ErrorReason reason, const QString &text) override { fail(reason, text); }

    QTextToSpeech *q;
    std::unique_ptr<QTextToSpeechEngine> engine;
    QString engineName;
    QLocale announcedLocale;
    QVoice announcedVoice;
    QTextToSpeech::State state = QTextToSpeech::Ready;
    QTextToSpeech::ErrorReason errorReason = QTextToSpeech::ErrorReason::NoError;
    QString errorString;
    double rate = 0.0;
    double pitch = 0.0;
    double volume = 1.0;

    QList<Utterance> queue;
    Utterance current; // id -1 when none
    qsizetype nextId = 0;
    qsizetype base = 0;     // where the text that the engine speaks starts in the current utterance
    qsizetype lastWord = 0; // the start of the last word reported, in the current utterance
    bool pauseAfterUtterance = false;
};

QList<std::pair<qsizetype, qsizetype>> qtts_words(const QString &text) {
    QList<std::pair<qsizetype, qsizetype>> words;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
    for (qsizetype start = 0, end; (end = finder.toNextBoundary()) != -1; start = end) {
        const bool word =
            std::any_of(text.cbegin() + start, text.cbegin() + end, [](QChar c) { return c.isLetterOrNumber(); });
        if (word)
            words.append({start, end - start});
    }
    return words;
}

QList<QLocale> QTextToSpeechEngine::locales() const {
    QList<QLocale> result;
    for (const QVoice &v : voices()) {
        if (!result.contains(v.locale()))
            result.append(v.locale());
    }
    std::sort(result.begin(), result.end(), [](const QLocale &a, const QLocale &b) { return a.name() < b.name(); });
    return result;
}

QStringList QTextToSpeechEngine::available() {
    QStringList names;
#if defined(Q_OS_ANDROID)
    names << QStringLiteral("android");
#endif
#if defined(NT_TTS_SPEECHD)
    names << QStringLiteral("speechd");
#endif
#if defined(NT_TTS_PIPER)
    if (qtts_piperAvailable())
        names << QStringLiteral("piper");
#endif
#if defined(NT_TTS_FLITE)
    if (qtts_fliteAvailable())
        names << QStringLiteral("flite");
#endif
    return names;
}

std::unique_ptr<QTextToSpeechEngine> QTextToSpeechEngine::create(const QString &name, const QVariantMap &params,
                                                                 Listener *listener, QObject *context) {
#if defined(Q_OS_ANDROID)
    if (name == QLatin1String("android"))
        return qtts_createAndroid(params, listener, context);
#endif
#if defined(NT_TTS_SPEECHD)
    if (name == QLatin1String("speechd"))
        return qtts_createSpeechd(params, listener, context);
#endif
#if defined(NT_TTS_PIPER)
    if (name == QLatin1String("piper"))
        return qtts_createPiper(params, listener, context);
#endif
#if defined(NT_TTS_FLITE)
    if (name == QLatin1String("flite"))
        return qtts_createFlite(params, listener, context);
#endif
    Q_UNUSED(name)
    Q_UNUSED(params)
    Q_UNUSED(listener)
    Q_UNUSED(context)
    return nullptr;
}

/*!
    Constructs a text-to-speech object with the given \a parent, using the default engine of the
    system.
*/
QTextToSpeech::QTextToSpeech(QObject *parent) : QTextToSpeech(QString(), QVariantMap(), parent) {}

/*!
    Constructs a text-to-speech object with the given \a parent, using the \a engine named. An empty
    name chooses the default engine.

    \sa availableEngines()
*/
QTextToSpeech::QTextToSpeech(const QString &engine, QObject *parent) : QTextToSpeech(engine, QVariantMap(), parent) {}

/*!
    Constructs a text-to-speech object with the given \a parent, using the \a engine named, with
    \a params for the engine; see the parameters of the \c piper and \c flite engines above. The other
    engines take none.
*/
QTextToSpeech::QTextToSpeech(const QString &engine, const QVariantMap &params, QObject *parent)
    : QObject(parent), d(std::make_unique<QTextToSpeechPrivate>(this)) {
    setEngine(engine, params);
}

/*!
    Destroys the object; speech stops.
*/
QTextToSpeech::~QTextToSpeech() {
    if (d->engine && d->current.id >= 0)
        d->engine->stop();
}

/*!
    Changes to the \a engine named, with \a params for it; an empty name chooses the default engine.
    What was being spoken stops. Returns \c true if the engine was started; otherwise the state
    becomes Error with the reason ErrorReason::Initialization, and \c false is returned.

    \sa engine(), availableEngines()
*/
bool QTextToSpeech::setEngine(const QString &engine, const QVariantMap &params) {
    QString name = engine;
    if (name.isEmpty()) {
        const QStringList names = availableEngines();
        if (!names.isEmpty())
            name = names.first();
    }
    if (d->engine && name == d->engineName)
        return true;
    stop(BoundaryHint::Immediate);
    const QString oldName = d->engineName;
    const double oldRate = d->rate;
    const double oldPitch = d->pitch;
    const double oldVolume = d->volume;
    d->changing([&] {
        d->engine.reset();
        d->engineName = name;
        d->errorReason = ErrorReason::NoError;
        d->errorString.clear();
        d->setState(Ready);
        if (!name.isEmpty())
            d->engine = QTextToSpeechEngine::create(name, params, d.get(), this);
        if (d->engine) {
            d->rate = d->engine->rate();
            d->pitch = d->engine->pitch();
            d->volume = d->engine->volume();
        }
        return true;
    });
    if (d->engineName != oldName)
        emit engineChanged(d->engineName);
    if (d->rate != oldRate)
        emit rateChanged(d->rate);
    if (d->pitch != oldPitch)
        emit pitchChanged(d->pitch);
    if (d->volume != oldVolume)
        emit volumeChanged(d->volume);
    if (!d->engine) {
        d->fail(ErrorReason::Initialization, name.isEmpty()
                                                 ? tr("No text-to-speech engine is available")
                                                 : tr("The text-to-speech engine \"%1\" is not available").arg(name));
        return false;
    }
    return d->state != Error;
}

/*!
    Returns the name of the engine, such as \c speechd.

    \sa setEngine()
*/
QString QTextToSpeech::engine() const { return d->engineName; }

/*!
    Returns what the engine can do.
*/
QTextToSpeech::Capabilities QTextToSpeech::engineCapabilities() const {
    if (!d->engine)
        return Capability::None;
    return d->engine->capabilities() | Capability::PauseResume;
}

/*!
    Returns what the speech is doing.

    \sa stateChanged()
*/
QTextToSpeech::State QTextToSpeech::state() const { return d->state; }

/*!
    Returns why the last error happened, or ErrorReason::NoError.

    \sa errorString(), errorOccurred()
*/
QTextToSpeech::ErrorReason QTextToSpeech::errorReason() const { return d->errorReason; }

/*!
    Returns a description of the last error, or an empty string.

    \sa errorReason()
*/
QString QTextToSpeech::errorString() const { return d->errorString; }

/*!
    Returns the locales that the voices of the engine speak.

    \sa setLocale()
*/
QList<QLocale> QTextToSpeech::availableLocales() const { return d->engine ? d->engine->locales() : QList<QLocale>(); }

/*!
    Returns the locale whose language is spoken.

    \sa setLocale()
*/
QLocale QTextToSpeech::locale() const { return d->locale(); }

/*!
    Returns the voice that speaks.

    \sa setVoice()
*/
QVoice QTextToSpeech::voice() const { return d->voice(); }

/*!
    Returns the voices of the engine that speak locale().

    \sa findVoices(), setVoice()
*/
QList<QVoice> QTextToSpeech::availableVoices() const {
    QList<QVoice> voices = allVoices();
    const QLocale current = locale();
    voices.removeIf([&](const QVoice &v) { return v.locale() != current; });
    return voices;
}

QList<QVoice> QTextToSpeech::allVoices() const { return d->engine ? d->engine->voices() : QList<QVoice>(); }

/*!
    \fn template <typename... Criteria> QList<QVoice> QTextToSpeech::findVoices(Criteria &&...criteria) const

    Returns the voices of the engine, in every locale, that match all the \a criteria. A criterion
    is a QVoice::Gender, a QVoice::Age, a QLocale, a QLocale::Language, a QLocale::Territory, a name
    (a QString), or a QRegularExpression that the name matches:

    \code
    const QList<QVoice> british = speech.findVoices(QLocale::English, QLocale::UnitedKingdom);
    \endcode

    \sa availableVoices()
*/

/*!
    Returns the speaking rate, from -1.0 (slowest) through 0.0 (normal) to 1.0 (fastest).

    \sa setRate()
*/
double QTextToSpeech::rate() const { return d->rate; }

/*!
    Returns the pitch, from -1.0 (lowest) through 0.0 (normal) to 1.0 (highest).

    \sa setPitch()
*/
double QTextToSpeech::pitch() const { return d->pitch; }

/*!
    Returns the volume, from 0.0 (silent) to 1.0 (loudest).

    \sa setVolume()
*/
double QTextToSpeech::volume() const { return d->volume; }

/*!
    Returns the names of the engines that this build of Nt has, the default first.
*/
QStringList QTextToSpeech::availableEngines() { return QTextToSpeechEngine::available(); }

/*!
    Speaks \a text, after stopping whatever was being spoken and dropping the queue.

    \sa enqueue(), stop()
*/
void QTextToSpeech::say(const QString &text) {
    stop(BoundaryHint::Immediate);
    enqueue(text);
}

/*!
    Adds \a text to the queue, to be spoken after the text before it, and returns its id, which
    aboutToSynthesize() and sayingWord() give. Returns -1, and queues nothing, if \a text has
    nothing to say or the engine could not be started.

    \sa say()
*/
qsizetype QTextToSpeech::enqueue(const QString &text) {
    if (!d->engine || !hasSpeech(text) || (d->state == Error && !d->engine->isReady()))
        return -1;
    const qsizetype id = d->nextId++;
    d->queue.append(Utterance{id, text});
    if (d->current.id < 0 && d->state != Paused)
        d->startNext();
    return id;
}

/*!
    Stops speaking and drops the queue. With \a boundaryHint BoundaryHint::Utterance, the utterance
    being spoken is finished first.

    \sa pause()
*/
void QTextToSpeech::stop(QTextToSpeech::BoundaryHint boundaryHint) {
    d->queue.clear();
    d->pauseAfterUtterance = false;
    if (boundaryHint == BoundaryHint::Utterance && d->current.id >= 0 && d->state == Speaking)
        return;
    if (d->current.id >= 0 && d->ready())
        d->engine->stop();
    d->current = Utterance();
    if (d->state == Speaking || d->state == Paused)
        d->setState(Ready);
}

/*!
    Pauses speaking; resume() continues from the last word that was reported, or from the start of
    the utterance if the engine reports no words. With \a boundaryHint BoundaryHint::Utterance, the
    utterance being spoken is finished first.

    \sa resume(), stop()
*/
void QTextToSpeech::pause(QTextToSpeech::BoundaryHint boundaryHint) {
    if (d->state != Speaking)
        return;
    if (boundaryHint == BoundaryHint::Utterance) {
        d->pauseAfterUtterance = true;
        return;
    }
    if (d->current.id >= 0 && d->ready())
        d->engine->stop();
    d->setState(Paused);
}

/*!
    Continues the speech that pause() paused. It also cancels a pause after the utterance that has
    not happened yet.
*/
void QTextToSpeech::resume() {
    if (d->state == Speaking) {
        d->pauseAfterUtterance = false;
        return;
    }
    if (d->state != Paused)
        return;
    if (d->current.id < 0) {
        d->startNext();
        return;
    }
    d->base = d->lastWord;
    d->setState(Speaking);
    if (d->ready())
        d->engine->speak(d->current.text.mid(d->base));
}

/*!
    Sets the language to that of \a locale, with a voice that speaks it. A locale that no voice
    speaks changes nothing.

    \sa availableLocales(), localeChanged()
*/
void QTextToSpeech::setLocale(const QLocale &locale) {
    if (!d->engine)
        return;
    d->changing([&] { return d->engine->setLocale(locale); });
}

/*!
    Sets the speaking rate to \a rate, from -1.0 to 1.0; it applies to the next utterance.

    \sa rate()
*/
void QTextToSpeech::setRate(double rate) {
    rate = std::clamp(rate, -1.0, 1.0);
    if (rate == d->rate || !d->engine)
        return;
    if (d->engine->setRate(rate)) {
        d->rate = rate;
        emit rateChanged(rate);
    }
}

/*!
    Sets the pitch to \a pitch, from -1.0 to 1.0; it applies to the next utterance.

    \sa pitch()
*/
void QTextToSpeech::setPitch(double pitch) {
    pitch = std::clamp(pitch, -1.0, 1.0);
    if (pitch == d->pitch || !d->engine)
        return;
    if (d->engine->setPitch(pitch)) {
        d->pitch = pitch;
        emit pitchChanged(pitch);
    }
}

/*!
    Sets the volume to \a volume, from 0.0 to 1.0; it applies to the next utterance.

    \sa volume()
*/
void QTextToSpeech::setVolume(double volume) {
    volume = std::clamp(volume, 0.0, 1.0);
    if (volume == d->volume || !d->engine)
        return;
    if (d->engine->setVolume(volume)) {
        d->volume = volume;
        emit volumeChanged(volume);
    }
}

/*!
    Sets the voice to \a voice, one of the voices of the engine; the locale becomes the voice's.

    \sa availableVoices(), findVoices()
*/
void QTextToSpeech::setVoice(const QVoice &voice) {
    if (!d->engine)
        return;
    d->changing([&] { return d->engine->setVoice(voice); });
}

/*!
    \fn void QTextToSpeech::engineChanged(const QString &engine)
    This signal is emitted when the engine changes to \a engine.
*/

/*!
    \fn void QTextToSpeech::stateChanged(QTextToSpeech::State state)
    This signal is emitted when the state changes to \a state.
*/

/*!
    \fn void QTextToSpeech::errorOccurred(QTextToSpeech::ErrorReason reason, const QString &errorString)
    This signal is emitted when the engine fails, for \a reason, described by \a errorString. The
    state then becomes Error.
*/

/*!
    \fn void QTextToSpeech::localeChanged(const QLocale &locale)
    This signal is emitted when the locale changes to \a locale.
*/

/*!
    \fn void QTextToSpeech::rateChanged(double rate)
    This signal is emitted when the rate changes to \a rate.
*/

/*!
    \fn void QTextToSpeech::pitchChanged(double pitch)
    This signal is emitted when the pitch changes to \a pitch.
*/

/*!
    \fn void QTextToSpeech::volumeChanged(double volume)
    This signal is emitted when the volume changes to \a volume.
*/

/*!
    \fn void QTextToSpeech::voiceChanged(const QVoice &voice)
    This signal is emitted when the voice changes to \a voice.
*/

/*!
    \fn void QTextToSpeech::sayingWord(const QString &word, qsizetype id, qsizetype start, qsizetype length)
    This signal is emitted when the engine starts to speak \a word, which is \a length characters
    at \a start in the text of the utterance \a id.

    \sa enqueue()
*/

/*!
    \fn void QTextToSpeech::aboutToSynthesize(qsizetype id)
    This signal is emitted just before the utterance \a id is handed to the engine.

    \sa enqueue()
*/

#include "moc_qtexttospeech.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
