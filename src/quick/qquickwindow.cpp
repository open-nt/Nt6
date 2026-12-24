// MIT License - see LICENSE
#include "qaccessible_p.h"
#include "qquickaccessible_p.h"
#include "qquickwindow_p.h"

#include "qpa/qplatformintegration_p.h"
#include "qwindow_p.h"

#include "qquickitemlayer_p.h"
#include "qquickpointerhandler_p.h"
#include "qquickshapes_p.h"
#include "qquicktext_p.h"
#include "qsgpainternode_p.h"
#include "qsgrhirenderer_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qmath.h>
#include <QtGui/qbackingstore.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qinputmethod.h>
#include <QtGui/qoffscreensurface.h>
#include <QtGui/qopenglcontext.h>
#include <QtGui/qpainter.h>
#include <QtQuick/qquickitem.h>
#include <rhi/qrhi.h>
#include <rhi/qrhigles2.h>

#include <algorithm>
#include <cstdlib>

namespace {

// What the program asked for with setGraphicsApi() or setSceneGraphBackend(), if anything.
QSGRendererInterface::GraphicsApi requestedApi = QSGRendererInterface::Unknown;
QString requestedBackend;
QQuickWindow::TextRenderType textRendering = QQuickWindow::QtTextRendering;
bool defaultAlphaBuffer = false;

QSGRendererInterface::GraphicsApi chooseApi() {
    if (requestedApi == QSGRendererInterface::Software || requestedApi == QSGRendererInterface::OpenGL)
        return requestedApi;
    const QString backend = requestedBackend.isEmpty() ? qEnvironmentVariable("QT_QUICK_BACKEND") : requestedBackend;
    if (backend == QLatin1String("software"))
        return QSGRendererInterface::Software;
    const QString rhi = qEnvironmentVariable("QSG_RHI_BACKEND");
    if (rhi == QLatin1String("opengl") || rhi == QLatin1String("gl"))
        return QSGRendererInterface::OpenGL;
    const QString platform = QGuiApplication::platformName();
    // On Android the platform composes the frames of windows on the GPU (QAndroidCompositor).
    if (platform.startsWith(QLatin1String("eglfs")) || platform.startsWith(QLatin1String("wayland")) ||
        platform == QLatin1String("xcb") || platform == QLatin1String("android"))
        return QSGRendererInterface::OpenGL;
    return QSGRendererInterface::Software;
}

class WindowRendererInterface : public QSGRendererInterface {
public:
    explicit WindowRendererInterface(QQuickWindowPrivate *window) : m_window(window) {}
    GraphicsApi graphicsApi() const override { return m_window->activeApi(); }
    void *getResource(QQuickWindow *window, Resource resource) const override {
        (void)window;
        if (resource == PainterResource)
            return m_window->painter;
        if (resource == RhiResource)
            return m_window->rhi.get();
        if (resource == RhiSwapchainResource)
            return m_window->swapChain.get();
        if (resource == OpenGLContextResource && m_window->rhi) {
            const auto *handles = static_cast<const QRhiGles2NativeHandles *>(m_window->rhi->nativeHandles());
            return handles ? handles->context : nullptr;
        }
        return nullptr;
    }

private:
    QQuickWindowPrivate *m_window;
};

// The content item of a window: the root of its items, and the root focus scope.
class RootItem : public QQuickItem {
public:
    RootItem() { setFlag(ItemIsFocusScope); }
};

bool acceptsAnything(QQuickItem *) { return true; }
bool acceptsHover(QQuickItem *item) { return QQuickItemPrivate::get(item)->hoverEnabled; }
bool acceptsTouch(QQuickItem *item) { return QQuickItemPrivate::get(item)->acceptTouch; }

Qt::MouseButton pressedButton;
bool acceptsPressedButton(QQuickItem *item) { return (item->acceptedMouseButtons() & pressedButton) != 0; }
// A press goes to the items that take its button and to those with pointer handlers.
bool acceptsPressOrHandlers(QQuickItem *item) {
    return acceptsPressedButton(item) || QtQuickPrivate::hasPointerHandlers(item);
}

bool containsPoint(QQuickItem *item, const QPointF &scenePos) { return item->contains(item->mapFromScene(scenePos)); }

void collectItemsAt(QQuickItem *item, const QPointF &scenePos, bool (*accepts)(QQuickItem *), bool handlerMargins,
                    QList<QQuickItem *> *out) {
    QQuickItemPrivate *d = QQuickItemPrivate::get(item);
    if (!d->effectiveVisible)
        return;
    const QPointF local = item->mapFromScene(scenePos);
    if (item->clip() && !item->clipRect().contains(local))
        return;
    const QList<QQuickItem *> children = d->paintOrderChildItems();
    for (auto it = children.crbegin(); it != children.crend(); ++it)
        if (QQuickItemPrivate::get(*it)->z >= 0)
            collectItemsAt(*it, scenePos, accepts, handlerMargins, out);
    if (d->effectiveEnable && accepts(item) &&
        (item->contains(local) || (handlerMargins && QtQuickPrivate::handlerMarginContains(item, local))))
        out->append(item);
    for (auto it = children.crbegin(); it != children.crend(); ++it)
        if (QQuickItemPrivate::get(*it)->z < 0)
            collectItemsAt(*it, scenePos, accepts, handlerMargins, out);
}

} // namespace

QQuickWindowPrivate::QQuickWindowPrivate(QQuickWindow *window)
    : q(window), rootNode(std::make_unique<QSGRootNode>()),
      rendererInterface(std::make_unique<WindowRendererInterface>(this)), api(chooseApi()) {}

QQuickWindowPrivate::~QQuickWindowPrivate() { releaseRhi(); }

void QQuickWindowPrivate::polishItems() {
    for (int round = 0; round < 100 && !itemsToPolish.isEmpty(); ++round) {
        const QList<QPointer<QQuickItem>> items = std::exchange(itemsToPolish, {});
        for (const QPointer<QQuickItem> &item : items)
            if (item && QQuickItemPrivate::get(item)->window == q)
                item->ensurePolished();
    }
}

void QQuickWindowPrivate::syncSceneGraph() {
    emit q->beforeSynchronizing();
    rootNode->removeAllChildNodes();
    if (contentItem)
        if (QSGNode *node = syncItem(contentItem))
            rootNode->appendChildNode(node);
    synced = true;
    emit q->afterSynchronizing();
}

