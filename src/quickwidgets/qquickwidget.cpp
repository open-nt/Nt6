// MIT License - see LICENSE
#include "qquickwidget.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>

/*!
    \module NtQuickWidgets
    \title Nt Quick Widgets
    \brief The widget that shows a Qt Quick scene among other widgets.
    \cmaketarget Nt::QuickWidgets

    Nt Quick Widgets has one class, QQuickWidget, which shows a QML document in a widget, so that a Qt Quick
    user interface can sit in a layout, a splitter or a dock of a widgets application.

    \sa {Using Nt Quick}
*/

// The widget shows a QQuickView that is never shown itself: the view loads the document and keeps the scene,
// and each time it asks for a frame the widget paints the image the view renders. Events that reach the widget
// go on to the view, whose coordinates are the widget's.
class QQuickWidgetPrivate : public QObject {
public:
    QQuickWidgetPrivate(QQuickWidget *widget, QQuickView *quickView) : q(widget), view(quickView) {
        view->installEventFilter(this);
        QObject::connect(view, &QQuickView::statusChanged, widget, [this](QQuickView::Status status) {
            q->updateGeometry();
            followRoot();
            q->update();
            emit q->statusChanged(static_cast<QQuickWidget::Status>(status));
        });
        // With SizeViewToRootObject the view takes the size of the root item; the widget follows it.
        QObject::connect(view, &QWindow::widthChanged, widget, [this] { followRoot(); });
        QObject::connect(view, &QWindow::heightChanged, widget, [this] { followRoot(); });
    }

    bool eventFilter(QObject *watched, QEvent *event) override {
        if (watched == view && event->type() == QEvent::UpdateRequest)
            q->update();
        return false;
    }

    void followRoot() {
        if (view->resizeMode() == QQuickView::SizeViewToRootObject && view->size().isValid() &&
            !view->size().isEmpty() && view->size() != q->size())
            q->resize(view->size());
    }

    // Sends \a event to the view and tells the widget's event whether the scene took it.
    void forward(QEvent *event) {
        event->setAccepted(false);
        QCoreApplication::sendEvent(view, event);
    }

    QQuickWidget *q;
    QQuickView *view;
};

/*!
    \class QQuickWidget
    \inmodule QtQuickWidgets
    \brief The QQuickWidget class provides a widget for displaying a Qt Quick user interface.

    A QQuickWidget shows a QML document among other widgets, as QQuickView does in a window of its own:

    \code
    QQuickWidget *gauge = new QQuickWidget(QUrl(QStringLiteral("qrc:/Gauge.qml")), panel);
    gauge->setResizeMode(QQuickWidget::SizeRootObjectToView);
    layout->addWidget(gauge);
    \endcode

    The widget forwards mouse, wheel, key and focus events to the scene, and paints a frame each time the scene
    changes.

    \differences
    The scene is drawn in software into an image that the widget paints, also when the application uses OpenGL:
    there is no framebuffer object, no QSurfaceFormat or render target, and \c format() and \c setFormat() are
    missing. Touch, drag and drop and input method events do not reach the scene.
    \enddifferences

    \sa QQuickView, {Using Nt Quick}
*/

/*!
    Constructs a widget with the given \a parent and an engine of its own.
*/
QQuickWidget::QQuickWidget(QWidget *parent)
    : QWidget(parent), d(std::make_unique<QQuickWidgetPrivate>(this, new QQuickView)) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

/*!
    Constructs a widget with the given \a parent that makes its document with \a engine.
*/
QQuickWidget::QQuickWidget(QQmlEngine *engine, QWidget *parent)
    : QWidget(parent), d(std::make_unique<QQuickWidgetPrivate>(this, new QQuickView(engine, nullptr))) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

/*!
    Constructs a widget with the given \a parent that shows the document at \a source.
*/
QQuickWidget::QQuickWidget(const QUrl &source, QWidget *parent) : QQuickWidget(parent) { setSource(source); }

/*!
    Destroys the widget, its scene and, unless it was given one, its engine.
*/
QQuickWidget::~QQuickWidget() {
    QQuickView *view = d->view;
    d.reset();
    delete view;
}

/*!
    Returns the URL of the document.
*/
QUrl QQuickWidget::source() const { return d->view->source(); }

/*!
    Loads the document at \a url and shows its root item.
*/
void QQuickWidget::setSource(const QUrl &url) {
    if (size().isValid() && !size().isEmpty())
        d->view->resize(size());
    d->view->setSource(url);
}

/*!
    Sets \a initialProperties on the root object when the next document is made.
*/
void QQuickWidget::setInitialProperties(const QVariantMap &initialProperties) {
    d->view->setInitialProperties(initialProperties);
}

