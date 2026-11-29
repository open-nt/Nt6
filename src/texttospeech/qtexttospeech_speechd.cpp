// MIT License - see LICENSE
//
// The "speechd" engine: speech-dispatcher, spoken to in SSIP (its text protocol) over its Unix socket, without
// libspeechd. Commands are answered in order, each with lines "NNN-data" and a last line "NNN text"; codes 700-799
// are events, which come between the answers when notifications are on. Each utterance goes as SSML with a mark
// before each word, so that the INDEX MARK events say which word is being spoken. Commands wait for their answer
// (on a local socket that takes a moment); events are handed on from the event loop, never from inside a command.
// Writes are flushed before waiting, since QLocalSocket::waitForReadyRead() does not send them.

#include "qtexttospeechengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qprocess.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qlocalsocket.h>

#include <cmath>

namespace {

constexpr int kReplyTimeout = 5000; // milliseconds

struct Reply {
    int code = 0;
    QList<QByteArray> lines; // the data lines, without their code
    QByteArray text;         // the last line, without its code
    bool ok() const { return code >= 200 && code < 300; }
};

// Letters, digits, '-' and '_' only: the client name is three such tokens joined by colons.
QByteArray token(const QString &text, const char *fallback) {
    QByteArray out;
    for (QChar c : text) {
        if (c.unicode() < 128 && (c.isLetterOrNumber() || c == u'-' || c == u'_'))
            out += char(c.unicode());
    }
    return out.isEmpty() ? QByteArray(fallback) : out;
}

QByteArray escapeXml(QStringView text) {
    QString out;
    out.reserve(text.size());
    for (QChar c : text) {
        if (c == u'&')
            out += QLatin1String("&amp;");
        else if (c == u'<')
            out += QLatin1String("&lt;");
        else if (c == u'>')
            out += QLatin1String("&gt;");
        else if (c.unicode() < 0x20)
            out += u' '; // line breaks and control characters, which would end the data or are not XML
        else
            out += c;
    }
    return out.toUtf8();
}

// "en-gb", "en", "pt-br" or "es-419" to a locale; the C locale for a language that QLocale does not know.
QLocale localeFor(const QByteArray &code) {
    const QList<QByteArray> parts = code.split('-');
    QString name = QString::fromLatin1(parts.value(0)).toLower();
    if (name.isEmpty())
        return QLocale::c();
    if (parts.size() > 1 && parts.at(1).size() == 2)
        name += u'_' + QString::fromLatin1(parts.at(1)).toUpper();
    return QLocale(name);
}

int toSpeechd(double value) { return int(std::lround(value * 100.0)); }

class SpeechdEngine : public QTextToSpeechEngine {
public:
    SpeechdEngine(Listener *listener) : QTextToSpeechEngine(listener) {
        QObject::connect(&m_socket, &QLocalSocket::readyRead, &m_context, [this] { onReadyRead(); });
        QObject::connect(&m_socket, &QLocalSocket::disconnected, &m_context, [this] {
            if (m_waiting == 0)
                lost();
        });
        QString error;
        if (!open(&error)) {
            m_socket.abort();
            listener->engineError(QTextToSpeech::ErrorReason::Initialization, error);
        }
    }
    ~SpeechdEngine() override {
        QObject::disconnect(&m_socket, nullptr, &m_context, nullptr);
        if (m_connected) {
            m_socket.write("QUIT\r\n");
            m_socket.flush();
        }
        m_socket.abort();
    }
    SpeechdEngine(const SpeechdEngine &) = delete;
    SpeechdEngine &operator=(const SpeechdEngine &) = delete;

    bool isReady() const override { return m_connected; }
    QTextToSpeech::Capabilities capabilities() const override {
        return QTextToSpeech::Capability::Speak | QTextToSpeech::Capability::WordByWordProgress;
    }
    QList<QVoice> voices() const override { return m_voices; }
    QLocale locale() const override { return m_locale; }
    QVoice voice() const override { return m_voice; }

