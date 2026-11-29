// MIT License - see LICENSE
//
// The "piper" engine: Piper (github.com/OHF-Voice/piper1-gpl, and the older C++ rhasspy/piper), a neural
// synthesizer that runs on the CPU, with its voices (<name>.onnx and <name>.onnx.json) found in the usual
// directories. One piper process per voice and rate stays running, since loading a voice takes seconds: it reads a
// line of text at a time on its standard input and writes a WAV file for each into a directory (-d), naming the file
// in its output ("Wrote <path>" in the log of the Python piper, the path alone from the C++ one). Each utterance goes
// as one line per sentence, so that the first sentence plays while the next ones are synthesized; each file is
// played by the sound player of the system (pw-play, paplay or aplay) and deleted. Piper does not say where the
// words are, so the engine marks the start of each sentence instead, for pause() and resume().

#include "qtexttospeechengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qhash.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qprocess.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtCore/qtextboundaryfinder.h>
#include <QtCore/qtimer.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

struct PiperVoiceFile {
    QString model; // the .onnx file
    QString name;  // "alan (medium)", or "semaine (prudence)" for a speaker of a voice with several
    QLocale locale;
    int speaker = -1; // the speaker id, for a voice with several
};

// The directories that hold Piper voices, in the order searched.
QStringList voiceDirectories(const QVariantMap &params) {
    QStringList dirs;
    const QVariant given = params.value(QStringLiteral("voices"));
    if (given.isValid())
        dirs << (given.typeId() == QMetaType::QStringList ? given.toStringList() : QStringList{given.toString()});
    const QString env = qEnvironmentVariable("PIPER_VOICES");
    if (!env.isEmpty())
        dirs << env.split(u':', Qt::SkipEmptyParts);
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QLatin1String("/.local/share");
    QStringList dataDirs = qEnvironmentVariable("XDG_DATA_DIRS").split(u':', Qt::SkipEmptyParts);
    if (dataDirs.isEmpty())
        dataDirs = {QStringLiteral("/usr/local/share"), QStringLiteral("/usr/share")};
    dataDirs.prepend(dataHome);
    for (const QString &d : std::as_const(dataDirs))
        dirs << d + QLatin1String("/piper") << d + QLatin1String("/piper-voices") << d + QLatin1String("/piper/voices");
    return dirs;
}

QList<PiperVoiceFile> findVoices(const QStringList &dirs) {
    QList<PiperVoiceFile> voices;
    QStringList seen;
    for (const QString &dir : dirs) {
        const QStringList models = QDir(dir).entryList({QStringLiteral("*.onnx")}, QDir::Files, QDir::Name);
        for (const QString &file : models) {
            const QString model = QDir(dir).filePath(file);
            QFile config(model + QLatin1String(".json"));
            if (seen.contains(file) || !config.open(QIODevice::ReadOnly))
                continue;
            seen << file;
            const QJsonObject json = QJsonDocument::fromJson(config.readAll()).object();
            // "en_GB-alan-medium": the language, the name and the quality, when the configuration does not say.
            const QStringList parts = QFileInfo(file).completeBaseName().split(u'-');
            QString code = json.value(QLatin1String("language")).toObject().value(QLatin1String("code")).toString();
            if (code.isEmpty())
                code = parts.value(0);
            const QLocale locale(code);
            if (locale.language() == QLocale::C)
                continue;
            QString name = json.value(QLatin1String("dataset")).toString();
            if (name.isEmpty())
                name = parts.value(1, parts.value(0));
            const QString quality =
                json.value(QLatin1String("audio")).toObject().value(QLatin1String("quality")).toString();
            const QJsonObject speakers = json.value(QLatin1String("speaker_id_map")).toObject();
            if (speakers.size() > 1) {
                for (auto it = speakers.begin(); it != speakers.end(); ++it)
                    voices.append({model, name + QLatin1String(" (") + it.key() + u')', locale, it.value().toInt()});
            } else {
                voices.append(
                    {model, quality.isEmpty() ? name : name + QLatin1String(" (") + quality + u')', locale, -1});
            }
        }
    }
    return voices;
}

