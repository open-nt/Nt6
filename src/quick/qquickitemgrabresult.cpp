// MIT License - see LICENSE
#include "qquickitemgrabresult_p.h"

#include "qquickitem_p.h"
#include "qquickitemlayer_p.h"
#include "qquickwindow_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qhash.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtQml/qjsengine.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickitemgrabresult.h>
#include <QtQuick/qquickwindow.h>

#include <cmath>

namespace {

// The live grab results by their URLs, for the Image items that show them; Image may read them on any thread.
QMutex g_grabbedMutex;
QHash<QString, QQuickItemGrabResult *> &grabbed() {
    static QHash<QString, QQuickItemGrabResult *> results;
    return results;
}
quint64 g_grabCount = 0;

} // namespace

namespace QtQuickPrivate {

QImage grabbedImage(const QUrl &url) {
    QMutexLocker lock(&g_grabbedMutex);
    QQuickItemGrabResult *result = grabbed().value(url.toString());
    return result ? result->image() : QImage();
}

// Makes grab results, which have a private constructor, and fills them in.
class ItemGrabber {
public:
    static QQuickItemGrabResult *make() { return new QQuickItemGrabResult; }

    // The size in pixels of the picture of `item`, or an invalid size, with a warning, when it cannot be grabbed.
    static QSize pixelSize(const QQuickItem *item, const QSize &targetSize) {
        if (item->width() <= 0 || item->height() <= 0) {
            qWarning("grabToImage: the item has an invalid size");
            return QSize();
        }
        if (targetSize.isEmpty() && targetSize != QSize())
            qWarning("grabToImage: the target size is empty; grabbing at the size of the item");
        if (!targetSize.isEmpty())
            return targetSize;
        return QSize(static_cast<int>(std::ceil(item->width())), static_cast<int>(std::ceil(item->height())));
    }

    // Paints `item` and its children into `result`, at `size` pixels, gives it its URL and emits ready(). An item that
    // is gone by now leaves the image null.
    static void finish(QQuickItemGrabResult *result, QQuickItem *item, const QSize &size) {
        if (item) {
            if (QQuickWindow *window = item->window())
                QQuickWindowPrivate::get(window)->polishItems();
            const QImage image = renderItemImage(item, QSizeF(size), 1.0);
            QMutexLocker lock(&g_grabbedMutex);
            result->m_image = image;
            result->m_url = QUrl(QStringLiteral("itemgrabber:#%1").arg(++g_grabCount));
            grabbed().insert(result->m_url.toString(), result);
        }
        emit result->ready();
    }
};

} // namespace QtQuickPrivate

using QtQuickPrivate::ItemGrabber;

/*!
    \class QQuickItemGrabResult
    \inmodule NtQuick
    \since 5.4
    \brief The QQuickItemGrabResult class holds the picture of an item that QQuickItem::grabToImage() took.

    The grab happens when control returns to the event loop: wait for ready() before reading image() or url().

    \code
    QSharedPointer<QQuickItemGrabResult> result = item->grabToImage(QSize(64, 64));
    QObject::connect(result.data(), &QQuickItemGrabResult::ready, [result] {
        result->saveToFile(QStringLiteral("thumbnail.png"));
    });
    \endcode

    In QML the result is handed to the function given to \c{grabToImage()}, and its \c url can be the source of an
    Image for as long as the result lives:

    \code
    source.grabToImage(function(result) { preview.source = result.url })
    \endcode

    \differences
    The item is painted in software into the image, whichever way its window draws, so an item that is in no window
    can be grabbed as well. The URL is set when ready() is emitted, not when the result is made. \c saveToFile()
    with a QUrl saves only to local files.
    \enddifferences

    \sa QQuickItem::grabToImage()
*/

QQuickItemGrabResult::QQuickItemGrabResult(QObject *parent) : QObject(parent) {}

/*!
    Destroys the result. Its url() no longer shows the picture.
*/
QQuickItemGrabResult::~QQuickItemGrabResult() {
    if (m_url.isEmpty())
        return;
    QMutexLocker lock(&g_grabbedMutex);
    grabbed().remove(m_url.toString());
}

