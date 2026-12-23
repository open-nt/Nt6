// MIT License - see LICENSE
//
// The engines behind QSpeechToText. An engine listens for one utterance at a time and reports what it hears to its
// listener; QSpeechToText keeps the state, the text and the errors, so that every engine behaves the same.
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qlocale.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtTextToSpeech/qspeechtotext.h>

#include <memory>

class QSpeechToTextEngine {
public:
    // What an engine reports, on the thread of the QSpeechToText.
    class Listener {
    public:
        virtual ~Listener() = default;
        // Listening has begun: the microphone is open.
        virtual void engineListening() = 0;
        // The speaker has stopped and the words are being worked out.
        virtual void engineProcessing() = 0;
        // What has been heard so far, while listening.
        virtual void enginePartial(const QString &text) = 0;
        // The words of the utterance; empty when nothing was understood. Listening is over.
        virtual void engineResult(const QString &text) = 0;
        // Listening failed and is over.
        virtual void engineError(QSpeechToText::ErrorReason reason, const QString &text) = 0;
    };

    explicit QSpeechToTextEngine(Listener *listener) : m_listener(listener) {}
    virtual ~QSpeechToTextEngine() = default;
    QSpeechToTextEngine(const QSpeechToTextEngine &) = delete;
    QSpeechToTextEngine &operator=(const QSpeechToTextEngine &) = delete;

    // Why the engine cannot listen at all (no model, no recorder), or empty.
    virtual QString setupError() const { return {}; }

    virtual QList<QLocale> locales() const = 0;
    virtual QLocale locale() const = 0;
    // False when the engine cannot hear the language of locale.
    virtual bool setLocale(const QLocale &locale) = 0;

    // Starts listening for one utterance; engineListening() follows, then engineResult() or engineError().
    virtual void start() = 0;
    // Stops listening and works out what was heard so far.
    virtual void stop() = 0;
    // Stops at once; nothing more is reported.
    virtual void cancel() = 0;

    // The engines that this build has, best first, and one of them made by name.
    static QStringList available();
    static std::unique_ptr<QSpeechToTextEngine> create(const QString &name, const QVariantMap &params,
                                                       Listener *listener, QObject *context);

protected:
    Listener *listener() const { return m_listener; }

private:
    Listener *m_listener;
};

std::unique_ptr<QSpeechToTextEngine> qstt_createWhisper(const QVariantMap &params,
                                                        QSpeechToTextEngine::Listener *listener, QObject *context);
bool qstt_whisperAvailable();
std::unique_ptr<QSpeechToTextEngine> qstt_createAndroid(const QVariantMap &params,
                                                        QSpeechToTextEngine::Listener *listener, QObject *context);
