// MIT License - see LICENSE
//
// content: URIs for QFile: ContentResolver.openFileDescriptor() gives a ParcelFileDescriptor, whose descriptor QFile
// reads and writes as it does that of a file.
#include "qcontent_android_p.h"

#include <QtCore/qcoreapplication_platform.h>
#include <QtCore/qjnienvironment.h>
#include <QtCore/qjniobject.h>

namespace {

// The mode of openFileDescriptor(): "r", "w", "wt", "wa", "rw" or "rwt".
QString modeOf(QIODevice::OpenMode mode) {
    const bool read = mode.testFlag(QIODevice::ReadOnly);
    const bool write = mode.testFlag(QIODevice::WriteOnly);
    if (!write)
        return QStringLiteral("r");
    if (mode.testFlag(QIODevice::Append))
        return read ? QStringLiteral("rw") : QStringLiteral("wa");
    // QFile empties a file opened only for writing, as "wt" does; "w" alone need not.
    if (!read || mode.testFlag(QIODevice::Truncate))
        return read ? QStringLiteral("rwt") : QStringLiteral("wt");
    return QStringLiteral("rw");
}

} // namespace

int QtAndroidPrivate::openContentUri(const QString &uri, QIODevice::OpenMode mode, QString *error) {
    const QJniObject context(QNativeInterface::QAndroidApplication::context());
    if (!context.isValid()) {
        *error = QStringLiteral("No Android context");
        return -1;
    }
    QJniEnvironment env;
    const QJniObject javaUri = QJniObject::callStaticObjectMethod(
        "android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;", QJniObject::fromString(uri).object());
    const QJniObject resolver = context.callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;");
    if (env.checkAndClearExceptions() || !javaUri.isValid() || !resolver.isValid()) {
        *error = QStringLiteral("Invalid content URI");
        return -1;
    }
    const QJniObject descriptor =
        resolver.callObjectMethod("openFileDescriptor",
                                  "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;",
                                  javaUri.object(), QJniObject::fromString(modeOf(mode)).object());
    // FileNotFoundException, or SecurityException when the application was not granted the document.
    if (env.checkAndClearExceptions() || !descriptor.isValid()) {
        *error = QStringLiteral("Cannot open the content URI");
        return -1;
    }
    // The descriptor is ours from here: QFile closes it.
    const int fd = descriptor.callMethod<jint>("detachFd", "()I");
    if (env.checkAndClearExceptions() || fd < 0) {
        *error = QStringLiteral("Cannot open the content URI");
        return -1;
    }
    return fd;
}
