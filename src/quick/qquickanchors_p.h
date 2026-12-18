// MIT License - see LICENSE
#pragma once

#include "qquickitem_p.h"

#include <QtCore/qobject.h>

class QQuickAnchors : public QObject, public QQuickItemChangeListener {
    Q_OBJECT
    Q_PROPERTY(QQuickAnchorLine left READ left WRITE setLeft RESET resetLeft NOTIFY leftChanged)
    Q_PROPERTY(QQuickAnchorLine right READ right WRITE setRight RESET resetRight NOTIFY rightChanged)
    Q_PROPERTY(QQuickAnchorLine horizontalCenter READ horizontalCenter WRITE setHorizontalCenter RESET
                   resetHorizontalCenter NOTIFY horizontalCenterChanged)
    Q_PROPERTY(QQuickAnchorLine top READ top WRITE setTop RESET resetTop NOTIFY topChanged)
    Q_PROPERTY(QQuickAnchorLine bottom READ bottom WRITE setBottom RESET resetBottom NOTIFY bottomChanged)
    Q_PROPERTY(QQuickAnchorLine verticalCenter READ verticalCenter WRITE setVerticalCenter RESET resetVerticalCenter
                   NOTIFY verticalCenterChanged)
    Q_PROPERTY(QQuickAnchorLine baseline READ baseline WRITE setBaseline RESET resetBaseline NOTIFY baselineChanged)
    Q_PROPERTY(qreal margins READ margins WRITE setMargins NOTIFY marginsChanged)
    Q_PROPERTY(qreal leftMargin READ leftMargin WRITE setLeftMargin RESET resetLeftMargin NOTIFY leftMarginChanged)
    Q_PROPERTY(qreal rightMargin READ rightMargin WRITE setRightMargin RESET resetRightMargin NOTIFY rightMarginChanged)
    Q_PROPERTY(qreal horizontalCenterOffset READ horizontalCenterOffset WRITE setHorizontalCenterOffset NOTIFY
                   horizontalCenterOffsetChanged)
    Q_PROPERTY(qreal topMargin READ topMargin WRITE setTopMargin RESET resetTopMargin NOTIFY topMarginChanged)
    Q_PROPERTY(
        qreal bottomMargin READ bottomMargin WRITE setBottomMargin RESET resetBottomMargin NOTIFY bottomMarginChanged)
    Q_PROPERTY(qreal verticalCenterOffset READ verticalCenterOffset WRITE setVerticalCenterOffset NOTIFY
                   verticalCenterOffsetChanged)
    Q_PROPERTY(qreal baselineOffset READ baselineOffset WRITE setBaselineOffset NOTIFY baselineOffsetChanged)
    Q_PROPERTY(QQuickItem *fill READ fill WRITE setFill RESET resetFill NOTIFY fillChanged)
    Q_PROPERTY(QQuickItem *centerIn READ centerIn WRITE setCenterIn RESET resetCenterIn NOTIFY centerInChanged)
    Q_PROPERTY(bool alignWhenCentered READ alignWhenCentered WRITE setAlignWhenCentered NOTIFY centerAlignedChanged)

public:
    explicit QQuickAnchors(QQuickItem *item, QObject *parent = nullptr);
    ~QQuickAnchors() override;

    enum Anchor {
        InvalidAnchor = 0x0,
        LeftAnchor = 0x01,
        RightAnchor = 0x02,
        TopAnchor = 0x04,
        BottomAnchor = 0x08,
        HCenterAnchor = 0x10,
        VCenterAnchor = 0x20,
        BaselineAnchor = 0x40,
        Horizontal_Mask = LeftAnchor | RightAnchor | HCenterAnchor,
        Vertical_Mask = TopAnchor | BottomAnchor | VCenterAnchor | BaselineAnchor
    };
    Q_DECLARE_FLAGS(Anchors, Anchor)

    QQuickAnchorLine left() const { return m_lines[0]; }
    void setLeft(const QQuickAnchorLine &edge) { setLine(0, edge); }
    void resetLeft() { setLine(0, QQuickAnchorLine()); }
    QQuickAnchorLine right() const { return m_lines[1]; }
    void setRight(const QQuickAnchorLine &edge) { setLine(1, edge); }
    void resetRight() { setLine(1, QQuickAnchorLine()); }
    QQuickAnchorLine horizontalCenter() const { return m_lines[2]; }
    void setHorizontalCenter(const QQuickAnchorLine &edge) { setLine(2, edge); }
    void resetHorizontalCenter() { setLine(2, QQuickAnchorLine()); }
    QQuickAnchorLine top() const { return m_lines[3]; }
    void setTop(const QQuickAnchorLine &edge) { setLine(3, edge); }
    void resetTop() { setLine(3, QQuickAnchorLine()); }
    QQuickAnchorLine bottom() const { return m_lines[4]; }
    void setBottom(const QQuickAnchorLine &edge) { setLine(4, edge); }
    void resetBottom() { setLine(4, QQuickAnchorLine()); }
    QQuickAnchorLine verticalCenter() const { return m_lines[5]; }
    void setVerticalCenter(const QQuickAnchorLine &edge) { setLine(5, edge); }
    void resetVerticalCenter() { setLine(5, QQuickAnchorLine()); }
    QQuickAnchorLine baseline() const { return m_lines[6]; }
    void setBaseline(const QQuickAnchorLine &edge) { setLine(6, edge); }
    void resetBaseline() { setLine(6, QQuickAnchorLine()); }

