// MIT License - see LICENSE
#include <QtQuick/qquickview.h>

#include "../qml/qqmlengine_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qpointer.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>

class QQuickViewPrivate {
public:
    explicit QQuickViewPrivate(QQuickView *view) : q(view) {}

    void clear();
    void load(QQmlComponent *loaded);
    void updateSize();

    QQuickView *q;
    QPointer<QQmlEngine> engine;
    bool ownsEngine = false;
    QQmlComponent *component = nullptr;
    QPointer<QObject> root;
    QUrl source;
    QVariantMap initialProperties;
    QList<QQmlError> errors;
    QQuickView::ResizeMode mode = QQuickView::SizeViewToRootObject;
    QSize initialSize;
    bool resizing = false;
};

void QQuickViewPrivate::clear() {
    QtQmlPrivate::endObjects(root.data());
    delete root.data();
    root = nullptr;
    delete component;
    component = nullptr;
    errors.clear();
}

void QQuickViewPrivate::load(QQmlComponent *loaded) {
    component = loaded;
    if (component->isError()) {
        errors = component->errors();
        for (const QQmlError &error : std::as_const(errors))
            qWarning().noquote() << error.toString();
        emit q->statusChanged(QQuickView::Error);
        return;
    }
    QObject *object =
        initialProperties.isEmpty() ? component->create() : component->createWithInitialProperties(initialProperties);
    if (!object) {
        errors = component->errors();
        for (const QQmlError &error : std::as_const(errors))
            qWarning().noquote() << error.toString();
        emit q->statusChanged(QQuickView::Error);
        return;
    }
    root = object;
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        item->setParentItem(q->contentItem());
        initialSize = QSize(qRound(item->width()), qRound(item->height()));
        QObject::connect(item, &QQuickItem::widthChanged, q, [this]() { updateSize(); });
        QObject::connect(item, &QQuickItem::heightChanged, q, [this]() { updateSize(); });
        // A window that has no size yet starts at that of the item, in either mode.
        if (q->size().isEmpty() && !initialSize.isEmpty())
            q->resize(initialSize);
        updateSize();
    } else {
        qWarning("QQuickView: the root object is not an Item; use QQmlApplicationEngine for a Window");
    }
    emit q->statusChanged(QQuickView::Ready);
}

void QQuickViewPrivate::updateSize() {
    auto *item = qobject_cast<QQuickItem *>(root.data());
    if (!item || resizing)
        return;
    resizing = true;
    if (mode == QQuickView::SizeViewToRootObject) {
        const QSize size(qRound(item->width()), qRound(item->height()));
        if (size.isValid() && !size.isEmpty() && size != q->size())
            q->resize(size);
    } else {
        item->setSize(QSizeF(q->size()));
    }
    resizing = false;
}

/*!
    \class QQuickView
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QQuickView class is a window that shows a QML file whose root is an Item.

    \code
    QGuiApplication app(argc, argv);
    QQuickView view(QUrl::fromLocalFile("main.qml"));
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.show();
    return app.exec();
    \endcode

    The view makes its own QQmlEngine unless one is given. A QML file whose root is a \c Window is not
    shown by the view; load it with QQmlApplicationEngine instead.

    \differences
    The view draws with the QPainter scene graph renderer described under QSGNode, on every platform.
    \enddifferences

    \sa QQuickWindow, QQmlApplicationEngine
*/

/*!
    \enum QQuickView::ResizeMode

    Whether the view follows the size of the root item, or the root item the size of the view.

    \value SizeViewToRootObject The view takes the size of the root item; the default.
    \value SizeRootObjectToView The root item takes the size of the view. A view without a size starts at that
    of the root item.
*/

/*!
    \enum QQuickView::Status

    How loading the source went.

    \value Null No source is set.
    \value Ready The source is loaded and shown.
    \value Loading The source is being loaded.
    \value Error The source could not be loaded; errors() says why.
*/

