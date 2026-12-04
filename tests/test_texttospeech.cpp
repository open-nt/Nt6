// MIT License - see LICENSE
//
// Nt TextToSpeech: QVoice, and QTextToSpeech with the speechd engine against a speech-dispatcher that the test
// plays on a socket of its own, in a thread of its own (the engine waits for the answers to its commands). The test
// moves the speech on word by word with step(), and checks the queue, the words, pause and resume, stop, the voices,
// the settings sent, and what happens when the daemon is missing or goes away. The piper engine runs a piper and a
// sound player played by shell scripts.
#include <QtCore>
#include <QtNetwork>
#include <QtTextToSpeech>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

template <typename F> bool waitFor(F condition, int msecs = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > msecs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return true;
}

// speech-dispatcher, as far as the engine needs it: the answers to its commands, and for each message BEGIN, an
// INDEX MARK for each mark, one per step(), and END.
class FakeSpeechd : public QObject {
public:
    explicit FakeSpeechd(const QString &path) : m_path(path) {
        moveToThread(&m_thread);
        m_thread.start();
        QMetaObject::invokeMethod(this, [this] { listen(); }, Qt::BlockingQueuedConnection);
    }
    ~FakeSpeechd() override {
        QMetaObject::invokeMethod(
            this,
            [this] {
                delete m_server;
                m_server = nullptr;
                m_client = nullptr;
            },
            Qt::BlockingQueuedConnection);
        m_thread.quit();
        m_thread.wait();
    }
    FakeSpeechd(const FakeSpeechd &) = delete;
    FakeSpeechd &operator=(const FakeSpeechd &) = delete;

    void step() {
        QMetaObject::invokeMethod(this, [this] { advance(); }, Qt::BlockingQueuedConnection);
    }
    void drop() {
        QMetaObject::invokeMethod(
            this,
            [this] {
                if (m_client)
                    m_client->abort();
            },
            Qt::BlockingQueuedConnection);
    }
    QList<QByteArray> commands() const {
        const QMutexLocker locker(&m_mutex);
        return m_commands;
    }
    bool received(const QByteArray &command) const { return commands().contains(command); }
    QList<QByteArray> messages() const {
        const QMutexLocker locker(&m_mutex);
        return m_messages;
    }
    void clear() {
        const QMutexLocker locker(&m_mutex);
        m_commands.clear();
        m_messages.clear();
    }

private:
    void listen() {
        m_server = new QLocalServer;
        QLocalServer::removeServer(m_path);
        if (!m_server->listen(m_path))
            std::printf("FAIL cannot listen on %s\n", qPrintable(m_path));
        QObject::connect(m_server, &QLocalServer::newConnection, m_server, [this] {
            m_client = m_server->nextPendingConnection();
            QObject::connect(m_client, &QLocalSocket::readyRead, m_client, [this] { read(); });
        });
    }

    void send(const QByteArray &bytes) {
        if (m_client)
            m_client->write(bytes);
    }
    void notify(int code, const QByteArray &text, const QByteArray &mark = QByteArray()) {
        const QByteArray c = QByteArray::number(code);
        QByteArray out = c + '-' + QByteArray::number(m_message) + "\r\n" + c + "-7\r\n";
        if (!mark.isNull())
            out += c + '-' + mark + "\r\n";
        send(out + c + ' ' + text + "\r\n");
    }

    void read() {
        while (m_client && m_client->canReadLine()) {
            QByteArray line = m_client->readLine();
            line.chop(2); // "\r\n"
            if (m_data) {
                if (line == ".") {
                    m_data = false;
                    message();
                } else {
                    m_text += line;
                }
                continue;
            }
            {
                const QMutexLocker locker(&m_mutex);
                m_commands.append(line);
            }
            answer(line);
        }
    }

