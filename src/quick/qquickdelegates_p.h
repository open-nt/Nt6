// MIT License - see LICENSE
#pragma once

#include "qquickcontrol_p.h"

// ItemDelegate: a row of a view that can be clicked.
class QQuickItemDelegate : public QQuickAbstractButton {
    Q_OBJECT
    Q_PROPERTY(bool highlighted READ isHighlighted WRITE setHighlighted NOTIFY highlightedChanged)

public:
    explicit QQuickItemDelegate(QQuickItem *parent = nullptr);
    bool isHighlighted() const { return m_highlighted; }
    void setHighlighted(bool highlighted);

signals:
    void highlightedChanged() { emitSignal(&QQuickItemDelegate::highlightedChanged); }

protected:
    void buttonChange() override;
    QColor defaultLabelColor() const override;
    // Item delegates with an indicator keep it at the right-hand end.
    QRectF contentRect() const override;
    void layoutIndicator() override;

private:
    bool m_highlighted = false;
};

// CheckDelegate: an item delegate with a check box.
class QQuickCheckDelegate : public QQuickItemDelegate {
    Q_OBJECT
    Q_PROPERTY(bool tristate READ isTristate WRITE setTristate NOTIFY tristateChanged)
    Q_PROPERTY(Qt::CheckState checkState READ checkState WRITE setCheckState NOTIFY checkStateChanged)

public:
    explicit QQuickCheckDelegate(QQuickItem *parent = nullptr);
    bool isTristate() const { return m_tristate; }
    void setTristate(bool tristate);
    Qt::CheckState checkState() const { return m_checkState; }
    void setCheckState(Qt::CheckState state);

signals:
    void tristateChanged() { emitSignal(&QQuickCheckDelegate::tristateChanged); }
    void checkStateChanged() { emitSignal(&QQuickCheckDelegate::checkStateChanged); }

protected:
    void nextCheckState() override;
    void buttonChange() override;

private:
    bool m_tristate = false;
    Qt::CheckState m_checkState = Qt::Unchecked;
    bool m_syncing = false;
};

// RadioDelegate: an item delegate with a radio button.
class QQuickRadioDelegate : public QQuickItemDelegate {
    Q_OBJECT

public:
    explicit QQuickRadioDelegate(QQuickItem *parent = nullptr);
};

// SwitchDelegate: an item delegate with a switch.
class QQuickSwitchDelegate : public QQuickItemDelegate {
    Q_OBJECT
    Q_PROPERTY(qreal position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(qreal visualPosition READ visualPosition NOTIFY visualPositionChanged)

public:
    explicit QQuickSwitchDelegate(QQuickItem *parent = nullptr);
    qreal position() const { return m_position; }
    void setPosition(qreal position);
    qreal visualPosition() const { return m_position; }

signals:
    void positionChanged() { emitSignal(&QQuickSwitchDelegate::positionChanged); }
    void visualPositionChanged() { emitSignal(&QQuickSwitchDelegate::visualPositionChanged); }

protected:
    void buttonChange() override;

private:
    qreal m_position = 0;
};

// DelayButton: a button that must be held down for a while to act.
class QQuickDelayButton : public QQuickButton {
    Q_OBJECT
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged)

public:
    explicit QQuickDelayButton(QQuickItem *parent = nullptr);
    int delay() const { return m_delay; }
    void setDelay(int delay);
    qreal progress() const { return m_progress; }
    void setProgress(qreal progress);

signals:
    void delayChanged() { emitSignal(&QQuickDelayButton::delayChanged); }
    void progressChanged() { emitSignal(&QQuickDelayButton::progressChanged); }
    void activated() { emitSignal(&QQuickDelayButton::activated); }

protected:
    void buttonChange() override;
    void nextCheckState() override;
    void paintBackground(QPainter *painter, const QSizeF &size) override;

private:
    void tick();

    int m_delay = 300;
    qreal m_progress = 0;
    QTimer m_timer;
    bool m_wasDown = false;
    bool m_activatedInPress = false;
};

// ToolSeparator: a line between groups of tool buttons.
class QQuickToolSeparator : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(Qt::Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool horizontal READ isHorizontal NOTIFY orientationChanged)
    Q_PROPERTY(bool vertical READ isVertical NOTIFY orientationChanged)

public:
    explicit QQuickToolSeparator(QQuickItem *parent = nullptr);
    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);
    bool isHorizontal() const { return m_orientation == Qt::Horizontal; }
    bool isVertical() const { return m_orientation == Qt::Vertical; }

