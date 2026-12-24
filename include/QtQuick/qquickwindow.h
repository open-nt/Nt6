// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qwindow.h>
#include <QtQuick/qsgrendererinterface.h>

#include <memory>

class QQuickItem;
class QQuickWindowPrivate;
class QSGTexture;
class QSGRectangleNode;
class QSGImageNode;
class QQmlIncubationController;
class QRhi;
class QRhiSwapChain;

class QQuickWindow : public QWindow {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QQuickItem *contentItem READ contentItem CONSTANT)
    Q_PROPERTY(QQuickItem *activeFocusItem READ activeFocusItem NOTIFY activeFocusItemChanged)

public:
    enum CreateTextureOption {
        TextureHasAlphaChannel = 0x0001,
        TextureHasMipmaps = 0x0002,
        TextureOwnsGLTexture = 0x0004,
        TextureCanUseAtlas = 0x0008,
        TextureIsOpaque = 0x0010
    };
    Q_DECLARE_FLAGS(CreateTextureOptions, CreateTextureOption)

    enum SceneGraphError { ContextNotAvailable = 1 };
    Q_ENUM(SceneGraphError)

    enum TextRenderType { QtTextRendering, NativeTextRendering, CurveTextRendering };
    Q_ENUM(TextRenderType)

    explicit QQuickWindow(QWindow *parent = nullptr);
    ~QQuickWindow() override;

    QQuickItem *contentItem() const;
    QQuickItem *activeFocusItem() const;
    QQuickItem *mouseGrabberItem() const;

    QImage grabWindow();

    void setColor(const QColor &color);
    QColor color() const;
    static bool hasDefaultAlphaBuffer();
    static void setDefaultAlphaBuffer(bool useAlpha);

    void setPersistentGraphics(bool persistent);
    bool isPersistentGraphics() const;
    void setPersistentSceneGraph(bool persistent);
    bool isPersistentSceneGraph() const;

    bool isSceneGraphInitialized() const;

    QSGTexture *createTextureFromImage(const QImage &image) const;
    QSGTexture *createTextureFromImage(const QImage &image, CreateTextureOptions options) const;
    QSGRectangleNode *createRectangleNode() const;
    QSGImageNode *createImageNode() const;

    QSGRendererInterface *rendererInterface() const;

    static void setGraphicsApi(QSGRendererInterface::GraphicsApi api);
    static QSGRendererInterface::GraphicsApi graphicsApi();
    static void setSceneGraphBackend(const QString &backend);
    static QString sceneGraphBackend();

    static TextRenderType textRenderType();
    static void setTextRenderType(TextRenderType renderType);

    qreal effectiveDevicePixelRatio() const;
    QRhi *rhi() const;
    QRhiSwapChain *swapChain() const;

public slots:
    void update();
    void releaseResources();

signals:
    /*!
        This signal is emitted after a frame has been shown.
    */
    void frameSwapped() { emitSignal(&QQuickWindow::frameSwapped); }
    /*!
        This signal is emitted when the scene graph has been initialized, before the first frame.
    */
    void sceneGraphInitialized() { emitSignal(&QQuickWindow::sceneGraphInitialized); }
    /*!
        This signal is emitted when the scene graph has released its resources.
    */
    void sceneGraphInvalidated() { emitSignal(&QQuickWindow::sceneGraphInvalidated); }
    /*!
        This signal is emitted before the items are synchronized with the scene graph.
    */
    void beforeSynchronizing() { emitSignal(&QQuickWindow::beforeSynchronizing); }
    /*!
        This signal is emitted after the items are synchronized with the scene graph.
    */
    void afterSynchronizing() { emitSignal(&QQuickWindow::afterSynchronizing); }
    /*!
        This signal is emitted before the scene graph renders a frame.
    */
    void beforeRendering() { emitSignal(&QQuickWindow::beforeRendering); }
    /*!
        This signal is emitted after the scene graph has rendered a frame.
    */
    void afterRendering() { emitSignal(&QQuickWindow::afterRendering); }
    /*!
        This signal is emitted after the animations have advanced, before a frame is rendered.
    */
    void afterAnimating() { emitSignal(&QQuickWindow::afterAnimating); }
    /*!
        This signal is emitted at the end of each frame.
    */
    void afterFrameEnd() { emitSignal(&QQuickWindow::afterFrameEnd); }
    /*!
        This signal is emitted when the clear color changes to \a color.
    */
    void colorChanged(const QColor &color) { emitSignal(&QQuickWindow::colorChanged, color); }
    /*!
        This signal is emitted when another item takes active focus.
    */
    void activeFocusItemChanged() { emitSignal(&QQuickWindow::activeFocusItemChanged); }
    /*!
        This signal is emitted when the scene graph cannot render, with the \a error and a \a message that
        describes it.
    */
    void sceneGraphError(QQuickWindow::SceneGraphError error, const QString &message) {
        emitSignal(&QQuickWindow::sceneGraphError, error, message);
    }

protected:
    bool event(QEvent *event) override;
    void exposeEvent(QExposeEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void touchEvent(QTouchEvent *event) override;

private:
    friend class QQuickItem;
    friend class QQuickItemPrivate;
    friend class QQuickWindowPrivate;
    std::unique_ptr<QQuickWindowPrivate> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickWindow::CreateTextureOptions)
