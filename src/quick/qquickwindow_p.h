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
class QRhi;
class QRhiRenderPassDescriptor;
class QRhiSwapChain;

namespace QtQuickPrivate {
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
    QList<QQuickItem *> itemsAt(QQuickItem *item, const QPointF &scenePos, bool (*accepts)(QQuickItem *)) const;
    bool sendFilteredEvent(QQuickItem *target, QEvent *event);
    bool deliverMouse(QQuickItem *item, QMouseEvent *event, QEvent::Type type);
    void deliverPress(QMouseEvent *event);
    void deliverHover(const QPointF &scenePos, const QPointF &globalPos, Qt::KeyboardModifiers modifiers);
    void clearHover();
    void setMouseGrabber(QQuickItem *item);
    void deliverKey(QKeyEvent *event);

    QSGRendererInterface::GraphicsApi activeApi() const { return rhiFailed ? QSGRendererInterface::Software : api; }

    QQuickWindow *q;
    QQuickItem *contentItem = nullptr;
    QQuickItem *activeFocusItem = nullptr;
    QQuickItem *mouseGrabber = nullptr;
    QQuickItem *touchGrabber = nullptr;
    QList<QQuickItem *> hoverItems;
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
