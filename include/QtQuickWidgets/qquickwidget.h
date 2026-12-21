// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtQml/qqmlerror.h>
#include <QtQuick/qquickwindow.h>
#include <QtWidgets/qwidget.h>

#include <memory>

class QQmlEngine;
class QQmlContext;
class QQuickItem;
class QQuickWidgetPrivate;

class QQuickWidget : public QWidget {
    Q_OBJECT
    Q_PROPERTY(ResizeMode resizeMode READ resizeMode WRITE setResizeMode)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QUrl source READ source WRITE setSource DESIGNABLE true)

public:
    /*!
        \enum QQuickWidget::ResizeMode

        \value SizeViewToRootObject The widget takes the size of the root item of the document.
        \value SizeRootObjectToView The root item takes the size of the widget.
    */
    enum ResizeMode { SizeViewToRootObject, SizeRootObjectToView };
    Q_ENUM(ResizeMode)
    /*!
        \enum QQuickWidget::Status

        \value Null No document is set.
        \value Ready The document was loaded and its root object made.
        \value Loading The document is being loaded.
        \value Error The document could not be loaded or made; errors() says why.
    */
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)

    explicit QQuickWidget(QWidget *parent = nullptr);
    QQuickWidget(QQmlEngine *engine, QWidget *parent);
    explicit QQuickWidget(const QUrl &source, QWidget *parent = nullptr);
    ~QQuickWidget() override;

    QUrl source() const;
    QQmlEngine *engine() const;
    QQmlContext *rootContext() const;
    QQuickItem *rootObject() const;

    ResizeMode resizeMode() const;
    void setResizeMode(ResizeMode mode);

    Status status() const;
    QList<QQmlError> errors() const;

    QSize sizeHint() const override;
    QSize initialSize() const;

    void setClearColor(const QColor &color);
    QQuickWindow *quickWindow() const;
    QImage grabFramebuffer() const;

public slots:
    void setSource(const QUrl &url);
    void setInitialProperties(const QVariantMap &initialProperties);
    void loadFromModule(const QString &uri, const QString &typeName);

signals:
    /*!
        This signal is emitted when the status of the widget changes to \a status.
    */
    void statusChanged(QQuickWidget::Status status) { emitSignal(&QQuickWidget::statusChanged, status); }
    /*!
        This signal is emitted when the scene graph cannot draw, with the \a error and a \a message.
    */
    void sceneGraphError(QQuickWindow::SceneGraphError error, const QString &message) {
        emitSignal(&QQuickWidget::sceneGraphError, error, message);
    }

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    std::unique_ptr<QQuickWidgetPrivate> d;
};
