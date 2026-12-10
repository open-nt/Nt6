// MIT License - see LICENSE
//
// The archives of Nt Installer: tar (plain, gzip, xz, Zstandard) and zip, written and read with the system's
// compression libraries. Entries keep their permissions, modification times and symbolic links; owners are not
// stored. Reading takes a window of a device, since the archives of an offline installer lie inside its binary.
#pragma once

#include <QtCore/qiodevice.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <functional>

namespace QInstaller {

class Archive {
public:
    enum Format { Unknown, Tar, TarGz, TarXz, TarZst, Zip, SevenZip };

    struct Entry {
        QString path; // relative, '/' separated, no trailing slash
        qint64 size = 0;
        qint64 mtime = 0; // seconds since the epoch, UTC
        uint mode = 0;    // the nine permission bits
        bool isDir = false;
        bool isSymLink = false;
        QString linkTarget;
    };

    // A part of a device: size -1 means up to its end.
    struct Source {
        QIODevice *device = nullptr;
        qint64 offset = 0;
        qint64 size = -1;
    };

    static Format formatFromString(const QString &name);   // "tar.gz", "zip", ...
    static Format formatFromFileName(const QString &name); // by suffix
    static Format detect(const Source &source);            // by content
    static QString suffix(Format format);                  // "tar.gz", without a dot in front
    static bool isSupported(Format format);                // in this build
    static Format defaultFormat();                         // tar.xz where liblzma is, else tar.gz
    static QStringList supportedFormats();

    // Writes the files and directories of sources to archivePath. Each is stored under its file name, a directory
    // with what is in it. level is the compression level, -1 for the default of the format.
    static bool create(const QString &archivePath, const QStringList &sources, Format format, int level,
                       QString *error);

    static bool list(const Source &source, QList<Entry> *entries, QString *error);

    // Extracts into targetDir, which is made. created gets the absolute paths of what was written, in order, the
    // directories that were already there left out. An entry that would land outside targetDir is an error.
    static bool extract(const Source &source, const QString &targetDir, QStringList *created, QString *error,
                        const std::function<void(const QString &)> &progress = {});

    static bool list(const QString &archivePath, QList<Entry> *entries, QString *error);
    static bool extract(const QString &archivePath, const QString &targetDir, QStringList *created, QString *error,
                        const std::function<void(const QString &)> &progress = {});
};

} // namespace QInstaller
