// MIT License - see LICENSE
#pragma once

#include "qquickitem_p.h"
#include "qquickstate_p.h"

#include <QtCore/qpointer.h>
#include <QtQuick/qquickitem.h>

// The base of Column, Row, Grid and Flow: places the visible children one after another.
class QQuickBasePositioner : public QQuickItem, public QQuickItemChangeListener {
    Q_OBJECT
    Q_PROPERTY(qreal spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(qreal padding READ padding WRITE setPadding RESET resetPadding NOTIFY paddingChanged)
    Q_PROPERTY(qreal topPadding READ topPadding WRITE setTopPadding RESET resetTopPadding NOTIFY topPaddingChanged)
    Q_PROPERTY(qreal leftPadding READ leftPadding WRITE setLeftPadding RESET resetLeftPadding NOTIFY leftPaddingChanged)
    Q_PROPERTY(
        qreal rightPadding READ rightPadding WRITE setRightPadding RESET resetRightPadding NOTIFY rightPaddingChanged)
    Q_PROPERTY(qreal bottomPadding READ bottomPadding WRITE setBottomPadding RESET resetBottomPadding NOTIFY
                   bottomPaddingChanged)
    Q_PROPERTY(QQuickTransition *populate READ populate WRITE setPopulate NOTIFY populateChanged)
    Q_PROPERTY(QQuickTransition *move READ move WRITE setMove NOTIFY moveChanged)
    Q_PROPERTY(QQuickTransition *add READ add WRITE setAdd NOTIFY addChanged)

public:
    explicit QQuickBasePositioner(QQuickItem *parent = nullptr);
    ~QQuickBasePositioner() override;

    qreal spacing() const { return m_spacing; }
    void setSpacing(qreal spacing);
    qreal padding() const { return m_padding; }
    void setPadding(qreal padding);
    void resetPadding() { setPadding(0); }
    qreal topPadding() const;
    void setTopPadding(qreal padding);
    void resetTopPadding();
    qreal leftPadding() const;
    void setLeftPadding(qreal padding);
    void resetLeftPadding();
    qreal rightPadding() const;
    void setRightPadding(qreal padding);
    void resetRightPadding();
    qreal bottomPadding() const;
    void setBottomPadding(qreal padding);
    void resetBottomPadding();
    QQuickTransition *populate() const { return m_populate; }
    void setPopulate(QQuickTransition *transition);
    QQuickTransition *move() const { return m_move; }
    void setMove(QQuickTransition *transition);
    QQuickTransition *add() const { return m_add; }
    void setAdd(QQuickTransition *transition);

    Q_INVOKABLE void forceLayout();

    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemVisibilityChanged(QQuickItem *item) override;
    void itemImplicitWidthChanged(QQuickItem *item) override;
    void itemImplicitHeightChanged(QQuickItem *item) override;
    void itemSiblingOrderChanged(QQuickItem *item) override;
    void itemDestroyed(QQuickItem *item) override;

signals:
    void spacingChanged() { emitSignal(&QQuickBasePositioner::spacingChanged); }
    void paddingChanged() { emitSignal(&QQuickBasePositioner::paddingChanged); }
    void topPaddingChanged() { emitSignal(&QQuickBasePositioner::topPaddingChanged); }
    void leftPaddingChanged() { emitSignal(&QQuickBasePositioner::leftPaddingChanged); }
    void rightPaddingChanged() { emitSignal(&QQuickBasePositioner::rightPaddingChanged); }
    void bottomPaddingChanged() { emitSignal(&QQuickBasePositioner::bottomPaddingChanged); }
    void populateChanged() { emitSignal(&QQuickBasePositioner::populateChanged); }
    void moveChanged() { emitSignal(&QQuickBasePositioner::moveChanged); }
    void addChanged() { emitSignal(&QQuickBasePositioner::addChanged); }
    void positioningComplete() { emitSignal(&QQuickBasePositioner::positioningComplete); }

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void updatePolish() override;

    // Places the items and returns the size that they take, paddings included.
    virtual QSizeF doPositioning(const QList<QQuickItem *> &items) = 0;
    // True when the layout depends on the width or height of the positioner itself.
    virtual bool dependsOnSize() const { return false; }
    void schedule();

private:
    void layout();
    void watch(QQuickItem *child, bool on);

    qreal m_spacing = 0;
    qreal m_padding = 0;
    qreal m_top = 0;
    qreal m_left = 0;
    qreal m_right = 0;
    qreal m_bottom = 0;
    bool m_topSet = false;
    bool m_leftSet = false;
    bool m_rightSet = false;
    bool m_bottomSet = false;
    bool m_inLayout = false;
    QPointer<QQuickTransition> m_populate;
    QPointer<QQuickTransition> m_move;
    QPointer<QQuickTransition> m_add;
};

class QQuickColumn : public QQuickBasePositioner {
    Q_OBJECT
public:
    explicit QQuickColumn(QQuickItem *parent = nullptr);
    ~QQuickColumn() override;

protected:
    QSizeF doPositioning(const QList<QQuickItem *> &items) override;
};

class QQuickRow : public QQuickBasePositioner {
    Q_OBJECT
    Q_PROPERTY(
        Qt::LayoutDirection layoutDirection READ layoutDirection WRITE setLayoutDirection NOTIFY layoutDirectionChanged)
    Q_PROPERTY(Qt::LayoutDirection effectiveLayoutDirection READ layoutDirection NOTIFY effectiveLayoutDirectionChanged)
public:
    explicit QQuickRow(QQuickItem *parent = nullptr);
    ~QQuickRow() override;

