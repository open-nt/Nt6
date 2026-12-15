// MIT License - see LICENSE
#include <QtWidgets/qdockwidget.h>

#include <QtGui/qaction.h>
#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include "qfusionstyle_p.h"
#include <QtWidgets/qstyleoption.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qtoolbutton.h>

#include <algorithm>

namespace {

constexpr int kFrame = 1;       // the frame around a dock widget
constexpr int kTitleMargin = 3; // around the text of the title bar

// With Fusion a dock widget looks as in Qt: no frame while docked, a title bar one pixel above and below the text,
// and buttons of 18 by 14 pixels with the style's framed icons.
constexpr QSize kFusionButton(18, 14);

int frameOf(const QDockWidget *dock) {
    return QtPrivate::fusionStyle(dock->style()) && !dock->isFloating() ? 0 : kFrame;
}

int titleMarginOf(const QDockWidget *dock) {
    return QtPrivate::fusionStyle(dock->style())
               ? dock->style()->pixelMetric(QStyle::PM_DockWidgetTitleMargin, nullptr, dock)
               : kTitleMargin;
}

} // namespace

/*!
    \class QDockWidget
    \brief The QDockWidget class provides a panel that sits at a side of a QMainWindow or floats as a window.

    A dock widget has a title bar and a widget. Put it in a main window with QMainWindow::addDockWidget():

    \code
    auto *dock = new QDockWidget("Files", window);
    dock->setWidget(new QListWidget);
    window->addDockWidget(Qt::LeftDockWidgetArea, dock);
    \endcode

    The title bar has a button that closes (hides) the dock widget and one that makes it float as a window of its own
    above the main window; the features say which buttons there are. Double-clicking the title bar, or
    setFloating(), docks a floating dock widget again. toggleViewAction() is a checkable action that shows and hides
    the dock widget.

    Dock widgets on the left and the right of a QMainWindow, around its central widget.

    \image widgets/qdockwidget.png QDockWidget in the light color scheme

    \differences
    A dock widget cannot be dragged to another side of the window or into a floating position; setFloating() and the
    title bar move it. A vertical title bar (\c DockWidgetVerticalTitleBar) is drawn horizontally. With Fusion the
    title bar looks as in Qt (no frame while docked, the framed icons of QStyle::SP_TitleBarNormalButton and
    QStyle::SP_DockWidgetCloseButton), except that Qt dims the title in an inactive window with its dark palette and Nt
    does not; with the other styles the buttons show "x" and "+" instead of icons.
    \enddifferences

    \sa QMainWindow
*/

/*!
    \enum QDockWidget::DockWidgetFeature

    What the user can do with a dock widget. DockWidgetFeatures is a typedef for \c{QFlags<DockWidgetFeature>}.

    \value DockWidgetClosable The title bar has a button that closes the dock widget.
    \value DockWidgetMovable The dock widget may be moved; recorded only in Nt.
    \value DockWidgetFloatable The title bar has a button that makes the dock widget float.
    \value DockWidgetVerticalTitleBar The title bar is on the left; recorded only in Nt.
    \value DockWidgetFeatureMask All of the above.
    \value NoDockWidgetFeatures None.
*/

/*!
    Constructs a dock widget with the given window \a title, \a parent and window \a flags.
*/
QDockWidget::QDockWidget(const QString &title, QWidget *parent, Qt::WindowFlags flags) : QWidget(parent, flags) {
    init(title);
}

/*!
    Constructs a dock widget with the given \a parent and window \a flags.
*/
QDockWidget::QDockWidget(QWidget *parent, Qt::WindowFlags flags) : QWidget(parent, flags) { init(QString()); }

/*!
    Destroys the dock widget.
*/
QDockWidget::~QDockWidget() = default;

