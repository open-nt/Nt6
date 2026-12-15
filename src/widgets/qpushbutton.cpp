// MIT License - see LICENSE
#include <QtWidgets/qpushbutton.h>
#include "qmaterialstyle_p.h"
#include "qstylesheet_p.h"
#include "../gui/qpa/qplatformintegration_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qmaterialstyle.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qstyleoption.h>

namespace {

// The dialog that the button is in, or null.
QDialog *dialogOf(const QWidget *w) { return dynamic_cast<QDialog *>(w->window()); }

} // namespace

/*!
    \class QPushButton
    \brief The QPushButton class provides a command button.

    A push button is clicked to run a command. Connect to clicked():

    \code
    QPushButton *quit = new QPushButton("Quit", window);
    QObject::connect(quit, &QPushButton::clicked, &app, &QApplication::quit);
    \endcode

    The button is drawn by the style: it looks pressed while it is down, and shows the keyboard focus. Space
    clicks the button while it has the focus.

    In a QDialog, Return and Enter click the default button: the button that has the focus if it is an auto-default
    button, which the buttons of a dialog are, and otherwise the one set with setDefault():

    \code
    QPushButton *ok = new QPushButton("OK", dialog);
    ok->setDefault(true);
    connect(ok, &QPushButton::clicked, dialog, &QDialog::accept);
    \endcode

    Push buttons: normal, with the keyboard focus, pressed, checked, flat, and disabled.

    \image widgets/qpushbutton.png QPushButton in the light color scheme

    \differences
    There are no menus (\c setMenu()).
    \enddifferences

    \sa QAbstractButton, QCheckBox
*/

/*!
    Constructs a button with no text and the given \a parent.
*/
QPushButton::QPushButton(QWidget *parent) : QAbstractButton(parent) {
    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
}

/*!
    Constructs a button that shows \a text, with the given \a parent.
*/
QPushButton::QPushButton(const QString &text, QWidget *parent) : QAbstractButton(parent) {
    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    setText(text);
}

/*!
    Constructs a button that shows \a icon and \a text, with the given \a parent.
*/
QPushButton::QPushButton(const QIcon &icon, const QString &text, QWidget *parent) : QPushButton(text, parent) {
    setIcon(icon);
}

/*!
    Destroys the button.
*/
QPushButton::~QPushButton() = default;

/*!
    Returns whether the button becomes the default button of its dialog while it has the focus. Unless it was set,
    it is \c true for a button in a QDialog and \c false otherwise.

    \sa setAutoDefault(), isDefault()
*/
bool QPushButton::autoDefault() const {
    if (m_autoDefault == AutoDefault::Auto)
        return dialogOf(this) != nullptr;
    return m_autoDefault == AutoDefault::On;
}

/*!
    Sets whether the button becomes the default button of its dialog while it has the focus to \a enable.

    \sa autoDefault()
*/
void QPushButton::setAutoDefault(bool enable) {
    m_autoDefault = enable ? AutoDefault::On : AutoDefault::Off;
    update();
}

/*!
    \fn bool QPushButton::isDefault() const

    Returns whether the button is the default button of its dialog: the one that Return clicks when no auto-default
    button has the focus. The default is \c false.

    \sa setDefault()
*/

/*!
    Makes the button the default button of its dialog if \a enable is \c true. The other push buttons of the dialog
    stop being the default. The default button is drawn with a stronger border.

    \sa isDefault(), autoDefault()
*/
void QPushButton::setDefault(bool enable) {
    if (m_default == enable)
        return;
    m_default = enable;
    if (enable) {
        if (QDialog *dialog = dialogOf(this)) {
            for (QPushButton *other : dialog->findChildren<QPushButton *>()) {
                if (other != this && other->m_default) {
                    other->m_default = false;
                    other->update();
                }
            }
        }
    }
    update();
}

/*!
    \fn bool QPushButton::isFlat() const

    Returns whether the button is flat: it has no bevel until the mouse is over it or it is pressed. The default is \c false.

    \sa setFlat()
*/

/*!
    Sets whether the button is flat to \a flat.

    \sa isFlat()
*/
void QPushButton::setFlat(bool flat) {
    m_flat = flat;
    update();
}

/*!
    \reimp
*/
QSize QPushButton::sizeHint() const {
    const QFontMetrics fm = fontMetrics();
    const QSize text = fm.size(Qt::TextSingleLine, QtPrivate::withoutMnemonics(this->text()));
    QStyleOptionButton option;
    option.initFrom(this);
    option.text = this->text();
    option.icon = icon();
    option.iconSize = iconSize();
    const QSize contents = this->text().isEmpty() ? QSize(0, fm.height()) : text;
    // A style sheet that gives the button its padding or border sizes it too.
    if (const QMargins box = QtPrivate::styleSheetRule(this, false).boxMargins(); !box.isNull()) {
        const int picture = icon().isNull() ? 0 : iconSize().width() + 4;
        return QSize(contents.width() + picture + box.left() + box.right(),
                     std::max(contents.height(), icon().isNull() ? 0 : iconSize().height()) + box.top() +
                         box.bottom());
    }
    return style()->sizeFromContents(QStyle::CT_PushButton, &option, contents, this);
}

