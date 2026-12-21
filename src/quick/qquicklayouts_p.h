// MIT License - see LICENSE
#pragma once

#include "qquickitem_p.h"

#include <QtCore/qpointer.h>
#include <QtQuick/qquickitem.h>

#include <limits>

class QQuickLayout;

// The Layout attached object: what an item asks of the layout that holds it.
class QQuickLayoutAttached : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal minimumWidth READ minimumWidth WRITE setMinimumWidth NOTIFY minimumWidthChanged)
    Q_PROPERTY(qreal minimumHeight READ minimumHeight WRITE setMinimumHeight NOTIFY minimumHeightChanged)
    Q_PROPERTY(qreal preferredWidth READ preferredWidth WRITE setPreferredWidth NOTIFY preferredWidthChanged)
    Q_PROPERTY(qreal preferredHeight READ preferredHeight WRITE setPreferredHeight NOTIFY preferredHeightChanged)
    Q_PROPERTY(qreal maximumWidth READ maximumWidth WRITE setMaximumWidth NOTIFY maximumWidthChanged)
    Q_PROPERTY(qreal maximumHeight READ maximumHeight WRITE setMaximumHeight NOTIFY maximumHeightChanged)
    Q_PROPERTY(bool fillWidth READ fillWidth WRITE setFillWidth NOTIFY fillWidthChanged)
    Q_PROPERTY(bool fillHeight READ fillHeight WRITE setFillHeight NOTIFY fillHeightChanged)
    Q_PROPERTY(int row READ row WRITE setRow NOTIFY rowChanged)
    Q_PROPERTY(int column READ column WRITE setColumn NOTIFY columnChanged)
    Q_PROPERTY(int rowSpan READ rowSpan WRITE setRowSpan NOTIFY rowSpanChanged)
    Q_PROPERTY(int columnSpan READ columnSpan WRITE setColumnSpan NOTIFY columnSpanChanged)
    Q_PROPERTY(Qt::Alignment alignment READ alignment WRITE setAlignment NOTIFY alignmentChanged)
    Q_PROPERTY(int horizontalStretchFactor READ horizontalStretchFactor WRITE setHorizontalStretchFactor NOTIFY
                   horizontalStretchFactorChanged)
    Q_PROPERTY(int verticalStretchFactor READ verticalStretchFactor WRITE setVerticalStretchFactor NOTIFY
                   verticalStretchFactorChanged)
    Q_PROPERTY(qreal margins READ margins WRITE setMargins NOTIFY marginsChanged)
    Q_PROPERTY(qreal leftMargin READ leftMargin WRITE setLeftMargin RESET resetLeftMargin NOTIFY leftMarginChanged)
    Q_PROPERTY(qreal topMargin READ topMargin WRITE setTopMargin RESET resetTopMargin NOTIFY topMarginChanged)
    Q_PROPERTY(qreal rightMargin READ rightMargin WRITE setRightMargin RESET resetRightMargin NOTIFY rightMarginChanged)
    Q_PROPERTY(
        qreal bottomMargin READ bottomMargin WRITE setBottomMargin RESET resetBottomMargin NOTIFY bottomMarginChanged)