    bool setLocale(const QLocale &locale) override {
        for (const QVoice &v : std::as_const(m_voices)) {
            if (v.locale() == locale)
                return setVoice(v);
        }
        return false;
    }
    bool setVoice(const QVoice &voice) override {
        const QString name = QtPrivate::voiceData(voice).toString();
        const qsizetype i = m_voiceNames.indexOf(name);
        if (i < 0 || !m_connected)
            return false;
        if (!command("SET SELF LANGUAGE " + m_voiceLanguages.at(i)).ok() ||
            !command("SET SELF SYNTHESIS_VOICE " + name.toUtf8()).ok())
            return false;
        m_voice = m_voices.at(i);
        m_locale = m_voice.locale();
        return true;
    }

    double rate() const override { return m_rate; }
    double pitch() const override { return m_pitch; }
    double volume() const override { return m_volume; }
    bool setRate(double rate) override { return setValue("RATE", toSpeechd(rate), &m_rate, rate); }
    bool setPitch(double pitch) override { return setValue("PITCH", toSpeechd(pitch), &m_pitch, pitch); }
    bool setVolume(double volume) override {
        return setValue("VOLUME", toSpeechd(volume * 2.0 - 1.0), &m_volume, volume);
    }

    void speak(const QString &text) override {
        if (m_message >= 0)
            stop();
        if (!m_connected) {
            listener()->engineError(QTextToSpeech::ErrorReason::Playback,
                                    QCoreApplication::translate("QTextToSpeech", "speech-dispatcher is not connected"));
            return;
        }
        m_words = qtts_words(text);
        QByteArray ssml = "<speak>";
        qsizetype at = 0;
        for (qsizetype i = 0; i < m_words.size(); ++i) {
            const auto [start, length] = m_words.at(i);
            ssml += escapeXml(QStringView(text).mid(at, start - at));
            ssml += "<mark name=\"" + QByteArray::number(i) + "\"/>";
            ssml += escapeXml(QStringView(text).mid(start, length));
            at = start + length;
        }
        ssml += escapeXml(QStringView(text).mid(at));
        ssml += "</speak>";

        const Reply ready = command("SPEAK");
        if (ready.code != 230) {
            failCommand(ready, "SPEAK");
            return;
        }
        m_socket.write(ssml + "\r\n.\r\n");
        m_socket.flush();
        const Reply queued = waitReply();
        if (queued.code != 225) {
            failCommand(queued, "SPEAK");
            return;
        }
        m_message = queued.lines.value(0).toLongLong();
    }