signals:
    void orientationChanged() { emitSignal(&QQuickToolSeparator::orientationChanged); }

private:
    void sizeLine();
    Qt::Orientation m_orientation = Qt::Vertical;
};

// MenuSeparator: a line between groups of menu items.
class QQuickMenuSeparator : public QQuickControl {
    Q_OBJECT

public:
    explicit QQuickMenuSeparator(QQuickItem *parent = nullptr);
};

class QQuickRangeSlider;

// One of the two ends of a RangeSlider.
class QQuickRangeSliderNode : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)
    Q_PROPERTY(qreal visualPosition READ visualPosition NOTIFY visualPositionChanged)
    Q_PROPERTY(QQuickItem *handle READ handle WRITE setHandle NOTIFY handleChanged)
    Q_PROPERTY(bool pressed READ isPressed WRITE setPressed NOTIFY pressedChanged)
    Q_PROPERTY(bool hovered READ isHovered NOTIFY hoveredChanged)
    Q_PROPERTY(qreal implicitHandleWidth READ implicitHandleWidth NOTIFY implicitHandleWidthChanged)
    Q_PROPERTY(qreal implicitHandleHeight READ implicitHandleHeight NOTIFY implicitHandleHeightChanged)

public:
    QQuickRangeSliderNode(qreal value, QQuickRangeSlider *slider);

    qreal value() const { return m_value; }
    void setValue(qreal value);
    qreal position() const;
    qreal visualPosition() const;
    QQuickItem *handle() const { return m_handle; }
    void setHandle(QQuickItem *handle);
    bool isPressed() const { return m_pressed; }
    void setPressed(bool pressed);
    bool isHovered() const { return m_hovered; }
    void setHovered(bool hovered);
    qreal implicitHandleWidth() const { return m_handle ? m_handle->implicitWidth() : 0; }
    qreal implicitHandleHeight() const { return m_handle ? m_handle->implicitHeight() : 0; }

    // Sets the value without keeping it on its side of the other node, as setValues() does.
    void setValueUnchecked(qreal value);
    bool ownHandle = false;

    Q_INVOKABLE void increase();
    Q_INVOKABLE void decrease();

signals:
    void valueChanged() { emitSignal(&QQuickRangeSliderNode::valueChanged); }
    void positionChanged() { emitSignal(&QQuickRangeSliderNode::positionChanged); }
    void visualPositionChanged() { emitSignal(&QQuickRangeSliderNode::visualPositionChanged); }
    void handleChanged() { emitSignal(&QQuickRangeSliderNode::handleChanged); }
    void pressedChanged() { emitSignal(&QQuickRangeSliderNode::pressedChanged); }
    void hoveredChanged() { emitSignal(&QQuickRangeSliderNode::hoveredChanged); }
    void implicitHandleWidthChanged() { emitSignal(&QQuickRangeSliderNode::implicitHandleWidthChanged); }
    void implicitHandleHeightChanged() { emitSignal(&QQuickRangeSliderNode::implicitHandleHeightChanged); }
    void moved() { emitSignal(&QQuickRangeSliderNode::moved); }

private:
    QQuickRangeSlider *m_slider;
    qreal m_value;
    QPointer<QQuickItem> m_handle;
    bool m_pressed = false;
    bool m_hovered = false;
};

// RangeSlider: picks a range with two handles.
class QQuickRangeSlider : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(qreal from READ from WRITE setFrom NOTIFY fromChanged)
    Q_PROPERTY(qreal to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(QQuickRangeSliderNode *first READ first CONSTANT)
    Q_PROPERTY(QQuickRangeSliderNode *second READ second CONSTANT)
    Q_PROPERTY(qreal stepSize READ stepSize WRITE setStepSize NOTIFY stepSizeChanged)
    Q_PROPERTY(SnapMode snapMode READ snapMode WRITE setSnapMode NOTIFY snapModeChanged)
    Q_PROPERTY(Qt::Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool horizontal READ isHorizontal NOTIFY orientationChanged)
    Q_PROPERTY(bool vertical READ isVertical NOTIFY orientationChanged)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)