    Qt::LayoutDirection layoutDirection() const { return m_direction; }
    void setLayoutDirection(Qt::LayoutDirection direction);

signals:
    void layoutDirectionChanged() { emitSignal(&QQuickRow::layoutDirectionChanged); }
    void effectiveLayoutDirectionChanged() { emitSignal(&QQuickRow::effectiveLayoutDirectionChanged); }

protected:
    QSizeF doPositioning(const QList<QQuickItem *> &items) override;
    bool dependsOnSize() const override { return m_direction == Qt::RightToLeft; }

private:
    Qt::LayoutDirection m_direction = Qt::LeftToRight;
};

class QQuickGrid : public QQuickBasePositioner {
    Q_OBJECT
    Q_PROPERTY(int rows READ rows WRITE setRows NOTIFY rowsChanged)
    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(qreal rowSpacing READ rowSpacing WRITE setRowSpacing RESET resetRowSpacing NOTIFY rowSpacingChanged)
    Q_PROPERTY(qreal columnSpacing READ columnSpacing WRITE setColumnSpacing RESET resetColumnSpacing NOTIFY
                   columnSpacingChanged)
    Q_PROPERTY(Flow flow READ flow WRITE setFlow NOTIFY flowChanged)
    Q_PROPERTY(
        Qt::LayoutDirection layoutDirection READ layoutDirection WRITE setLayoutDirection NOTIFY layoutDirectionChanged)
    Q_PROPERTY(Qt::LayoutDirection effectiveLayoutDirection READ layoutDirection NOTIFY effectiveLayoutDirectionChanged)
    Q_PROPERTY(HAlignment horizontalItemAlignment READ hItemAlign WRITE setHItemAlign NOTIFY horizontalAlignmentChanged)
    Q_PROPERTY(VAlignment verticalItemAlignment READ vItemAlign WRITE setVItemAlign NOTIFY verticalAlignmentChanged)

public:
    enum Flow { LeftToRight, TopToBottom };
    Q_ENUM(Flow)
    enum HAlignment { AlignLeft = Qt::AlignLeft, AlignRight = Qt::AlignRight, AlignHCenter = Qt::AlignHCenter };
    Q_ENUM(HAlignment)
    enum VAlignment { AlignTop = Qt::AlignTop, AlignBottom = Qt::AlignBottom, AlignVCenter = Qt::AlignVCenter };
    Q_ENUM(VAlignment)

    explicit QQuickGrid(QQuickItem *parent = nullptr);
    ~QQuickGrid() override;