QString findPiper(const QVariantMap &params) {
    const QString given = params.value(QStringLiteral("piper")).toString();
    if (!given.isEmpty())
        return given.contains(u'/') ? (QFileInfo(given).isExecutable() ? given : QString())
                                    : QStandardPaths::findExecutable(given);
    QString path = QStandardPaths::findExecutable(QStringLiteral("piper"));
    if (path.isEmpty())
        path = QStandardPaths::findExecutable(QStringLiteral("piper-tts"));
    if (path.isEmpty())
        path =
            QStandardPaths::findExecutable(QStringLiteral("piper"), {QDir::homePath() + QLatin1String("/.local/bin")});
    return path;
}

// The sound player and the arguments before the file name.
QStringList findPlayer(const QVariantMap &params) {
    const QString given = params.value(QStringLiteral("player")).toString();
    if (!given.isEmpty())
        return {given};
    if (const QString p = QStandardPaths::findExecutable(QStringLiteral("pw-play")); !p.isEmpty())
        return {p};
    if (const QString p = QStandardPaths::findExecutable(QStringLiteral("paplay")); !p.isEmpty())
        return {p};
    if (const QString p = QStandardPaths::findExecutable(QStringLiteral("aplay")); !p.isEmpty())
        return {p, QStringLiteral("-q")};
    return {};
}

// Scales the 16-bit samples of a WAV file by volume, in place.
void scaleWav(const QString &path, double volume) {
    QFile file(path);
    if (volume >= 1.0 || !file.open(QIODevice::ReadWrite))
        return;
    QByteArray bytes = file.readAll();
    if (bytes.size() < 12 || !bytes.startsWith("RIFF") || bytes.mid(8, 4) != "WAVE")
        return;
    qsizetype at = 12;
    int bits = 0;
    while (at + 8 <= bytes.size()) {
        const QByteArray id = bytes.mid(at, 4);
        quint32 size = 0;
        std::memcpy(&size, bytes.constData() + at + 4, 4); // little-endian, as the machines Nt runs on
        const qsizetype body = at + 8;
        if (id == "fmt " && body + 16 <= bytes.size()) {
            quint16 b = 0;
            std::memcpy(&b, bytes.constData() + body + 14, 2);
            bits = b;
        } else if (id == "data" && bits == 16) {
            const qsizetype end = std::min<qsizetype>(bytes.size(), body + qsizetype(size));
            for (qsizetype i = body; i + 1 < end; i += 2) {
                qint16 sample = 0;
                std::memcpy(&sample, bytes.constData() + i, 2);
                sample = qint16(std::lround(sample * volume));
                std::memcpy(bytes.data() + i, &sample, 2);
            }
            file.seek(0);
            file.write(bytes);
            return;
        }
        at = body + qsizetype(size) + (size & 1);
    }
}

class PiperEngine : public QTextToSpeechEngine {
public:
    PiperEngine(const QVariantMap &params, Listener *listener) : QTextToSpeechEngine(listener) {
        m_program = findPiper(params);
        m_player = findPlayer(params);
        m_files = findVoices(voiceDirectories(params));
        for (const PiperVoiceFile &f : std::as_const(m_files))
            m_voices.append(QtPrivate::makeVoice(f.name, f.locale, QVoice::Unknown, QVoice::Other,
                                                 f.model + u'#' + QString::number(f.speaker)));
        QString error;
        if (m_program.isEmpty())
            error = QCoreApplication::translate("QTextToSpeech", "Piper is not installed");
        else if (m_voices.isEmpty())
            error = QCoreApplication::translate("QTextToSpeech", "No Piper voices were found");
        else if (m_player.isEmpty())
            error =
                QCoreApplication::translate("QTextToSpeech", "No sound player (pw-play, paplay or aplay) was found");
        else if (!m_dir.isValid())
            error = QCoreApplication::translate("QTextToSpeech", "Cannot make a temporary directory");
        if (!error.isEmpty()) {
            listener->engineError(QTextToSpeech::ErrorReason::Initialization, error);
            return;
        }
        // The voice of the system's language if there is one.
        const QLocale system;
        m_current = 0;
        for (int pass = 0; pass < 2; ++pass) {
            const auto it = std::find_if(m_voices.cbegin(), m_voices.cend(), [&](const QVoice &v) {
                return pass == 0 ? v.locale() == system : v.locale().language() == system.language();
            });
            if (it != m_voices.cend()) {
                m_current = it - m_voices.cbegin();
                break;
            }
        }
        m_ok = true;
        // Started once the code that made the engine has chosen a voice, so that the voice is loaded once.
        QTimer::singleShot(0, &m_context, [this] {
            if (!m_piper)
                startPiper();
        });
    }
    ~PiperEngine() override {
        stopPlayer();
        if (m_piper) {
            QObject::disconnect(m_piper, nullptr, &m_context, nullptr);
            m_piper->kill();
            m_piper->waitForFinished(1000);
            delete m_piper;
        }
    }
    PiperEngine(const PiperEngine &) = delete;
    PiperEngine &operator=(const PiperEngine &) = delete;

