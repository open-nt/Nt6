// MIT License - see LICENSE
#include "packageinfo_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qxmlstream.h>

#include <algorithm>

namespace QInstaller {

namespace {

QStringList splitList(const QString &text) {
    QStringList result;
    const QStringList parts = text.split(QLatin1Char(','));
    for (const QString &part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            result.append(trimmed);
    }
    return result;
}

qint64 sizeOfTree(const QFileInfo &info) {
    if (info.isSymLink())
        return 0;
    if (!info.isDir())
        return info.size();
    qint64 size = 0;
    const QFileInfoList children =
        QDir(info.absoluteFilePath())
            .entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo &child : children)
        size += sizeOfTree(child);
    return size;
}

void collectFiles(const QDir &dir, const QString &prefix, QStringList *out) {
    const QFileInfoList children =
        dir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &child : children) {
        if (child.isDir())
            collectFiles(QDir(child.absoluteFilePath()), prefix + child.fileName() + QLatin1Char('/'), out);
        else
            out->append(prefix + child.fileName());
    }
}

} // namespace

void PackageInfo::read(QXmlStreamReader &xml) {
    while (xml.readNextStartElement()) {
        const QString element = xml.name().toString();
        if (element == QLatin1String("Licenses")) {
            while (xml.readNextStartElement()) {
                if (xml.name() == QLatin1String("License")) {
                    licenses.append({xml.attributes().value(QLatin1String("name")).toString(),
                                     xml.attributes().value(QLatin1String("file")).toString()});
                }
                xml.skipCurrentElement();
            }
        } else if (element == QLatin1String("Operations")) {
            while (xml.readNextStartElement()) {
                if (xml.name() != QLatin1String("Operation")) {
                    xml.skipCurrentElement();
                    continue;
                }
                OperationSpec spec;
                spec.name = xml.attributes().value(QLatin1String("name")).toString();
                while (xml.readNextStartElement()) {
                    if (xml.name() == QLatin1String("Argument"))
                        spec.arguments.append(xml.readElementText());
                    else
                        xml.skipCurrentElement();
                }
                operations.append(spec);
            }
        } else if (element == QLatin1String("UserInterfaces") || element == QLatin1String("Translations")) {
            QStringList &list = element == QLatin1String("UserInterfaces") ? userInterfaces : translations;
            while (xml.readNextStartElement())
                list.append(xml.readElementText().trimmed());
        } else if (element == QLatin1String("UpdateFile")) {
            for (const char *key : {"UncompressedSize", "CompressedSize"}) {
                if (xml.attributes().hasAttribute(QLatin1String(key)))
                    values.insert(QLatin1String(key), xml.attributes().value(QLatin1String(key)).toString());
            }
            xml.skipCurrentElement();
        } else if (element == QLatin1String("DownloadableArchives")) {
            archives = splitList(xml.readElementText());
        } else {
            // A text in another language (xml:lang) does not replace the plain one.
            const bool translated = xml.attributes().hasAttribute(QLatin1String("xml:lang"));
            if (element == QLatin1String("Default") &&
                xml.attributes().hasAttribute(QLatin1String("isAbsoluteCheckState")))
                values.insert(QStringLiteral("DefaultIsAbsolute"), QStringLiteral("true"));
            const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
            if (!translated || !values.contains(element))
                values.insert(element, text);
        }
    }
}