    int rows() const { return m_rows; }
    void setRows(int rows);
    int columns() const { return m_columns; }
    void setColumns(int columns);
    qreal rowSpacing() const { return m_rowSpacingSet ? m_rowSpacing : spacing(); }
    void setRowSpacing(qreal spacing);
    void resetRowSpacing();
    qreal columnSpacing() const { return m_columnSpacingSet ? m_columnSpacing : spacing(); }
    void setColumnSpacing(qreal spacing);
    void resetColumnSpacing();
    Flow flow() const { return m_flow; }
    void setFlow(Flow flow);
    Qt::LayoutDirection layoutDirection() const { return m_direction; }
    void setLayoutDirection(Qt::LayoutDirection direction);
    HAlignment hItemAlign() const { return m_hAlign; }
    void setHItemAlign(HAlignment alignment);
    VAlignment vItemAlign() const { return m_vAlign; }
    void setVItemAlign(VAlignment alignment);

signals:
    void rowsChanged() { emitSignal(&QQuickGrid::rowsChanged); }
    void columnsChanged() { emitSignal(&QQuickGrid::columnsChanged); }
    void rowSpacingChanged() { emitSignal(&QQuickGrid::rowSpacingChanged); }
    void columnSpacingChanged() { emitSignal(&QQuickGrid::columnSpacingChanged); }
    void flowChanged() { emitSignal(&QQuickGrid::flowChanged); }
    void layoutDirectionChanged() { emitSignal(&QQuickGrid::layoutDirectionChanged); }
    void effectiveLayoutDirectionChanged() { emitSignal(&QQuickGrid::effectiveLayoutDirectionChanged); }
    void horizontalAlignmentChanged(QQuickGrid::HAlignment alignment) {
        emitSignal(&QQuickGrid::horizontalAlignmentChanged, alignment);
    }
    void verticalAlignmentChanged(QQuickGrid::VAlignment alignment) {
        emitSignal(&QQuickGrid::verticalAlignmentChanged, alignment);
    }

protected:
    QSizeF doPositioning(const QList<QQuickItem *> &items) override;
    bool dependsOnSize() const override { return m_direction == Qt::RightToLeft; }

private:
    int m_rows = -1;
    int m_columns = -1;
    qreal m_rowSpacing = 0;
    qreal m_columnSpacing = 0;
    bool m_rowSpacingSet = false;
    bool m_columnSpacingSet = false;
    Flow m_flow = LeftToRight;
    Qt::LayoutDirection m_direction = Qt::LeftToRight;
    HAlignment m_hAlign = AlignLeft;
    VAlignment m_vAlign = AlignTop;
};

class QQuickFlow : public QQuickBasePositioner {
    Q_OBJECT
    Q_PROPERTY(Flow flow READ flow WRITE setFlow NOTIFY flowChanged)
    Q_PROPERTY(
        Qt::LayoutDirection layoutDirection READ layoutDirection WRITE setLayoutDirection NOTIFY layoutDirectionChanged)
    Q_PROPERTY(Qt::LayoutDirection effectiveLayoutDirection READ layoutDirection NOTIFY effectiveLayoutDirectionChanged)

public:
    enum Flow { LeftToRight, TopToBottom };
    Q_ENUM(Flow)

    explicit QQuickFlow(QQuickItem *parent = nullptr);
    ~QQuickFlow() override;

    Flow flow() const { return m_flow; }
    void setFlow(Flow flow);
    Qt::LayoutDirection layoutDirection() const { return m_direction; }
    void setLayoutDirection(Qt::LayoutDirection direction);

signals:
    void flowChanged() { emitSignal(&QQuickFlow::flowChanged); }
    void layoutDirectionChanged() { emitSignal(&QQuickFlow::layoutDirectionChanged); }
    void effectiveLayoutDirectionChanged() { emitSignal(&QQuickFlow::effectiveLayoutDirectionChanged); }

protected:
    QSizeF doPositioning(const QList<QQuickItem *> &items) override;
    bool dependsOnSize() const override { return true; }

private:
    Flow m_flow = LeftToRight;
    Qt::LayoutDirection m_direction = Qt::LeftToRight;
};
