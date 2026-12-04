// MIT License - see LICENSE
//
// The "flite" engine: CMU Flite, a small synthesizer in C, loaded at run time with dlopen (libflite.so.1), so that
// nothing of it is needed to build Nt. Its voices are the libraries libflite_cmu_<lang>_<name>.so.1 next to
// libflite, and .flitevox files in the voice directories. A thread of the engine makes each sentence, with the times
// at which its words end, and writes it as a WAV file; QTextToSpeechSentenceEngine plays the files and reports the
// words at those times.

#include "qtexttospeechsentences_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qmutex.h>
#include <QtCore/qthread.h>

#include <dlfcn.h>

#include <atomic>
#include <cmath>

namespace {

// The parts of Flite's structures that are read; the same in Flite 2.0 to 2.3.
struct cst_features;
struct cst_utterance;
struct cst_relation;
struct cst_item;
struct cst_voice {
    const char *name;
    cst_features *features;
};
struct cst_wave {
    const char *type;
    int sample_rate;
    int num_samples;
    int num_channels;
    short *samples;
};

using LangInit = void (*)(cst_voice *);
using LexInit = void *(*)();

struct Flite {
    void *library = nullptr;
    int (*init)() = nullptr;
    cst_utterance *(*synthText)(const char *, cst_voice *) = nullptr;
    cst_wave *(*uttWave)(cst_utterance *) = nullptr;
    void (*deleteUtterance)(cst_utterance *) = nullptr;
    void (*setFloat)(cst_features *, const char *, float) = nullptr;
    float (*getFloat)(const cst_features *, const char *, float) = nullptr;
    cst_relation *(*uttRelation)(const cst_utterance *, const char *) = nullptr;
    cst_item *(*relationHead)(cst_relation *) = nullptr;
    cst_item *(*itemNext)(const cst_item *) = nullptr;
    const char *(*itemString)(const cst_item *, const char *) = nullptr;
    float (*ffeatureFloat)(const cst_item *, const char *) = nullptr;
    cst_voice *(*voiceLoad)(const char *) = nullptr;
    int (*addLang)(const char *, LangInit, LexInit) = nullptr;
    QString directory; // where libflite is, and its voice libraries
    bool ok = false;
};

template <typename T> void resolve(void *library, const char *name, T &function) {
    function = reinterpret_cast<T>(dlsym(library, name)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
}

Flite &flite() {
    static Flite f = [] {
        Flite l;
        l.library = dlopen("libflite.so.1", RTLD_NOW | RTLD_GLOBAL);
        if (!l.library)
            return l;
        resolve(l.library, "flite_init", l.init);
        resolve(l.library, "flite_synth_text", l.synthText);
        resolve(l.library, "utt_wave", l.uttWave);
        resolve(l.library, "delete_utterance", l.deleteUtterance);
        resolve(l.library, "feat_set_float", l.setFloat);
        resolve(l.library, "get_param_float", l.getFloat);
        resolve(l.library, "utt_relation", l.uttRelation);
        resolve(l.library, "relation_head", l.relationHead);
        resolve(l.library, "item_next", l.itemNext);
        resolve(l.library, "item_feat_string", l.itemString);
        resolve(l.library, "ffeature_float", l.ffeatureFloat);
        resolve(l.library, "flite_voice_load", l.voiceLoad);
        resolve(l.library, "flite_add_lang", l.addLang);
        l.ok = l.init && l.synthText && l.uttWave && l.deleteUtterance && l.setFloat && l.getFloat;
        if (!l.ok)
            return l;
        l.init();
        Dl_info info{};
        if (dladdr(reinterpret_cast<void *>(l.init), &info) && info.dli_fname) // NOLINT
            l.directory = QFileInfo(QString::fromLocal8Bit(info.dli_fname)).absolutePath();
        // The English language, for .flitevox voices, which name it but do not bring it.
        void *lang = dlopen("libflite_usenglish.so.1", RTLD_NOW | RTLD_GLOBAL);
        void *lex = dlopen("libflite_cmulex.so.1", RTLD_NOW | RTLD_GLOBAL);
        if (l.addLang && lang && lex) {
            LangInit usEnglish = nullptr;
            LexInit cmuLex = nullptr;
            resolve(lang, "usenglish_init", usEnglish);
            resolve(lex, "cmulex_init", cmuLex);
            if (usEnglish && cmuLex) {
                l.addLang("eng", usEnglish, cmuLex);
                l.addLang("usenglish", usEnglish, cmuLex);
            }
        }
        return l;
    }();
    return f;
}

// The CMU voices whose gender is known.
QVoice::Gender genderOf(const QString &name) {
    static const QStringList male{QStringLiteral("awb"), QStringLiteral("bdl"),   QStringLiteral("jmk"),
                                  QStringLiteral("kal"), QStringLiteral("kal16"), QStringLiteral("ksp"),
                                  QStringLiteral("rms"), QStringLiteral("rxr"),   QStringLiteral("fem")};
    static const QStringList female{QStringLiteral("clb"), QStringLiteral("slt"), QStringLiteral("eey"),
                                    QStringLiteral("ljm"), QStringLiteral("lnh"), QStringLiteral("slp")};
    return male.contains(name) ? QVoice::Male : female.contains(name) ? QVoice::Female : QVoice::Unknown;
}

struct FliteVoiceSource {
    QString name; // "slt"
    QLocale locale;
    QString library; // libflite_cmu_us_slt.so.1, or empty
    QString symbol;  // register_cmu_us_slt
    QString vox;     // a .flitevox file, or empty
};

QList<FliteVoiceSource> findVoices(const QVariantMap &params) {
    QList<FliteVoiceSource> voices;
    const Flite &f = flite();
    // Voice libraries: libflite_cmu_us_kal.so.1 and the like; not the languages, lexicons or the talking clock.
    if (!f.directory.isEmpty()) {
        const QStringList files =
            QDir(f.directory).entryList({QStringLiteral("libflite_cmu_*.so.1")}, QDir::Files, QDir::Name);
        for (const QString &file : files) {
            const QString id = file.mid(13, file.size() - 13 - 5); // "libflite_cmu_us_kal.so.1" -> "us_kal"
            const qsizetype sep = id.indexOf(u'_');
            if (sep < 0 || id.endsWith(QLatin1String("_lang")) || id.endsWith(QLatin1String("_lex")) ||
                id.startsWith(QLatin1String("time_")) || id.startsWith(QLatin1String("indic_")) ||
                id.startsWith(QLatin1String("grapheme_")))
                continue;
            const QString lang = id.left(sep);
            if (lang != QLatin1String("us"))
                continue; // only the US English libraries register a voice of their own
            voices.append({id.mid(sep + 1), QLocale(QLocale::English, QLocale::UnitedStates), file,
                           QLatin1String("register_cmu_") + id, QString()});
        }
    }
    // .flitevox voices, such as cmu_us_aew.flitevox.
    const QStringList dirs = qtts_voiceDirectories(params, "FLITE_VOICES", {QStringLiteral("flite")});
    if (f.voiceLoad) {
        for (const QString &dir : dirs) {
            const QStringList files = QDir(dir).entryList({QStringLiteral("*.flitevox")}, QDir::Files, QDir::Name);
            for (const QString &file : files) {
                QString name = QFileInfo(file).completeBaseName(); // "cmu_us_aew"
                if (name.startsWith(QLatin1String("cmu_us_")))
                    name = name.mid(7);
                const bool taken = std::any_of(voices.cbegin(), voices.cend(),
                                               [&](const FliteVoiceSource &v) { return v.name == name; });
                if (!taken)
                    voices.append({name, QLocale(QLocale::English, QLocale::UnitedStates), QString(), QString(),
                                   QDir(dir).filePath(file)});
            }
        }
    }
    return voices;
}

// A sentence to make, with the settings it is made with.
struct Job {
    quint64 n = 0;
    quint64 generation = 0;
    QString sentence;
    qsizetype voice = 0;
    double stretch = 1.0; // the length of the phonemes
    double pitch = 0.0;   // -1 to 1
    QString file;
};

// The thread that runs Flite: it loads the voices it needs and makes one sentence at a time.
class FliteWorker : public QObject {
public:
    explicit FliteWorker(const QList<FliteVoiceSource> &sources) : m_sources(sources), m_voices(sources.size()) {}

    std::atomic<quint64> generation{0}; // a job of an older generation was stopped

    // Makes job, on the worker's thread; returns NoError, or the reason it could not, with the text in error.
    QTextToSpeech::ErrorReason make(const Job &job, QList<QTextToSpeechSentenceEngine::WordTime> *words,
                                    QString *error) {
        Flite &f = flite();
        cst_voice *voice = load(job.voice);
        if (!voice) {
            *error = QCoreApplication::translate("QTextToSpeech", "The Flite voice %1 cannot be loaded")
                         .arg(m_sources.at(job.voice).name);
            return QTextToSpeech::ErrorReason::Configuration;
        }
        float &mean = m_means[job.voice];
        if (mean <= 0.0f)
            mean = f.getFloat(voice->features, "int_f0_target_mean", 100.0f);
        f.setFloat(voice->features, "duration_stretch", float(job.stretch));
        f.setFloat(voice->features, "int_f0_target_mean", float(double(mean) * std::exp2(job.pitch * 0.5)));
        const QByteArray text = job.sentence.toUtf8();
        cst_utterance *utt = f.synthText(text.constData(), voice);
        if (!utt) {
            *error = QCoreApplication::translate("QTextToSpeech", "Flite could not speak the text");
            return QTextToSpeech::ErrorReason::Input;
        }
        const cst_wave *wave = f.uttWave(utt);
        bool ok = wave && wave->num_channels == 1 &&
                  qtts_writeWav(job.file, wave->samples, wave->num_samples, wave->sample_rate);
        if (ok)
            *words = wordTimes(utt, job.sentence);
        f.deleteUtterance(utt);
        if (!ok)
            *error = QCoreApplication::translate("QTextToSpeech", "Flite could not write the audio");
        return ok ? QTextToSpeech::ErrorReason::NoError : QTextToSpeech::ErrorReason::Playback;
    }

private:
    cst_voice *load(qsizetype i) {
        if (m_voices.at(i))
            return m_voices.at(i);
        const FliteVoiceSource &s = m_sources.at(i);
        cst_voice *voice = nullptr;
        if (!s.vox.isEmpty()) {
            voice = flite().voiceLoad(QFile::encodeName(s.vox).constData());
        } else if (void *library = dlopen(QFile::encodeName(s.library).constData(), RTLD_NOW | RTLD_GLOBAL)) {
            cst_voice *(*reg)(const char *) = nullptr;
            resolve(library, s.symbol.toLatin1().constData(), reg);
            if (reg)
                voice = reg(nullptr);
        }
        m_voices[i] = voice;
        return voice;
    }

    // The words of sentence and when they start, from the tokens of the utterance: Flite splits the text at white
    // space, as here, and gives each token the words it says and their segments.
    QList<QTextToSpeechSentenceEngine::WordTime> wordTimes(const cst_utterance *utt, const QString &sentence) const {
        const Flite &f = flite();
        QList<QTextToSpeechSentenceEngine::WordTime> result;
        if (!f.uttRelation || !f.relationHead || !f.itemNext || !f.ffeatureFloat)
            return result;
        // The pieces of the sentence between spaces that have a letter or a digit, trimmed of punctuation.
        QList<std::pair<qsizetype, qsizetype>> pieces;
        for (qsizetype i = 0; i < sentence.size();) {
            while (i < sentence.size() && sentence.at(i).isSpace())
                ++i;
            qsizetype end = i;
            while (end < sentence.size() && !sentence.at(end).isSpace())
                ++end;
            qsizetype a = i;
            qsizetype b = end;
            while (a < b && !sentence.at(a).isLetterOrNumber())
                ++a;
            while (b > a && !sentence.at(b - 1).isLetterOrNumber())
                --b;
            if (b > a)
                pieces.append({a, b - a});
            i = end;
        }
        qsizetype piece = 0;
        for (cst_item *token = f.relationHead(f.uttRelation(utt, "Token")); token; token = f.itemNext(token)) {
            const char *name = f.itemString ? f.itemString(token, "name") : "";
            if (!name || !*name)
                continue;
            if (piece >= pieces.size())
                return {}; // the tokens and the pieces do not match: no words
            const float start = f.ffeatureFloat(token, "daughter1.R:SylStructure.daughter1.daughter1.R:Segment.p.end");
            result.append({pieces.at(piece).first, pieces.at(piece).second, double(start)});
            ++piece;
        }
        return piece == pieces.size() ? result : QList<QTextToSpeechSentenceEngine::WordTime>();
    }

    QList<FliteVoiceSource> m_sources;
    QList<cst_voice *> m_voices; // loaded on first use, and kept: Flite has no way to free a registered voice
    QList<float> m_means = QList<float>(m_voices.size(), 0.0f);
};

class FliteEngine : public QTextToSpeechSentenceEngine {
public:
    FliteEngine(const QVariantMap &params, Listener *listener) : QTextToSpeechSentenceEngine(params, listener) {
        const QList<FliteVoiceSource> sources = findVoices(params);
        for (const FliteVoiceSource &s : sources)
            m_voices.append(QtPrivate::makeVoice(s.name, s.locale, genderOf(s.name), QVoice::Adult,
                                                 s.vox.isEmpty() ? s.library : s.vox));
        QString error = setupError();
        if (!flite().ok)
            error = QCoreApplication::translate("QTextToSpeech", "Flite (libflite.so.1) is not installed");
        else if (m_voices.isEmpty())
            error = QCoreApplication::translate("QTextToSpeech", "No Flite voices were found");
        if (!error.isEmpty()) {
            listener->engineError(QTextToSpeech::ErrorReason::Initialization, error);
            return;
        }
        // slt, a clear female voice, when it is there; kal, the voice of the flite program, else.
        for (const QString &preferred : {QStringLiteral("slt"), QStringLiteral("kal")}) {
            const auto it = std::find_if(m_voices.cbegin(), m_voices.cend(),
                                         [&](const QVoice &v) { return v.name() == preferred; });
            if (it != m_voices.cend()) {
                m_current = it - m_voices.cbegin();
                break;
            }
        }
        m_worker = new FliteWorker(sources);
        m_worker->moveToThread(&m_thread);
        m_thread.start();
        m_ok = true;
    }
    ~FliteEngine() override {
        if (m_worker) {
            ++m_worker->generation; // what is queued is not made
            m_thread.quit();
            m_thread.wait();
            delete m_worker;
        }
    }
    FliteEngine(const FliteEngine &) = delete;
    FliteEngine &operator=(const FliteEngine &) = delete;

    bool isReady() const override { return m_ok; }
    QTextToSpeech::Capabilities capabilities() const override {
        return QTextToSpeech::Capability::Speak | QTextToSpeech::Capability::WordByWordProgress;
    }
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
    double pitch() const override { return m_pitch; }
    bool setRate(double rate) override {
        m_rate = rate;
        return true;
    }
    bool setPitch(double pitch) override {
        m_pitch = pitch;
        return true;
    }

protected:
    void synthesize(quint64 n, const QString &sentence) override {
        Job job;
        job.n = n;
        job.generation = m_worker->generation.load();
        job.sentence = sentence;
        job.voice = m_current;
        job.stretch = std::exp2(-m_rate);
        job.pitch = m_pitch;
        job.file = directory() + QLatin1String("/") + QString::number(n) + QLatin1String(".wav");
        QObject *back = context();
        FliteWorker *worker = m_worker;
        QMetaObject::invokeMethod(
            worker,
            [this, worker, back, job] {
                if (job.generation != worker->generation.load())
                    return; // stopped before it was made
                QList<WordTime> words;
                QString error;
                const QTextToSpeech::ErrorReason reason = worker->make(job, &words, &error);
                // Back on the thread of the engine; the context is gone, and the call with it, if the engine is.
                QMetaObject::invokeMethod(
                    back,
                    [this, worker, job, reason, words, error] {
                        if (job.generation != worker->generation.load())
                            return; // stopped while it was made
                        if (reason == QTextToSpeech::ErrorReason::NoError)
                            delivered(job.n, job.file, words);
                        else
                            failed(reason, error);
                    },
                    Qt::QueuedConnection);
            },
            Qt::QueuedConnection);
    }
    void cancel() override {
        if (m_worker)
            ++m_worker->generation;
    }

private:
    QThread m_thread;
    FliteWorker *m_worker = nullptr;
    QList<QVoice> m_voices;
    qsizetype m_current = 0;
    bool m_ok = false;
    double m_rate = 0.0;
    double m_pitch = 0.0;
};

} // namespace

bool qtts_fliteAvailable() { return flite().ok && !findVoices(QVariantMap()).isEmpty(); }

std::unique_ptr<QTextToSpeechEngine> qtts_createFlite(const QVariantMap &params,
                                                      QTextToSpeechEngine::Listener *listener, QObject *) {
    return std::make_unique<FliteEngine>(params, listener);
}
