// MIT License - see LICENSE
//
// The "piper" engine: Piper (github.com/OHF-Voice/piper1-gpl, and the older C++ rhasspy/piper), a neural
// synthesizer that runs on the CPU, with its voices (<name>.onnx and <name>.onnx.json) found in the usual
// directories. One piper process per voice and rate stays running, since loading a voice takes seconds: it reads a
// line of text at a time on its standard input and writes a WAV file for each into a directory (-d), naming the file
// in its output ("Wrote <path>" in the log of the Python piper, the path alone from the C++ one).
// QTextToSpeechSentenceEngine gives it one line per sentence and plays the files. Piper does not say where the words
// are, so only the start of each sentence is marked, for pause() and resume().

#include "qtexttospeechsentences_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qprocess.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtimer.h>

#include <algorithm>
#include <cmath>

namespace {

struct PiperVoiceFile {
    QString model; // the .onnx file
    QString name;  // "alan (medium)", or "semaine (prudence)" for a speaker of a voice with several
    QLocale locale;
    int speaker = -1; // the speaker id, for a voice with several
};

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

class PiperEngine : public QTextToSpeechSentenceEngine {
public:
    PiperEngine(const QVariantMap &params, Listener *listener) : QTextToSpeechSentenceEngine(params, listener) {
        m_program = findPiper(params);
        m_files = findVoices(qtts_voiceDirectories(
            params, "PIPER_VOICES",
            {QStringLiteral("piper"), QStringLiteral("piper-voices"), QStringLiteral("piper/voices")}));
        for (const PiperVoiceFile &f : std::as_const(m_files))
            m_voices.append(QtPrivate::makeVoice(f.name, f.locale, QVoice::Unknown, QVoice::Other,
                                                 f.model + u'#' + QString::number(f.speaker)));
        QString error = setupError();
        if (m_program.isEmpty())
            error = QCoreApplication::translate("QTextToSpeech", "Piper is not installed");
        else if (m_voices.isEmpty())
            error = QCoreApplication::translate("QTextToSpeech", "No Piper voices were found");
        if (!error.isEmpty()) {
            listener->engineError(QTextToSpeech::ErrorReason::Initialization, error);
            return;
        }
        // The voice of the system's language if there is one.
        const QLocale system;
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
        QTimer::singleShot(0, context(), [this] {
            if (!m_piper)
                startPiper();
        });
    }
    ~PiperEngine() override { stopPiper(); }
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
    bool setRate(double rate) override {
        m_rate = rate;
        return true;
    }
    bool setPitch(double) override { return false; } // Piper's voices have one pitch

protected:
    void prepare() override {
        if (m_ok && (!m_piper || m_running != config()))
            startPiper();
    }
    void synthesize(quint64 n, const QString &sentence) override {
        if (!m_piper)
            return;
        m_piper->write(sentence.toUtf8() + '\n');
        m_lines.append(n);
    }

private:
    QString lengthScale() const {
        // The length of the phonemes: 2^-rate, so that a rate of 1 speaks twice as fast.
        return QString::number(std::exp2(-m_rate), 'f', 3);
    }
    QString config() const { return QtPrivate::voiceData(m_voices.at(m_current)).toString() + u'|' + lengthScale(); }

    void stopPiper() {
        if (!m_piper)
            return;
        QObject::disconnect(m_piper, nullptr, context(), nullptr);
        m_piper->kill();
        m_piper->waitForFinished(1000);
        delete m_piper;
        m_piper = nullptr;
    }

    void startPiper() {
        stopPiper();
        m_running = config();
        m_lines.clear(); // the lines of the old process are not coming
        m_output.clear();
        const PiperVoiceFile &file = m_files.at(m_current);
        QStringList args{
            QStringLiteral("-m"), file.model, QStringLiteral("-d"), directory(), QStringLiteral("--length-scale"),
            lengthScale()};
        if (file.speaker >= 0)
            args << QStringLiteral("-s") << QString::number(file.speaker);
        m_piper = new QProcess;
        m_piper->setProcessChannelMode(QProcess::MergedChannels);
        QObject::connect(m_piper, &QProcess::readyReadStandardOutput, context(), [this] { readPiper(); });
        QObject::connect(m_piper, &QProcess::finished, context(), [this](int code, QProcess::ExitStatus) {
            const QString text = QCoreApplication::translate("QTextToSpeech", "Piper stopped (exit code %1): %2")
                                     .arg(code)
                                     .arg(QString::fromUtf8(m_output.trimmed().right(300)));
            m_piper->deleteLater();
            m_piper = nullptr;
            failed(QTextToSpeech::ErrorReason::Playback, text);
        });
        QObject::connect(m_piper, &QProcess::errorOccurred, context(), [this](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            m_piper->deleteLater();
            m_piper = nullptr;
            failed(QTextToSpeech::ErrorReason::Playback,
                   QCoreApplication::translate("QTextToSpeech", "Piper could not be started: %1").arg(m_program));
        });
        m_piper->start(m_program, args);
    }

    // Finds the WAV files that piper names, in the order of the lines it was given.
    void readPiper() {
        m_output += m_piper->readAll();
        qsizetype from = 0;
        qsizetype end;
        while ((end = m_output.indexOf('\n', from)) >= 0) {
            const QString line = QString::fromUtf8(m_output.mid(from, end - from)).trimmed();
            from = end + 1;
            const qsizetype at = line.indexOf(directory());
            if (at < 0 || !line.endsWith(QLatin1String(".wav")) || m_lines.isEmpty())
                continue;
            delivered(m_lines.takeFirst(), line.mid(at));
        }
        m_output.remove(0, from);
        // Keep the end of the output for the message if piper stops.
        if (m_output.size() > 4096)
            m_output = m_output.right(4096);
    }

    QString m_program;
    QList<PiperVoiceFile> m_files;
    QList<QVoice> m_voices;
    qsizetype m_current = 0;
    bool m_ok = false;
    double m_rate = 0.0;

    QProcess *m_piper = nullptr;
    QString m_running; // the voice and rate that m_piper speaks with
    QByteArray m_output;
    QList<quint64> m_lines; // the sentences given to piper and not named yet, in order
};

} // namespace

bool qtts_piperAvailable() { return !findPiper(QVariantMap()).isEmpty(); }

std::unique_ptr<QTextToSpeechEngine> qtts_createPiper(const QVariantMap &params,
                                                      QTextToSpeechEngine::Listener *listener, QObject *) {
    return std::make_unique<PiperEngine>(params, listener);
}
