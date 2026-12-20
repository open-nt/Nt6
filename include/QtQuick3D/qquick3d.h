// MIT License - see LICENSE
#pragma once

#include <QtGui/qsurfaceformat.h>

class QQuick3D {
public:
    static QSurfaceFormat idealSurfaceFormat(int samples = -1);
};