public:
    explicit QQuickLayoutAttached(QObject *object);

    qreal minimumWidth() const { return m_minimumWidth >= 0 ? m_minimumWidth : 0; }
    bool isMinimumWidthSet() const { return m_minimumWidth >= 0; }
    void setMinimumWidth(qreal width);
    qreal minimumHeight() const { return m_minimumHeight >= 0 ? m_minimumHeight : 0; }
    bool isMinimumHeightSet() const { return m_minimumHeight >= 0; }
    void setMinimumHeight(qreal height);
    qreal preferredWidth() const { return m_preferredWidth; }
    void setPreferredWidth(qreal width);
    qreal preferredHeight() const { return m_preferredHeight; }
    void setPreferredHeight(qreal height);
    qreal maximumWidth() const { return m_maximumWidth >= 0 ? m_maximumWidth : std::numeric_limits<qreal>::infinity(); }
    bool isMaximumWidthSet() const { return m_maximumWidth >= 0; }
    void setMaximumWidth(qreal width);
    qreal maximumHeight() const {
        return m_maximumHeight >= 0 ? m_maximumHeight : std::numeric_limits<qreal>::infinity();
    }
    bool isMaximumHeightSet() const { return m_maximumHeight >= 0; }
    void setMaximumHeight(qreal height);
    bool fillWidth() const;
    void setFillWidth(bool fill);
    bool isFillWidthSet() const { return m_fillWidthSet; }
    bool fillHeight() const;
    void setFillHeight(bool fill);
    bool isFillHeightSet() const { return m_fillHeightSet; }
    int row() const { return m_row; }
    void setRow(int row);
    int column() const { return m_column; }
    void setColumn(int column);
    int rowSpan() const { return m_rowSpan; }
    void setRowSpan(int span);
    int columnSpan() const { return m_columnSpan; }
    void setColumnSpan(int span);
    Qt::Alignment alignment() const { return m_alignment; }
    void setAlignment(Qt::Alignment alignment);
    int horizontalStretchFactor() const { return m_horizontalStretch; }
    void setHorizontalStretchFactor(int factor);
    int verticalStretchFactor() const { return m_verticalStretch; }
    void setVerticalStretchFactor(int factor);
    qreal margins() const { return m_margins; }
    void setMargins(qreal margins);
    qreal leftMargin() const { return m_leftSet ? m_left : m_margins; }
    void setLeftMargin(qreal margin);
    void resetLeftMargin();
    qreal topMargin() const { return m_topSet ? m_top : m_margins; }
    void setTopMargin(qreal margin);
    void resetTopMargin();
    qreal rightMargin() const { return m_rightSet ? m_right : m_margins; }
    void setRightMargin(qreal margin);
    void resetRightMargin();
    qreal bottomMargin() const { return m_bottomSet ? m_bottom : m_margins; }
    void setBottomMargin(qreal margin);
    void resetBottomMargin();

signals:
    void minimumWidthChanged() { emitSignal(&QQuickLayoutAttached::minimumWidthChanged); }
    void minimumHeightChanged() { emitSignal(&QQuickLayoutAttached::minimumHeightChanged); }
    void preferredWidthChanged() { emitSignal(&QQuickLayoutAttached::preferredWidthChanged); }
    void preferredHeightChanged() { emitSignal(&QQuickLayoutAttached::preferredHeightChanged); }
    void maximumWidthChanged() { emitSignal(&QQuickLayoutAttached::maximumWidthChanged); }
    void maximumHeightChanged() { emitSignal(&QQuickLayoutAttached::maximumHeightChanged); }
    void fillWidthChanged() { emitSignal(&QQuickLayoutAttached::fillWidthChanged); }
    void fillHeightChanged() { emitSignal(&QQuickLayoutAttached::fillHeightChanged); }
    void rowChanged() { emitSignal(&QQuickLayoutAttached::rowChanged); }
    void columnChanged() { emitSignal(&QQuickLayoutAttached::columnChanged); }
    void rowSpanChanged() { emitSignal(&QQuickLayoutAttached::rowSpanChanged); }
    void columnSpanChanged() { emitSignal(&QQuickLayoutAttached::columnSpanChanged); }
    void alignmentChanged() { emitSignal(&QQuickLayoutAttached::alignmentChanged); }
    void horizontalStretchFactorChanged() { emitSignal(&QQuickLayoutAttached::horizontalStretchFactorChanged); }
    void verticalStretchFactorChanged() { emitSignal(&QQuickLayoutAttached::verticalStretchFactorChanged); }
    void marginsChanged() { emitSignal(&QQuickLayoutAttached::marginsChanged); }
    void leftMarginChanged() { emitSignal(&QQuickLayoutAttached::leftMarginChanged); }
    void topMarginChanged() { emitSignal(&QQuickLayoutAttached::topMarginChanged); }
    void rightMarginChanged() { emitSignal(&QQuickLayoutAttached::rightMarginChanged); }
    void bottomMarginChanged() { emitSignal(&QQuickLayoutAttached::bottomMarginChanged); }

private:
    void invalidate();

    qreal m_minimumWidth = -1;  // Not set.
    qreal m_minimumHeight = -1; // Not set.
    qreal m_preferredWidth = -1;
    qreal m_preferredHeight = -1;
    qreal m_maximumWidth = -1;  // Not set.
    qreal m_maximumHeight = -1; // Not set.
    bool m_fillWidth = false;
    bool m_fillHeight = false;
    bool m_fillWidthSet = false;
    bool m_fillHeightSet = false;
    int m_row = -1;
    int m_column = -1;
    int m_rowSpan = 1;
    int m_columnSpan = 1;
    Qt::Alignment m_alignment;
    int m_horizontalStretch = -1;
    int m_verticalStretch = -1;
    qreal m_margins = 0;
    qreal m_left = 0;
    qreal m_top = 0;
    qreal m_right = 0;
    qreal m_bottom = 0;
    bool m_leftSet = false;
    bool m_topSet = false;
    bool m_rightSet = false;
    bool m_bottomSet = false;
};