namespace {

// Where an item draws itself, in its coordinates: its rectangle, and more for the items that draw past it, as text that
// does not fit (however it is aligned) and a shape, whose paths may go anywhere.
QRectF ownPaintBounds(const QQuickItem *item) {
    QRectF bounds = item->boundingRect();
    if (const auto *text = dynamic_cast<const QQuickText *>(item)) {
        const qreal w = text->contentWidth(), h = text->contentHeight();
        bounds.adjust(-w, -h, w, h);
    } else if (const auto *shape = dynamic_cast<const QQuickShape *>(item)) {
        bounds |= shape->shapeBoundingRect();
    }
    return bounds;
}

} // namespace

QSGNode *QQuickWindowPrivate::syncItem(QQuickItem *item) {
    QQuickItemPrivate *d = QQuickItemPrivate::get(item);
    if (!d->effectiveVisible || d->opacity <= 0)
        return nullptr;
    if (!d->itemNode) {
        d->itemNode = new QtQuickPrivate::ItemNode;
        d->itemNode->setFlag(QSGNode::OwnedByParent, false);
    }
    auto *itemNode = static_cast<QtQuickPrivate::ItemNode *>(d->itemNode);
    // Where the subtree draws, in the item's coordinates: the item, its children, or the clip if it has one.
    itemNode->bounded = false;
    itemNode->bounds = ownPaintBounds(item);
    bool bounded = true;
    const auto addChild = [&](QQuickItem *child, QSGNode *node) {
        const auto *childNode = static_cast<const QtQuickPrivate::ItemNode *>(node);
        if (!childNode->bounded)
            bounded = false;
        else
            itemNode->bounds |= QQuickItemPrivate::get(child)->itemToParentTransform().mapRect(childNode->bounds);
    };
    d->itemNode->setMatrix(QMatrix4x4(d->itemToParentTransform()));
    d->itemNode->removeAllChildNodes();
    QSGNode *container = d->itemNode;

    if (d->opacity < 1) {
        if (!d->opacityNode) {
            d->opacityNode = new QSGOpacityNode;
            d->opacityNode->setFlag(QSGNode::OwnedByParent, false);
        }
        d->opacityNode->removeAllChildNodes();
        d->opacityNode->setOpacity(d->opacity);
        container->appendChildNode(d->opacityNode);
        container = d->opacityNode;
    } else if (d->opacityNode) {
        d->opacityNode->removeAllChildNodes();
        delete d->opacityNode;
        d->opacityNode = nullptr;
    }

    if (d->clip) {
        if (!d->clipNode) {
            d->clipNode = new QSGClipNode;
            d->clipNode->setFlag(QSGNode::OwnedByParent, false);
            d->clipNode->setIsRectangular(true);
        }
        d->clipNode->removeAllChildNodes();
        d->clipNode->setClipRect(item->clipRect());
        container->appendChildNode(d->clipNode);
        container = d->clipNode;
    } else if (d->clipNode) {
        d->clipNode->removeAllChildNodes();
        delete d->clipNode;
        d->clipNode = nullptr;
    }

    if (d->layer && d->layer->enabled()) {
        // A layer: the item and its children as one image, drawn as it is or through the effect.
        if (QQuickItem *effect = d->layer->effectItem()) {
            effect->setSize(item->size());
            if (QSGNode *node = syncItem(effect))
                container->appendChildNode(node);
        } else {
            if (!d->layerNode) {
                d->layerNode = new QtQuickPrivate::FunctionNode([item](QPainter *target) {
                    QQuickItemLayer *layer = QQuickItemPrivate::get(item)->layer;
                    const QRectF area = layer && !layer->sourceRect().isEmpty()
                                            ? layer->sourceRect()
                                            : QRectF(0, 0, item->width(), item->height());
                    if (area.isEmpty())
                        return;
                    const qreal scale = QtQuickPrivate::deviceScale(target);
                    QImage image(std::max(1, qCeil(area.width() * scale)), std::max(1, qCeil(area.height() * scale)),
                                 QImage::Format_ARGB32_Premultiplied);
                    image.fill(Qt::transparent);
                    {
                        QPainter p(&image);
                        p.setRenderHint(QPainter::Antialiasing, true);
                        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
                        p.scale(scale, scale);
                        p.translate(-area.topLeft());
                        QtQuickPrivate::paintItemTree(&p, item, true);
                    }
                    target->drawImage(area, image);
                });
                d->layerNode->setFlag(QSGNode::OwnedByParent, false);
            }
            container->appendChildNode(d->layerNode);
        }
        return d->itemNode;
    }

    const QList<QQuickItem *> children = d->paintOrderChildItems();
    qsizetype i = 0;
    for (; i < children.size() && QQuickItemPrivate::get(children[i])->z < 0; ++i)
        if (QSGNode *node = syncItem(children[i])) {
            container->appendChildNode(node);
            addChild(children[i], node);
        }

    if (QSGNode *paintNode = d->ensurePaintNode(d->itemNode))
        container->appendChildNode(paintNode);

    for (; i < children.size(); ++i)
        if (QSGNode *node = syncItem(children[i])) {
            container->appendChildNode(node);
            addChild(children[i], node);
        }
    // Nothing is drawn outside the clip, whatever the children do.
    if (d->clip) {
        itemNode->bounds = item->clipRect();
        bounded = true;
    }
    itemNode->bounded = bounded;
    return d->itemNode;
}

void QQuickWindowPrivate::paintScene(QPainter *p, const QSize &size, bool background) {
    painter = p;
    if (background) {
        p->save();
        p->setCompositionMode(QPainter::CompositionMode_Source);
        p->fillRect(QRectF(QPointF(0, 0), QSizeF(size)), color);
        p->restore();
    }
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    QtQuickPrivate::renderTree(p, rootNode.get());
    painter = nullptr;
}

void QQuickWindowPrivate::renderFrame() {
    if (inFrame)
        return;
    inFrame = true;
    updatePending = false;
    polishItems();
    emit q->afterAnimating();
    if (!sceneGraphInitialized) {
        sceneGraphInitialized = true;
        emit q->sceneGraphInitialized();
    }
    syncSceneGraph();
    updatePending = false;
    if (q->isExposed() && q->width() > 0 && q->height() > 0) {
        emit q->beforeRendering();
        bool rendered = false;
        if (activeApi() == QSGRendererInterface::OpenGL)
            rendered = renderRhi();
        if (!rendered)
            renderSoftware();
        emit q->afterRendering();
        emit q->frameSwapped();
    }
    emit q->afterFrameEnd();
    inFrame = false;
    if (updatePending)
        q->requestUpdate();
}

