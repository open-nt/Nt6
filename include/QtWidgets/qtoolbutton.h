// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtGui/qaction.h>
#include <QtCore/qtimer.h>
#include <QtWidgets/qabstractbutton.h>

class QMenu;
class QStyleOptionToolButton;

class QToolButton : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(ToolButtonPopupMode popupMode READ popupMode WRITE setPopupMode)
    Q_PROPERTY(Qt::ToolButtonStyle toolButtonStyle READ toolButtonStyle WRITE setToolButtonStyle)
    Q_PROPERTY(bool autoRaise READ autoRaise WRITE setAutoRaise)
    Q_PROPERTY(Qt::ArrowType arrowType READ arrowType WRITE setArrowType)
public:
    enum ToolButtonPopupMode { DelayedPopup, MenuButtonPopup, InstantPopup };
    Q_ENUM(ToolButtonPopupMode)

    explicit QToolButton(QWidget *parent = nullptr);
    ~QToolButton() override;

    bool autoRaise() const { return m_autoRaise; }
    void setAutoRaise(bool enable);
    Qt::ArrowType arrowType() const { return m_arrow; }
    void setArrowType(Qt::ArrowType type);
    Qt::ToolButtonStyle toolButtonStyle() const { return m_style; }
    QAction *defaultAction() const { return m_defaultAction.data(); }
    QMenu *menu() const;
    void setMenu(QMenu *menu);
    ToolButtonPopupMode popupMode() const { return m_popupMode; }
    void setPopupMode(ToolButtonPopupMode mode);

    QSize sizeHint() const override;

public slots:
    void setToolButtonStyle(Qt::ToolButtonStyle style);
    void setDefaultAction(QAction *action);
    void showMenu();

signals:
    /*!
        This signal is emitted when \a action, an action of the button such as its default action, is triggered.
    */
    void triggered(QAction *action) { emitSignal(&QToolButton::triggered, action); }

protected:
    void initStyleOption(QStyleOptionToolButton *option) const;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void actionEvent(QActionEvent *event) override;

private:
    void syncAction();

    bool m_autoRaise = false;
    Qt::ArrowType m_arrow = Qt::NoArrow;
    Qt::ToolButtonStyle m_style = Qt::ToolButtonIconOnly;
    QPointer<QAction> m_defaultAction;
    // The same action as a plain pointer, only ever compared: while the action is being destroyed, reading the
    // QPointer would cast an object that is no longer a QAction.
    const QAction *m_defaultActionAddress = nullptr;
    // Whether the button shows its icon and its text, from its tool button style: a button without an icon shows
    // its text whatever the style.
    bool showsIcon() const { return !icon().isNull() && m_style != Qt::ToolButtonTextOnly; }
    bool showsText() const { return !text().isEmpty() && (!showsIcon() || m_style != Qt::ToolButtonIconOnly); }
    QMetaObject::Connection m_triggered;
    QPointer<QWidget> m_menu; // a QMenu
    ToolButtonPopupMode m_popupMode = DelayedPopup;
    QTimer m_popupTimer;            // DelayedPopup: the menu opens when the button is held
    bool m_pressOpenedMenu = false; // the release of that press is not a click
    QMenu *activeMenu() const;      // menu(), or the menu of the default action
    QRect menuArrowRect() const;
};
