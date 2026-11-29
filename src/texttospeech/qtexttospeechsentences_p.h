// MIT License - see LICENSE
//
// The base of the engines that make a WAV file for each sentence (piper, flite) and play it with the sound player of
// the system. It splits each utterance into sentences, asks the engine for the audio of each in turn, plays the
// files in order as they come (the next sentences are made while one plays), scales them to the volume, marks the
// start of each sentence for resume(), and reports the words of a sentence at the times the engine gives, counted
// from the start of the player.
#pragma once

#include "qtexttospeechengine_p.h"

#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtemporarydir.h>

class QProcess;

class QTextToSpeechSentenceEngine : public QTextToSpeechEngine {
public:
    // A word of a sentence (start and length in the sentence) and the second at which it is spoken in its audio.
    struct WordTime {
        qsizetype start = 0;
        qsizetype length = 0;
        double seconds = 0.0;
    };

    QTextToSpeechSentenceEngine(const QVariantMap &params, Listener *listener);
    ~QTextToSpeechSentenceEngine() override;

    double volume() const override { return m_volume; }
    bool setVolume(double volume) override {
        m_volume = volume;
        return true;
    }

    void speak(const QString &text) final;
    void stop() final;

protected:
    // Called before the sentences of an utterance are given, to apply new settings.
    virtual void prepare() {}
    // Makes the audio of sentence number n (one line, without line breaks); the engine calls delivered() when it is
    // made, now or later, in the order the sentences were given.
    virtual void synthesize(quint64 n, const QString &sentence) = 0;
    // Forgets the sentences given and not delivered yet.
    virtual void cancel() {}

    void delivered(quint64 n, const QString &wavFile, const QList<WordTime> &words = {});
    // The engine cannot go on: stops, and reports reason if an utterance was being spoken.
    void failed(QTextToSpeech::ErrorReason reason, const QString &text);

    // An error for the constructor of the engine to report, or an empty string: no sound player, no directory.
    QString setupError() const;
    QString directory() const { return m_dir.path(); }
    QObject *context() { return &m_context; }
    bool isSpeaking() const { return m_speaking; }

private:
    struct Sentence {
        qsizetype start = 0; // in the utterance
        quint64 n = 0;
    };
    struct Audio {
        QString file;
        QList<WordTime> words;
    };

    void playNext();
    void stopPlayer();

    QObject m_context; // the receiver of the signals and timers; first, so it goes last
    QTemporaryDir m_dir;
    QStringList m_player;
    double m_volume = 1.0;
    quint64 m_next = 0;
    QList<Sentence> m_pending;
    QHash<quint64, Audio> m_ready;
    QProcess *m_playing = nullptr;
    quint64 m_generation = 0; // changes when the words of a playing sentence no longer apply
    bool m_speaking = false;
};

// The directories to search for voices: those of the parameter "voices" (a path or a list), of the environment
// variable env (separated by colons) if given, then each of subdirectories under $XDG_DATA_HOME and $XDG_DATA_DIRS.
QStringList qtts_voiceDirectories(const QVariantMap &params, const char *env, const QStringList &subdirectories);
// Scales the 16-bit samples of a WAV file by volume, in place.
void qtts_scaleWav(const QString &path, double volume);
// Writes mono 16-bit samples as a WAV file.
bool qtts_writeWav(const QString &path, const qint16 *samples, qsizetype count, int sampleRate);
