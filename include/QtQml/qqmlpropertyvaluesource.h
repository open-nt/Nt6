// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

class QQmlProperty;

class QQmlPropertyValueSource {
public:
    QQmlPropertyValueSource();
    virtual ~QQmlPropertyValueSource();
    virtual void setTarget(const QQmlProperty &property) = 0;
};

#define QQmlPropertyValueSource_iid "org.qt-project.Qt.QQmlPropertyValueSource"
