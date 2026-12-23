// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtGui/qimage.h>

class QQuickItem;

namespace QtQuickPrivate {
class ItemGrabber;
}

class QQuickItemGrabResult : public QObject {
    Q_OBJECT
    Q_PROPERTY(QImage image READ image CONSTANT)
    Q_PROPERTY(QUrl url READ url CONSTANT)
public:
    ~QQuickItemGrabResult() override;

    QImage image() const;
    QUrl url() const;

    Q_INVOKABLE bool saveToFile(const QString &fileName) const;
    bool saveToFile(const QUrl &fileName) const;

signals:
    /*!
        This signal is emitted when the item has been grabbed: image() and url() hold the picture from then on.
    */
    void ready() { emitSignal(&QQuickItemGrabResult::ready); }

private:
    friend class QtQuickPrivate::ItemGrabber;
    explicit QQuickItemGrabResult(QObject *parent = nullptr);

    QImage m_image;
    QUrl m_url;
};