void PackageInfo::write(QXmlStreamWriter &xml, const QString &element) const {
    xml.writeStartElement(element);
    // The elements people look for first, then the rest by name: the file is the same each time it is made.
    QStringList keys = values.keys();
    std::sort(keys.begin(), keys.end());
    const QStringList first = {QStringLiteral("Name"), QStringLiteral("DisplayName"), QStringLiteral("Description"),
                               QStringLiteral("Version"), QStringLiteral("ReleaseDate")};
    for (const QString &key : first) {
        if (values.contains(key))
            xml.writeTextElement(key, values.value(key));
    }
    for (const QString &key : std::as_const(keys)) {
        if (first.contains(key) || key == QLatin1String("UncompressedSize") || key == QLatin1String("CompressedSize"))
            continue;
        xml.writeTextElement(key, values.value(key));
    }
    if (values.contains(QStringLiteral("UncompressedSize"))) {
        xml.writeStartElement(QStringLiteral("UpdateFile"));
        xml.writeAttribute(QStringLiteral("UncompressedSize"), values.value(QStringLiteral("UncompressedSize")));
        xml.writeAttribute(QStringLiteral("CompressedSize"), values.value(QStringLiteral("CompressedSize")));
        xml.writeAttribute(QStringLiteral("OS"), QStringLiteral("Any"));
        xml.writeEndElement();
    }
    if (!archives.isEmpty())
        xml.writeTextElement(QStringLiteral("DownloadableArchives"), archives.join(QLatin1Char(',')));
    if (!licenses.isEmpty()) {
        xml.writeStartElement(QStringLiteral("Licenses"));
        for (const License &license : licenses) {
            xml.writeStartElement(QStringLiteral("License"));
            xml.writeAttribute(QStringLiteral("name"), license.name);
            xml.writeAttribute(QStringLiteral("file"), license.file);
            xml.writeEndElement();
        }
        xml.writeEndElement();
    }
    if (!operations.isEmpty()) {
        xml.writeStartElement(QStringLiteral("Operations"));
        for (const OperationSpec &spec : operations) {
            xml.writeStartElement(QStringLiteral("Operation"));
            xml.writeAttribute(QStringLiteral("name"), spec.name);
            for (const QString &argument : spec.arguments)
                xml.writeTextElement(QStringLiteral("Argument"), argument);
            xml.writeEndElement();
        }
        xml.writeEndElement();
    }
    const auto writeList = [&](const QString &outer, const QString &inner, const QStringList &list) {
        if (list.isEmpty())
            return;
        xml.writeStartElement(outer);
        for (const QString &item : list)
            xml.writeTextElement(inner, item);
        xml.writeEndElement();
    };
    writeList(QStringLiteral("UserInterfaces"), QStringLiteral("UserInterface"), userInterfaces);
    writeList(QStringLiteral("Translations"), QStringLiteral("Translation"), translations);
    xml.writeEndElement();
}

bool readPackageFile(const QString &path, PackageInfo *info, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read ") + path + QLatin1String(": ") + file.errorString();
        return false;
    }
    QXmlStreamReader xml(file.readAll());
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("Package")) {
        *error = path + QStringLiteral(": the root element is not <Package>.");
        return false;
    }
    info->read(xml);
    if (xml.hasError()) {
        *error = path + QLatin1String(": ") + xml.errorString();
        return false;
    }
    for (const char *key : {"DisplayName", "Version"}) {
        if (info->values.value(QLatin1String(key)).isEmpty()) {
            *error = path + QStringLiteral(": <") + QLatin1String(key) + QStringLiteral("> is missing.");
            return false;
        }
    }
    return true;
}

bool readUpdatesXml(const QByteArray &data, QList<PackageInfo> *packages, QString *error) {
    QXmlStreamReader xml(data);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("Updates")) {
        *error = QStringLiteral("Updates.xml: the root element is not <Updates>.");
        return false;
    }
    while (xml.readNextStartElement()) {
        if (xml.name() == QLatin1String("PackageUpdate")) {
            PackageInfo info;
            info.read(xml);
            if (!info.name().isEmpty())
                packages->append(info);
        } else {
            xml.skipCurrentElement();
        }
    }
    if (xml.hasError()) {
        *error = QStringLiteral("Updates.xml: ") + xml.errorString();
        return false;
    }
    return true;
}

QByteArray writeUpdatesXml(const QString &applicationName, const QString &applicationVersion,
                           const QList<PackageInfo> &packages) {
    QByteArray data;
    QXmlStreamWriter xml(&data);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement(QStringLiteral("Updates"));
    xml.writeTextElement(QStringLiteral("ApplicationName"), applicationName);
    xml.writeTextElement(QStringLiteral("ApplicationVersion"), applicationVersion);
    xml.writeTextElement(QStringLiteral("Checksum"), QStringLiteral("true"));
    for (const PackageInfo &info : packages)
        info.write(xml, QStringLiteral("PackageUpdate"));
    xml.writeEndElement();
    xml.writeEndDocument();
    return data;
}