    bool isReady() const override { return m_ok; }
    QTextToSpeech::Capabilities capabilities() const override { return QTextToSpeech::Capability::Speak; }
    QList<QVoice> voices() const override { return m_voices; }
    QLocale locale() const override { return m_ok ? m_voices.at(m_current).locale() : QLocale(); }
    QVoice voice() const override { return m_ok ? m_voices.at(m_current) : QVoice(); }

    bool setLocale(const QLocale &locale) override {
        const auto it =
            std::find_if(m_voices.cbegin(), m_voices.cend(), [&](const QVoice &v) { return v.locale() == locale; });
        return it != m_voices.cend() && setVoice(*it);
    }
    bool setVoice(const QVoice &voice) override {
        const qsizetype i = m_voices.indexOf(voice);
        if (i < 0)
            return false;
        m_current = i;
        return true;
    }

    double rate() const override { return m_rate; }
    double volume() const override { return m_volume; }
    bool setRate(double rate) override {
        m_rate = rate;
        return true;
    }
    bool setPitch(double) override { return false; } // Piper's voices have one pitch
    bool setVolume(double volume) override {
        m_volume = volume;
        return true;
    }

    void speak(const QString &text) override {
        stop();
        if (!m_ok)
            return;
        if (!m_piper || m_running != config())
            startPiper();
        // Line breaks are spaces here: Unicode ends a sentence at each, which would cut text wrapped into lines.
        QString flat = text;
        for (QChar &c : flat) {
            if (c.unicode() < 0x20)
                c = u' ';
        }
        QTextBoundaryFinder finder(QTextBoundaryFinder::Sentence, flat);
        for (qsizetype start = 0, end; (end = finder.toNextBoundary()) != -1; start = end) {
            const QString sentence = flat.mid(start, end - start);
            if (!std::any_of(sentence.cbegin(), sentence.cend(), [](QChar c) { return c.isLetterOrNumber(); }))
                continue;
            m_piper->write(sentence.trimmed().toUtf8() + '\n');
            m_pending.append({start, ++m_sent});
        }
        m_speaking = !m_pending.isEmpty();
        if (!m_speaking)
            QMetaObject::invokeMethod(&m_context, [this] { listener()->engineFinished(); }, Qt::QueuedConnection);
    }

    void stop() override {
        m_speaking = false;
        m_pending.clear();
        for (const QString &file : std::as_const(m_ready))
            QFile::remove(file);
        m_ready.clear();
        stopPlayer();
    }

private:
    struct Sentence {
        qsizetype start;
        quint64 line; // the number of the line that piper was given
    };

    QString config() const {
        // length_scale is the length of the phonemes: 2^-rate, so that a rate of 1 speaks twice as fast.
        return QtPrivate::voiceData(m_voices.at(m_current)).toString() + u'|' +
               QString::number(std::exp2(-m_rate), 'f', 3);
    }