bool QQuickWindowPrivate::ensureRhi() {
    if (rhiFailed)
        return false;
    if (rhi)
        return true;
    // OpenGL ES 3.0, or desktop OpenGL 3.3 where there is no OpenGL ES, as the OpenGLES2 backend needs.
    QSurfaceFormat requested = q->requestedFormat();
    if (QQuickWindow::hasDefaultAlphaBuffer())
        requested.setAlphaBufferSize(8);
    QSurfaceFormat es = requested;
    es.setRenderableType(QSurfaceFormat::OpenGLES);
    if (es.majorVersion() < 3)
        es.setVersion(3, 0);
    QSurfaceFormat core = requested;
    core.setRenderableType(QSurfaceFormat::OpenGL);
    core.setProfile(QSurfaceFormat::CoreProfile);
    if (core.majorVersion() * 10 + core.minorVersion() < 33)
        core.setVersion(3, 3);
    const bool wantsDesktop = requested.renderableType() == QSurfaceFormat::OpenGL;
    for (const QSurfaceFormat &format :
         wantsDesktop ? QList<QSurfaceFormat>{core, es} : QList<QSurfaceFormat>{es, core}) {
        std::unique_ptr<QOffscreenSurface> surface(QRhiGles2InitParams::newFallbackSurface(format));
        QRhiGles2InitParams params;
        params.format = format;
        params.fallbackSurface = surface.get();
        params.window = q;
        std::unique_ptr<QRhi> made(QRhi::create(QRhi::OpenGLES2, &params));
        if (made) {
            fallbackSurface = std::move(surface);
            rhi = std::move(made);
            break;
        }
    }
    if (!rhi) {
        rhiFailed = true;
        emit q->sceneGraphError(QQuickWindow::ContextNotAvailable,
                                QStringLiteral("No OpenGL context could be made for QRhi; drawing in software"));
        return false;
    }
    rhiRenderer = std::make_unique<QtQuickPrivate::RhiRenderer>(rhi.get());
    rhiRenderer->setPainterSlot(&painter);
    return true;
}

bool QQuickWindowPrivate::renderRhi() {
    if (!ensureRhi())
        return false;
    if (!swapChain) {
        q->create();
        swapChain.reset(rhi->newSwapChain());
        swapChain->setWindow(q);
        if (QQuickWindow::hasDefaultAlphaBuffer())
            swapChain->setFlags(QRhiSwapChain::SurfaceHasPreMulAlpha);
        swapChainPass.reset(swapChain->newCompatibleRenderPassDescriptor());
        swapChain->setRenderPassDescriptor(swapChainPass.get());
        swapChainBuilt = false;
    }
    if (!swapChainBuilt || swapChain->currentPixelSize() != swapChain->surfacePixelSize()) {
        if (!swapChain->createOrResize()) {
            rhiFailed = true;
            releaseRhi();
            emit q->sceneGraphError(QQuickWindow::ContextNotAvailable,
                                    QStringLiteral("The swap chain could not be made; drawing in software"));
            return false;
        }
        swapChainBuilt = true;
    }
    QRhi::FrameOpResult result = rhi->beginFrame(swapChain.get());
    if (result == QRhi::FrameOpSwapChainOutOfDate) {
        if (!swapChain->createOrResize())
            return false;
        result = rhi->beginFrame(swapChain.get());
    }
    if (result != QRhi::FrameOpSuccess) {
        if (result == QRhi::FrameOpError || result == QRhi::FrameOpDeviceLost) {
            rhiFailed = true;
            releaseRhi();
            emit q->sceneGraphError(QQuickWindow::ContextNotAvailable,
                                    QStringLiteral("A frame could not be drawn with QRhi; drawing in software"));
            return false;
        }
        return true; // not drawable now; the next frame tries again
    }
    QRhiRenderTarget *target = swapChain->currentFrameRenderTarget();
    const qreal scale = q->width() > 0 ? qreal(target->pixelSize().width()) / q->width() : 1.0;
    rhiRenderer->render(swapChain->currentFrameCommandBuffer(), target, rootNode.get(), color, scale);
    rhi->endFrame(swapChain.get());
    return true;
}

void QQuickWindowPrivate::releaseRhi() {
    rhiRenderer.reset();
    swapChain.reset();
    swapChainPass.reset();
    swapChainBuilt = false;
    rhi.reset();
    fallbackSurface.reset();
}

void QQuickWindowPrivate::renderSoftware() {
    if (!backingStore)
        backingStore = std::make_unique<QBackingStore>(q);
    const QSize size = q->size();
    backingStore->resize(size);
    const QRect rect(QPoint(0, 0), size);
    backingStore->beginPaint(QRegion(rect));
    if (QPaintDevice *device = backingStore->paintDevice()) {
        QPainter p(device);
        paintScene(&p, size);
    }
    backingStore->endPaint();
    backingStore->flush(QRegion(rect));
}

void QQuickWindowPrivate::scheduleUpdate() {
    if (updatePending)
        return;
    updatePending = true;
    if (!inFrame)
        q->requestUpdate();
}

void QQuickWindowPrivate::itemRemoved(QQuickItem *item, bool leaving) {
    const bool dying = QQuickItemPrivate::get(item)->inDestructor;
    if (mouseGrabber == item) {
        if (dying)
            mouseGrabber = nullptr;
        else
            setMouseGrabber(nullptr);
    }
    if (touchGrabber == item)
        touchGrabber = nullptr;
    handlersRemoved(item, dying);
    if (hoverItems.removeAll(item) > 0)
        QQuickItemPrivate::get(item)->hovered = false;
    if (!leaving)
        return;
    if (activeFocusChain.removeAll(item) > 0) {
        QQuickItemPrivate::get(item)->activeFocus = false;
        if (!dying) {
            item->itemChange(QQuickItem::ItemActiveFocusHasChanged, QQuickItem::ItemChangeData(false));
            emit item->activeFocusChanged(false);
        }
    }
    if (activeFocusItem == item) {
        activeFocusItem = nullptr;
        emit q->activeFocusItemChanged();
    }
}

void QQuickWindowPrivate::setFocusInScope(QQuickItem *scope, QQuickItem *item, Qt::FocusReason reason) {
    (void)scope;
    item->setFocus(true, reason);
}

void QQuickWindowPrivate::clearFocusInScope(QQuickItem *scope, QQuickItem *item, Qt::FocusReason reason) {
    (void)scope;
    item->setFocus(false, reason);
}