// The base of RowLayout, ColumnLayout, GridLayout and StackLayout: sizes and places its visible children.
class QQuickLayout : public QQuickItem, public QQuickItemChangeListener {
    Q_OBJECT

public:
    explicit QQuickLayout(QQuickItem *parent = nullptr);
    ~QQuickLayout() override;

    static QQuickLayoutAttached *qmlAttachedProperties(QObject *object);

    // Rearranges the items now, or at the next frame.
    void invalidate();

    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemVisibilityChanged(QQuickItem *item) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemSiblingOrderChanged(QQuickItem *item) override;
    void itemDestroyed(QQuickItem *item) override;

    // The sizes an item asks for, along one axis: its Layout attached properties, or its implicit size.
    struct Hints {
        qreal minimum = 0;
        qreal preferred = 0;
        qreal maximum = 0;
        bool fill = false;
        int stretch = -1;
        qreal marginBefore = 0;
        qreal marginAfter = 0;
    };
    static Hints hints(QQuickItem *item, Qt::Orientation orientation);
    // The hints of the cell that holds an item with the hints `h`: its margins are a part of the sizes.
    static Hints cellHints(Hints h);
    // Sizes the cells of `items` along one axis within `available`.
    static QList<qreal> distribute(const QList<Hints> &items, qreal available, qreal spacing);

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void updatePolish() override;

    // Places the items within `rect`, and returns the implicit size of the layout.
    virtual QSizeF arrange(const QList<QQuickItem *> &items, const QRectF &rect) = 0;
    // Items that a layout leaves out: those that are not visible, unless the layout keeps them.
    virtual bool includes(QQuickItem *item) const { return item->isVisible(); }
    // The smallest and the largest size that the items of the layout allow it along one axis.
    struct Limits {
        qreal minimum = 0;
        qreal maximum = std::numeric_limits<qreal>::infinity();
        bool operator==(const Limits &other) const { return minimum == other.minimum && maximum == other.maximum; }
    };
    virtual Limits limits(Qt::Orientation orientation) const = 0;
    // Places `item` in `cell`, by its hints and alignment, which `direction` mirrors.
    static void place(QQuickItem *item, const QRectF &cell, Qt::Alignment defaultAlignment,
                      Qt::LayoutDirection direction);
    QList<QQuickItem *> layoutItems() const;

private:
    void rearrange();
    void updateLimits();
    void watch(QQuickItem *child, bool on);

    bool m_inLayout = false;
    Limits m_widthLimits;
    Limits m_heightLimits;
};

class QQuickLinearLayout : public QQuickLayout {
    Q_OBJECT
    Q_PROPERTY(qreal spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(
        Qt::LayoutDirection layoutDirection READ layoutDirection WRITE setLayoutDirection NOTIFY layoutDirectionChanged)
    Q_PROPERTY(bool uniformCellSizes READ uniformCellSizes WRITE setUniformCellSizes NOTIFY uniformCellSizesChanged)

public:
    QQuickLinearLayout(Qt::Orientation orientation, QQuickItem *parent);

    qreal spacing() const { return m_spacing; }
    void setSpacing(qreal spacing);
    Qt::LayoutDirection layoutDirection() const { return m_direction; }
    void setLayoutDirection(Qt::LayoutDirection direction);
    bool uniformCellSizes() const { return m_uniform; }
    void setUniformCellSizes(bool uniform);

signals:
    void spacingChanged() { emitSignal(&QQuickLinearLayout::spacingChanged); }
    void layoutDirectionChanged() { emitSignal(&QQuickLinearLayout::layoutDirectionChanged); }
    void uniformCellSizesChanged() { emitSignal(&QQuickLinearLayout::uniformCellSizesChanged); }

protected:
    QSizeF arrange(const QList<QQuickItem *> &items, const QRectF &rect) override;
    Limits limits(Qt::Orientation orientation) const override;

private:
    Qt::Orientation m_orientation;
    qreal m_spacing = 5;
    Qt::LayoutDirection m_direction = Qt::LeftToRight;
    bool m_uniform = false;
};

class QQuickRowLayout : public QQuickLinearLayout {
    Q_OBJECT

public:
    explicit QQuickRowLayout(QQuickItem *parent = nullptr) : QQuickLinearLayout(Qt::Horizontal, parent) {}
};

class QQuickColumnLayout : public QQuickLinearLayout {
    Q_OBJECT

public:
    explicit QQuickColumnLayout(QQuickItem *parent = nullptr) : QQuickLinearLayout(Qt::Vertical, parent) {}
};

class QQuickGridLayout : public QQuickLayout {
    Q_OBJECT
    Q_PROPERTY(qreal columnSpacing READ columnSpacing WRITE setColumnSpacing NOTIFY columnSpacingChanged)
    Q_PROPERTY(qreal rowSpacing READ rowSpacing WRITE setRowSpacing NOTIFY rowSpacingChanged)
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(int rows READ rows WRITE setRows NOTIFY rowsChanged)
    Q_PROPERTY(Flow flow READ flow WRITE setFlow NOTIFY flowChanged)
    Q_PROPERTY(
        Qt::LayoutDirection layoutDirection READ layoutDirection WRITE setLayoutDirection NOTIFY layoutDirectionChanged)
    Q_PROPERTY(bool uniformCellWidths READ uniformCellWidths WRITE setUniformCellWidths NOTIFY uniformCellWidthsChanged)
    Q_PROPERTY(
        bool uniformCellHeights READ uniformCellHeights WRITE setUniformCellHeights NOTIFY uniformCellHeightsChanged)

public:
    enum Flow { LeftToRight, TopToBottom };
    Q_ENUM(Flow)