public:
    enum SnapMode { NoSnap, SnapAlways, SnapOnRelease };
    Q_ENUM(SnapMode)

    explicit QQuickRangeSlider(QQuickItem *parent = nullptr);

    qreal from() const { return m_from; }
    void setFrom(qreal from);
    qreal to() const { return m_to; }
    void setTo(qreal to);
    QQuickRangeSliderNode *first() const { return m_first; }
    QQuickRangeSliderNode *second() const { return m_second; }
    qreal stepSize() const { return m_stepSize; }
    void setStepSize(qreal step);
    SnapMode snapMode() const { return m_snapMode; }
    void setSnapMode(SnapMode mode);
    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);
    bool isHorizontal() const { return m_orientation == Qt::Horizontal; }
    bool isVertical() const { return m_orientation == Qt::Vertical; }
    bool live() const { return m_live; }
    void setLive(bool live);

    Q_INVOKABLE void setValues(qreal firstValue, qreal secondValue);
    Q_INVOKABLE qreal valueAt(qreal position) const;

    // Keeps \a value inside the range and on its side of the other node.
    qreal bound(const QQuickRangeSliderNode *node, qreal value) const;
    qreal positionOf(qreal value) const;
    qreal snapped(qreal value) const;
    qreal step() const;
    void nodeChange();

signals:
    void fromChanged() { emitSignal(&QQuickRangeSlider::fromChanged); }
    void toChanged() { emitSignal(&QQuickRangeSlider::toChanged); }
    void stepSizeChanged() { emitSignal(&QQuickRangeSlider::stepSizeChanged); }
    void snapModeChanged() { emitSignal(&QQuickRangeSlider::snapModeChanged); }
    void orientationChanged() { emitSignal(&QQuickRangeSlider::orientationChanged); }
    void liveChanged() { emitSignal(&QQuickRangeSlider::liveChanged); }

protected:
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;

private:
    QQuickControlVisual *makeKnob(QQuickRangeSliderNode **node);
    qreal positionAt(const QPointF &point) const;
    void layoutHandles();
    void moveNode(QQuickRangeSliderNode *node, qreal value);

    qreal m_from = 0;
    qreal m_to = 1;
    qreal m_stepSize = 0;
    SnapMode m_snapMode = NoSnap;
    Qt::Orientation m_orientation = Qt::Horizontal;
    bool m_live = true;
    QQuickRangeSliderNode *m_first = nullptr;
    QQuickRangeSliderNode *m_second = nullptr;
    QQuickRangeSliderNode *m_pressedNode = nullptr;
    QQuickRangeSliderNode *m_focusNode = nullptr;
    qreal m_pressOffset = 0;
};

// Dial: a round knob that turns to pick a value.
class QQuickDial : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(qreal from READ from WRITE setFrom NOTIFY fromChanged)
    Q_PROPERTY(qreal to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(qreal position READ position NOTIFY positionChanged)
    Q_PROPERTY(qreal angle READ angle NOTIFY angleChanged)
    Q_PROPERTY(qreal startAngle READ startAngle WRITE setStartAngle NOTIFY startAngleChanged)
    Q_PROPERTY(qreal endAngle READ endAngle WRITE setEndAngle NOTIFY endAngleChanged)
    Q_PROPERTY(qreal stepSize READ stepSize WRITE setStepSize NOTIFY stepSizeChanged)
    Q_PROPERTY(SnapMode snapMode READ snapMode WRITE setSnapMode NOTIFY snapModeChanged)
    Q_PROPERTY(InputMode inputMode READ inputMode WRITE setInputMode NOTIFY inputModeChanged)
    Q_PROPERTY(bool wrap READ wrap WRITE setWrap NOTIFY wrapChanged)
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(QQuickItem *handle READ handle WRITE setHandle NOTIFY handleChanged)

public:
    enum SnapMode { NoSnap, SnapAlways, SnapOnRelease };
    Q_ENUM(SnapMode)
    enum InputMode { Circular, Horizontal, Vertical };
    Q_ENUM(InputMode)

    explicit QQuickDial(QQuickItem *parent = nullptr);

    qreal from() const { return m_from; }
    void setFrom(qreal from);
    qreal to() const { return m_to; }
    void setTo(qreal to);
    qreal value() const { return m_value; }
    void setValue(qreal value);
    qreal position() const;
    qreal angle() const;
    qreal startAngle() const { return m_startAngle; }
    void setStartAngle(qreal angle);
    qreal endAngle() const { return m_endAngle; }
    void setEndAngle(qreal angle);
    qreal stepSize() const { return m_stepSize; }
    void setStepSize(qreal step);
    SnapMode snapMode() const { return m_snapMode; }
    void setSnapMode(SnapMode mode);
    InputMode inputMode() const { return m_inputMode; }
    void setInputMode(InputMode mode);
    bool wrap() const { return m_wrap; }
    void setWrap(bool wrap);
    bool isPressed() const { return m_pressed; }
    bool live() const { return m_live; }
    void setLive(bool live);
    QQuickItem *handle() const { return m_handle; }
    void setHandle(QQuickItem *handle);

    Q_INVOKABLE void increase();
    Q_INVOKABLE void decrease();

signals:
    void fromChanged() { emitSignal(&QQuickDial::fromChanged); }
    void toChanged() { emitSignal(&QQuickDial::toChanged); }
    void valueChanged() { emitSignal(&QQuickDial::valueChanged); }
    void positionChanged() { emitSignal(&QQuickDial::positionChanged); }
    void angleChanged() { emitSignal(&QQuickDial::angleChanged); }
    void startAngleChanged() { emitSignal(&QQuickDial::startAngleChanged); }
    void endAngleChanged() { emitSignal(&QQuickDial::endAngleChanged); }
    void stepSizeChanged() { emitSignal(&QQuickDial::stepSizeChanged); }
    void snapModeChanged() { emitSignal(&QQuickDial::snapModeChanged); }
    void inputModeChanged() { emitSignal(&QQuickDial::inputModeChanged); }
    void wrapChanged() { emitSignal(&QQuickDial::wrapChanged); }
    void pressedChanged() { emitSignal(&QQuickDial::pressedChanged); }
    void liveChanged() { emitSignal(&QQuickDial::liveChanged); }
    void handleChanged() { emitSignal(&QQuickDial::handleChanged); }
    void moved() { emitSignal(&QQuickDial::moved); }

protected:
    QSizeF implicitControlSize() const override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    qreal positionAt(const QPointF &point) const;
    qreal snapped(qreal value) const;
    qreal valueAt(qreal position) const { return m_from + (m_to - m_from) * position; }
    void moveTo(qreal value);
    void valueChange(qreal oldPosition, qreal oldAngle);
    void layoutHandle();
    void setPressed(bool pressed);

    qreal m_from = 0;
    qreal m_to = 1;
    qreal m_value = 0;
    qreal m_startAngle = -140;
    qreal m_endAngle = 140;
    qreal m_stepSize = 0;
    SnapMode m_snapMode = NoSnap;
    InputMode m_inputMode = Circular;
    bool m_wrap = false;
    bool m_pressed = false;
    bool m_live = true;
    QPointF m_pressPoint;
    qreal m_pressPosition = 0;
    qreal m_lastPosition = 0;
    QPointer<QQuickItem> m_handle;
    bool m_ownHandle = false;
};