    void answer(const QByteArray &line) {
        if (line.startsWith("SET SELF CLIENT_NAME "))
            send("208 OK CLIENT NAME SET\r\n");
        else if (line == "SET SELF NOTIFICATION ALL on")
            send("220 OK NOTIFICATION SET\r\n");
        else if (line == "SET SELF SSML_MODE on")
            send("219 OK SSML MODE SET\r\n");
        else if (line == "LIST SYNTHESIS_VOICES")
            send("249-English (Great Britain)\ten-gb\tnone\r\n"
                 "249-English (Great Britain)+female2\ten-gb\tfemale2\r\n"
                 "249-English (America)\ten-us\tnone\r\n"
                 "249-English (America)+male1\ten-us\tmale1\r\n"
                 "249-German\tde\tnone\r\n"
                 "249-Nonsense\tqqq\tnone\r\n"
                 "249 OK VOICE LIST SENT\r\n");
        else if (line == "GET LANGUAGE")
            send("251-en-US\r\n251 OK GET RETURNED\r\n");
        else if (line == "GET RATE" || line == "GET PITCH")
            send("251-0\r\n251 OK GET RETURNED\r\n");
        else if (line == "GET VOLUME")
            send("251-100\r\n251 OK GET RETURNED\r\n");
        else if (line.startsWith("SET SELF LANGUAGE "))
            send("201 OK LANGUAGE SET\r\n");
        else if (line.startsWith("SET SELF SYNTHESIS_VOICE "))
            send("209 OK VOICE SET\r\n");
        else if (line.startsWith("SET SELF RATE ") || line.startsWith("SET SELF PITCH ") ||
                 line.startsWith("SET SELF VOLUME "))
            send("203 OK SET\r\n");
        else if (line == "SPEAK") {
            m_data = true;
            m_text.clear();
            send("230 OK RECEIVING DATA\r\n");
        } else if (line == "CANCEL SELF") {
            send("213 OK CANCELED\r\n");
            if (m_speaking) {
                m_speaking = false;
                notify(703, "CANCELED");
            }
        } else
            send("300 UNKNOWN COMMAND\r\n");
    }

    void message() {
        {
            const QMutexLocker locker(&m_mutex);
            m_messages.append(m_text);
        }
        ++m_message;
        m_marks.clear();
        const QRegularExpression mark(QStringLiteral("<mark name=\"([^\"]*)\"/>"));
        for (auto it = mark.globalMatch(QString::fromUtf8(m_text)); it.hasNext();)
            m_marks.append(it.next().captured(1).toUtf8());
        m_speaking = true;
        send("225-" + QByteArray::number(m_message) + "\r\n225 OK MESSAGE QUEUED\r\n");
        notify(701, "BEGIN");
    }

    void advance() {
        if (!m_speaking)
            return;
        if (!m_marks.isEmpty()) {
            notify(700, "INDEX MARK", m_marks.takeFirst());
            return;
        }
        m_speaking = false;
        notify(702, "END");
    }

    QString m_path;
    QThread m_thread;
    QLocalServer *m_server = nullptr;
    QLocalSocket *m_client = nullptr;
    bool m_data = false;
    QByteArray m_text;
    bool m_speaking = false;
    qint64 m_message = 40;
    QList<QByteArray> m_marks;

    mutable QMutex m_mutex;
    QList<QByteArray> m_commands;
    QList<QByteArray> m_messages;
};

struct Word {
    QString word;
    qsizetype id;
    qsizetype start;
    qsizetype length;
};

struct Recorder {
    explicit Recorder(QTextToSpeech *speech) {
        QObject::connect(speech, &QTextToSpeech::sayingWord, speech,
                         [this](const QString &word, qsizetype id, qsizetype start, qsizetype length) {
                             words.append({word, id, start, length});
                         });
        QObject::connect(speech, &QTextToSpeech::aboutToSynthesize, speech,
                         [this](qsizetype id) { started.append(id); });
        QObject::connect(speech, &QTextToSpeech::stateChanged, speech,
                         [this](QTextToSpeech::State s) { states.append(s); });
        QObject::connect(speech, &QTextToSpeech::errorOccurred, speech,
                         [this](QTextToSpeech::ErrorReason r, const QString &) { errors.append(r); });
        QObject::connect(speech, &QTextToSpeech::localeChanged, speech, [this] { ++localeChanges; });
        QObject::connect(speech, &QTextToSpeech::voiceChanged, speech, [this] { ++voiceChanges; });
    }
    void clear() {
        words.clear();
        started.clear();
        states.clear();
        errors.clear();
        localeChanges = 0;
        voiceChanges = 0;
    }
    QList<Word> words;
    QList<qsizetype> started;
    QList<QTextToSpeech::State> states;
    QList<QTextToSpeech::ErrorReason> errors;
    int localeChanges = 0;
    int voiceChanges = 0;
};