void QDockWidget::init(const QString &title) {
    // The title buttons have Qt's object names and, as in Qt, take no keyboard focus.
    m_closeButton = new QToolButton(this);
    m_closeButton->setObjectName(QStringLiteral("qt_dockwidget_closebutton"));
    m_closeButton->setFocusPolicy(Qt::NoFocus);
    m_closeButton->setText(QStringLiteral("x"));
    m_closeButton->setAutoRaise(true);
    m_closeButton->setToolTip(QStringLiteral("Close"));
    m_floatButton = new QToolButton(this);
    m_floatButton->setObjectName(QStringLiteral("qt_dockwidget_floatbutton"));
    m_floatButton->setFocusPolicy(Qt::NoFocus);
    m_floatButton->setText(QStringLiteral("+"));
    m_floatButton->setAutoRaise(true);
    m_floatButton->setToolTip(QStringLiteral("Float"));
    QObject::connect(m_closeButton, &QToolButton::clicked, this, [this] { close(); });
    QObject::connect(m_floatButton, &QToolButton::clicked, this, [this] { setFloating(!isFloating()); });
    m_toggleView = new QAction(title, this);
    m_toggleView->setCheckable(true);
    m_toggleView->setChecked(!isHidden());
    QObject::connect(m_toggleView, &QAction::triggered, this, [this](bool checked) {
        setVisible(checked);
        if (checked && isWindow())
            raise();
    });
    QObject::connect(this, &QWidget::windowTitleChanged, m_toggleView, &QAction::setText);
    setWindowTitle(title);
    updateButtons();
}

/*!
    \fn QWidget *QDockWidget::widget() const

    Returns the widget of the dock widget, or \c nullptr.

    \sa setWidget()
*/

/*!
    Makes \a widget the widget of the dock widget, under the title bar. The dock widget takes it as a child; a widget
    it had before stays a child, hidden.

    \sa widget()
*/
void QDockWidget::setWidget(QWidget *widget) {
    if (m_widget == widget)
        return;
    if (m_widget)
        m_widget->hide();
    m_widget = widget;
    if (widget) {
        if (widget->parentWidget() != this)
            widget->setParent(this);
        widget->show();
    }
    layoutParts();
    updateGeometry();
}

/*!
    Sets what the user can do with the dock widget to \a features.

    \sa features()
*/
void QDockWidget::setFeatures(DockWidgetFeatures features) {
    features &= DockWidgetFeatureMask;
    if (m_features == features)
        return;
    m_features = features;
    updateButtons();
    emit featuresChanged(features);
}

/*!
    \fn QDockWidget::DockWidgetFeatures QDockWidget::features() const

    Returns what the user can do with the dock widget: by default close, move and float it.

    \sa setFeatures()
*/

/*!
    Makes the dock widget float as a window above its main window if \a floating is \c true, and docks it again
    otherwise. A floating dock widget keeps its size and is placed where it was on the screen.

    \sa isFloating(), topLevelChanged()
*/
void QDockWidget::setFloating(bool floating) {
    if (floating == isFloating() || !parentWidget())
        return;
    const bool shown = !isHidden();
    const QRect onScreen(mapToGlobal(QPoint(0, 0)), size());
    setWindowFlags(floating ? Qt::Tool : Qt::Widget);
    if (floating)
        setGeometry(onScreen);
    if (shown)
        show();
    updateButtons();
    layoutParts();
    if (QWidget *p = parentWidget())
        p->updateGeometry();
    if (auto *window = dynamic_cast<QMainWindow *>(parentWidget()))
        window->relayout();
    emit topLevelChanged(floating);
}

/*!
    \since 6.3

    Returns the side of the main window that the dock widget is docked at, or \c Qt::NoDockWidgetArea if it is not in
    a main window.

    \sa setDockLocation(), QMainWindow::dockWidgetArea()
*/
Qt::DockWidgetArea QDockWidget::dockLocation() const {
    if (const auto *window = dynamic_cast<const QMainWindow *>(parentWidget()))
        return window->dockWidgetArea(const_cast<QDockWidget *>(this));
    return Qt::NoDockWidgetArea;
}

/*!
    \since 6.3

    Moves the dock widget to the side \a area of its main window, as QMainWindow::addDockWidget() does. Nothing
    happens if the dock widget is not in a main window or \a area is not one side.

    \sa dockLocation()
*/
void QDockWidget::setDockLocation(Qt::DockWidgetArea area) {
    auto *window = dynamic_cast<QMainWindow *>(parentWidget());
    if (!window || area == dockLocation())
        return;
    if (area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea || area == Qt::TopDockWidgetArea ||
        area == Qt::BottomDockWidgetArea)
        window->addDockWidget(area, this);
}

/*!
    \fn bool QDockWidget::isFloating() const

    Returns whether the dock widget floats as a window.

    \sa setFloating()
*/

/*!
    Sets the areas of a QMainWindow that the dock widget may go in to \a areas.

    \sa allowedAreas(), isAreaAllowed()
*/
void QDockWidget::setAllowedAreas(Qt::DockWidgetAreas areas) {
    areas &= Qt::AllDockWidgetAreas;
    if (m_allowedAreas == areas)
        return;
    m_allowedAreas = areas;
    emit allowedAreasChanged(areas);
}

