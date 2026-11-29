// MIT License - see LICENSE
//
// The engines behind QTextToSpeech. An engine speaks one utterance at a time and tells its listener where it is;
// QTextToSpeech keeps the queue of utterances, the ids, the state and the pausing (it stops the engine and speaks
// the rest of the text from the last word when it resumes), so that every engine behaves the same.
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qlocale.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtTextToSpeech/qtexttospeech.h>
#include <QtTextToSpeech/qvoice.h>

#include <memory>

class QTextToSpeechEngine {
public:
    // What an engine reports, on the thread of the QTextToSpeech.
    class Listener {
    public:
        virtual ~Listener() = default;
        // An engine that starts asynchronously (Android) is now ready, or failed (then engineError() follows).
        virtual void engineReady() = 0;
        // The word of the current utterance at start, length characters long, is about to be spoken.
        virtual void engineWord(qsizetype start, qsizetype length) = 0;
        // Speaking has reached start in the current utterance, a place that resume() can go back to, such as the
        // start of a sentence, for engines that do not report words.
        virtual void engineMark(qsizetype start) = 0;
        // The current utterance was spoken to its end.
        virtual void engineFinished() = 0;
        virtual void engineError(QTextToSpeech::ErrorReason reason, const QString &text) = 0;
    };

    explicit QTextToSpeechEngine(Listener *listener) : m_listener(listener) {}
    virtual ~QTextToSpeechEngine() = default;
    QTextToSpeechEngine(const QTextToSpeechEngine &) = delete;
    QTextToSpeechEngine &operator=(const QTextToSpeechEngine &) = delete;

    // False while an engine that starts asynchronously is not ready yet.
    virtual bool isReady() const { return true; }
    virtual QTextToSpeech::Capabilities capabilities() const = 0;

    // Every voice of the engine, in the engine's order, and every locale that a voice has.
    virtual QList<QVoice> voices() const = 0;
    QList<QLocale> locales() const;

    virtual QLocale locale() const = 0;
    virtual QVoice voice() const = 0;
    // Each returns false when the engine cannot use the value; a new locale also chooses a voice of it, and a new
    // voice brings its locale.
    virtual bool setLocale(const QLocale &locale) = 0;
    virtual bool setVoice(const QVoice &voice) = 0;

    // Values in the ranges of QTextToSpeech, applied to the next utterance.
    virtual double rate() const { return 0.0; }
    virtual double pitch() const { return 0.0; }
    virtual double volume() const { return 1.0; }
    virtual bool setRate(double rate) = 0;
    virtual bool setPitch(double pitch) = 0;
    virtual bool setVolume(double volume) = 0;

    // Speaks text, after stopping whatever was being spoken. Word positions are reported in text.
    virtual void speak(const QString &text) = 0;
    // Stops at once; the stopped utterance is not reported as finished.
    virtual void stop() = 0;

    // The engines that this build has, best first, and one of them made by name.
    static QStringList available();
    static std::unique_ptr<QTextToSpeechEngine> create(const QString &name, const QVariantMap &params,
                                                       Listener *listener, QObject *context);

protected:
    Listener *listener() const { return m_listener; }

private:
    Listener *m_listener;
};

// The words of text as (start, length) pairs, for engines that mark them.
QList<std::pair<qsizetype, qsizetype>> qtts_words(const QString &text);

std::unique_ptr<QTextToSpeechEngine> qtts_createSpeechd(const QVariantMap &params,
                                                        QTextToSpeechEngine::Listener *listener, QObject *context);
std::unique_ptr<QTextToSpeechEngine> qtts_createPiper(const QVariantMap &params,
                                                      QTextToSpeechEngine::Listener *listener, QObject *context);
bool qtts_piperAvailable();
std::unique_ptr<QTextToSpeechEngine> qtts_createFlite(const QVariantMap &params,
                                                      QTextToSpeechEngine::Listener *listener, QObject *context);
bool qtts_fliteAvailable();
std::unique_ptr<QTextToSpeechEngine> qtts_createAndroid(const QVariantMap &params,
                                                        QTextToSpeechEngine::Listener *listener, QObject *context);