/*!
    \reimp
*/
void QPushButton::paintEvent(QPaintEvent *event) {
    (void)event;
    QPainter painter(this);
    painter.setFont(font());
    QStyleOptionButton option;
    initStyleOption(&option);
    if (const QtPrivate::StyleSheetRule sheet = QtPrivate::styleSheetRule(this, true); sheet.hasBox()) {
        // The sheet drew the box before this; only the label is left.
        QRect area = rect();
        if (!option.icon.isNull()) {
            const QSize size = option.iconSize;
            const int words = option.text.isEmpty() ? 0 : fontMetrics().horizontalAdvance(option.text) + 4;
            const int x = area.left() + (area.width() - size.width() - words) / 2;
            option.icon.paint(&painter, QRect(x, (height() - size.height()) / 2, size.width(), size.height()),
                              Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
            if (words > 0)
                area = QRect(x + size.width() + 4, 0, words, height());
        }
        style()->drawItemText(&painter, area, Qt::AlignCenter, option.palette, isEnabled(),
                              QtPrivate::withoutMnemonics(option.text), QPalette::ButtonText);
    } else {
        style()->drawControl(QStyle::CE_PushButton, &option, &painter, this);
    }
    if (const auto *material = QtPrivate::materialStyle(style()))
        material->drawButtonBadge(&painter, this);
    // A floating action button of the Material style shows its menu without an arrow.
    const bool fab = QtPrivate::materialStyle(style()) && property("materialButton").toString() == QLatin1String("fab");
    if (m_menu && !fab) {
        // The arrow that tells the button opens a menu.
        QStyleOption arrow = option;
        const int size = std::max(6, height() / 3);
        arrow.rect = QRect(width() - size - 6, (height() - size) / 2, size, size);
        style()->drawPrimitive(QStyle::PE_IndicatorArrowDown, &arrow, &painter, this);
    }
}

/*!
    \reimp

    While the menu that a press opened is shown, the button stays down however the pointer moves.
*/
void QPushButton::mouseMoveEvent(QMouseEvent *event) {
    if (menu() && menu()->isVisible()) {
        event->accept();
        return;
    }
    QAbstractButton::mouseMoveEvent(event);
}

/*!
    \reimp

    The release of a press that opened the menu does not click the button, which stays down until the menu closes.
*/
void QPushButton::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && menu() && menu()->isVisible()) {
        event->accept();
        return;
    }
    QAbstractButton::mouseReleaseEvent(event);
}

/*!
    \reimp
*/
void QPushButton::keyPressEvent(QKeyEvent *event) {
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && (autoDefault() || m_default)) {
        click();
        event->accept();
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

/*!
    \reimp
*/
void QPushButton::focusInEvent(QFocusEvent *event) {
    QAbstractButton::focusInEvent(event);
    update();
}

/*!
    \reimp
*/
void QPushButton::focusOutEvent(QFocusEvent *event) {
    QAbstractButton::focusOutEvent(event);
    update();
}

/*!
    \since 6.0

    Fills \a option with the state of the button, for the style to draw it.
*/
void QPushButton::initStyleOption(QStyleOptionButton *option) const {
    if (!option)
        return;
    option->initFrom(this);
    // The color a style sheet asks for in the state the button is in now.
    if (const QtPrivate::StyleSheetRule sheet = QtPrivate::styleSheetRule(this, true); sheet.color)
        option->palette.setColor(QPalette::ButtonText, *sheet.color);
    option->text = text();
    option->icon = icon();
    option->iconSize = iconSize();
    if (m_flat)
        option->features |= QStyleOptionButton::Flat;
    if (m_menu)
        option->features |= QStyleOptionButton::HasMenu;
    if (m_default || (autoDefault() && hasFocus()))
        option->features |= QStyleOptionButton::DefaultButton;
    option->state |= isDown() ? QStyle::State_Sunken : QStyle::State_Raised;
    if (isChecked())
        option->state |= QStyle::State_On;
}

/*!
    \since 6.0

    Returns the menu that the button opens, or \c nullptr.
*/
QMenu *QPushButton::menu() const { return static_cast<QMenu *>(m_menu.data()); }

/*!
    \since 6.0

    Makes the button open \a menu, below it, when it is pressed, and draws an arrow on it; \c nullptr removes the
    menu. The button does not take ownership of the menu.

    \code
    auto *menu = new QMenu(button);
    menu->addAction("Copy");
    button->setMenu(menu);
    \endcode
*/
void QPushButton::setMenu(QMenu *menu) {
    if (menu == m_menu)
        return;
    QObject::disconnect(m_menuConnection);
    m_menu = menu;
    if (menu)
        m_menuConnection = QObject::connect(this, &QAbstractButton::pressed, this, [this] { showMenu(); });
    updateGeometry();
    update();
}

/*!
    \since 6.0

    Opens the menu of the button below it, or above it if there is no room. The button stays down while the menu
    is open.
*/
void QPushButton::showMenu() {
    QMenu *m = menu();
    if (!m)
        return;
    setDown(true);
    QPointer<QPushButton> guard(this);
    QObject::connect(
        m, &QMenu::aboutToHide, this,
        [guard] {
            if (guard)
                guard->setDown(false);
        },
        Qt::SingleShotConnection);
    const auto *material = QtPrivate::materialStyle(style());
    if (!material || !material->popupFabMenu(this, m))
        m->popup(mapToGlobal(QPoint(0, height())));
}

#include "moc_qpushbutton.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