/*!
    \fn Qt::DockWidgetAreas QDockWidget::allowedAreas() const

    Returns the areas of a QMainWindow that the dock widget may go in, Qt::AllDockWidgetAreas by default.

    \sa setAllowedAreas()
*/

/*!
    \fn bool QDockWidget::isAreaAllowed(Qt::DockWidgetArea area) const

    Returns whether the dock widget may go in \a area.
*/

/*!
    Replaces the title bar with \a widget, or brings back the standard title bar if it is \c nullptr. The dock widget
    takes the widget as a child.

    \sa titleBarWidget()
*/
void QDockWidget::setTitleBarWidget(QWidget *widget) {
    if (m_customTitle == widget)
        return;
    if (m_customTitle)
        m_customTitle->hide();
    m_customTitle = widget;
    if (widget) {
        if (widget->parentWidget() != this)
            widget->setParent(this);
        widget->show();
    }
    updateButtons();
    layoutParts();
    updateGeometry();
    update();
}

/*!
    \fn QWidget *QDockWidget::titleBarWidget() const

    Returns the widget that replaces the title bar, or \c nullptr.

    \sa setTitleBarWidget()
*/

/*!
    \fn QAction *QDockWidget::toggleViewAction() const

    Returns a checkable action that shows and hides the dock widget, with its window title as the text.
*/

int QDockWidget::titleHeight() const {
    if (m_customTitle)
        return m_customTitle->sizeHint().height();
    const int margin = titleMarginOf(this);
    if (QtPrivate::fusionStyle(style()))
        return std::max(fontMetrics().height(), kFusionButton.height()) + 2 * margin;
    return std::max(fontMetrics().height() + 2 * margin, m_closeButton->sizeHint().height());
}

QRect QDockWidget::titleRect() const {
    const int frame = frameOf(this);
    return QRect(frame, frame, width() - 2 * frame, titleHeight());
}

void QDockWidget::layoutParts() {
    if (!m_closeButton)
        return;
    const QRect title = titleRect();
    if (m_customTitle)
        m_customTitle->setGeometry(title);
    const bool fusion = QtPrivate::fusionStyle(style()) != nullptr;
    // Fusion's buttons keep their size, a pixel apart and from the right, and sit as high as in Qt (a pixel above the
    // middle of the title bar).
    const QSize size = fusion ? kFusionButton : QSize(title.height(), title.height());
    const int gap = fusion ? 1 : 0;
    int right = title.right() + 1;
    for (QToolButton *button : {m_closeButton, m_floatButton}) {
        if (button->isHidden())
            continue;
        right -= size.width() + gap;
        const int top = fusion ? (title.height() - size.height() - 1) / 2 : (title.height() - size.height()) / 2;
        button->setGeometry(right, title.top() + top, size.width(), size.height());
    }
    const int frame = frameOf(this);
    if (m_widget)
        m_widget->setGeometry(
            QRect(frame, title.bottom() + 1, width() - 2 * frame, std::max(0, height() - title.height() - 2 * frame)));
}

void QDockWidget::updateButtons() {
    m_closeButton->setVisible(!m_customTitle && m_features.testFlag(DockWidgetClosable));
    m_floatButton->setVisible(!m_customTitle && m_features.testFlag(DockWidgetFloatable));
    m_floatButton->setToolTip(isFloating() ? QStringLiteral("Dock") : QStringLiteral("Float"));
    // Fusion shows its framed icons, the other styles a character.
    const bool fusion = QtPrivate::fusionStyle(style()) != nullptr;
    m_closeButton->setIcon(fusion ? style()->standardIcon(QStyle::SP_DockWidgetCloseButton, nullptr, this) : QIcon());
    m_floatButton->setIcon(fusion ? style()->standardIcon(QStyle::SP_TitleBarNormalButton, nullptr, this) : QIcon());
    m_closeButton->setText(fusion ? QString() : QStringLiteral("x"));
    m_floatButton->setText(fusion ? QString() : QStringLiteral("+"));
    for (QToolButton *button : {m_closeButton, m_floatButton}) {
        if (fusion) {
            button->setIconSize(kFusionButton - QSize(8, 4));
            button->setFixedSize(kFusionButton);
        } else {
            button->setMinimumSize(0, 0);
            button->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        }
    }
    layoutParts();
}

