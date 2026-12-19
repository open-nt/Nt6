// MIT License - see LICENSE
#pragma once

#include <QtCore/qurl.h>
#include <QtQml/qqmlerror.h>
#include <QtQuick/qquickwindow.h>

class QQmlEngine;
class QQmlContext;
class QQmlComponent;
class QQuickViewPrivate;

class QQuickView : public QQuickWindow {
    Q_OBJECT
    Q_PROPERTY(ResizeMode resizeMode READ resizeMode WRITE setResizeMode)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QUrl source READ source WRITE setSource DESIGNABLE true)

public:
    enum ResizeMode { SizeViewToRootObject, SizeRootObjectToView };
    Q_ENUM(ResizeMode)
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)

    explicit QQuickView(QWindow *parent = nullptr);
    QQuickView(QQmlEngine *engine, QWindow *parent);
    explicit QQuickView(const QUrl &source, QWindow *parent = nullptr);
    ~QQuickView() override;

    QUrl source() const;
    QQmlEngine *engine() const;
    QQmlContext *rootContext() const;
    QQuickItem *rootObject() const;

    ResizeMode resizeMode() const;
    void setResizeMode(ResizeMode mode);

    Status status() const;
    QList<QQmlError> errors() const;

    QSize sizeHint() const;
    QSize initialSize() const;

public slots:
    void setSource(const QUrl &url);
    void setInitialProperties(const QVariantMap &initialProperties);
    void loadFromModule(const QString &uri, const QString &typeName);

signals:
    /*!
        This signal is emitted when the status of the view changes to \a status.
    */
    void statusChanged(QQuickView::Status status) { emitSignal(&QQuickView::statusChanged, status); }

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    friend class QQuickViewPrivate;
    std::unique_ptr<QQuickViewPrivate> v;
};