void testVoice() {
    const QVoice none;
    CHECK(none.name().isEmpty());
    CHECK(none.gender() == QVoice::Unknown);
    CHECK(none.age() == QVoice::Other);
    CHECK(none.locale() == QLocale::c());
    CHECK(QVoice::genderName(QVoice::Female) == QLatin1String("Female"));
    CHECK(QVoice::genderName(QVoice::Unknown) == QLatin1String("Unknown Gender"));
    CHECK(QVoice::ageName(QVoice::Senior) == QLatin1String("Senior"));
    CHECK(QVoice::ageName(QVoice::Other) == QLatin1String("Other Age"));
    CHECK(none == QVoice());
    CHECK(QMetaType::fromType<QVoice>().isValid());
}

void testNoDaemon(const QString &dir) {
    qputenv("SPEECHD_ADDRESS", ("unix_socket:" + dir + "/missing.sock").toUtf8());
    QTextToSpeech speech;
    CHECK(speech.engine() == QLatin1String("speechd"));
    CHECK(speech.state() == QTextToSpeech::Error);
    CHECK(speech.errorReason() == QTextToSpeech::ErrorReason::Initialization);
    CHECK(!speech.errorString().isEmpty());
    CHECK(speech.enqueue(QStringLiteral("nobody listens")) == -1);
    CHECK(speech.availableVoices().isEmpty());

    qputenv("SPEECHD_ADDRESS", "inet_socket:127.0.0.1:6560");
    QTextToSpeech tcp;
    CHECK(tcp.state() == QTextToSpeech::Error);

    QTextToSpeech unknown(QStringLiteral("nosuchengine"));
    CHECK(unknown.state() == QTextToSpeech::Error);
    CHECK(unknown.errorReason() == QTextToSpeech::ErrorReason::Initialization);
    CHECK(unknown.engineCapabilities() == QTextToSpeech::Capability::None);
}

