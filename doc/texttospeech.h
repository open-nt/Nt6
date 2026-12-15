// MIT License - see LICENSE
//
// Overview page about Nt TextToSpeech for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-texttospeech.html
    \title Using Nt TextToSpeech
    \ingroup guides
    \brief How to speak text with the speech engine of Android, or speech-dispatcher, Piper or Flite on Linux.

    Nt TextToSpeech is Qt TextToSpeech: QTextToSpeech speaks text with the engine of the system,
    and QVoice describes its voices. It depends only on Nt Core, and on Linux on Nt Network too,
    so it also works in programs without a GUI:

    \code
    find_package(Nt6 REQUIRED)
    add_executable(announcer main.cpp)
    target_link_libraries(announcer PRIVATE Nt::TextToSpeech)
    \endcode

    A project written for Qt links with \c Qt6::TextToSpeech and finds it with
    \c{find_package(Qt6 COMPONENTS TextToSpeech)}, as with Qt.

    \section1 Speaking

    say() speaks at once, after stopping whatever was being spoken. enqueue() adds text to a queue
    and returns an id, which aboutToSynthesize() gives when that text starts and sayingWord() gives
    with each of its words:

    \code
    QTextToSpeech speech;
    connect(&speech, &QTextToSpeech::sayingWord, this,
            [this](const QString &word, qsizetype, qsizetype start, qsizetype length) {
                highlight(start, length);
            });
    connect(&speech, &QTextToSpeech::stateChanged, this, [](QTextToSpeech::State state) {
        if (state == QTextToSpeech::Error)
            qWarning() << "speech failed";
    });
    speech.enqueue(QStringLiteral("Contact front."));
    speech.enqueue(QStringLiteral("Two vehicles at the north gate."));
    \endcode

    stop() drops the queue; pause() and resume() hold the speech and go on from the last word.
    With QTextToSpeech::BoundaryHint::Utterance, both wait until the utterance being spoken is
    finished.

    \section1 Voices and Settings

    availableLocales() lists the languages that the voices speak; setLocale() chooses one and a
    voice that speaks it. availableVoices() lists the voices of the current locale, and
    findVoices() searches all of them by gender, age, locale, language, territory or name:

    \code
    speech.setLocale(QLocale(QLocale::German, QLocale::Germany));
    const QList<QVoice> female = speech.findVoices(QLocale::English, QVoice::Female);
    if (!female.isEmpty())
        speech.setVoice(female.first());
    speech.setRate(0.25);    // -1 to 1, 0 is normal
    speech.setPitch(-0.1);   // -1 to 1, 0 is normal
    speech.setVolume(0.8);   // 0 to 1
    \endcode

    \section1 Android

    The \c android engine speaks with \c android.speech.tts.TextToSpeech, through the activity
    \c org.nt.NtActivity that the APKs built with \c{nt_android_add_apk()} use, so an APK made
    without a JDK (a plain \c NativeActivity) has no speech. The engine is chosen by the user in
    the settings of the system; on most phones it is Speech Services by Google, and its voices
    are those installed there (the voices that need the network are listed too). Each APK
    declares that it looks for the text-to-speech service, which Android 11 and later require.

    The engine starts in the background, so a new QTextToSpeech has no voices for a moment. Text
    given to it meanwhile waits, and the locale or voice chosen meanwhile is applied when the
    engine is ready; localeChanged() and voiceChanged() report what it chose. Words are reported
    by the engines that say where they are, as Google's does.

    \section1 speech-dispatcher

    The \c speechd engine speaks with speech-dispatcher, the speech service of the Linux desktop,
    which runs espeak-ng, Festival, Piper or another synthesizer behind it. Nt speaks the
    protocol of speech-dispatcher over its socket itself, so neither libspeechd nor its headers
    are needed to build. The socket is the one named by \c SPEECHD_ADDRESS
    (\c{unix_socket:/path}), or else
    \c{$XDG_RUNTIME_DIR/speech-dispatcher/speechd.sock}; when nothing listens there, Nt starts
    the daemon with \c{speech-dispatcher --spawn}, as libspeechd does. On Debian and Ubuntu, the
    package \c speech-dispatcher provides it.

    Each utterance is sent as SSML with a mark before each word, so the synthesizer reports the
    words as it speaks them. The voices are those of the output module that speech-dispatcher uses
    by default (with espeak-ng, every language and variant it has).

    \section1 Piper

    The \c piper engine speaks with \l{https://github.com/OHF-Voice/piper1-gpl}{Piper}, a neural
    synthesizer that runs well on the CPU of a laptop or a Raspberry Pi and sounds much more natural
    than espeak-ng. Nt runs the \c piper program (installed with \c{pip install piper-tts}, or the
    older C++ release) and plays what it makes with \c pw-play, \c paplay or \c aplay, so it needs
    no library at build time either. It is listed in availableEngines() when \c piper (or
    \c piper-tts) is on the \c PATH or in \c{~/.local/bin}:

    \code
    QTextToSpeech speech(QStringLiteral("piper"));
    speech.setLocale(QLocale(QLocale::English, QLocale::UnitedKingdom));
    speech.say(QStringLiteral("Piper is speaking. Each sentence is made while the last one plays."));
    \endcode

    A voice is a pair of files, \c{en_GB-alan-medium.onnx} and \c{en_GB-alan-medium.onnx.json},
    as \c{python3 -m piper.download_voices en_GB-alan-medium} downloads them. Nt looks for them in
    the directories given with the parameter \c voices, then in those of \c PIPER_VOICES
    (separated by colons), then in \c piper, \c piper-voices and \c{piper/voices} under
    \c{$XDG_DATA_HOME} (\c{~/.local/share}) and each of \c{$XDG_DATA_DIRS}. A voice with several
    speakers is listed once for each, as \c{semaine (prudence)}. The voice is chosen from the
    language of the system; the voice found first is used when none speaks it.

    Loading a voice takes Piper a few seconds, so Nt keeps one \c piper process running and gives it
    one sentence at a time: the first sentence plays as soon as it is made, and the next ones are
    made meanwhile. A new voice or a new rate starts the process again. The rate becomes Piper's
    length scale (a rate of 1.0 speaks twice as fast); Piper has no pitch. Piper does not say when
    each word is spoken, so there is no sayingWord(); resume() goes back to the start of the
    sentence that was paused.

    \section1 Flite

    The \c flite engine speaks with \l{http://cmuflite.org}{CMU Flite}, a small synthesizer
    written in C that needs little memory and starts at once. Its voices are clear but plainly
    synthetic, and English only. Nt loads \c libflite.so.1 when the engine is made, with
    \c dlopen, so Flite is needed neither to build Nt nor to run it; the engine is listed in
    availableEngines() when the library and at least one voice are found. On Debian and Ubuntu,
    the package \c libflite1 provides the library and the voices \c awb, \c kal, \c kal16,
    \c rms and \c slt:

    \code
    QTextToSpeech speech(QStringLiteral("flite"));
    speech.setVoice(speech.findVoices(QStringLiteral("awb")).value(0));
    speech.say(QStringLiteral("Flite is speaking, word by word."));
    \endcode

    The voices are the libraries \c{libflite_cmu_us_<name>.so.1} next to \c libflite, and
    \c .flitevox files (such as \c cmu_us_aew.flitevox from the Flite web site) in the directories
    given with the parameter \c voices, in those of \c FLITE_VOICES (separated by colons), and in
    \c flite under \c{$XDG_DATA_HOME} and each of \c{$XDG_DATA_DIRS}. The default voice is
    \c slt, or \c kal when \c slt is not there.

    A thread of the engine makes each sentence while the one before plays, with
    \c pw-play, \c paplay or \c aplay as for Piper (the parameter \c player names another). Flite
    says when each word starts, so sayingWord() reports the words as they are heard and resume()
    goes on from the last word. The rate sets the length of the sounds (a rate of 1.0 speaks
    twice as fast) and the pitch moves the voice up or down by half an octave at most.

    \sa QTextToSpeech, QVoice
*/