/*!
    Loads the type \a typeName of the module \a uri and shows it.
*/
void QQuickWidget::loadFromModule(const QString &uri, const QString &typeName) {
    d->view->loadFromModule(uri, typeName);
}

/*!
    Returns the engine that makes the document.
*/
QQmlEngine *QQuickWidget::engine() const { return d->view->engine(); }

/*!
    Returns the root context of the engine.
*/
QQmlContext *QQuickWidget::rootContext() const { return d->view->rootContext(); }

/*!
    Returns the root item of the document, or null.
*/
QQuickItem *QQuickWidget::rootObject() const { return d->view->rootObject(); }

/*!
    Returns how the widget and the root item size each other.
*/
QQuickWidget::ResizeMode QQuickWidget::resizeMode() const { return static_cast<ResizeMode>(d->view->resizeMode()); }

/*!
    Sets how the widget and the root item size each other to \a mode.
*/
void QQuickWidget::setResizeMode(ResizeMode mode) {
    d->view->setResizeMode(static_cast<QQuickView::ResizeMode>(mode));
    if (mode == SizeRootObjectToView && size().isValid() && !size().isEmpty())
        d->view->resize(size());
    d->followRoot();
}

/*!
    Returns the status of the document.
*/
QQuickWidget::Status QQuickWidget::status() const { return static_cast<Status>(d->view->status()); }

/*!
    Returns the errors of the last load.
*/
QList<QQmlError> QQuickWidget::errors() const { return d->view->errors(); }

/*!
    \reimp
*/
QSize QQuickWidget::sizeHint() const {
    const QSize initial = initialSize();
    return initial.isValid() && !initial.isEmpty() ? initial : QWidget::sizeHint();
}

/*!
    Returns the size of the root item when it was made.
*/
QSize QQuickWidget::initialSize() const { return d->view->initialSize(); }

/*!
    Sets the \a color the scene is drawn on.
*/
void QQuickWidget::setClearColor(const QColor &color) {
    d->view->setColor(color);
    update();
}

/*!
    Returns the window that holds the scene. It is never shown.
*/
QQuickWindow *QQuickWidget::quickWindow() const { return d->view; }

/*!
    Renders the scene and returns the image.
*/
QImage QQuickWidget::grabFramebuffer() const { return d->view->grabWindow(); }

/*!
    \reimp
*/
bool QQuickWidget::event(QEvent *event) {
    if (event->type() == QEvent::ShortcutOverride) {
        d->forward(event);
        if (event->isAccepted())
            return true;
    }
    return QWidget::event(event);
}

/*!
    \reimp
*/
void QQuickWidget::paintEvent(QPaintEvent *event) {
    (void)event;
    QPainter painter(this);
    painter.drawImage(QPointF(0, 0), d->view->grabWindow());
}

/*!
    \reimp
*/
void QQuickWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    if (d->view->size() != size())
        d->view->resize(size());
    update();
}

/*!
    \reimp
*/
void QQuickWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (d->view->size() != size() && !size().isEmpty())
        d->view->resize(size());
    update();
}

/*!
    \reimp
*/
void QQuickWidget::hideEvent(QHideEvent *event) { QWidget::hideEvent(event); }

/*!
    \reimp
*/
void QQuickWidget::mousePressEvent(QMouseEvent *event) { d->forward(event); }

/*!
    \reimp
*/
void QQuickWidget::mouseReleaseEvent(QMouseEvent *event) { d->forward(event); }

/*!
    \reimp
*/
void QQuickWidget::mouseDoubleClickEvent(QMouseEvent *event) { d->forward(event); }

/*!
    \reimp
*/
void QQuickWidget::mouseMoveEvent(QMouseEvent *event) { d->forward(event); }

/*!
    \reimp
*/
void QQuickWidget::wheelEvent(QWheelEvent *event) { d->forward(event); }

/*!
    \reimp
*/
void QQuickWidget::keyPressEvent(QKeyEvent *event) { d->forward(event); }

/*!
    \reimp
*/
void QQuickWidget::keyReleaseEvent(QKeyEvent *event) { d->forward(event); }

/*!
    \reimp
*/
void QQuickWidget::focusInEvent(QFocusEvent *event) {
    QWidget::focusInEvent(event);
    QFocusEvent in(QEvent::FocusIn, event->reason());
    QCoreApplication::sendEvent(d->view, &in);
}

/*!
    \reimp
*/
void QQuickWidget::focusOutEvent(QFocusEvent *event) {
    QWidget::focusOutEvent(event);
    QFocusEvent out(QEvent::FocusOut, event->reason());
    QCoreApplication::sendEvent(d->view, &out);
}

/*!
    \reimp
*/
void QQuickWidget::leaveEvent(QEvent *event) {
    QWidget::leaveEvent(event);
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(d->view, &leave);
}

#include "moc_qquickwidget.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