void QQuickWindowPrivate::updateActiveFocus(Qt::FocusReason reason) {
    QList<QQuickItem *> chain;
    if (contentItem) {
        chain.append(contentItem);
        QQuickItem *scope = contentItem;
        while (QQuickItem *focused = QQuickItemPrivate::focusItemIn(scope)) {
            chain.append(focused);
            if (!focused->isFocusScope())
                break;
            scope = focused;
        }
    }
    if (chain == activeFocusChain)
        return;
    const QList<QQuickItem *> oldChain = std::exchange(activeFocusChain, chain);
    QQuickItem *oldItem = activeFocusItem;
    QQuickItem *newItem = chain.isEmpty() ? nullptr : chain.last();
    activeFocusItem = newItem;

    QList<QQuickItem *> lost;
    QList<QQuickItem *> gained;
    for (QQuickItem *item : oldChain)
        if (!chain.contains(item))
            lost.append(item);
    for (QQuickItem *item : chain)
        if (!oldChain.contains(item))
            gained.append(item);
    for (QQuickItem *item : lost)
        QQuickItemPrivate::get(item)->activeFocus = false;
    for (QQuickItem *item : gained)
        QQuickItemPrivate::get(item)->activeFocus = true;

    if (oldItem && oldItem != newItem && lost.contains(oldItem)) {
        QFocusEvent out(QEvent::FocusOut, reason);
        QCoreApplication::sendEvent(oldItem, &out);
    }
    for (QQuickItem *item : lost) {
        item->itemChange(QQuickItem::ItemActiveFocusHasChanged, QQuickItem::ItemChangeData(false));
        emit item->activeFocusChanged(false);
    }
    for (QQuickItem *item : gained) {
        item->itemChange(QQuickItem::ItemActiveFocusHasChanged, QQuickItem::ItemChangeData(true));
        emit item->activeFocusChanged(true);
    }
    if (newItem != oldItem) {
        if (newItem) {
            QFocusEvent in(QEvent::FocusIn, reason);
            QCoreApplication::sendEvent(newItem, &in);
        }
        emit q->activeFocusItemChanged();
        updateInputPanel();
    }
}

// As for widgets: the platform is told what the item takes and where it is, so that the window can slide up until the
// item is above the keyboard. The window is not made shorter, as its contents are laid out for its height.
void QQuickWindowPrivate::updateInputPanel() {
    QPlatformIntegration *integration = QtPrivate::GuiAccess::integration();
    if (!integration || !integration->hasInputPanel())
        return;
    QQuickItem *item = activeFocusItem;
    const bool takesText = item && item->flags().testFlag(QQuickItem::ItemAcceptsInputMethod) &&
                           item->inputMethodQuery(Qt::ImEnabled).toBool();
    if (takesText) {
        const int hints = item->inputMethodQuery(Qt::ImHints).toInt();
        integration->setInputMethodHints(Qt::InputMethodHints(static_cast<Qt::InputMethodHint>(hints)));
        const QRectF rect = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        integration->setInputItem(q, q->height(), rect.toAlignedRect());
    }
    QGuiApplication::inputMethod()->setVisible(takesText);
}

QList<QQuickItem *> QQuickWindowPrivate::itemsAt(QQuickItem *item, const QPointF &scenePos,
                                                 bool (*accepts)(QQuickItem *), bool handlerMargins) const {
    QList<QQuickItem *> items;
    if (item)
        collectItemsAt(item, scenePos, accepts, handlerMargins, &items);
    return items;
}

static QMouseEvent localMouseEvent(QQuickItem *item, QMouseEvent *event, QEvent::Type type) {
    QMouseEvent local(type, item->mapFromScene(event->position()), event->globalPosition(), event->button(),
                      event->buttons(), event->modifiers());
    local.setTimestamp(event->timestamp());
    return local;
}

bool QQuickWindowPrivate::sendFilteredEvent(QQuickItem *target, QEvent *event) {
    QList<QQuickItem *> filters;
    for (QQuickItem *p = target->parentItem(); p; p = p->parentItem())
        if (p->filtersChildMouseEvents() && p->isEnabled() && p->isVisible())
            filters.prepend(p);
    for (QQuickItem *filter : filters) {
        if (event->type() >= QEvent::MouseButtonPress && event->type() <= QEvent::MouseMove) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            QMouseEvent local = localMouseEvent(filter, mouse, mouse->type());
            if (filter->childMouseEventFilter(target, &local))
                return true;
        } else if (filter->childMouseEventFilter(target, event)) {
            return true;
        }
    }
    return false;
}

bool QQuickWindowPrivate::deliverMouse(QQuickItem *item, QMouseEvent *event, QEvent::Type type) {
    QMouseEvent local = localMouseEvent(item, event, type);
    local.setAccepted(true);
    QCoreApplication::sendEvent(item, &local);
    return local.isAccepted();
}

void QQuickWindowPrivate::deliverPress(QMouseEvent *event, bool handlers) {
    pressedButton = event->button();
    // From the top: the handlers of each item, then the item. Once an item or a handler has taken the press, the
    // handlers further down still see it and may grab it passively.
    QtQuickPrivate::PointerEvent handlerEvent;
    if (handlers)
        handlerEvent = mouseHandlerEvent(event, QEventPoint::Pressed);
    QList<QPointer<QQuickItem>> candidates;
    for (QQuickItem *item : itemsAt(contentItem, event->position(), acceptsPressOrHandlers, true))
        candidates.append(item);
    bool accepted = false;
    for (const QPointer<QQuickItem> &guard : std::as_const(candidates)) {
        QQuickItem *target = guard.data();
        if (!target)
            continue;
        if (handlers && QtQuickPrivate::hasPointerHandlers(target) && deliverToItemHandlers(target, &handlerEvent))
            accepted = true;
        if (accepted || !guard || !acceptsPressedButton(target) || !containsPoint(target, event->position()))
            continue;
        if (sendFilteredEvent(target, event)) {
            accepted = true;
            continue;
        }
        if (!guard)
            continue;
        if (deliverMouse(target, event, QEvent::MouseButtonPress)) {
            if (guard && !mouseGrabber && !exclusiveHandler(false, 0))
                setMouseGrabber(target);
            accepted = true;
        }
    }
    event->setAccepted(accepted || (handlers && hasHandlerGrabs(false)));
}