    void stop() override {
        if (m_message < 0)
            return;
        m_message = -1;
        if (m_connected)
            command("CANCEL SELF");
    }

private:
    bool open(QString *error) {
        QString path;
        bool spawn = true;
        const QString address = qEnvironmentVariable("SPEECHD_ADDRESS");
        if (!address.isEmpty() && address != QLatin1String("unix_socket")) {
            if (!address.startsWith(QLatin1String("unix_socket:"))) {
                *error = QCoreApplication::translate("QTextToSpeech",
                                                     "The speech-dispatcher address %1 is not a Unix socket")
                             .arg(address);
                return false;
            }
            path = address.mid(12);
            spawn = false;
        }
        if (path.isEmpty()) {
            const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
            path = runtime.isEmpty() ? QDir::homePath() + QLatin1String("/.cache/speech-dispatcher/speechd.sock")
                                     : runtime + QLatin1String("/speech-dispatcher/speechd.sock");
        }
        m_socket.connectToServer(path);
        if (!m_socket.waitForConnected(kReplyTimeout) && spawn) {
            // As libspeechd does: start the daemon, which returns once it listens, and try again.
            m_socket.abort();
            if (QProcess::execute(QStringLiteral("speech-dispatcher"), {QStringLiteral("--spawn")}) >= 0) {
                m_socket.connectToServer(path);
                m_socket.waitForConnected(kReplyTimeout);
            }
        }
        if (m_socket.state() != QLocalSocket::ConnectedState) {
            *error = QCoreApplication::translate("QTextToSpeech", "Cannot connect to speech-dispatcher at %1: %2")
                         .arg(path, m_socket.errorString());
            return false;
        }
        m_connected = true;

        const QByteArray user = token(qEnvironmentVariable("USER"), "user");
        const QByteArray app = token(QCoreApplication::applicationName(), "nt");
        const Reply voices = [&] {
            if (!command("SET SELF CLIENT_NAME " + user + ':' + app + ":main").ok() ||
                !command("SET SELF NOTIFICATION ALL on").ok() || !command("SET SELF SSML_MODE on").ok())
                return Reply();
            return command("LIST SYNTHESIS_VOICES");
        }();
        const Reply language = voices.ok() ? command("GET LANGUAGE") : Reply();
        if (!language.ok() || !m_connected) {
            *error = QCoreApplication::translate("QTextToSpeech", "speech-dispatcher did not answer: %1")
                         .arg(QString::fromUtf8(language.code ? language.text : voices.text));
            m_connected = false;
            return false;
        }
        // A voice whose language names its territory ("en-gb") comes before the voices that only share the locale
        // ("en", "en-029"), so that it is the one chosen for the locale.
        QHash<QByteArray, QLocale> localeOf;
        QList<qsizetype> others; // the indexes of the voices whose language does not name a territory
        for (const QByteArray &line : voices.lines) {
            const QList<QByteArray> fields = line.split('\t');
            if (fields.size() < 2)
                continue;
            auto known = localeOf.constFind(fields.at(1));
            if (known == localeOf.constEnd())
                known = localeOf.insert(fields.at(1), localeFor(fields.at(1)));
            const QLocale locale = *known;
            if (locale.language() == QLocale::C)
                continue;
            const QList<QByteArray> tags = fields.at(1).split('-');
            if (tags.size() < 2 || tags.at(1).size() != 2)
                others.append(m_voices.size());
            const QByteArray variant = fields.value(2).toLower();
            const QVoice::Gender gender = variant.startsWith("female") ? QVoice::Female
                                          : variant.startsWith("male") ? QVoice::Male
                                                                       : QVoice::Unknown;
            const QString name = QString::fromUtf8(fields.at(0));
            m_voices.append(QtPrivate::makeVoice(name, locale, gender, QVoice::Other, name));
            m_voiceNames.append(name);
            m_voiceLanguages.append(fields.at(1));
        }
        // Moves the others to the end, keeping the order of both parts.
        QList<bool> other(m_voices.size(), false);
        for (qsizetype i : std::as_const(others))
            other[i] = true;
        QList<QVoice> sortedVoices;
        QStringList sortedNames;
        QList<QByteArray> sortedLanguages;
        for (bool second : {false, true}) {
            for (qsizetype i = 0; i < m_voices.size(); ++i) {
                if (other.at(i) != second)
                    continue;
                sortedVoices.append(m_voices.at(i));
                sortedNames.append(m_voiceNames.at(i));
                sortedLanguages.append(m_voiceLanguages.at(i));
            }
        }
        m_voices = sortedVoices;
        m_voiceNames = sortedNames;
        m_voiceLanguages = sortedLanguages;
        m_rate = readValue("RATE", 0.0);
        m_pitch = readValue("PITCH", 0.0);
        m_volume = (readValue("VOLUME", 1.0) + 1.0) / 2.0;

        // speech-dispatcher has no command that names its voice: take the first of its language.
        m_locale = localeFor(language.lines.value(0));
        for (int pass = 0; pass < 2 && m_voice.name().isEmpty(); ++pass) {
            for (const QVoice &v : std::as_const(m_voices)) {
                if (pass == 0 ? v.locale() == m_locale : v.locale().language() == m_locale.language()) {
                    m_voice = v;
                    break;
                }
            }
        }
        if (!m_voice.name().isEmpty())
            m_locale = m_voice.locale();
        return true;
    }

    double readValue(const char *name, double fallback) {
        const Reply r = command(QByteArray("GET ") + name);
        bool ok = false;
        const int value = r.lines.value(0).toInt(&ok);
        return r.ok() && ok ? value / 100.0 : fallback;
    }

    bool setValue(const char *name, int value, double *store, double newValue) {
        if (!m_connected || !command("SET SELF " + QByteArray(name) + ' ' + QByteArray::number(value)).ok())
            return false;
        *store = newValue;
        return true;
    }

    void failCommand(const Reply &reply, const char *what) {
        if (!m_connected)
            return; // lost() reported it
        listener()->engineError(QTextToSpeech::ErrorReason::Input,
                                QCoreApplication::translate("QTextToSpeech", "speech-dispatcher refused %1: %2")
                                    .arg(QString::fromLatin1(what), QString::fromUtf8(reply.text)));
    }