    void startPiper() {
        if (m_piper) {
            QObject::disconnect(m_piper, nullptr, &m_context, nullptr);
            m_piper->kill();
            m_piper->waitForFinished(1000);
            delete m_piper;
        }
        m_running = config();
        m_received = m_sent; // the lines of the old process are not coming
        m_output.clear();
        const PiperVoiceFile &file = m_files.at(m_current);
        QStringList args{QStringLiteral("-m"),
                         file.model,
                         QStringLiteral("-d"),
                         m_dir.path(),
                         QStringLiteral("--length-scale"),
                         QString::number(std::exp2(-m_rate), 'f', 3)};
        if (file.speaker >= 0)
            args << QStringLiteral("-s") << QString::number(file.speaker);
        m_piper = new QProcess;
        m_piper->setProcessChannelMode(QProcess::MergedChannels);
        QObject::connect(m_piper, &QProcess::readyReadStandardOutput, &m_context, [this] { readPiper(); });
        QObject::connect(m_piper, &QProcess::finished, &m_context, [this](int code, QProcess::ExitStatus) {
            failed(QCoreApplication::translate("QTextToSpeech", "Piper stopped (exit code %1): %2")
                       .arg(code)
                       .arg(QString::fromUtf8(m_output.trimmed().right(300))));
        });
        QObject::connect(m_piper, &QProcess::errorOccurred, &m_context, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                failed(QCoreApplication::translate("QTextToSpeech", "Piper could not be started: %1").arg(m_program));
        });
        m_piper->start(m_program, args);
    }

    void failed(const QString &text) {
        const bool speaking = m_speaking;
        stop();
        if (m_piper) {
            m_piper->deleteLater();
            m_piper = nullptr;
        }
        if (speaking)
            listener()->engineError(QTextToSpeech::ErrorReason::Playback, text);
    }

    // Finds the WAV files that piper names, in the order of the lines it was given.
    void readPiper() {
        m_output += m_piper->readAll();
        qsizetype end;
        while ((end = m_output.indexOf('\n')) >= 0) {
            const QString line = QString::fromUtf8(m_output.left(end)).trimmed();
            m_output.remove(0, end + 1);
            const qsizetype at = line.indexOf(m_dir.path());
            if (at < 0 || !line.endsWith(QLatin1String(".wav")))
                continue;
            const QString path = line.mid(at);
            const quint64 number = ++m_received;
            const bool wanted =
                std::any_of(m_pending.cbegin(), m_pending.cend(), [&](const Sentence &s) { return s.line == number; });
            if (wanted)
                m_ready.insert(number, path);
            else
                QFile::remove(path);
        }
        // Keep the end of the output for the message if piper stops.
        if (m_output.size() > 4096)
            m_output = m_output.right(4096);
        playNext();
    }

    void playNext() {
        if (m_playing || m_pending.isEmpty() || !m_ready.contains(m_pending.first().line))
            return;
        const Sentence sentence = m_pending.takeFirst();
        const QString path = m_ready.take(sentence.line);
        scaleWav(path, m_volume);
        listener()->engineMark(sentence.start);
        m_playing = new QProcess;
        QObject::connect(m_playing, &QProcess::finished, &m_context, [this, path](int, QProcess::ExitStatus) {
            QFile::remove(path);
            m_playing->deleteLater();
            m_playing = nullptr;
            if (!m_speaking)
                return;
            if (m_pending.isEmpty()) {
                m_speaking = false;
                listener()->engineFinished();
                return;
            }
            playNext();
        });
        QObject::connect(m_playing, &QProcess::errorOccurred, &m_context, [this, path](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            QFile::remove(path);
            m_playing->deleteLater();
            m_playing = nullptr;
            const bool speaking = m_speaking;
            stop();
            if (speaking)
                listener()->engineError(
                    QTextToSpeech::ErrorReason::Playback,
                    QCoreApplication::translate("QTextToSpeech", "The sound player %1 could not be started")
                        .arg(m_player.first()));
        });
        m_playing->start(m_player.first(), m_player.mid(1) << path);
    }

    void stopPlayer() {
        if (!m_playing)
            return;
        QObject::disconnect(m_playing, nullptr, &m_context, nullptr);
        m_playing->kill();
        m_playing->waitForFinished(1000);
        delete m_playing;
        m_playing = nullptr;
    }

    QObject m_context; // the receiver of the processes' signals; first, so it goes last
    QTemporaryDir m_dir;
    QString m_program;
    QStringList m_player;
    QList<PiperVoiceFile> m_files;
    QList<QVoice> m_voices;
    qsizetype m_current = 0;
    bool m_ok = false;
    double m_rate = 0.0;
    double m_volume = 1.0;

    QProcess *m_piper = nullptr;
    QString m_running; // the voice and rate that m_piper speaks with
    QByteArray m_output;
    quint64 m_sent = 0;     // the lines given to piper
    quint64 m_received = 0; // the files it named
    QList<Sentence> m_pending;
    QHash<quint64, QString> m_ready; // the files of sentences still to play, by line
    QProcess *m_playing = nullptr;
    bool m_speaking = false;
};

} // namespace

bool qtts_piperAvailable() { return !findPiper(QVariantMap()).isEmpty(); }

std::unique_ptr<QTextToSpeechEngine> qtts_createPiper(const QVariantMap &params,
                                                      QTextToSpeechEngine::Listener *listener, QObject *) {
    return std::make_unique<PiperEngine>(params, listener);
}
