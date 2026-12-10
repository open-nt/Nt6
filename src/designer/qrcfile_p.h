// MIT License - see LICENSE
#pragma once

// A Qt resource collection (.qrc file): prefixes with the files in them, read and written as Designer's resource
// editor needs them.

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

namespace QtDesignerPrivate {

struct QrcEntry {
    QString prefix; // "/" or "/icons"
    QString file;   // the path as written in the file, relative to the .qrc
    QString alias;  // the name that the program uses instead of the path, empty for none
    // The name of the resource in the program: ":/icons/new.png".
    QString resourcePath() const;
};

struct QrcFile {
    QList<QrcEntry> entries;
    // Reads the file; returns false and sets the error text if it cannot be read or is not a resource collection.
    static bool load(const QString &path, QrcFile *result, QString *errorMessage = nullptr);
    bool save(const QString &path, QString *errorMessage = nullptr) const;
    // The text of the file.
    QString toText() const;
    static bool fromText(const QString &text, QrcFile *result, QString *errorMessage = nullptr);
};

} // namespace QtDesignerPrivate