void QQuickWindowPrivate::setMouseGrabber(QQuickItem *item) {
    if (mouseGrabber == item)
        return;
    if (item)
        cancelExclusiveHandlers(false);
    QQuickItem *old = mouseGrabber;
    mouseGrabber = item;
    if (old) {
        QEvent ungrab(QEvent::UngrabMouse);
        QCoreApplication::sendEvent(old, &ungrab);
    }
}

void QQuickWindowPrivate::deliverHover(const QPointF &scenePos, const QPointF &globalPos,
                                       Qt::KeyboardModifiers modifiers) {
    QList<QQuickItem *> now;
    const QList<QQuickItem *> under = itemsAt(contentItem, scenePos, acceptsHover);
    if (!under.isEmpty()) {
        QQuickItem *top = under.first();
        for (QQuickItem *item = top; item; item = item->parentItem())
            if (under.contains(item))
                now.append(item);
    }
    const QPointF oldScene = lastMousePos;
    const QList<QQuickItem *> before = hoverItems;
    for (QQuickItem *item : before) {
        if (now.contains(item))
            continue;
        hoverItems.removeAll(item);
        QQuickItemPrivate::get(item)->hovered = false;
        QHoverEvent leave(QEvent::HoverLeave, item->mapFromScene(scenePos), globalPos, item->mapFromScene(oldScene),
                          modifiers);
        QCoreApplication::sendEvent(item, &leave);
    }
    for (auto it = now.crbegin(); it != now.crend(); ++it) {
        QQuickItem *item = *it;
        const QPointer<QQuickItem> guard(item);
        const bool entering = !hoverItems.contains(item);
        if (entering) {
            hoverItems.append(item);
            QQuickItemPrivate::get(item)->hovered = true;
        }
        QHoverEvent hover(entering ? QEvent::HoverEnter : QEvent::HoverMove, item->mapFromScene(scenePos), globalPos,
                          item->mapFromScene(oldScene), modifiers);
        QCoreApplication::sendEvent(item, &hover);
        if (!guard)
            return;
    }
    hoverCursorItem = nullptr;
    for (QQuickItem *item : now) {
        if (QQuickItemPrivate::get(item)->hasCursor) {
            hoverCursorItem = item;
            break;
        }
    }
    updateCursor();
}

// The cursor of the window: that of the handler holding the mouse, of the topmost hovered handler that has one, or
// of the topmost hovered item that has one.
void QQuickWindowPrivate::updateCursor() {
    const auto handlerCursor = [](const QQuickPointerHandler *handler) {
        return handler && handler->isCursorShapeExplicitlySet();
    };
    QQuickPointerHandler *grabber = exclusiveHandler(false, 0);
    if (handlerCursor(grabber) && grabber->active()) {
        q->setCursor(QCursor(grabber->cursorShape()));
        return;
    }
    for (const QPointer<QQuickPointerHandler> &handler : std::as_const(hoveredHandlers)) {
        if (handlerCursor(handler)) {
            q->setCursor(QCursor(handler->cursorShape()));
            return;
        }
    }
    if (hoverCursorItem)
        q->setCursor(hoverCursorItem->cursor());
    else
        q->unsetCursor();
}

void QQuickWindowPrivate::clearHover() {
    const QList<QQuickItem *> before = std::exchange(hoverItems, {});
    for (QQuickItem *item : before) {
        QQuickItemPrivate::get(item)->hovered = false;
        const QPointF pos = item->mapFromScene(lastMousePos);
        QHoverEvent leave(QEvent::HoverLeave, pos, pos, pos, Qt::NoModifier);
        QCoreApplication::sendEvent(item, &leave);
    }
}

void QQuickWindowPrivate::deliverKey(QKeyEvent *event) {
    QQuickItem *item = activeFocusItem;
    while (item) {
        const QPointer<QQuickItem> guard(item);
        QQuickItemPrivate *d = QQuickItemPrivate::get(item);
        const bool press = event->type() == QEvent::KeyPress;
        if (d->keyHandler) {
            event->setAccepted(false);
            if (press)
                d->keyHandler->keyPressed(event, false);
            else
                d->keyHandler->keyReleased(event, false);
            if (event->isAccepted() || !guard)
                return;
        }
        if (item->isEnabled()) {
            event->setAccepted(true);
            QCoreApplication::sendEvent(item, event);
            if (event->isAccepted() || !guard)
                return;
        }
        if (d->keyHandler) {
            event->setAccepted(false);
            if (press)
                d->keyHandler->keyPressed(event, true);
            else
                d->keyHandler->keyReleased(event, true);
            if (event->isAccepted() || !guard)
                return;
        }
        item = item->parentItem();
    }
    event->ignore();
}

/*!
    \class QQuickWindow
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QQuickWindow class is a window that shows a scene of QQuickItem objects.

    Items show in the window once they are descendants of its contentItem(). The window draws them in a
    frame whenever one of them changes: it lays out items that asked for polish(), asks items with contents
    for their scene graph nodes, and paints the nodes.

    On platforms with OpenGL (Android, eglfs, Wayland and X11) the window draws on the GPU, with QRhi and its OpenGLES2
    backend, on OpenGL ES 3.0 or OpenGL 3.3: rectangles, images and the geometry of the built-in materials are drawn as
    batched triangles, and what items paint with QPainter, such as text, is rasterized into textures that are kept from
    one frame to the next while the item does not change. Elsewhere, and when OpenGL fails, it paints in software into
    its backing store. Set the environment variable \c QT_QUICK_BACKEND to \c software, or call setGraphicsApi()
    with QSGRendererInterface::Software, to choose software rendering at run time, as on boards with no GPU; set
    \c QSG_RHI_BACKEND to \c opengl to draw on the GPU on another platform, such as \c offscreen.

    \code
    QQuickWindow window;
    auto *rect = new QQuickRectangle(window.contentItem());
    window.resize(320, 240);
    window.show();
    \endcode

    \differences
    The scene graph is built and drawn on the GUI thread; there is no render thread. The GPU backend is OpenGL only:
    Vulkan, Metal and Direct3D are not available to Qt Quick. Shaders of QSGMaterial subclasses are not run: the
    built-in materials are drawn by Nt, and other materials with QPainter. Clips that are not rectangles, and
    geometry drawn as lines or points, are painted with QPainter on the GPU backend too.
    \enddifferences

    \sa QQuickView, QQuickItem
*/

/*!
    \enum QQuickWindow::CreateTextureOption

    How createTextureFromImage() makes a texture.

    \value TextureHasAlphaChannel The texture has an alpha channel.
    \value TextureHasMipmaps The texture has mipmaps; ignored by Nt.
    \value TextureOwnsGLTexture The texture owns its OpenGL texture; ignored by Nt.
    \value TextureCanUseAtlas The texture may be put in an atlas; ignored by Nt.
    \value TextureIsOpaque The texture is opaque.
*/

