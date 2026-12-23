// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtQuick/qquickitem.h>

// Flipable: an item with a front and a back; the back shows when the item's transform turns it over.
class QQuickFlipable : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *front READ front WRITE setFront NOTIFY frontChanged)
    Q_PROPERTY(QQuickItem *back READ back WRITE setBack NOTIFY backChanged)
    Q_PROPERTY(Side side READ side NOTIFY sideChanged)

public:
    enum Side { Front, Back };
    Q_ENUM(Side)

    explicit QQuickFlipable(QQuickItem *parent = nullptr);
    ~QQuickFlipable() override;

    QQuickItem *front() const { return m_front; }
    void setFront(QQuickItem *front);
    QQuickItem *back() const { return m_back; }
    void setBack(QQuickItem *back);
    Side side() const { return m_side; }

signals:
    void frontChanged() { emitSignal(&QQuickFlipable::frontChanged); }
    void backChanged() { emitSignal(&QQuickFlipable::backChanged); }
    void sideChanged() { emitSignal(&QQuickFlipable::sideChanged); }

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;

private:
    // Works out the side from the item's transformation, and shows that side.
    void updateSide();
    void updateBackTransform();

    QPointer<QQuickItem> m_front;
    QPointer<QQuickItem> m_back;
    Side m_side = Front;
    // How the back is mirrored so that it reads the right way round: about its vertical or horizontal middle.
    bool m_mirrorHorizontally = true;
};