    qreal margins() const { return m_margins; }
    void setMargins(qreal margins);
    qreal leftMargin() const { return m_leftSet ? m_left : m_margins; }
    void setLeftMargin(qreal m);
    void resetLeftMargin();
    qreal rightMargin() const { return m_rightSet ? m_right : m_margins; }
    void setRightMargin(qreal m);
    void resetRightMargin();
    qreal topMargin() const { return m_topSet ? m_top : m_margins; }
    void setTopMargin(qreal m);
    void resetTopMargin();
    qreal bottomMargin() const { return m_bottomSet ? m_bottom : m_margins; }
    void setBottomMargin(qreal m);
    void resetBottomMargin();
    qreal horizontalCenterOffset() const { return m_hOffset; }
    void setHorizontalCenterOffset(qreal o);
    qreal verticalCenterOffset() const { return m_vOffset; }
    void setVerticalCenterOffset(qreal o);
    qreal baselineOffset() const { return m_baselineOffset; }
    void setBaselineOffset(qreal o);

    QQuickItem *fill() const { return m_fill; }
    void setFill(QQuickItem *item);
    void resetFill() { setFill(nullptr); }
    QQuickItem *centerIn() const { return m_centerIn; }
    void setCenterIn(QQuickItem *item);
    void resetCenterIn() { setCenterIn(nullptr); }

    bool alignWhenCentered() const { return m_alignWhenCentered; }
    void setAlignWhenCentered(bool aligned);

    Anchors usedAnchors() const;
    bool isHorizontallyAnchored() const;
    bool isVerticallyAnchored() const;

    // Places the item as its anchors say.
    void update();

    void itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) override;
    void itemDestroyed(QQuickItem *item) override;
    void itemParentChanged(QQuickItem *item, QQuickItem *parent) override;

signals:
    void leftChanged() { emitSignal(&QQuickAnchors::leftChanged); }
    void rightChanged() { emitSignal(&QQuickAnchors::rightChanged); }
    void topChanged() { emitSignal(&QQuickAnchors::topChanged); }
    void bottomChanged() { emitSignal(&QQuickAnchors::bottomChanged); }
    void verticalCenterChanged() { emitSignal(&QQuickAnchors::verticalCenterChanged); }
    void horizontalCenterChanged() { emitSignal(&QQuickAnchors::horizontalCenterChanged); }
    void baselineChanged() { emitSignal(&QQuickAnchors::baselineChanged); }
    void fillChanged() { emitSignal(&QQuickAnchors::fillChanged); }
    void centerInChanged() { emitSignal(&QQuickAnchors::centerInChanged); }
    void leftMarginChanged() { emitSignal(&QQuickAnchors::leftMarginChanged); }
    void rightMarginChanged() { emitSignal(&QQuickAnchors::rightMarginChanged); }
    void topMarginChanged() { emitSignal(&QQuickAnchors::topMarginChanged); }
    void bottomMarginChanged() { emitSignal(&QQuickAnchors::bottomMarginChanged); }
    void marginsChanged() { emitSignal(&QQuickAnchors::marginsChanged); }
    void verticalCenterOffsetChanged() { emitSignal(&QQuickAnchors::verticalCenterOffsetChanged); }
    void horizontalCenterOffsetChanged() { emitSignal(&QQuickAnchors::horizontalCenterOffsetChanged); }
    void baselineOffsetChanged() { emitSignal(&QQuickAnchors::baselineOffsetChanged); }
    void centerAlignedChanged() { emitSignal(&QQuickAnchors::centerAlignedChanged); }

private:
    void setLine(int index, const QQuickAnchorLine &line);
    void relisten();
    qreal linePosition(const QQuickAnchorLine &line, bool horizontal) const;

    QQuickItem *m_item;
    QQuickAnchorLine m_lines[7];
    QQuickItem *m_fill = nullptr;
    QQuickItem *m_centerIn = nullptr;
    QList<QQuickItem *> m_watched;
    qreal m_margins = 0;
    qreal m_left = 0;
    qreal m_right = 0;
    qreal m_top = 0;
    qreal m_bottom = 0;
    qreal m_hOffset = 0;
    qreal m_vOffset = 0;
    qreal m_baselineOffset = 0;
    bool m_leftSet = false;
    bool m_rightSet = false;
    bool m_topSet = false;
    bool m_bottomSet = false;
    bool m_alignWhenCentered = true;
    bool m_updating = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickAnchors::Anchors)