    explicit QQuickGridLayout(QQuickItem *parent = nullptr);

    qreal columnSpacing() const { return m_columnSpacing; }
    void setColumnSpacing(qreal spacing);
    qreal rowSpacing() const { return m_rowSpacing; }
    void setRowSpacing(qreal spacing);
    int columns() const { return m_columns; }
    void setColumns(int columns);
    int rows() const { return m_rows; }
    void setRows(int rows);
    Flow flow() const { return m_flow; }
    void setFlow(Flow flow);
    Qt::LayoutDirection layoutDirection() const { return m_direction; }
    void setLayoutDirection(Qt::LayoutDirection direction);
    bool uniformCellWidths() const { return m_uniformWidths; }
    void setUniformCellWidths(bool uniform);
    bool uniformCellHeights() const { return m_uniformHeights; }
    void setUniformCellHeights(bool uniform);

signals:
    void columnSpacingChanged() { emitSignal(&QQuickGridLayout::columnSpacingChanged); }
    void rowSpacingChanged() { emitSignal(&QQuickGridLayout::rowSpacingChanged); }
    void columnsChanged() { emitSignal(&QQuickGridLayout::columnsChanged); }
    void rowsChanged() { emitSignal(&QQuickGridLayout::rowsChanged); }
    void flowChanged() { emitSignal(&QQuickGridLayout::flowChanged); }
    void layoutDirectionChanged() { emitSignal(&QQuickGridLayout::layoutDirectionChanged); }
    void uniformCellWidthsChanged() { emitSignal(&QQuickGridLayout::uniformCellWidthsChanged); }
    void uniformCellHeightsChanged() { emitSignal(&QQuickGridLayout::uniformCellHeightsChanged); }

protected:
    QSizeF arrange(const QList<QQuickItem *> &items, const QRectF &rect) override;
    Limits limits(Qt::Orientation orientation) const override;

private:
    qreal m_columnSpacing = 5;
    qreal m_rowSpacing = 5;
    int m_columns = -1;
    int m_rows = -1;
    Flow m_flow = LeftToRight;
    Qt::LayoutDirection m_direction = Qt::LeftToRight;
    bool m_uniformWidths = false;
    bool m_uniformHeights = false;
};

class QQuickStackLayout : public QQuickLayout {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)

public:
    explicit QQuickStackLayout(QQuickItem *parent = nullptr);

    int count() const { return m_count; }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    Q_INVOKABLE QQuickItem *itemAt(int index) const;

signals:
    void countChanged() { emitSignal(&QQuickStackLayout::countChanged); }
    void currentIndexChanged() { emitSignal(&QQuickStackLayout::currentIndexChanged); }

protected:
    QSizeF arrange(const QList<QQuickItem *> &items, const QRectF &rect) override;
    Limits limits(Qt::Orientation orientation) const override;
    bool includes(QQuickItem *) const override { return true; }
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void updateVisibility();

    int m_count = 0;
    int m_currentIndex = -1;
    bool m_explicitIndex = false;
};
