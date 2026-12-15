// MIT License - see LICENSE
//
// What a package.xml says, and the same again as a <PackageUpdate> of Updates.xml, which is how the packages of an
// installer and of a repository are listed. Also the reading of a packages directory for the tools.
#pragma once

#include "archive_p.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

class QXmlStreamReader;
class QXmlStreamWriter;

namespace QInstaller {

struct PackageInfo {
    struct License {
        QString name;
        QString file;
    };
    struct OperationSpec {
        QString name;
        QStringList arguments;
    };

    QHash<QString, QString> values; // the elements with plain text: Name, DisplayName, Version, Dependencies, ...
    QList<License> licenses;
    QList<OperationSpec> operations;
    QStringList userInterfaces;
    QStringList translations;
    QStringList archives; // DownloadableArchives

    QString name() const { return values.value(QStringLiteral("Name")); }
    QString version() const { return values.value(QStringLiteral("Version")); }

    // The reader stands on the start element of a <Package> or <PackageUpdate>.
    void read(QXmlStreamReader &xml);
    void write(QXmlStreamWriter &xml, const QString &element) const;
};

bool readPackageFile(const QString &path, PackageInfo *info, QString *error);
bool readUpdatesXml(const QByteArray &data, QList<PackageInfo> *packages, QString *error);
QByteArray writeUpdatesXml(const QString &applicationName, const QString &applicationVersion,
                           const QList<PackageInfo> &packages);

struct PackageSource {
    QString directory; // holds meta/ and data/
    PackageInfo info;
};

// Reads the packages of the given directories. include and exclude name packages; an empty include takes all.
bool readPackageSources(const QStringList &packagesDirectories, const QStringList &include, const QStringList &exclude,
                        QList<PackageSource> *sources, QString *error);

// Packs data/ of a package into outputDirectory/<name>/<version><archive> and notes the archives and sizes in
// source->info. Each directory of data/ becomes an archive of its name, the loose files become "content", and files
// that are archives already are copied.
bool createPackageArchives(PackageSource *source, Archive::Format format, int level, const QString &outputDirectory,
                           QString *error);

// The files of meta/, relative to it.
QStringList metaFiles(const PackageSource &source);

} // namespace QInstaller
