// MIT License - see LICENSE
#include "qtexttospeechsentences_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtCore/qfile.h>
#include <QtCore/qprocess.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtextboundaryfinder.h>
#include <QtCore/qtimer.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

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

void putLe(QByteArray &out, quint32 value, int bytes) {
    for (int i = 0; i < bytes; ++i)
        out += char((value >> (8 * i)) & 0xff);
}

} // namespace

QStringList qtts_voiceDirectories(const QVariantMap &params, const char *env, const QStringList &subdirectories) {
    QStringList dirs;
    const QVariant given = params.value(QStringLiteral("voices"));
    if (given.isValid())
        dirs << (given.typeId() == QMetaType::QStringList ? given.toStringList() : QStringList{given.toString()});
    if (env) {
        const QString fromEnv = qEnvironmentVariable(env);
        if (!fromEnv.isEmpty())
            dirs << fromEnv.split(u':', Qt::SkipEmptyParts);
    }
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QLatin1String("/.local/share");
    QStringList dataDirs = qEnvironmentVariable("XDG_DATA_DIRS").split(u':', Qt::SkipEmptyParts);
    if (dataDirs.isEmpty())
        dataDirs = {QStringLiteral("/usr/local/share"), QStringLiteral("/usr/share")};
    dataDirs.prepend(dataHome);
    for (const QString &d : std::as_const(dataDirs)) {
        for (const QString &sub : subdirectories)
            dirs << d + u'/' + sub;
    }
    return dirs;
}

void qtts_scaleWav(const QString &path, double volume) {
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

bool qtts_writeWav(const QString &path, const qint16 *samples, qsizetype count, int sampleRate) {
    const quint32 dataSize = quint32(count) * 2;
    QByteArray out("RIFF");
    putLe(out, 36 + dataSize, 4);
    out += "WAVEfmt ";
    putLe(out, 16, 4);
    putLe(out, 1, 2); // PCM
    putLe(out, 1, 2); // mono
    putLe(out, quint32(sampleRate), 4);
    putLe(out, quint32(sampleRate) * 2, 4);
    putLe(out, 2, 2);
    putLe(out, 16, 2);
    out += "data";
    putLe(out, dataSize, 4);
    out.append(reinterpret_cast<const char *>(samples), qsizetype(dataSize));
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(out) == out.size();
}

QTextToSpeechSentenceEngine::QTextToSpeechSentenceEngine(const QVariantMap &params, Listener *listener)
    : QTextToSpeechEngine(listener), m_player(findPlayer(params)) {}

QTextToSpeechSentenceEngine::~QTextToSpeechSentenceEngine() { stopPlayer(); }

QString QTextToSpeechSentenceEngine::setupError() const {
    if (m_player.isEmpty())
        return QCoreApplication::translate("QTextToSpeech", "No sound player (pw-play, paplay or aplay) was found");
    if (!m_dir.isValid())
        return QCoreApplication::translate("QTextToSpeech", "Cannot make a temporary directory");
    return QString();
}

void QTextToSpeechSentenceEngine::speak(const QString &text) {
    stop();
    prepare();
    // Line breaks are spaces here: Unicode ends a sentence at each, which would cut text wrapped into lines.
    QString flat = text;
    for (QChar &c : flat) {
        if (c.unicode() < 0x20)
            c = u' ';
    }
    QList<std::pair<quint64, QString>> sentences;
    QTextBoundaryFinder finder(QTextBoundaryFinder::Sentence, flat);
    for (qsizetype start = 0, end; (end = finder.toNextBoundary()) != -1; start = end) {
        const QString sentence = flat.mid(start, end - start);
        if (!std::any_of(sentence.cbegin(), sentence.cend(), [](QChar c) { return c.isLetterOrNumber(); }))
            continue;
        // The sentence as given to the engine starts with its first character that is not a space.
        qsizetype first = 0;
        while (sentence.at(first).isSpace())
            ++first;
        const quint64 n = ++m_next;
        m_pending.append({start + first, n});
        sentences.append({n, sentence.mid(first).trimmed()});
    }
    m_speaking = !m_pending.isEmpty();
    if (!m_speaking) {
        QMetaObject::invokeMethod(&m_context, [this] { listener()->engineFinished(); }, Qt::QueuedConnection);
        return;
    }
    for (const auto &[n, sentence] : std::as_const(sentences)) {
        if (!m_speaking)
            break; // failed meanwhile
        synthesize(n, sentence);
    }
}

void QTextToSpeechSentenceEngine::stop() {
    m_speaking = false;
    m_pending.clear();
    for (const Audio &audio : std::as_const(m_ready))
        QFile::remove(audio.file);
    m_ready.clear();
    stopPlayer();
    cancel();
}

void QTextToSpeechSentenceEngine::delivered(quint64 n, const QString &wavFile, const QList<WordTime> &words) {
    const bool wanted = std::any_of(m_pending.cbegin(), m_pending.cend(), [&](const Sentence &s) { return s.n == n; });
    if (!wanted) {
        QFile::remove(wavFile);
        return;
    }
    m_ready.insert(n, {wavFile, words});
    playNext();
}

void QTextToSpeechSentenceEngine::failed(QTextToSpeech::ErrorReason reason, const QString &text) {
    const bool speaking = m_speaking;
    stop();
    if (speaking)
        listener()->engineError(reason, text);
}

void QTextToSpeechSentenceEngine::playNext() {
    if (m_playing || m_pending.isEmpty() || !m_ready.contains(m_pending.first().n))
        return;
    const Sentence sentence = m_pending.takeFirst();
    const Audio audio = m_ready.take(sentence.n);
    qtts_scaleWav(audio.file, m_volume);
    listener()->engineMark(sentence.start);
    const quint64 generation = ++m_generation;
    m_playing = new QProcess;
    QObject::connect(m_playing, &QProcess::started, &m_context, [this, generation, sentence, audio] {
        // The words, at their times from the start of the player.
        for (const WordTime &w : audio.words) {
            QTimer::singleShot(int(std::lround(w.seconds * 1000.0)), &m_context, [this, generation, sentence, w] {
                if (generation == m_generation && m_speaking)
                    listener()->engineWord(sentence.start + w.start, w.length);
            });
        }
    });
    const QString file = audio.file;
    QObject::connect(m_playing, &QProcess::finished, &m_context, [this, file](int, QProcess::ExitStatus) {
        QFile::remove(file);
        m_playing->deleteLater();
        m_playing = nullptr;
        ++m_generation;
        if (!m_speaking)
            return;
        if (m_pending.isEmpty()) {
            m_speaking = false;
            listener()->engineFinished();
            return;
        }
        playNext();
    });
    QObject::connect(m_playing, &QProcess::errorOccurred, &m_context, [this, file](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        QFile::remove(file);
        m_playing->deleteLater();
        m_playing = nullptr;
        failed(QTextToSpeech::ErrorReason::Playback,
               QCoreApplication::translate("QTextToSpeech", "The sound player %1 could not be started")
                   .arg(m_player.first()));
    });
    m_playing->start(m_player.first(), m_player.mid(1) << file);
}

void QTextToSpeechSentenceEngine::stopPlayer() {
    ++m_generation;
    if (!m_playing)
        return;
    QObject::disconnect(m_playing, nullptr, &m_context, nullptr);
    m_playing->kill();
    m_playing->waitForFinished(1000);
    delete m_playing;
    m_playing = nullptr;
}
