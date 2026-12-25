// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>

class QQuickStyle {
public:
    static QString name();
    static void setStyle(const QString &style);
    static void setFallbackStyle(const QString &style);
};
