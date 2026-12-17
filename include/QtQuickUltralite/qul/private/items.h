// MIT License - see LICENSE
#pragma once

// The items of Nt Quick Ultralite: the C++ side of the QML types that ntqmltocpp compiles. The generated code
// makes them and sets their properties; applications use them through QML.

#include <platforminterface/drawingdevice.h>
#include <platforminterface/rect.h>
#include <platforminterface/rgba32.h>
#include <platforminterface/transform.h>
#include <qul/model.h>
#include <qul/object.h>
#include <qul/private/resources.h>
#include <qul/property.h>
#include <qul/signal.h>
#include <qul/timer.h>

#include <cstdint>
#include <string>
#include <vector>

namespace Qul {
namespace Private {
namespace Items {

using PlatformInterface::Rect;
using PlatformInterface::Rgba32;

struct Item;

// What an item paints with: the device, the part of it to paint (in device pixels), the opacity (0 to 256) and the
// mapping from the item's coordinates to the device's.
struct PaintContext {
    PlatformInterface::DrawingDevice *device = nullptr;
    Rect clip;
    int opacity = 256;
    PlatformInterface::Transform transform;
};

// Runs when a property that changes how an item looks changes: the engine repaints the item.
struct VisualObserver : Observer {
    explicit VisualObserver(Item *item) : m_item(item) {}
    void run() override;

private:
    Item *m_item;
};

// The base of every visual type: Item in QML.
struct Item : Object {
    // Where the scale and rotation of an item are centered.
    enum TransformOrigin { TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };

    Item();
    virtual ~Item();

    Property<qreal> x;
    Property<qreal> y;
    Property<qreal> z;
    Property<qreal> width;
    Property<qreal> height;
    Property<qreal> implicitWidth;
    Property<qreal> implicitHeight;
    Property<qreal> opacity;
    Property<qreal> rotation;
    Property<qreal> scale;
    Property<int> transformOrigin;
    Property<bool> visible;
    Property<bool> enabled;
    Property<bool> clip;
    Property<std::string> state;

    // The parent item; the compiled code sets it once.
    Item *parentItem() const { return m_parent; }
    // Makes the item a child of parent, after its other children (or after the child after, if given).
    void setParentItem(Item *parent, Item *after = nullptr);

    Item *firstChild() const { return m_firstChild; }
    Item *nextSibling() const { return m_next; }
    int childCount() const;

    // Maps a point in this item's coordinates to the scene's; and back.
    PlatformInterface::PointF mapToScene(qreal px, qreal py) const;
    PlatformInterface::Transform sceneTransform() const;
    // The mapping from this item's coordinates to its parent's: position, scale and rotation.
    PlatformInterface::Transform localTransform() const;
    // The area the item paints, in its own coordinates.
    virtual PlatformInterface::RectF boundingRect() const;
    // Returns false for items that positioners such as Row and Column leave out, like a Repeater.
    virtual bool isPositioned() const { return true; }
    // Called when a child is added to or removed from the item.
    virtual void childrenChanged() {}

    // Width and height that follow implicitWidth and implicitHeight until they are set; the types that have an
    // implicit size call it in their constructors.
    void bindSizeToImplicitSize();

    // Paints the item, without its children.
    virtual void paint(PaintContext &context);
    // Reads the properties that change how the item looks, so that the engine repaints it when they change.
    virtual void trackVisualProperties();
    // Returns true if the item takes touch events at the point, in its own coordinates.
    virtual bool acceptsTouchAt(qreal px, qreal py) const;
    // A touch event: touchState is one of TouchPoint::State, in the item's coordinates.
    virtual void touchEvent(int touchState, qreal px, qreal py);
    // The touch went to another item, or was cancelled.
    virtual void touchCancel();

    // Engine bookkeeping.
    Rect m_lastSceneRect;
    PlatformInterface::Transform m_lastTransform;
    qreal m_lastOpacity = -1;
    bool m_visualDirty = true;
    VisualObserver m_visualObserver;

private:
    Item *m_parent = nullptr;
    Item *m_firstChild = nullptr;
    Item *m_lastChild = nullptr;
    Item *m_next = nullptr;
    Item *m_prev = nullptr;
};

// The border of a Rectangle.
struct Border {
    Property<qreal> width;
    Property<Rgba32> color{Rgba32(0, 0, 0, 255)};
};

// A filled rectangle with an optional border and rounded corners.
struct Rectangle : Item {
    Rectangle();
    Property<Rgba32> color{Rgba32(255, 255, 255, 255)};
    Property<qreal> radius;
    Border border;

    void paint(PaintContext &context) override;
    void trackVisualProperties() override;
};

// The font that a Text uses, as QML names it; the engine finds the baked font nearest to it.
struct Font {
    Property<std::string> family;
    Property<int> pixelSize{-1};
    Property<qreal> pointSize{-1};
    Property<bool> bold;
    Property<bool> italic;
};

// One line of text, or several when it wraps or holds newlines.
struct Text : Item {
    enum HAlignment { AlignLeft = 1, AlignRight = 2, AlignHCenter = 4, AlignJustify = 8 };
    enum VAlignment { AlignTop = 0x20, AlignBottom = 0x40, AlignVCenter = 0x80 };
    enum WrapMode { NoWrap = 0, WordWrap = 1, WrapAnywhere = 3, Wrap = 4 };
    enum TextElideMode { ElideLeft = 0, ElideRight = 1, ElideMiddle = 2, ElideNone = 3 };

    Text();
    Property<std::string> text;
    Property<Rgba32> color{Rgba32(0, 0, 0, 255)};
    Property<int> horizontalAlignment{AlignLeft};
    Property<int> verticalAlignment{AlignTop};
    Property<int> wrapMode{NoWrap};
    Property<int> elide{ElideNone};
    Font font;

