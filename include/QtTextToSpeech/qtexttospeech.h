// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qlocale.h>
#include <QtCore/qobject.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtTextToSpeech/qvoice.h>

#include <memory>
#include <type_traits>
#include <utility>

class QTextToSpeechPrivate;

class QTextToSpeech : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString engine READ engine WRITE setEngine NOTIFY engineChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(double rate READ rate WRITE setRate NOTIFY rateChanged)
    Q_PROPERTY(double pitch READ pitch WRITE setPitch NOTIFY pitchChanged)
    Q_PROPERTY(QLocale locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(QVoice voice READ voice WRITE setVoice NOTIFY voiceChanged)
    Q_PROPERTY(Capabilities engineCapabilities READ engineCapabilities NOTIFY engineChanged)

public:
    enum State { Ready, Speaking, Paused, Error, Synthesizing };
    Q_ENUM(State)

    enum class ErrorReason { NoError, Initialization, Configuration, Input, Playback };
    Q_ENUM(ErrorReason)

    enum class BoundaryHint { Default, Immediate, Word, Sentence, Utterance };
    Q_ENUM(BoundaryHint)

    enum class Capability {
        None = 0,
        Speak = 1 << 0,
        PauseResume = 1 << 1,
        WordByWordProgress = 1 << 2,
        Synthesize = 1 << 3
    };
    Q_DECLARE_FLAGS(Capabilities, Capability)
    Q_FLAG(Capabilities)

    explicit QTextToSpeech(QObject *parent = nullptr);
    explicit QTextToSpeech(const QString &engine, QObject *parent = nullptr);
    QTextToSpeech(const QString &engine, const QVariantMap &params, QObject *parent = nullptr);
    ~QTextToSpeech() override;

    Q_INVOKABLE bool setEngine(const QString &engine, const QVariantMap &params = QVariantMap());
    QString engine() const;
    QTextToSpeech::Capabilities engineCapabilities() const;

    QTextToSpeech::State state() const;
    Q_INVOKABLE QTextToSpeech::ErrorReason errorReason() const;
    Q_INVOKABLE QString errorString() const;

    Q_INVOKABLE QList<QLocale> availableLocales() const;
    QLocale locale() const;

    QVoice voice() const;
    Q_INVOKABLE QList<QVoice> availableVoices() const;

    double rate() const;
    double pitch() const;
    double volume() const;

    Q_INVOKABLE static QStringList availableEngines();

    template <typename... Criteria> QList<QVoice> findVoices(Criteria &&...criteria) const {
        QList<QVoice> voices = allVoices();
        voices.removeIf([&](const QVoice &voice) { return !(voiceMatches(voice, criteria) && ...); });
        return voices;
    }

public slots:
    void say(const QString &text);
    qsizetype enqueue(const QString &text);
    void stop(QTextToSpeech::BoundaryHint boundaryHint = QTextToSpeech::BoundaryHint::Default);
    void pause(QTextToSpeech::BoundaryHint boundaryHint = QTextToSpeech::BoundaryHint::Default);
    void resume();

    void setLocale(const QLocale &locale);
    void setRate(double rate);
    void setPitch(double pitch);
    void setVolume(double volume);
    void setVoice(const QVoice &voice);

signals:
    void engineChanged(const QString &engine);
    void stateChanged(QTextToSpeech::State state);
    void errorOccurred(QTextToSpeech::ErrorReason reason, const QString &errorString);
    void localeChanged(const QLocale &locale);
    void rateChanged(double rate);
    void pitchChanged(double pitch);
    void volumeChanged(double volume);
    void voiceChanged(const QVoice &voice);
    void sayingWord(const QString &word, qsizetype id, qsizetype start, qsizetype length);
    void aboutToSynthesize(qsizetype id);

private:
    friend class QTextToSpeechPrivate;
    QList<QVoice> allVoices() const;

    static bool voiceMatches(const QVoice &voice, QVoice::Gender gender) { return voice.gender() == gender; }
    static bool voiceMatches(const QVoice &voice, QVoice::Age age) { return voice.age() == age; }
    static bool voiceMatches(const QVoice &voice, const QLocale &locale) { return voice.locale() == locale; }
    static bool voiceMatches(const QVoice &voice, QLocale::Language language) {
        return voice.locale().language() == language;
    }
    static bool voiceMatches(const QVoice &voice, QLocale::Territory territory) {
        return voice.locale().territory() == territory;
    }
    static bool voiceMatches(const QVoice &voice, const QString &name) { return voice.name() == name; }
    static bool voiceMatches(const QVoice &voice, const char *name) { return voice.name() == QString::fromUtf8(name); }
    static bool voiceMatches(const QVoice &voice, const QRegularExpression &name) {
        return name.match(voice.name()).hasMatch();
    }

    std::unique_ptr<QTextToSpeechPrivate> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QTextToSpeech::Capabilities)