void testEngine(FakeSpeechd &daemon, const QString &path) {
    qputenv("SPEECHD_ADDRESS", ("unix_socket:" + path).toUtf8());
    QTextToSpeech speech;
    Recorder r(&speech);
    if (speech.state() != QTextToSpeech::Ready)
        std::printf("speechd engine: %s\n", qPrintable(speech.errorString()));
    CHECK(speech.state() == QTextToSpeech::Ready);
    CHECK(speech.errorReason() == QTextToSpeech::ErrorReason::NoError);
    CHECK(speech.engineCapabilities().testFlag(QTextToSpeech::Capability::Speak));
    CHECK(speech.engineCapabilities().testFlag(QTextToSpeech::Capability::WordByWordProgress));
    CHECK(speech.engineCapabilities().testFlag(QTextToSpeech::Capability::PauseResume));
    CHECK(!speech.engineCapabilities().testFlag(QTextToSpeech::Capability::Synthesize));
    CHECK(daemon.received("SET SELF NOTIFICATION ALL on"));
    CHECK(daemon.received("SET SELF SSML_MODE on"));
    CHECK(daemon.commands().value(0).startsWith("SET SELF CLIENT_NAME "));

    // Voices, locales, and the voice of the daemon's language.
    const QLocale us(QLocale::English, QLocale::UnitedStates);
    const QLocale gb(QLocale::English, QLocale::UnitedKingdom);
    CHECK(speech.locale() == us);
    CHECK(speech.voice().name() == QLatin1String("English (America)"));
    CHECK(speech.availableVoices().size() == 2);
    const QList<QLocale> locales = speech.availableLocales();
    CHECK(locales.size() == 3);
    CHECK(locales.contains(gb) && locales.contains(us) && locales.contains(QLocale(QLocale::German)));
    CHECK(speech.findVoices(QVoice::Female).size() == 1);
    CHECK(speech.findVoices(QVoice::Female).value(0).locale() == gb);
    CHECK(speech.findVoices(QLocale::English).size() == 4);
    CHECK(speech.findVoices(QLocale::English, QVoice::Male).value(0).name() ==
          QLatin1String("English (America)+male1"));
    CHECK(speech.findVoices(QLocale::UnitedKingdom).size() == 2);
    CHECK(speech.findVoices(QRegularExpression(QStringLiteral("^Ger"))).size() == 1);
    CHECK(speech.findVoices(QStringLiteral("German")).size() == 1);
    CHECK(speech.findVoices(QStringLiteral("German"), QVoice::Female).isEmpty());

    // A voice survives a round trip through QDataStream.
    QByteArray bytes;
    {
        QDataStream out(&bytes, QIODevice::WriteOnly);
        out << speech.voice();
    }
    QVoice back;
    {
        QDataStream in(bytes);
        in >> back;
    }
    CHECK(back == speech.voice());

    daemon.clear();
    speech.setLocale(gb);
    CHECK(speech.locale() == gb);
    CHECK(speech.voice().name() == QLatin1String("English (Great Britain)"));
    CHECK(r.localeChanges == 1 && r.voiceChanges == 1);
    CHECK(daemon.received("SET SELF LANGUAGE en-gb"));
    CHECK(daemon.received("SET SELF SYNTHESIS_VOICE English (Great Britain)"));
    speech.setLocale(QLocale(QLocale::French, QLocale::France));
    CHECK(speech.locale() == gb);
    CHECK(r.localeChanges == 1);
    speech.setVoice(speech.findVoices(QVoice::Female).value(0));
    CHECK(speech.voice().gender() == QVoice::Female);
    CHECK(r.localeChanges == 1 && r.voiceChanges == 2);
    CHECK(daemon.received("SET SELF SYNTHESIS_VOICE English (Great Britain)+female2"));

    // Settings, in the units of speech-dispatcher.
    int rateChanges = 0;
    QObject::connect(&speech, &QTextToSpeech::rateChanged, &speech, [&] { ++rateChanges; });
    speech.setRate(0.5);
    speech.setPitch(-0.25);
    speech.setVolume(0.75);
    speech.setRate(5.0);
    CHECK(daemon.received("SET SELF RATE 50"));
    CHECK(daemon.received("SET SELF PITCH -25"));
    CHECK(daemon.received("SET SELF VOLUME 50"));
    CHECK(daemon.received("SET SELF RATE 100"));
    CHECK(speech.rate() == 1.0 && speech.pitch() == -0.25 && speech.volume() == 0.75);
    CHECK(rateChanges == 2);

    // A queue of two, word by word; the text is escaped for SSML and the words are those of the text.
    r.clear();
    daemon.clear();
    const QString first = QStringLiteral("Hello world & <friends>");
    const qsizetype id0 = speech.enqueue(first);
    const qsizetype id1 = speech.enqueue(QStringLiteral("Second one."));
    CHECK(id0 >= 0 && id1 == id0 + 1);
    CHECK(speech.state() == QTextToSpeech::Speaking);
    CHECK(r.started == QList<qsizetype>({id0}));
    CHECK(daemon.messages().value(0) ==
          "<speak><mark name=\"0\"/>Hello <mark name=\"1\"/>world &amp; &lt;<mark name=\"2\"/>friends&gt;</speak>");
    for (int i = 0; i < 3; ++i)
        daemon.step();
    CHECK(waitFor([&] { return r.words.size() == 3; }));
    CHECK(r.words.value(0).word == QLatin1String("Hello") && r.words.value(0).id == id0 &&
          r.words.value(0).start == 0 && r.words.value(0).length == 5);
    CHECK(r.words.value(1).word == QLatin1String("world") && r.words.value(1).start == 6);
    CHECK(r.words.value(2).word == QLatin1String("friends") && r.words.value(2).start == 15 &&
          r.words.value(2).length == 7);
    daemon.step(); // END of the first
    CHECK(waitFor([&] { return r.started.size() == 2; }));
    CHECK(r.started.value(1) == id1);
    CHECK(speech.state() == QTextToSpeech::Speaking);
    for (int i = 0; i < 3; ++i)
        daemon.step();
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }));
    CHECK(r.words.size() == 5 && r.words.value(4).word == QLatin1String("one") && r.words.value(4).id == id1);
    CHECK(r.states == QList<QTextToSpeech::State>({QTextToSpeech::Speaking, QTextToSpeech::Ready}));

    // Pause and resume: the rest is spoken from the last word, and its words keep their place in the text.
    r.clear();
    daemon.clear();
    speech.say(QStringLiteral("one two three four"));
    const qsizetype id2 = r.started.value(0);
    daemon.step();
    daemon.step();
    CHECK(waitFor([&] { return r.words.size() == 2; }));
    speech.pause();
    CHECK(speech.state() == QTextToSpeech::Paused);
    CHECK(daemon.received("CANCEL SELF"));
    QCoreApplication::processEvents(); // the CANCELED event of the old message changes nothing
    CHECK(speech.state() == QTextToSpeech::Paused);
    speech.resume();
    CHECK(speech.state() == QTextToSpeech::Speaking);
    CHECK(daemon.messages().value(1) ==
          "<speak><mark name=\"0\"/>two <mark name=\"1\"/>three <mark name=\"2\"/>four</speak>");
    daemon.step();
    CHECK(waitFor([&] { return r.words.size() == 3; }));
    CHECK(r.words.value(2).word == QLatin1String("two") && r.words.value(2).id == id2 && r.words.value(2).start == 4);
    for (int i = 0; i < 3; ++i)
        daemon.step();
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }));
    CHECK(r.words.size() == 5 && r.words.value(4).word == QLatin1String("four") && r.words.value(4).start == 14);
    CHECK(r.started.size() == 1);

    // stop() drops the queue.
    r.clear();
    daemon.clear();
    speech.say(QStringLiteral("alpha beta"));
    speech.enqueue(QStringLiteral("gamma"));
    speech.stop();
    CHECK(speech.state() == QTextToSpeech::Ready);
    CHECK(daemon.received("CANCEL SELF"));
    daemon.step();
    QThread::msleep(20);
    QCoreApplication::processEvents();
    CHECK(r.started.size() == 1 && r.words.isEmpty());
    CHECK(daemon.messages().size() == 1);

    // stop() at the end of the utterance finishes it, and speaks nothing more.
    r.clear();
    daemon.clear();
    speech.say(QStringLiteral("alpha beta"));
    speech.enqueue(QStringLiteral("gamma"));
    speech.stop(QTextToSpeech::BoundaryHint::Utterance);
    CHECK(speech.state() == QTextToSpeech::Speaking);
    for (int i = 0; i < 3; ++i)
        daemon.step();
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }));
    CHECK(r.words.size() == 2 && r.started.size() == 1);

    // pause() at the end of the utterance, then resume() goes on with the next.
    r.clear();
    daemon.clear();
    speech.say(QStringLiteral("alpha"));
    const qsizetype beta = speech.enqueue(QStringLiteral("beta"));
    speech.pause(QTextToSpeech::BoundaryHint::Utterance);
    CHECK(speech.state() == QTextToSpeech::Speaking);
    daemon.step();
    daemon.step();
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Paused; }));
    CHECK(r.started.size() == 1);
    speech.resume();
    CHECK(speech.state() == QTextToSpeech::Speaking);
    CHECK(r.started.value(1) == beta);
    CHECK(daemon.messages().value(1) == "<speak><mark name=\"0\"/>beta</speak>");
    daemon.step();
    daemon.step();
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }));

    // say() replaces what is being spoken; text without words is not queued.
    daemon.clear();
    speech.say(QStringLiteral("first words"));
    speech.say(QStringLiteral("second"));
    CHECK(daemon.messages().size() == 2 && daemon.messages().value(1) == "<speak><mark name=\"0\"/>second</speak>");
    speech.stop();
    CHECK(speech.enqueue(QStringLiteral(" \n ")) == -1);
    CHECK(speech.state() == QTextToSpeech::Ready);

    // The daemon goes away.
    r.clear();
    speech.say(QStringLiteral("going"));
    daemon.drop();
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Error; }));
    CHECK(speech.errorReason() == QTextToSpeech::ErrorReason::Playback);
    CHECK(r.errors == QList<QTextToSpeech::ErrorReason>({QTextToSpeech::ErrorReason::Playback}));
    CHECK(speech.enqueue(QStringLiteral("again")) == -1);
}

