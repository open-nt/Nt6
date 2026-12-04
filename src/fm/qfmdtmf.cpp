// MIT License - see LICENSE
#include <QtFM/qfmdtmf.h>

#include <algorithm>
#include <cmath>

namespace QtFM {

namespace {

// The keypad of ITU-T Q.23: a row frequency and a column frequency for each key.
constexpr float rows[4] = {697.0f, 770.0f, 852.0f, 941.0f};
constexpr float columns[4] = {1209.0f, 1336.0f, 1477.0f, 1633.0f};
constexpr char keypad[4][5] = {"123A", "456B", "789C", "*0#D"};

// The rise and fall of a tone, short enough not to shorten it and long enough not to click.
constexpr float edgeSeconds = 0.003f;
// The high tone is about 2 dB louder than the low one, the "twist" that transmitters use to make up for the loss of
// a line at higher frequencies. Together they stay below the soft clipper of the engine.
constexpr float lowLevel = 0.4f;
constexpr float highLevel = 0.5f;

} // namespace

/*!
    \class QtFM::Dtmf
    \inmodule NtFM
    \since 6.1
    \brief The Dtmf class makes the dual-tone multi-frequency tones of a telephone keypad.

    Each key of a telephone keypad sounds as two sine waves at once, one of four row frequencies and one of four column
    frequencies (ITU-T Q.23):

    \table
    \header \li \li 1209 Hz \li 1336 Hz \li 1477 Hz \li 1633 Hz
    \row \li 697 Hz \li 1 \li 2 \li 3 \li A
    \row \li 770 Hz \li 4 \li 5 \li 6 \li B
    \row \li 852 Hz \li 7 \li 8 \li 9 \li C
    \row \li 941 Hz \li * \li 0 \li # \li D
    \endtable

    tone() makes the patch of one key: two operators added together, each at a fixed frequency, so the pitch of a play
    does not change it. dial() makes a Sequence of keys, which Engine::play() starts each on its exact sample:

    \code
    Engine engine;
    engine.start();
    engine.play(Dtmf::tone(QLatin1Char('5')));
    // A number, after the 5: 100 ms of each key and 100 ms between them.
    PlayOptions after;
    after.delay = 0.3f;
    engine.play(Dtmf::dial(QStringLiteral("0800 123 456")), after);
    \endcode

    The high tone is about 2 dB louder than the low one, and each tone rises and falls in 3 ms so that it does not
    click. The tones are made for a person to hear or for a decoder at the far end of an audio link; there is no
    decoder of DTMF in Nt FM.

    \differences
    Nt only: Qt has no Nt FM.
    \enddifferences

    \sa QtFM::Patch, QtFM::Sequence
*/

/*!
    Sets \a low and \a high to the row and the column frequency of \a key, in Hz, and returns \c true if \a key is one
    of the keys \c 0 to \c 9, \c *, \c # or \c A to \c D (in either case). Otherwise returns \c false and leaves
    them alone. Either pointer may be \c nullptr.
*/
bool Dtmf::frequencies(QChar key, float *low, float *high) {
    const char16_t c = key.toUpper().unicode();
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            if (static_cast<char16_t>(keypad[row][column]) != c)
                continue;
            if (low)
                *low = rows[row];
            if (high)
                *high = columns[column];
            return true;
        }
    }
    return false;
}

/*!
    Returns the patch that sounds \a key for \a seconds (from 0.01 to 10), named after the key (\c{"dtmf-5"}), or
    an invalid patch if \a key is not a key of the keypad.

    \sa frequencies(), dial()
*/
Patch Dtmf::tone(QChar key, float seconds) {
    float low = 0;
    float high = 0;
    if (!frequencies(key, &low, &high))
        return Patch();
    seconds = std::isfinite(seconds) ? std::clamp(seconds, 0.01f, 10.0f) : 0.1f;
    // The tone holds for its length less the fall, so that it ends where it was asked to.
    const QByteArray hold = QByteArray::number(std::max(0.0, double(seconds) - double(edgeSeconds)), 'f', 4);
    const QByteArray edge = QByteArray::number(double(edgeSeconds), 'f', 4);
    const QByteArray env = R"("env": {"a": )" + edge + R"(, "d": 0, "s": 1, "r": )" + edge + R"(, "curve": 0})";
    const auto op = [&env](float hz, float level) {
        return R"({"fixed": )" + QByteArray::number(double(hz), 'f', 1) + R"(, "level": )" +
               QByteArray::number(double(level), 'f', 2) + ", " + env + "}";
    };
    const QByteArray json = R"({"name": "dtmf-)" + QString(key.toUpper()).toUtf8() +
                            R"(", "category": "dtmf", "algorithm": 1, "feedback": 0, "operators": [)" +
                            op(low, lowLevel) + ", " + op(high, highLevel) + R"(], "duration": )" + hold + "}";
    return Patch::fromJson(json);
}

/*!
    Returns a sequence that sounds the keys in \a keys one after another, each for \a toneSeconds with
    \a gapSeconds of silence before the next. Characters that are not keys of the keypad, such as spaces, dashes and
    parentheses, are skipped. The sequence's tempo is 60 beats a minute, so a beat is a second.

    \sa tone(), QtFM::Engine::play()
*/
Sequence Dtmf::dial(const QString &keys, float toneSeconds, float gapSeconds) {
    toneSeconds = std::isfinite(toneSeconds) ? std::clamp(toneSeconds, 0.01f, 10.0f) : 0.1f;
    gapSeconds = std::isfinite(gapSeconds) ? std::clamp(gapSeconds, 0.0f, 10.0f) : 0.1f;
    Sequence sequence;
    sequence.setTempo(60);
    float at = 0;
    for (const QChar key : keys) {
        const Patch patch = tone(key, toneSeconds);
        if (!patch.isValid())
            continue;
        sequence.addNote(at, patch);
        at += toneSeconds + gapSeconds;
    }
    return sequence;
}

} // namespace QtFM