/*!
    \enum QQuickWindow::SceneGraphError

    Why the scene graph could not render.

    \value ContextNotAvailable No graphics context could be made.
*/

/*!
    \enum QQuickWindow::TextRenderType

    How text is drawn.

    \value QtTextRendering Text is drawn by Nt; the only kind Nt has.
    \value NativeTextRendering Text is drawn by the platform's text engine.
    \value CurveTextRendering Text is drawn as curves.
*/

/*!
    Constructs a window with the window \a parent.
*/
QQuickWindow::QQuickWindow(QWindow *parent) : QWindow(parent), d(std::make_unique<QQuickWindowPrivate>(this)) {
    setSurfaceType(d->api == QSGRendererInterface::OpenGL ? QSurface::OpenGLSurface : QSurface::RasterSurface);
    d->contentItem = new RootItem;
    d->contentItem->setObjectName(QStringLiteral("contentItem"));
    QQuickItemPrivate::get(d->contentItem)->refWindow(this);
    d->updateActiveFocus(Qt::OtherFocusReason);
    QtPrivate::registerQuickAccessibility();
    connect(this, &QQuickWindow::activeFocusItemChanged, this, [this] { QtPrivate::notifyQuickAccessibleFocus(this); });
    connect(this, &QWindow::visibleChanged, this, [this](bool visible) {
        QtPrivate::notifyAccessible(this, visible ? QAccessible::ObjectShow : QAccessible::ObjectHide);
    });
}

/*!
    Destroys the window and its content item. Items in the content item that the window does not own are
    taken out of it.
*/
QQuickWindow::~QQuickWindow() {
    const QtQuickPrivate::TreeEnd end(this);
    QQuickItem *content = d->contentItem;
    d->contentItem = nullptr;
    delete content;
    d->activeFocusChain.clear();
    d->activeFocusItem = nullptr;
    d->rootNode.reset();
    d->releaseRhi();
    d->backingStore.reset();
}

/*!
    Returns the item that all items in the window are descendants of.
*/
QQuickItem *QQuickWindow::contentItem() const { return d->contentItem; }

/*!
    Returns the item that gets key events, or \c nullptr.
*/
QQuickItem *QQuickWindow::activeFocusItem() const { return d->activeFocusItem; }

/*!
    Returns the item that gets all mouse events, or \c nullptr.
*/
QQuickItem *QQuickWindow::mouseGrabberItem() const { return d->mouseGrabber; }