void writeFile(const QString &path, const QByteArray &bytes, bool executable = false) {
    QFile f(path);
    CHECK(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(bytes);
    f.close();
    if (executable)
        f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
}

QStringList lines(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts);
}

// The piper engine with a piper that writes each line it is given to a "WAV" file of its own and names it as the
// Python piper does, and a player that logs what it plays and finishes when the test creates go-<n>.
void testPiper(const QString &dir) {
    const QString voices = dir + QStringLiteral("/voices");
    QDir().mkpath(voices);
    // Only the voices of the test: no voices installed on the machine.
    qputenv("XDG_DATA_HOME", (dir + QStringLiteral("/none")).toUtf8());
    qputenv("XDG_DATA_DIRS", (dir + QStringLiteral("/none")).toUtf8());
    qunsetenv("PIPER_VOICES");
    writeFile(voices + QStringLiteral("/en_GB-alan-medium.onnx"), "");
    writeFile(voices + QStringLiteral("/en_GB-alan-medium.onnx.json"),
              R"({"language": {"code": "en_GB"}, "dataset": "alan", "audio": {"quality": "medium"}})");
    writeFile(voices + QStringLiteral("/en_US-multi-low.onnx"), "");
    writeFile(voices + QStringLiteral("/en_US-multi-low.onnx.json"),
              R"({"language": {"code": "en_US"}, "dataset": "multi", "speaker_id_map": {"a": 0, "b": 1}})");
    writeFile(voices + QStringLiteral("/de_DE-thorsten-medium.onnx"), "");
    writeFile(voices + QStringLiteral("/de_DE-thorsten-medium.onnx.json"), R"({"audio": {"quality": "medium"}})");
    writeFile(voices + QStringLiteral("/no-config.onnx"), "");
    writeFile(dir + QStringLiteral("/piper"),
              "#!/bin/sh\n"
              "d=$(dirname \"$0\")\n"
              "echo \"$@\" >> \"$d/piper-args\"\n"
              "out=\n"
              "while [ $# -gt 0 ]; do [ \"$1\" = -d ] && out=\"$2\"; shift; done\n"
              "n=0\n"
              "while IFS= read -r line; do\n"
              "  n=$((n + 1)); f=\"$out/$$-$n.wav\"; printf '%s' \"$line\" > \"$f\"\n"
              "  echo \"INFO:piper:Wrote $f\" >&2\n"
              "done\n",
              true);
    writeFile(dir + QStringLiteral("/player"),
              "#!/bin/sh\n"
              "d=$(dirname \"$0\")\n"
              "n=$(( $(cat \"$d/count\" 2>/dev/null || echo 0) + 1 )); echo $n > \"$d/count\"\n"
              "printf '%s\\n' \"$(cat \"$1\")\" >> \"$d/played\"\n"
              "while [ ! -e \"$d/go-$n\" ]; do sleep 0.01; done\n",
              true);
    const auto release = [&](int n) { writeFile(dir + QStringLiteral("/go-") + QString::number(n), ""); };
    const QString played = dir + QStringLiteral("/played");
    const QString args = dir + QStringLiteral("/piper-args");

    QTextToSpeech speech(QStringLiteral("piper"), {{QStringLiteral("piper"), dir + QStringLiteral("/piper")},
                                                   {QStringLiteral("player"), dir + QStringLiteral("/player")},
                                                   {QStringLiteral("voices"), voices}});
    Recorder r(&speech);
    if (speech.state() != QTextToSpeech::Ready)
        std::printf("piper engine: %s\n", qPrintable(speech.errorString()));
    CHECK(speech.state() == QTextToSpeech::Ready);
    CHECK(speech.engine() == QLatin1String("piper"));
    CHECK(speech.engineCapabilities() == (QTextToSpeech::Capability::Speak | QTextToSpeech::Capability::PauseResume));
    const QList<QVoice> all = speech.findVoices();
    CHECK(all.size() == 4);
    CHECK(speech.findVoices(QStringLiteral("alan (medium)")).value(0).locale() ==
          QLocale(QLocale::English, QLocale::UnitedKingdom));
    CHECK(speech.findVoices(QStringLiteral("thorsten (medium)")).value(0).locale() ==
          QLocale(QLocale::German, QLocale::Germany));
    CHECK(speech.findVoices(QRegularExpression(QStringLiteral("^multi"))).size() == 2);
    speech.setPitch(0.5);
    CHECK(speech.pitch() == 0.0);

    // A voice with several speakers; each sentence is a line for piper, played in turn.
    speech.setVoice(speech.findVoices(QStringLiteral("multi (b)")).value(0));
    CHECK(speech.locale() == QLocale(QLocale::English, QLocale::UnitedStates));
    speech.say(QStringLiteral("Hello there. How are\nyou?"));
    CHECK(waitFor([&] { return lines(played).size() == 1; }));
    CHECK(lines(args).size() == 1);
    CHECK(lines(args).value(0).contains(QLatin1String("en_US-multi-low.onnx")));
    CHECK(lines(args).value(0).endsWith(QLatin1String("--length-scale 1.000 -s 1")));
    CHECK(lines(played).value(0) == QLatin1String("Hello there."));
    release(1);
    CHECK(waitFor([&] { return lines(played).size() == 2; }));
    CHECK(lines(played).value(1) == QLatin1String("How are you?"));
    CHECK(speech.state() == QTextToSpeech::Speaking);

    // Paused in the second sentence, it goes on from the start of that sentence.
    speech.pause();
    CHECK(speech.state() == QTextToSpeech::Paused);
    speech.resume();
    CHECK(waitFor([&] { return lines(played).size() == 3; }));
    CHECK(lines(played).value(2) == QLatin1String("How are you?"));
    release(3);
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }));
    CHECK(r.started.size() == 1 && r.errors.isEmpty());

    // A new rate starts piper again with the length of its phonemes.
    speech.setRate(1.0);
    speech.say(QStringLiteral("Faster."));
    CHECK(waitFor([&] { return lines(played).size() == 4; }));
    CHECK(lines(args).size() == 2 && lines(args).value(1).contains(QLatin1String("--length-scale 0.500")));

    // stop() stops the player and plays nothing more.
    speech.enqueue(QStringLiteral("Never heard."));
    speech.stop();
    CHECK(speech.state() == QTextToSpeech::Ready);
    release(4);
    QThread::msleep(100);
    QCoreApplication::processEvents();
    CHECK(lines(played).size() == 4);

    // No piper.
    QTextToSpeech missing(QStringLiteral("piper"), {{QStringLiteral("piper"), dir + QStringLiteral("/nothing")},
                                                    {QStringLiteral("voices"), voices}});
    CHECK(missing.state() == QTextToSpeech::Error);
    CHECK(missing.errorReason() == QTextToSpeech::ErrorReason::Initialization);
}