/*!
    Returns the picture of the item, a null image until ready() has been emitted.
*/
QImage QQuickItemGrabResult::image() const { return m_image; }

/*!
    Returns a URL of the form \c{itemgrabber:#<n>} that an Image can show while the result lives, or an empty URL
    until ready() has been emitted.
*/
QUrl QQuickItemGrabResult::url() const { return m_url; }

/*!
    Saves the picture to the file \a fileName, in the format its suffix names. Returns \c true on success.
*/
bool QQuickItemGrabResult::saveToFile(const QString &fileName) const {
    if (m_image.isNull())
        return false;
    return m_image.save(fileName);
}

/*!
    \overload
    \since 6.2

    Saves the picture to the local file that \a fileName names. Returns \c false, with a warning, for a URL that is
    not a local file.
*/
bool QQuickItemGrabResult::saveToFile(const QUrl &fileName) const {
    if (!fileName.isLocalFile()) {
        qWarning().noquote() << "QQuickItemGrabResult::saveToFile: only local files are supported:"
                             << fileName.toString();
        return false;
    }
    return saveToFile(fileName.toLocalFile());
}

/*!
    \since 5.4

    Grabs the item and its children into an image, at \a targetSize pixels or, if \a targetSize is not valid, at the
    size of the item. The result is filled in when control returns to the event loop, and emits
    QQuickItemGrabResult::ready() then. Returns a null pointer, with a warning, when the item has no size.

    \code
    const QSharedPointer<QQuickItemGrabResult> result = item->grabToImage();
    connect(result.data(), &QQuickItemGrabResult::ready, this, [result] { show(result->image()); });
    \endcode

    The item is painted whatever its own visibility, opacity and position; its children only when they are visible.
    It may be in no window. If the item is destroyed before the grab, ready() is emitted with a null image.

    \sa QQuickWindow::grabWindow()
*/
QSharedPointer<QQuickItemGrabResult> QQuickItem::grabToImage(const QSize &targetSize) {
    const QSize size = ItemGrabber::pixelSize(this, targetSize);
    if (!size.isValid())
        return {};
    QSharedPointer<QQuickItemGrabResult> result(ItemGrabber::make());
    QQuickItemGrabResult *raw = result.data();
    const QPointer<QQuickItem> item(this);
    QTimer::singleShot(0, raw, [raw, item, size] { ItemGrabber::finish(raw, item, size); });
    return result;
}

/*!
    \since 5.4

    Grabs the item into an image, as the other grabToImage() does, and calls \a callback with the
    QQuickItemGrabResult once it is ready: this is the form that QML calls, with \a targetSize given with
    \c{Qt.size()}. Returns \c false, with a warning, when the item has no size or no QML engine, or \a callback is not
    a function. The engine owns the result.

    \code
    Rectangle {
        id: badge
        width: 32; height: 32; color: "red"
        Component.onCompleted: badge.grabToImage(function(result) { result.saveToFile("badge.png") }, Qt.size(16, 16))
    }
    \endcode
*/
bool QQuickItem::grabToImage(const QJSValue &callback, const QSize &targetSize) {
    QQmlEngine *engine = qmlEngine(this);
    if (!engine) {
        qWarning("grabToImage: the item has no QML engine");
        return false;
    }
    if (!callback.isCallable()) {
        qWarning("grabToImage: the first argument must be a function");
        return false;
    }
    const QSize size = ItemGrabber::pixelSize(this, targetSize);
    if (!size.isValid())
        return false;
    QQuickItemGrabResult *result = ItemGrabber::make();
    const QPointer<QQuickItem> item(this);
    const QPointer<QQmlEngine> guard(engine);
    QTimer::singleShot(0, result, [result, item, guard, size, callback]() mutable {
        if (!item || !guard) {
            result->deleteLater();
            return;
        }
        ItemGrabber::finish(result, item, size);
        QJSEngine::setObjectOwnership(result, QJSEngine::JavaScriptOwnership);
        const QJSValue value = callback.call({guard->newQObject(result)});
        if (value.isError())
            qWarning().noquote() << "grabToImage:" << value.toString();
    });
    return true;
}

#include "moc_qquickitemgrabresult.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