bool readPackageSources(const QStringList &packagesDirectories, const QStringList &include, const QStringList &exclude,
                        QList<PackageSource> *sources, QString *error) {
    QStringList seen;
    for (const QString &directory : packagesDirectories) {
        const QDir dir(directory);
        if (!dir.exists()) {
            *error = QStringLiteral("No such packages directory: ") + directory;
            return false;
        }
        const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &entry : entries) {
            const QString packageXml = entry.absoluteFilePath() + QStringLiteral("/meta/package.xml");
            if (!QFileInfo::exists(packageXml)) {
                *error =
                    QStringLiteral("The package ") + entry.fileName() + QStringLiteral(" has no meta/package.xml.");
                return false;
            }
            PackageSource source;
            source.directory = entry.absoluteFilePath();
            if (!readPackageFile(packageXml, &source.info, error))
                return false;
            if (source.info.name().isEmpty())
                source.info.values.insert(QStringLiteral("Name"), entry.fileName());
            const QString name = source.info.name();
            if ((!include.isEmpty() && !include.contains(name)) || exclude.contains(name))
                continue;
            if (name.contains(QLatin1Char('-'))) {
                *error = QStringLiteral("The package name ") + name +
                         QStringLiteral(" has a dash, which separates a name from a version.");
                return false;
            }
            if (seen.contains(name)) {
                *error = QStringLiteral("The package ") + name + QStringLiteral(" is there twice.");
                return false;
            }
            seen.append(name);
            for (const PackageInfo::License &license : std::as_const(source.info.licenses)) {
                if (!QFileInfo::exists(source.directory + QStringLiteral("/meta/") + license.file)) {
                    *error = QStringLiteral("The package ") + name +
                             QStringLiteral(" names a license file that is not in meta/: ") + license.file;
                    return false;
                }
            }
            const QString script = source.info.values.value(QStringLiteral("Script"));
            if (!script.isEmpty() && !QFileInfo::exists(source.directory + QStringLiteral("/meta/") + script)) {
                *error = QStringLiteral("The package ") + name +
                         QStringLiteral(" names a script that is not in meta/: ") + script;
                return false;
            }
            sources->append(source);
        }
    }
    for (const QString &name : include) {
        if (!seen.contains(name)) {
            *error = QStringLiteral("No such package: ") + name;
            return false;
        }
    }
    if (sources->isEmpty()) {
        *error = QStringLiteral("There are no packages.");
        return false;
    }
    return true;
}

bool createPackageArchives(PackageSource *source, Archive::Format format, int level, const QString &outputDirectory,
                           QString *error) {
    const QString name = source->info.name();
    const QString version = source->info.version();
    const QString out = outputDirectory + QLatin1Char('/') + name;
    if (!QDir().mkpath(out)) {
        *error = QStringLiteral("Cannot create the directory ") + out;
        return false;
    }
    source->info.archives.clear();
    qint64 uncompressed = 0;
    qint64 compressed = 0;
    const QDir data(source->directory + QStringLiteral("/data"));
    const QFileInfoList entries =
        data.exists()
            ? data.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name)
            : QFileInfoList();
    QStringList loose;
    const auto add = [&](const QString &archiveName, const QStringList &inputs) {
        const QString path = out + QLatin1Char('/') + version + archiveName;
        if (!Archive::create(path, inputs, format, level, error))
            return false;
        source->info.archives.append(archiveName);
        compressed += QFileInfo(path).size();
        return true;
    };
    for (const QFileInfo &entry : entries) {
        uncompressed += sizeOfTree(entry);
        if (entry.isDir() && !entry.isSymLink()) {
            if (!add(entry.fileName() + QLatin1Char('.') + Archive::suffix(format), {entry.absoluteFilePath()}))
                return false;
        } else if (entry.isFile() && Archive::formatFromFileName(entry.fileName()) != Archive::Unknown) {
            const Archive::Format given = Archive::formatFromFileName(entry.fileName());
            if (!Archive::isSupported(given)) {
                *error = entry.absoluteFilePath() + QStringLiteral(": archives of this format are not supported.");
                return false;
            }
            const QString path = out + QLatin1Char('/') + version + entry.fileName();
            QFile::remove(path);
            if (!QFile::copy(entry.absoluteFilePath(), path)) {
                *error = QStringLiteral("Cannot copy ") + entry.absoluteFilePath();
                return false;
            }
            source->info.archives.append(entry.fileName());
            compressed += entry.size();
        } else {
            loose.append(entry.absoluteFilePath());
        }
    }
    if (!loose.isEmpty() && !add(QStringLiteral("content.") + Archive::suffix(format), loose))
        return false;
    source->info.values.insert(QStringLiteral("UncompressedSize"), QString::number(uncompressed));
    source->info.values.insert(QStringLiteral("CompressedSize"), QString::number(compressed));
    return true;
}

QStringList metaFiles(const PackageSource &source) {
    QStringList files;
    collectFiles(QDir(source.directory + QStringLiteral("/meta")), QString(), &files);
    return files;
}

} // namespace QInstaller