/*!
    Draws the window into an image and returns it. This works when the window is not shown. A shown window that draws
    on the GPU is drawn there and read back; others are painted in software.
*/
QImage QQuickWindow::grabWindow() {
    d->polishItems();
    d->syncSceneGraph();
    const qreal dpr = effectiveDevicePixelRatio();
    const QSize pixels(qRound(width() * dpr), qRound(height() * dpr));
    // A window that draws on the GPU is grabbed from the GPU once it is shown; until then it is painted in software,
    // so that a window that is only grabbed, as the one of a QQuickWidget, needs no OpenGL.
    if (d->activeApi() == QSGRendererInterface::OpenGL && !pixels.isEmpty() && (isVisible() || d->rhi) &&
        d->ensureRhi()) {
        QImage drawn = d->rhiRenderer->grab(d->rootNode.get(), pixels, d->color, dpr);
        if (!drawn.isNull()) {
            drawn = drawn.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            drawn.setDevicePixelRatio(dpr);
            return drawn;
        }
    }
    QImage image(QSize(qRound(width() * dpr), qRound(height() * dpr)), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    {
        QPainter p(&image);
        d->paintScene(&p, size());
    }
    return image;
}

/*!
    \since Nt 6.4

    Returns the QRhi that the window draws with, or \c nullptr when it draws in software or has not drawn yet. The QRhi
    is made with the first frame of a window that draws on the GPU, or when it is shown and grabbed.

    \sa swapChain(), rendererInterface()
*/
QRhi *QQuickWindow::rhi() const { return d->rhi.get(); }

/*!
    \since Nt 6.4

    Returns the swap chain that the window presents its frames with, or \c nullptr when it draws in software or has
    not shown a frame yet.

    \sa rhi()
*/
QRhiSwapChain *QQuickWindow::swapChain() const { return d->swapChain.get(); }

/*!
    Sets the color the window is filled with under its items to \a color.
*/
void QQuickWindow::setColor(const QColor &color) {
    if (color == d->color)
        return;
    d->color = color;
    d->scheduleUpdate();
    emit colorChanged(color);
}

/*!
    Returns the color the window is filled with under its items. The default is white.
*/
QColor QQuickWindow::color() const { return d->color; }

/*!
    Returns \c true if new windows ask for an alpha channel.
*/
bool QQuickWindow::hasDefaultAlphaBuffer() { return defaultAlphaBuffer; }

/*!
    Makes new windows ask for an alpha channel if \a useAlpha is \c true.
*/
void QQuickWindow::setDefaultAlphaBuffer(bool useAlpha) { defaultAlphaBuffer = useAlpha; }

/*!
    Keeps the graphics context when the window is hidden if \a persistent is \c true.
*/
void QQuickWindow::setPersistentGraphics(bool persistent) { d->persistentGraphics = persistent; }

/*!
    Returns \c true if the graphics context is kept when the window is hidden.
*/
bool QQuickWindow::isPersistentGraphics() const { return d->persistentGraphics; }

/*!
    Keeps the scene graph when the window is hidden if \a persistent is \c true.
*/
void QQuickWindow::setPersistentSceneGraph(bool persistent) { d->persistentSceneGraph = persistent; }

/*!
    Returns \c true if the scene graph is kept when the window is hidden.
*/
bool QQuickWindow::isPersistentSceneGraph() const { return d->persistentSceneGraph; }

/*!
    Returns \c true once the window has made its first frame.
*/
bool QQuickWindow::isSceneGraphInitialized() const { return d->sceneGraphInitialized; }

/*!
    Returns a new texture holding \a image. The caller owns it.
*/
QSGTexture *QQuickWindow::createTextureFromImage(const QImage &image) const {
    return createTextureFromImage(image, {});
}

/*!
    Returns a new texture holding \a image, made as \a options say. The caller owns it.
*/
QSGTexture *QQuickWindow::createTextureFromImage(const QImage &image, CreateTextureOptions options) const {
    const bool alpha =
        !options.testFlag(TextureIsOpaque) && (options.testFlag(TextureHasAlphaChannel) || image.hasAlphaChannel());
    return new QtQuickPrivate::PlainTexture(image, alpha);
}

/*!
    Returns a new node that draws a rectangle of one color. The caller owns it.
*/
QSGRectangleNode *QQuickWindow::createRectangleNode() const { return new QtQuickPrivate::RectangleNode; }

/*!
    Returns a new node that draws a texture. The caller owns it.
*/
QSGImageNode *QQuickWindow::createImageNode() const { return new QtQuickPrivate::ImageNode; }

/*!
    Returns what the window renders with.
*/
QSGRendererInterface *QQuickWindow::rendererInterface() const { return d->rendererInterface.get(); }

/*!
    Makes windows created after the call render with \a api: QSGRendererInterface::Software or
    QSGRendererInterface::OpenGL. Other values choose the default.
*/
void QQuickWindow::setGraphicsApi(QSGRendererInterface::GraphicsApi api) { requestedApi = api; }

/*!
    Returns what new windows render with.
*/
QSGRendererInterface::GraphicsApi QQuickWindow::graphicsApi() { return chooseApi(); }

/*!
    Makes windows created after the call use the scene graph \a backend: \c software, or an empty string
    for the default.
*/
void QQuickWindow::setSceneGraphBackend(const QString &backend) { requestedBackend = backend; }

/*!
    Returns the scene graph backend that setSceneGraphBackend() asked for.
*/
QString QQuickWindow::sceneGraphBackend() { return requestedBackend; }

/*!
    Returns how text is drawn.
*/
QQuickWindow::TextRenderType QQuickWindow::textRenderType() { return textRendering; }

/*!
    Asks for text to be drawn as \a renderType says. Nt draws all text itself.
*/
void QQuickWindow::setTextRenderType(TextRenderType renderType) { textRendering = renderType; }

/*!
    Returns the ratio of device pixels to the window's pixels that the window renders with.
*/
qreal QQuickWindow::effectiveDevicePixelRatio() const {
    const qreal dpr = devicePixelRatio();
    return dpr > 0 ? dpr : 1.0;
}

/*!
    Asks for a new frame.
*/
void QQuickWindow::update() { d->scheduleUpdate(); }

/*!
    Frees what the window holds for rendering, when it is not needed for the next frame.
*/
void QQuickWindow::releaseResources() {
    if (!d->persistentGraphics || !isVisible()) {
        d->releaseRhi();
        d->backingStore.reset();
        d->rhiFailed = false;
    } else if (d->rhiRenderer) {
        d->rhiRenderer->releaseResources();
    }
}

/*!
    \reimp
*/
bool QQuickWindow::event(QEvent *event) {
    switch (event->type()) {
    case QEvent::UpdateRequest:
        QWindow::event(event);
        d->renderFrame();
        return true;
    case QEvent::Leave:
        d->clearHover();
        d->deliverHoverHandlers(d->lastMousePos, Qt::NoModifier, false);
        return QWindow::event(event);
    default:
        return QWindow::event(event);
    }
}

/*!
    \reimp
*/
void QQuickWindow::exposeEvent(QExposeEvent *event) {
    (void)event;
    if (isExposed())
        d->renderFrame();
}

/*!
    \reimp
*/
void QQuickWindow::resizeEvent(QResizeEvent *event) {
    (void)event;
    d->contentItem->setSize(QSizeF(size()));
    d->scheduleUpdate();
}

/*!
    \reimp
*/
void QQuickWindow::showEvent(QShowEvent *event) {
    (void)event;
    d->scheduleUpdate();
}

/*!
    \reimp
*/
void QQuickWindow::hideEvent(QHideEvent *event) {
    (void)event;
    if (!d->persistentGraphics)
        releaseResources();
}

/*!
    \reimp
*/
void QQuickWindow::focusInEvent(QFocusEvent *event) {
    (void)event;
    d->updateActiveFocus(Qt::ActiveWindowFocusReason);
}

/*!
    \reimp
*/
void QQuickWindow::focusOutEvent(QFocusEvent *event) { (void)event; }

/*!
    \reimp
*/
void QQuickWindow::keyPressEvent(QKeyEvent *event) { d->deliverKey(event); }

/*!
    \reimp
*/
void QQuickWindow::keyReleaseEvent(QKeyEvent *event) { d->deliverKey(event); }

/*!
    \reimp
*/
void QQuickWindow::mousePressEvent(QMouseEvent *event) {
    d->lastMousePos = event->position();
    if (d->mouseGrabber || d->hasHandlerGrabs(false)) {
        // A second button while the first is held goes to the handlers and the item holding the grab.
        if (d->hasHandlerGrabs(false)) {
            QtQuickPrivate::PointerEvent handlerEvent = d->mouseHandlerEvent(event, QEventPoint::Pressed);
            d->deliverToHandlerGrabbers(&handlerEvent);
        }
        if (QQuickItem *grabber = d->mouseGrabber) {
            if (!d->sendFilteredEvent(grabber, event) && d->mouseGrabber == grabber)
                d->deliverMouse(grabber, event, QEvent::MouseButtonPress);
        }
        event->accept();
        return;
    }
    d->deliverPress(event);
}

/*!
    \reimp
*/
void QQuickWindow::mouseReleaseEvent(QMouseEvent *event) {
    d->lastMousePos = event->position();
    bool accepted = false;
    if (d->hasHandlerGrabs(false)) {
        QtQuickPrivate::PointerEvent handlerEvent = d->mouseHandlerEvent(event, QEventPoint::Released);
        d->deliverToHandlerGrabbers(&handlerEvent);
        accepted = true;
    }
    if (QQuickItem *grabber = d->mouseGrabber) {
        const QPointer<QQuickItem> guard(grabber);
        if (!d->sendFilteredEvent(grabber, event) && guard)
            d->deliverMouse(grabber, event, QEvent::MouseButtonRelease);
        if (event->buttons() == Qt::NoButton)
            d->setMouseGrabber(nullptr);
        accepted = true;
    }
    if (event->buttons() == Qt::NoButton)
        d->clearHandlerGrabs(false);
    event->setAccepted(accepted);
    d->deliverHover(event->position(), event->globalPosition(), event->modifiers());
    d->deliverHoverHandlers(event->position(), event->modifiers());
}

/*!
    \reimp
*/
void QQuickWindow::mouseDoubleClickEvent(QMouseEvent *event) {
    d->lastMousePos = event->position();
    // A handler holding the mouse counts taps itself; the items under it see no double click.
    if (d->exclusiveHandler(false, 0)) {
        event->accept();
        return;
    }
    QQuickItem *target = d->mouseGrabber;
    if (!target) {
        pressedButton = event->button();
        const QList<QQuickItem *> items = d->itemsAt(d->contentItem, event->position(), acceptsPressedButton);
        target = items.isEmpty() ? nullptr : items.first();
    }
    if (!target) {
        event->ignore();
        return;
    }
    if (!d->sendFilteredEvent(target, event))
        event->setAccepted(d->deliverMouse(target, event, QEvent::MouseButtonDblClick));
}

/*!
    \reimp
*/
void QQuickWindow::mouseMoveEvent(QMouseEvent *event) {
    const bool handlerGrabs = d->hasHandlerGrabs(false);
    if (d->mouseGrabber || handlerGrabs) {
        // The passive grabbers first: a handler that takes the mouse from the item grabbing it does so here.
        if (handlerGrabs) {
            QtQuickPrivate::PointerEvent handlerEvent = d->mouseHandlerEvent(event, QEventPoint::Updated);
            d->deliverToHandlerGrabbers(&handlerEvent);
        }
        if (QQuickItem *grabber = d->mouseGrabber) {
            const QPointer<QQuickItem> guard(grabber);
            if (!d->sendFilteredEvent(grabber, event) && guard && d->mouseGrabber == grabber)
                d->deliverMouse(grabber, event, QEvent::MouseMove);
        }
        event->accept();
    } else {
        d->deliverHover(event->position(), event->globalPosition(), event->modifiers());
        event->ignore();
    }
    d->deliverHoverHandlers(event->position(), event->modifiers());
    d->lastMousePos = event->position();
}

/*!
    \reimp
*/
void QQuickWindow::wheelEvent(QWheelEvent *event) {
    // From the top: the wheel handlers of each item, then the item.
    const QList<QQuickItem *> items = d->itemsAt(d->contentItem, event->position(), acceptsAnything, true);
    QtQuickPrivate::PointerEvent handlerEvent;
    handlerEvent.window = this;
    handlerEvent.type = QEvent::Wheel;
    handlerEvent.wheel = event;
    handlerEvent.buttons = event->buttons();
    handlerEvent.modifiers = event->modifiers();
    handlerEvent.timestamp = event->timestamp();
    handlerEvent.points.append(QEventPoint(0, QEventPoint::Stationary, event->position(), event->globalPosition()));
    handlerEvent.points.first().setPosition(event->position());
    handlerEvent.points.first().setPressPosition(event->position());
    QList<QPointer<QQuickItem>> guarded;
    for (QQuickItem *item : items)
        guarded.append(item);
    for (const QPointer<QQuickItem> &guard : std::as_const(guarded)) {
        QQuickItem *item = guard.data();
        if (!item)
            continue;
        if (QtQuickPrivate::hasPointerHandlers(item) && d->deliverToItemHandlers(item, &handlerEvent)) {
            event->accept();
            return;
        }
        if (!guard || !containsPoint(item, event->position()))
            continue;
        QWheelEvent local(item->mapFromScene(event->position()), event->globalPosition(), event->pixelDelta(),
                          event->angleDelta(), event->buttons(), event->modifiers(), event->phase(), event->inverted());
        local.setAccepted(true);
        QCoreApplication::sendEvent(item, &local);
        if (local.isAccepted()) {
            event->accept();
            return;
        }
    }
    event->ignore();
}

/*!
    \reimp
*/
void QQuickWindow::touchEvent(QTouchEvent *event) {
    // The handlers first: those grabbing the points, then those under points that went down.
    if (event->type() == QEvent::TouchBegin)
        d->clearHandlerGrabs(true);
    QtQuickPrivate::PointerEvent handlerEvent = d->touchHandlerEvent(event);
    const bool ending = event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel;
    const bool handled = d->deliverTouchToHandlers(&handlerEvent);
    if (event->type() == QEvent::TouchBegin) {
        d->touchGrabber = nullptr;
        if (event->pointCount() > 0 && !d->exclusiveHandler(true, event->points().first().id())) {
            const QEventPoint &first = event->points().first();
            const QList<QQuickItem *> items = d->itemsAt(d->contentItem, first.scenePosition(), acceptsTouch);
            if (!items.isEmpty())
                d->touchGrabber = items.first();
        }
    }
    QQuickItem *target = d->touchGrabber;
    if (!target) {
        // Handlers took the touch, so no mouse will be made of it: the items get the first point as the mouse.
        if (event->type() == QEvent::TouchBegin && handled && event->pointCount() > 0 &&
            !d->exclusiveHandler(true, event->points().first().id())) {
            d->touchMouseId = event->points().first().id();
            d->deliverTouchAsMouse(event->points().first(), QEvent::MouseButtonPress, event->modifiers());
        } else if (d->touchMouseId >= 0) {
            for (const QEventPoint &point : event->points()) {
                if (point.id() != d->touchMouseId)
                    continue;
                if (event->type() == QEvent::TouchCancel)
                    d->deliverTouchAsMouse(point, QEvent::None, event->modifiers());
                else if (point.state() == QEventPoint::Released)
                    d->deliverTouchAsMouse(point, QEvent::MouseButtonRelease, event->modifiers());
                else if (point.state() == QEventPoint::Updated)
                    d->deliverTouchAsMouse(point, QEvent::MouseMove, event->modifiers());
            }
        }
        event->setAccepted(handled);
        if (ending)
            d->clearHandlerGrabs(true, -1, event->type() == QEvent::TouchCancel);
        return;
    }
    QList<QEventPoint> points = event->points();
    for (QEventPoint &point : points)
        point.setPosition(target->mapFromScene(point.scenePosition()));
    QTouchEvent local(event->type(), event->modifiers(), points);
    local.setTimestamp(event->timestamp());
    local.setAccepted(true);
    QCoreApplication::sendEvent(target, &local);
    event->setAccepted(local.isAccepted() || handled);
    if (ending)
        d->clearHandlerGrabs(true, -1, event->type() == QEvent::TouchCancel);
    if (!local.isAccepted() || ending) {
        if (!local.isAccepted() && d->touchGrabber)
            d->touchGrabber->touchUngrabEvent();
        d->touchGrabber = nullptr;
    }
}

#include "moc_qquickwindow.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