// The flite engine with the libflite of the machine, if it has one, and a player that keeps a copy of each file and
// finishes when the test creates flite-go-<n>.
void testFlite(const QString &dir) {
    if (!QTextToSpeech::availableEngines().contains(QLatin1String("flite"))) {
        std::printf("Skipped: flite engine (no libflite.so.1 with voices)\n");
        QTextToSpeech missing(QStringLiteral("flite"));
        CHECK(missing.state() == QTextToSpeech::Error);
        CHECK(missing.errorReason() == QTextToSpeech::ErrorReason::Initialization);
        return;
    }
    const QString voices = dir + QStringLiteral("/flite-voices");
    QDir().mkpath(voices);
    writeFile(voices + QStringLiteral("/cmu_us_broken.flitevox"), "not a voice");
    writeFile(dir + QStringLiteral("/flite-player"),
              "#!/bin/sh\n"
              "d=$(dirname \"$0\")\n"
              "n=$(( $(cat \"$d/flite-count\" 2>/dev/null || echo 0) + 1 )); echo $n > \"$d/flite-count\"\n"
              "cp \"$1\" \"$d/flite-$n.wav\"\n"
              "while [ ! -e \"$d/flite-go-$n\" ]; do sleep 0.01; done\n",
              true);
    const auto release = [&](int n) { writeFile(dir + QStringLiteral("/flite-go-") + QString::number(n), ""); };
    const auto playedWav = [&](int n) {
        QFile f(dir + QStringLiteral("/flite-") + QString::number(n) + QStringLiteral(".wav"));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };

    QTextToSpeech speech(QStringLiteral("flite"), {{QStringLiteral("player"), dir + QStringLiteral("/flite-player")},
                                                   {QStringLiteral("voices"), voices}});
    Recorder r(&speech);
    if (speech.state() != QTextToSpeech::Ready)
        std::printf("flite engine: %s\n", qPrintable(speech.errorString()));
    CHECK(speech.state() == QTextToSpeech::Ready);
    CHECK(speech.engineCapabilities() == (QTextToSpeech::Capability::Speak | QTextToSpeech::Capability::PauseResume |
                                          QTextToSpeech::Capability::WordByWordProgress));
    const QList<QVoice> all = speech.availableVoices();
    CHECK(all.size() >= 2); // a voice library, and the .flitevox of the test
    CHECK(speech.findVoices(QStringLiteral("broken")).size() == 1);
    CHECK(speech.locale() == QLocale(QLocale::English, QLocale::UnitedStates));
    if (!speech.findVoices(QStringLiteral("slt")).isEmpty()) {
        CHECK(speech.voice().name() == QLatin1String("slt"));
        CHECK(speech.voice().gender() == QVoice::Female);
    }

    // Each sentence is a WAV file of its own; the words are reported while it plays.
    speech.say(QStringLiteral("Hello world. Good bye."));
    CHECK(waitFor([&] { return playedWav(1).startsWith("RIFF"); }));
    CHECK(waitFor([&] { return r.words.size() >= 2; }));
    CHECK(r.words.value(0).word == QLatin1String("Hello") && r.words.value(0).start == 0);
    CHECK(r.words.value(1).word == QLatin1String("world") && r.words.value(1).start == 6);
    release(1);
    CHECK(waitFor([&] { return r.words.size() == 4; }));
    CHECK(r.words.value(2).word == QLatin1String("Good") && r.words.value(2).start == 13);
    CHECK(r.words.value(3).word == QLatin1String("bye") && r.words.value(3).start == 18);
    release(2);
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }));
    CHECK(r.errors.isEmpty());

    // A faster rate makes shorter audio.
    const qsizetype normal = playedWav(1).size();
    speech.setRate(1.0);
    CHECK(speech.rate() == 1.0);
    speech.say(QStringLiteral("Hello world."));
    CHECK(waitFor([&] { return playedWav(3).startsWith("RIFF"); }));
    CHECK(playedWav(3).size() < normal * 3 / 4);
    release(3);
    CHECK(waitFor([&] { return speech.state() == QTextToSpeech::Ready; }));

    // A voice that cannot be loaded is an error of the configuration.
    r.clear();
    speech.setVoice(speech.findVoices(QStringLiteral("broken")).value(0));
    speech.say(QStringLiteral("Nothing."));
    CHECK(waitFor([&] { return !r.errors.isEmpty(); }));
    CHECK(r.errors.value(0) == QTextToSpeech::ErrorReason::Configuration);
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());

    testVoice();
    CHECK(QTextToSpeech::availableEngines().value(0) == QLatin1String("speechd"));
    testNoDaemon(dir.path());
    {
        const QString path = dir.path() + QStringLiteral("/speechd.sock");
        FakeSpeechd daemon(path);
        testEngine(daemon, path);
    }
    testPiper(dir.path());
    testFlite(dir.path());

    if (g_failures == 0)
        std::printf("All Nt TextToSpeech tests passed.\n");
    return g_failures == 0 ? 0 : 1;
}