    Reply command(const QByteArray &line) {
        if (!m_connected)
            return Reply();
        m_socket.write(line + "\r\n");
        m_socket.flush();
        return waitReply();
    }

    Reply waitReply() {
        ++m_waiting;
        QElapsedTimer timer;
        timer.start();
        while (m_replies.isEmpty() && m_connected) {
            parse();
            if (!m_replies.isEmpty())
                break;
            const qint64 left = kReplyTimeout - timer.elapsed();
            if (left <= 0 || m_socket.state() != QLocalSocket::ConnectedState) {
                m_connected = false;
                break;
            }
            m_socket.waitForReadyRead(int(left));
        }
        --m_waiting;
        if (!m_events.isEmpty() && m_waiting == 0)
            QTimer::singleShot(0, &m_context, [this] { dispatchEvents(); });
        if (m_replies.isEmpty()) {
            if (!m_connected && m_waiting == 0)
                QTimer::singleShot(0, &m_context, [this] { lost(); });
            return Reply();
        }
        return m_replies.takeFirst();
    }

    // Takes everything the socket has into m_input, so that waitForReadyRead() waits for new bytes, and sorts the
    // complete answers from the events.
    void parse() {
        m_input += m_socket.readAll();
        qsizetype from = 0;
        qsizetype end;
        while ((end = m_input.indexOf('\n', from)) >= 0) {
            QByteArray line = m_input.mid(from, end - from);
            from = end + 1;
            if (line.endsWith('\r'))
                line.chop(1);
            if (line.size() < 4)
                continue;
            const int code = line.left(3).toInt();
            if (line.at(3) == '-') {
                m_block.append(line.mid(4));
                continue;
            }
            Reply r{code, m_block, line.mid(4)};
            m_block.clear();
            if (code >= 700 && code < 800)
                m_events.append(r);
            else
                m_replies.append(r);
        }
        m_input.remove(0, from);
    }

    void onReadyRead() {
        parse();
        if (m_waiting == 0)
            dispatchEvents();
    }

    void dispatchEvents() {
        const QPointer<QObject> alive(&m_context);
        while (alive && !m_events.isEmpty() && m_waiting == 0) {
            const Reply event = m_events.takeFirst();
            if (m_message < 0 || event.lines.value(0).toLongLong() != m_message)
                continue; // an utterance that was stopped
            if (event.code == 700) {
                bool ok = false;
                const qsizetype i = event.lines.value(2).toLongLong(&ok);
                if (ok && i >= 0 && i < m_words.size())
                    listener()->engineWord(m_words.at(i).first, m_words.at(i).second);
            } else if (event.code == 702 || event.code == 703) {
                m_message = -1;
                listener()->engineFinished();
            }
        }
    }

    void lost() {
        if (m_reportedLoss || (m_socket.state() == QLocalSocket::ConnectedState && m_connected))
            return;
        m_reportedLoss = true;
        m_connected = false;
        m_message = -1;
        listener()->engineError(
            QTextToSpeech::ErrorReason::Playback,
            QCoreApplication::translate("QTextToSpeech", "The connection to speech-dispatcher was lost"));
    }

    QObject m_context; // the receiver of the socket's signals and of the queued calls; first, so it goes last
    QLocalSocket m_socket;
    bool m_connected = false;
    bool m_reportedLoss = false;
    int m_waiting = 0;
    QByteArray m_input;
    QList<QByteArray> m_block;
    QList<Reply> m_replies;
    QList<Reply> m_events;

    QList<QVoice> m_voices;
    QStringList m_voiceNames;
    QList<QByteArray> m_voiceLanguages;
    QLocale m_locale;
    QVoice m_voice;
    double m_rate = 0.0;
    double m_pitch = 0.0;
    double m_volume = 1.0;

    qint64 m_message = -1; // the id of the message being spoken
    QList<std::pair<qsizetype, qsizetype>> m_words;
};

} // namespace

std::unique_ptr<QTextToSpeechEngine> qtts_createSpeechd(const QVariantMap &, QTextToSpeechEngine::Listener *listener,
                                                        QObject *) {
    return std::make_unique<SpeechdEngine>(listener);
}
