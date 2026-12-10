// MIT License - see LICENSE
// A header of the ntlupdate fixture: classes, a namespace and nested classes.
#pragma once

#include <QtCore/qcoreapplication.h>
#include <QtCore/qobject.h>

namespace Editor {

class Dialog : public QObject {
    Q_OBJECT
public:
    QString title() const { return tr("Preferences"); }
    QString files(int n) const;
    QString openFile() const;

    class Page : public QObject {
        Q_OBJECT
    public:
        QString name() const { return tr("General"); }
        QString more() const { return tr("Advanced"); }
    };
};

} // namespace Editor

// A class without Q_OBJECT that declares its translation functions.
class Plain {
    Q_DECLARE_TR_FUNCTIONS(Plain)
public:
    QString text() const { return tr("Plain text"); }
};
