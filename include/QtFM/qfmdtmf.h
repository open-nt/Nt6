// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtFM/qfmpatch.h>
#include <QtFM/qfmsequence.h>

namespace QtFM {

class Dtmf {
public:
    static bool frequencies(QChar key, float *low, float *high);
    static Patch tone(QChar key, float seconds = 0.1f);
    static Sequence dial(const QString &keys, float toneSeconds = 0.1f, float gapSeconds = 0.1f);
};

} // namespace QtFM
