// MIT License - see LICENSE
#pragma once

#include "qquickitem_p.h"

#include <QtCore/qpointer.h>
#include <QtQuick/qquickwindow.h>
#include <QtQuick/qsgnode.h>

#include <memory>

class QBackingStore;
class QOffscreenSurface;
class QPainter;
class QQuickPointerHandler;
class QRhi;
class QRhiRenderPassDescriptor;
class QRhiSwapChain;

namespace QtQuickPrivate {
struct PointerEvent;
class RhiRenderer;
}

class QQuickWindowPrivate {
public:
    explicit QQuickWindowPrivate(QQuickWindow *window);
    ~QQuickWindowPrivate();

    static QQuickWindowPrivate *get(const QQuickWindow *window) { return window->d.get(); }

    // A frame: polish, build the scene graph from the items, and paint it.
    void polishItems();
    void syncSceneGraph();
    QSGNode *syncItem(QQuickItem *item);
    void paintScene(QPainter *painter, const QSize &size, bool background = true);
    void renderFrame();
    bool ensureRhi();
    bool renderRhi();
    void renderSoftware();
    void releaseRhi();
    void scheduleUpdate();

    // Items leaving the window, or being deleted, drop out of what the window remembers about them.
    // leaving is true when the item leaves the window, and false when it only becomes invisible.
    void itemRemoved(QQuickItem *item, bool leaving = true);

    // Focus.
    void setFocusInScope(QQuickItem *scope, QQuickItem *item, Qt::FocusReason reason);
    void clearFocusInScope(QQuickItem *scope, QQuickItem *item, Qt::FocusReason reason);
    void updateActiveFocus(Qt::FocusReason reason);
    // Shows a platform's on-screen keyboard for the item with the active focus if it takes text, or puts it away.
    void updateInputPanel();

    // Input.
    // handlerMargins: an item whose handlers reach the point through their margin counts too.
    QList<QQuickItem *> itemsAt(QQuickItem *item, const QPointF &scenePos, bool (*accepts)(QQuickItem *),
                                bool handlerMargins = false) const;
    bool sendFilteredEvent(QQuickItem *target, QEvent *event);
    bool deliverMouse(QQuickItem *item, QMouseEvent *event, QEvent::Type type);
    // handlers false: the press goes to the items alone, as for the touch point that the window makes a mouse.
    void deliverPress(QMouseEvent *event, bool handlers = true);
    void deliverHover(const QPointF &scenePos, const QPointF &globalPos, Qt::KeyboardModifiers modifiers);
    void clearHover();
    void setMouseGrabber(QQuickItem *item);
    void deliverKey(QKeyEvent *event);
    void updateCursor();

    // Pointer handlers (qquickpointerhandler.cpp). The mouse is the point with id 0 of the non-touch events.
    struct HandlerGrab {
        bool touch = false;
        int pointId = 0;
        QPointF scenePressPosition;
        QPointF scenePosition;
        QPointer<QQuickPointerHandler> exclusive;
        QList<QPointer<QQuickPointerHandler>> passive;
    };
    HandlerGrab *handlerGrab(bool touch, int pointId);
    QQuickPointerHandler *exclusiveHandler(bool touch, int pointId);
    bool hasHandlerGrabs(bool touch) const;
    bool grabHandlerExclusive(QQuickPointerHandler *handler, bool touch, const QEventPoint &point);
    void grabHandlerPassive(QQuickPointerHandler *handler, bool touch, const QEventPoint &point);
    void ungrabHandler(QQuickPointerHandler *handler, bool touch, const QEventPoint &point, bool exclusive);
    bool isGrabbing(const QQuickPointerHandler *handler, bool touch, int pointId, bool exclusiveOnly) const;
    // Ends the grabs of the points of a sequence: all of them, or one touch point.
    void clearHandlerGrabs(bool touch, int pointId = -1, bool cancel = false);
    // An item takes the mouse, or the touch points: the handler holding them exclusively loses them.
    void cancelExclusiveHandlers(bool touch);
    // Offers an event to the handlers of an item; true if one of them took an exclusive grab or a wheel event.
    bool deliverToItemHandlers(QQuickItem *item, QtQuickPrivate::PointerEvent *event);
    // Gives an event to the handlers grabbing its points: the passive grabbers first, then the exclusive ones.
    void deliverToHandlerGrabbers(QtQuickPrivate::PointerEvent *event,
                                  QList<QQuickPointerHandler *> *delivered = nullptr);
    // Touch: the grabbers, then the handlers under newly pressed points; true if any handler grabs a point.
    bool deliverTouchToHandlers(QtQuickPrivate::PointerEvent *event);
    QtQuickPrivate::PointerEvent mouseHandlerEvent(const QMouseEvent *event, QEventPoint::State state);
    QtQuickPrivate::PointerEvent touchHandlerEvent(const QTouchEvent *event);
    void deliverHoverHandlers(const QPointF &scenePos, Qt::KeyboardModifiers modifiers, bool inside = true);
    void handlersRemoved(QQuickItem *item, bool dying);
    // While handlers hold the touch points, the first point is also given to the items as the mouse.
    void deliverTouchAsMouse(const QEventPoint &point, QEvent::Type type, Qt::KeyboardModifiers modifiers);

    QSGRendererInterface::GraphicsApi activeApi() const { return rhiFailed ? QSGRendererInterface::Software : api; }

    QQuickWindow *q;
    QQuickItem *contentItem = nullptr;
    QQuickItem *activeFocusItem = nullptr;
    QQuickItem *mouseGrabber = nullptr;
    QQuickItem *touchGrabber = nullptr;
    QList<QQuickItem *> hoverItems;
    QPointer<QQuickItem> hoverCursorItem;
    QList<HandlerGrab> handlerGrabs;
    QList<QPointer<QQuickPointerHandler>> hoveredHandlers;
    int touchMouseId = -1;
    QList<QQuickItem *> activeFocusChain;
    QList<QPointer<QQuickItem>> itemsToPolish;
    QPointF lastMousePos;
    QColor color = Qt::white;
    std::unique_ptr<QSGRootNode> rootNode;
    std::unique_ptr<QSGRendererInterface> rendererInterface;
    std::unique_ptr<QBackingStore> backingStore;
    // The GPU backend, made with the first frame: deleted in the reverse order, the renderer first and the surface
    // that the QRhi falls back on last.
    std::unique_ptr<QOffscreenSurface> fallbackSurface;
    std::unique_ptr<QRhi> rhi;
    std::unique_ptr<QRhiSwapChain> swapChain;
    std::unique_ptr<QRhiRenderPassDescriptor> swapChainPass;
    std::unique_ptr<QtQuickPrivate::RhiRenderer> rhiRenderer;
    bool swapChainBuilt = false;
    QSGRendererInterface::GraphicsApi api = QSGRendererInterface::Software;
    QPainter *painter = nullptr;
    bool rhiFailed = false;
    bool updatePending = false;
    bool sceneGraphInitialized = false;
    bool persistentGraphics = true;
    bool persistentSceneGraph = true;
    bool inFrame = false;
    bool synced = false;
};