    // The baked font that the text uses now.
    const FontData *fontData() const;
    PlatformInterface::RectF boundingRect() const override;

    void paint(PaintContext &context) override;
    void trackVisualProperties() override;

    // Splits text into the lines that are drawn, at newlines and, with wrapping, at maxWidth (<= 0 for none).
    static std::vector<std::string> layoutLines(const FontData *font, const std::string &text, int wrapMode,
                                                qreal maxWidth);
    // The advance of text in font, in pixels.
    static int textWidth(const FontData *font, const char *text, std::size_t length);
};

// An image that ntqmltocpp baked.
struct Image : Item {
    enum FillMode { Stretch, PreserveAspectFit, PreserveAspectCrop, Tile, TileVertically, TileHorizontally, Pad };
    enum HAlignment { AlignLeft = 1, AlignRight = 2, AlignHCenter = 4 };
    enum VAlignment { AlignTop = 0x20, AlignBottom = 0x40, AlignVCenter = 0x80 };

    Image();
    Property<std::string> source;
    Property<int> fillMode{Stretch};
    Property<int> horizontalAlignment{AlignHCenter};
    Property<int> verticalAlignment{AlignVCenter};
    Property<bool> smooth{true};

    const ImageData *imageData() const;

    void paint(PaintContext &context) override;
    void trackVisualProperties() override;

protected:
    // Draws the image with its alpha as a mask of color, for ColorizedImage.
    void paintImage(PaintContext &context, bool colorize, Rgba32 color);
};

// An image whose alpha channel is drawn in one color.
struct ColorizedImage : Image {
    Property<Rgba32> color{Rgba32(0, 0, 0, 255)};
    void paint(PaintContext &context) override;
    void trackVisualProperties() override;
};

// The mouse or touch event of a MouseArea's signals.
struct MouseEvent {
    qreal x = 0;
    qreal y = 0;
    bool accepted = true;
    bool wasHeld = false;
    int button = 1;
    int buttons = 1;
    bool operator==(const MouseEvent &o) const { return x == o.x && y == o.y && accepted == o.accepted; }
};

// Takes touches in its area.
struct MouseArea : Item {
    MouseArea();
    Property<bool> pressed;
    Property<bool> containsMouse;
    Property<qreal> mouseX;
    Property<qreal> mouseY;
    Property<bool> preventStealing;
    Property<bool> propagateComposedEvents;

    Signal<void(MouseEvent mouse)> sigPressed;
    Signal<void(MouseEvent mouse)> sigReleased;
    Signal<void(MouseEvent mouse)> sigClicked;
    Signal<void(MouseEvent mouse)> sigPositionChanged;
    Signal<void()> sigCanceled;

    bool acceptsTouchAt(qreal px, qreal py) const override;
    void touchEvent(int touchState, qreal px, qreal py) override;
    void touchCancel() override;
};

// Positions its children one after another.
struct Positioner : Item {
    explicit Positioner(bool horizontal);
    ~Positioner() override;
    Property<qreal> spacing;
    Property<qreal> padding;
    // Lays the children out again.
    void relayout();
    void childrenChanged() override;

private:
    struct LayoutObserver : Observer {
        explicit LayoutObserver(Positioner *p) : positioner(p) {}
        void run() override { positioner->relayout(); }
        Positioner *positioner;
    };
    LayoutObserver m_layout;
    bool m_horizontal;
};

struct Row : Positioner {
    Row() : Positioner(true) {}
};

struct Column : Positioner {
    Column() : Positioner(false) {}
};

// Makes an item from a delegate for each item of a model. The items are made children of the Repeater's parent,
// after it. ntqmltocpp makes a subclass that implements createDelegate().
struct Repeater : Item {
    Repeater();
    ~Repeater() override;

    // The model when it is a number: that many items.
    Property<int> model;
    // The number of items made.
    Property<int> count;

    // The model when it is a ListModel; it replaces the number.
    void setListModel(ListModelBase *model);
    ListModelBase *listModel() const { return m_listModel; }

    Item *itemAt(int index) const;
    bool isPositioned() const override { return false; }

    // Makes the item for index; the subclass implements it.
    virtual Item *createDelegate(int index) = 0;
    // Tells the item for index that the data of the model changed.
    virtual void updateDelegate(Item *item, int index) {
        QUL_UNUSED(item);
        QUL_UNUSED(index);
    }

    // Makes the items again.
    void rebuild();

    Signal<void(int index, Item *item)> sigItemAdded;
    Signal<void(int index, Item *item)> sigItemRemoved;

private:
    struct ModelObserver : Observer {
        explicit ModelObserver(Repeater *r) : repeater(r) {}
        void run() override { repeater->rebuild(); }
        Repeater *repeater;
    };
    ModelObserver m_modelObserver;
    ListModelBase *m_listModel = nullptr;
    void *m_resetConnection = nullptr;
    void *m_changeConnection = nullptr;
    std::vector<Item *> m_items;
};

// Emits triggered after interval milliseconds, once or repeatedly.
struct Timer : Object, TimerBase {
    Timer();
    ~Timer() override;
    Property<int> interval{1000};
    Property<bool> running;
    Property<bool> repeat;
    Property<bool> triggeredOnStart;
    Signal<void()> sigTriggered;

    void start() { running.setValue(true); }
    void stop() { running.setValue(false); }
    void restart();

    void fire(uint64_t time) override;

private:
    struct RunningObserver : Observer {
        explicit RunningObserver(Timer *t) : timer(t) {}
        void run() override;
        Timer *timer;
    };
    RunningObserver m_observer;
};

} // namespace Items
} // namespace Private
} // namespace Qul