// Tumbler: a spinning wheel of entries with one in the middle current.
class QQuickTumbler : public QQuickControl {
    Q_OBJECT
    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(int visibleItemCount READ visibleItemCount WRITE setVisibleItemCount NOTIFY visibleItemCountChanged)
    Q_PROPERTY(bool wrap READ wrap WRITE setWrap RESET resetWrap NOTIFY wrapChanged)
    Q_PROPERTY(bool moving READ isMoving NOTIFY movingChanged)

public:
    explicit QQuickTumbler(QQuickItem *parent = nullptr);

    QVariant model() const { return m_model; }
    void setModel(const QVariant &model);
    int count() const { return static_cast<int>(m_entries.size()); }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    int visibleItemCount() const { return m_visibleItemCount; }
    void setVisibleItemCount(int count);
    bool wrap() const;
    void setWrap(bool wrap);
    void resetWrap();
    bool isMoving() const { return m_moving; }

    // The text of the entry at \a index.
    Q_INVOKABLE QString textAt(int index) const;
    // The scrolled offset, in entries, of the wheel; the current entry is at the whole part.
    qreal offset() const { return m_offset; }

signals:
    void modelChanged() { emitSignal(&QQuickTumbler::modelChanged); }
    void countChanged() { emitSignal(&QQuickTumbler::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickTumbler::currentIndexChanged); }
    void visibleItemCountChanged() { emitSignal(&QQuickTumbler::visibleItemCountChanged); }
    void wrapChanged() { emitSignal(&QQuickTumbler::wrapChanged); }
    void movingChanged() { emitSignal(&QQuickTumbler::movingChanged); }

protected:
    QSizeF implicitControlSize() const override;
    void componentComplete() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void fontChange() override;

private:
    qreal rowHeight() const;
    void rebuild();
    void setMoving(bool moving);
    void settle();
    int normalized(int index) const;

    QVariant m_model;
    QList<QVariant> m_entries;
    int m_currentIndex = -1;
    int m_pendingIndex = -1;
    int m_visibleItemCount = 5;
    int m_wrap = -1;
    bool m_moving = false;
    bool m_pressed = false;
    qreal m_offset = 0;
    qreal m_pressY = 0;
    qreal m_pressOffset = 0;
};