/*!
    Constructs a view with no source, with the window \a parent.
*/
QQuickView::QQuickView(QWindow *parent) : QQuickWindow(parent), v(std::make_unique<QQuickViewPrivate>(this)) {
    v->engine = new QQmlEngine(this);
    v->ownsEngine = true;
}

/*!
    Constructs a view that loads QML with \a engine, with the window \a parent.
*/
QQuickView::QQuickView(QQmlEngine *engine, QWindow *parent)
    : QQuickWindow(parent), v(std::make_unique<QQuickViewPrivate>(this)) {
    v->engine = engine;
}

/*!
    Constructs a view that shows \a source, with the window \a parent.
*/
QQuickView::QQuickView(const QUrl &source, QWindow *parent) : QQuickView(parent) { setSource(source); }

/*!
    Destroys the view and its root item.
*/
QQuickView::~QQuickView() { v->clear(); }

/*!
    Returns the URL of the QML file shown.
*/
QUrl QQuickView::source() const { return v->source; }

/*!
    Returns the engine the view loads QML with.
*/
QQmlEngine *QQuickView::engine() const { return v->engine; }

/*!
    Returns the root context of the engine.
*/
QQmlContext *QQuickView::rootContext() const { return v->engine ? v->engine->rootContext() : nullptr; }

/*!
    Returns the root item, or \c nullptr.
*/
QQuickItem *QQuickView::rootObject() const { return qobject_cast<QQuickItem *>(v->root.data()); }

/*!
    Returns how the view and the root item follow each other's size.
*/
QQuickView::ResizeMode QQuickView::resizeMode() const { return v->mode; }

/*!
    Sets how the view and the root item follow each other's size to \a mode.
*/
void QQuickView::setResizeMode(ResizeMode mode) {
    if (v->mode == mode)
        return;
    v->mode = mode;
    v->updateSize();
}

/*!
    Returns how loading the source went.
*/
QQuickView::Status QQuickView::status() const {
    if (!v->component)
        return Null;
    if (!v->errors.isEmpty())
        return Error;
    if (v->component->isLoading())
        return Loading;
    return v->root ? Ready : Error;
}

/*!
    Returns the errors of loading the source.
*/
QList<QQmlError> QQuickView::errors() const { return v->errors; }

/*!
    Returns the size of the root item, or an invalid size.
*/
QSize QQuickView::sizeHint() const {
    if (QQuickItem *item = rootObject())
        return {qRound(item->width()), qRound(item->height())};
    return {};
}

/*!
    Returns the size the root item had when it was made.
*/
QSize QQuickView::initialSize() const { return v->initialSize; }

/*!
    Shows the QML file at \a url, replacing the root item.
*/
void QQuickView::setSource(const QUrl &url) {
    v->clear();
    v->source = url;
    if (url.isEmpty() || !v->engine) {
        emit statusChanged(Null);
        return;
    }
    v->load(new QQmlComponent(v->engine, url, QQmlComponent::PreferSynchronous, this));
}

/*!
    Sets the properties the root item is made with by setSource() to \a initialProperties.
*/
void QQuickView::setInitialProperties(const QVariantMap &initialProperties) {
    v->initialProperties = initialProperties;
}

/*!
    Shows the QML type \a typeName of the module \a uri, replacing the root item.
*/
void QQuickView::loadFromModule(const QString &uri, const QString &typeName) {
    v->clear();
    v->source = QUrl();
    if (!v->engine)
        return;
    auto *component = new QQmlComponent(v->engine, this);
    component->loadFromModule(uri, typeName);
    v->load(component);
}

/*!
    \reimp
*/
void QQuickView::resizeEvent(QResizeEvent *event) {
    QQuickWindow::resizeEvent(event);
    if (v->mode == SizeRootObjectToView)
        v->updateSize();
}

#include "moc_qquickview.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc

#include "qqmlengine_p.h"