/*!
    \reimp
*/
QSize QDockWidget::sizeHint() const {
    const QSize content = m_widget ? m_widget->sizeHint().expandedTo(m_widget->minimumSizeHint()) : QSize(0, 0);
    const int titleWidth = fontMetrics().horizontalAdvance(windowTitle()) + 2 * titleMarginOf(this) + 2 * titleHeight();
    const int frame = frameOf(this);
    return QSize(std::max(content.width(), titleWidth) + 2 * frame, content.height() + titleHeight() + 2 * frame);
}

/*!
    \reimp
*/
QSize QDockWidget::minimumSizeHint() const {
    const QSize content = m_widget ? m_widget->minimumSizeHint() : QSize(0, 0);
    const int frame = frameOf(this);
    return QSize(std::max(content.width(), 2 * titleHeight()) + 2 * frame,
                 std::max(0, content.height()) + titleHeight() + 2 * frame);
}

/*!
    \reimp
*/
void QDockWidget::paintEvent(QPaintEvent *event) {
    (void)event;
    QPainter painter(this);
    if (QtPrivate::fusionStyle(style())) {
        // The style draws the frame of a floating dock widget and the title.
        QStyleOptionDockWidget option;
        initStyleOption(&option);
        if (isFloating()) {
            option.rect = rect();
            style()->drawPrimitive(QStyle::PE_FrameDockWidget, &option, &painter, this);
        }
        if (m_customTitle)
            return;
        QRect title = titleRect();
        for (QToolButton *button : {m_closeButton, m_floatButton})
            if (!button->isHidden())
                title.setRight(std::min(title.right(), button->geometry().left() - 1));
        option.rect = title;
        style()->drawControl(QStyle::CE_DockWidgetTitle, &option, &painter, this);
        return;
    }
    const QPalette::ColorGroup group = isEnabled() ? QPalette::Active : QPalette::Disabled;
    painter.setPen(palette().color(group, QPalette::Mid));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
    if (m_customTitle)
        return;
    const QRect title = titleRect();
    painter.fillRect(title, palette().color(group, QPalette::Button));
    painter.setPen(palette().color(group, QPalette::ButtonText));
    int right = title.right();
    for (QToolButton *button : {m_closeButton, m_floatButton})
        if (!button->isHidden())
            right -= title.height();
    painter.drawText(
        QRect(title.left() + kTitleMargin, title.top(), right - title.left() - kTitleMargin, title.height()),
        Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, windowTitle());
}

/*!
    \since 6.0

    Fills \a option with the state of the dock widget: its title and which of the close, move and float actions it
    offers. The title bar is never vertical.
*/
void QDockWidget::initStyleOption(QStyleOptionDockWidget *option) const {
    if (!option)
        return;
    option->initFrom(this);
    option->title = windowTitle();
    option->closable = m_features.testFlag(DockWidgetClosable);
    option->movable = m_features.testFlag(DockWidgetMovable);
    option->floatable = m_features.testFlag(DockWidgetFloatable);
    option->verticalTitleBar = false;
}

/*!
    \reimp
*/
void QDockWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    layoutParts();
}

/*!
    \reimp

    Double-clicking the title bar of a floatable dock widget makes it float, or docks it again.
*/
void QDockWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && titleRect().contains(event->pos()) && !m_customTitle &&
        m_features.testFlag(DockWidgetFloatable)) {
        setFloating(!isFloating());
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

/*!
    \reimp

    A dock widget that is not closable ignores the close.
*/
void QDockWidget::closeEvent(QCloseEvent *event) {
    if (!m_features.testFlag(DockWidgetClosable)) {
        event->ignore();
        return;
    }
    QWidget::closeEvent(event);
    if (!isWindow())
        hide();
}

/*!
    \reimp
*/
void QDockWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    m_toggleView->setChecked(true);
    emit visibilityChanged(true);
}

/*!
    \reimp
*/
void QDockWidget::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    if (isHidden())
        m_toggleView->setChecked(false);
    emit visibilityChanged(false);
}

/*!
    \reimp
*/
void QDockWidget::changeEvent(QEvent *event) {
    if (event->type() == QEvent::StyleChange)
        updateButtons();
    if (event->type() == QEvent::WindowTitleChange || event->type() == QEvent::FontChange ||
        event->type() == QEvent::StyleChange) {
        updateGeometry();
        layoutParts();
        update();
    }
    QWidget::changeEvent(event);
}

#include "moc_qdockwidget.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
