// MIT License - see LICENSE
#include "qfluentstyle_p.h"

#include "../gui/qpa/qplatformintegration_p.h"

#include <QtCore/qvariant.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qstylehints.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qabstractscrollarea.h>
#include <QtWidgets/qabstractslider.h>
#include <QtWidgets/qabstractspinbox.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qcalendarwidget.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qlistview.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qstyleoption.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qgraphicseffect.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qtoolbutton.h>

#include "qwidget_p.h"

#include <algorithm>
#include <cmath>

using QtPrivate::FluentColors;
using QtPrivate::fluentOver;

namespace {

// The channels of the animations of a widget.
enum Channel {
    HoverChannel,
    PressChannel,
    CheckChannel,
    FillChannel,
    SwitchChannel,
    StretchChannel,
    GrowChannel,
    ValueChannel,
    BusyChannel,
    TabLineChannel = 1000 // its position and width, in a tab bar
};

// The durations of WinUI as springs: a critically damped spring is at rest to within 1 percent after about
// 6.6 / sqrt(stiffness) seconds, and keeps its speed when it is turned around, which a timed curve does not.
constexpr QtPrivate::SpringSpec fastSpring{1.0, 6400};   // 83 ms: the fills that follow the pointer
constexpr QtPrivate::SpringSpec normalSpring{1.0, 1600}; // 167 ms: marks, knobs, the width of a scroll bar
constexpr QtPrivate::SpringSpec slowSpring{1.0, 400};    // 333 ms: a progress bar that has a new value

constexpr int buttonPadding = 11; // WinUI: 11 at the sides, 5 above and below
constexpr int fieldPadding = 10;
constexpr int chevronWidth = 32;
constexpr int spinButtonWidth = 24;
constexpr int spinMargin = 4;
constexpr int sliderExtent = 20;
constexpr int progressThickness = 4;
constexpr int footerButtonWidth = 110; // of the buttons of a dialog
constexpr int footerPadding = 14;      // between the top of a dialog's footer and its buttons
constexpr int footerGap = 6;           // between what is over the footer and the footer
constexpr int menuMargin = 4;
constexpr int menuLeft = 32;  // before the text of a menu row: its check mark or icon
constexpr int menuRight = 12; // after its shortcut

bool isSwitch(const QWidget *widget) {
    return qobject_cast<const QCheckBox *>(widget) && widget->property("materialSwitch").toBool();
}

bool isDestructive(const QWidget *widget) {
    if (!widget)
        return false;
    if (widget->property("ntDestructive").toBool())
        return true;
    const auto *box = qobject_cast<const QDialogButtonBox *>(widget->parentWidget());
    const auto *button = qobject_cast<const QAbstractButton *>(widget);
    return box && button &&
           box->buttonRole(const_cast<QAbstractButton *>(button)) == // NOLINT(cppcoreguidelines-pro-type-const-cast)
               QDialogButtonBox::DestructiveRole;
}

// A list marked as a navigation pane. In Nt a QListWidget is not a QListView, as it is in Qt, so both are asked for.
bool isListView(const QWidget *widget) {
    if (const auto *view = qobject_cast<const QListView *>(widget))
        return view->viewMode() == QListView::ListMode;
    const auto *list = qobject_cast<const QListWidget *>(widget);
    return list && list->viewMode() == QListView::ListMode;
}

bool isSidebar(const QWidget *widget) {
    return widget && widget->property("materialList").toString() == QLatin1String("navigationDrawer") &&
           isListView(widget);
}

constexpr int paneRowHeight = 40;
constexpr int panePadding = 12;

QString buttonKind(const QWidget *widget) { return widget ? widget->property("materialButton").toString() : QString(); }

// `color` as a disabled control has it: half as strong, or in high contrast the color that the theme has for it, as
// every color of such a theme is opaque.
QColor faded(const FluentColors &theme, QColor color, bool enabled) {
    if (enabled)
        return color;
    if (theme.highContrast)
        return theme.disabledText;
    color.setAlpha(static_cast<int>(std::lround(color.alpha() * 0.5)));
    return color;
}

// The width of the edge of a control: 1, or 2 in high contrast.
double edgeWidth(const FluentColors &theme) { return theme.borderWidth > 0 ? theme.borderWidth : 1.0; }

void fillRounded(QPainter *painter, const QRectF &rect, double radius, const QBrush &brush) {
    if (brush.style() == Qt::SolidPattern && brush.color().alpha() == 0)
        return;
    painter->setPen(Qt::NoPen);
    painter->setBrush(brush);
    painter->drawRoundedRect(rect, radius, radius);
}

// An outline of `width` that lies inside `rect`.
void strokeRounded(QPainter *painter, const QRectF &rect, double radius, const QBrush &brush, double width) {
    if ((brush.style() == Qt::SolidPattern && brush.color().alpha() == 0) || width <= 0)
        return;
    const double half = width / 2;
    painter->setPen(QPen(brush, width));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(rect.adjusted(half, half, -half, -half), std::max(0.0, radius - half),
                             std::max(0.0, radius - half));
}

// The edge of a raised control: `top` along the top and the sides, and `bottom` in the last few pixels, as Fluent's
// elevation border has it.
QBrush elevation(const QRectF &rect, const QColor &top, const QColor &bottom) {
    QLinearGradient gradient(rect.left(), rect.top(), rect.left(), rect.bottom());
    const double h = std::max(1.0, rect.height());
    gradient.setColorAt(0, top);
    gradient.setColorAt(std::max(0.0, (h - 4) / h), top);
    gradient.setColorAt(1, bottom);
    return QBrush(gradient);
}

// The color `part` of the way from `from` to `to`, translucency included.
QColor blend(const QColor &from, const QColor &to, double part) {
    const double t = std::clamp(part, 0.0, 1.0);
    const auto mix = [t](int a, int b) { return static_cast<int>(std::lround(a + (b - a) * t)); };
    return QColor(mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue()),
                  mix(from.alpha(), to.alpha()));
}

// Lines from point to point, with round ends, of the part `drawn` of their whole length.
void strokeLines(QPainter *painter, const QPointF &a, const QPointF &b, const QPointF &c, const QColor &color,
                 double width, double drawn = 1.0) {
    const auto length = [](const QPointF &from, const QPointF &to) {
        return std::hypot(to.x() - from.x(), to.y() - from.y());
    };
    const double first = length(a, b), second = length(b, c);
    double left = (first + second) * std::clamp(drawn, 0.0, 1.0);
    if (left <= 0 || first <= 0 || second <= 0)
        return;
    QPainterPath path(a);
    path.lineTo(a + (b - a) * std::min(1.0, left / first));
    left -= first;
    if (left > 0)
        path.lineTo(b + (c - b) * std::min(1.0, left / second));
    QPen pen(QBrush(color), width);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(path);
}

void drawChevron(QPainter *painter, const QPointF &center, const QColor &color, bool up = false) {
    const double sign = up ? -1.0 : 1.0;
    strokeLines(painter, center + QPointF(-3.5, -1.75 * sign), center + QPointF(0, 1.75 * sign),
                center + QPointF(3.5, -1.75 * sign), color, 1.2);
}

QString labelOf(const QString &text) {
    const qsizetype at = text.indexOf(QLatin1Char('\t'));
    return at < 0 ? text : text.left(at);
}

QString shortcutOf(const QString &text) {
    const qsizetype at = text.indexOf(QLatin1Char('\t'));
    return at < 0 ? QString() : text.mid(at + 1);
}

} // namespace

namespace {

// The InfoBar of WinUI: its severity, from the property "fluentInfoBar" ("informational", "success", "warning" or
// "error"), or -1.
int infoBarSeverity(const QWidget *widget) {
    const QString kind = widget ? widget->property("fluentInfoBar").toString().toLower() : QString();
    if (kind == QLatin1String("informational") || kind == QLatin1String("info"))
        return 0;
    if (kind == QLatin1String("success"))
        return 1;
    if (kind == QLatin1String("warning") || kind == QLatin1String("caution"))
        return 2;
    if (kind == QLatin1String("error") || kind == QLatin1String("critical"))
        return 3;
    return -1;
}

// What WinUI's InfoBar of each severity is filled with and has as its icon, in the light and the dark theme: the
// SystemFillColor...Background and SystemFillColor... resources (attention, success, caution, critical).
struct InfoBarColors {
    QRgb lightFill, darkFill, lightIcon, darkIcon;
};
constexpr InfoBarColors infoBarColors[] = {
    {0xF6F6F6, 0x2F2F2F, 0x005FB8, 0x60CDFF}, // informational
    {0xDFF6DD, 0x393D1B, 0x0F7B0F, 0x6CCB5F}, // success
    {0xFFF4CE, 0x433519, 0x9D5D00, 0xFCE100}, // warning
    {0xFDE7E9, 0x442726, 0xC42B1C, 0xFF99A4}, // error
};

constexpr int infoBarIconRoom = 48; // the icon is drawn in the margin at the start of the bar

} // namespace

QFluentStyle::QFluentStyle() : m_animator(std::make_unique<QtPrivate::Animator>()) {}

QFluentStyle::~QFluentStyle() = default;

// The colors go by the palette of the widget, so that an application that sets its own, dark or with another
// highlight, is followed.
FluentColors QFluentStyle::colorsOf(const QStyleOption *option) const {
    // In a high contrast theme, the colors of the theme and no others.
    if (QtPrivate::platformHighContrast()) {
        if (const QHighContrastColors theme = QtPrivate::platformHighContrastColors(); theme.isValid())
            return QtPrivate::fluentHighContrastColors(theme);
    }
    const QColor window = option->palette.color(QPalette::Active, QPalette::Window);
    const QColor text = option->palette.color(QPalette::Active, QPalette::WindowText);
    const bool dark = window.lightness() < text.lightness();
    const QColor highlight = option->palette.color(QPalette::Active, QPalette::Highlight);
    const FluentColors colors = QtPrivate::fluentColors(dark, QtPrivate::platformAccentColor());
    // A highlight that is not the accent of the style is the application's own.
    if (colors.accent.rgb() != highlight.rgb())
        return QtPrivate::fluentColors(dark, highlight);
    return colors;
}

double QFluentStyle::animated(const QWidget *widget, int channel, double target, QtPrivate::SpringSpec spring,
                              bool moves) const {
    if (!widget)
        return target;
    if (!QtPrivate::platformAnimationsEnabled() || (moves && QtPrivate::platformReducedMotion())) {
        m_animator->place(widget, channel, target);
        return target;
    }
    return m_animator->value(widget, channel, target, spring, 0.004);
}

double QFluentStyle::switchPosition(const QWidget *widget, bool on) const {
    return animated(widget, SwitchChannel, on ? 1.0 : 0.0, normalSpring, true);
}

bool QFluentStyle::showsFocus(const QStyleOption *option) const {
    return (option->state & State_HasFocus) && (m_keyboard || (option->state & State_KeyboardFocusChange));
}

void QFluentStyle::polish(QWidget *widget) {
    QFusionStyle::polish(widget);
    // The buttons of a dialog's footer are as wide as one another at least.
    if (auto *button = qobject_cast<QPushButton *>(widget);
        button && qobject_cast<QDialogButtonBox *>(button->parentWidget()))
        button->setMinimumWidth(std::max(button->minimumWidth(), footerButtonWidth));
    // The footer of a dialog is painted from above its buttons. The button box keeps that room as a margin of its own:
    // the spacing of the dialog's layout is smaller, and the footer would cover the last line of the text over it.
    if (auto *box = qobject_cast<QDialogButtonBox *>(widget); box && qobject_cast<QDialog *>(box->window())) {
        const QMargins m = box->contentsMargins();
        box->setContentsMargins(m.left(), std::max(m.top(), footerPadding + footerGap), m.right(), m.bottom());
    }
    // An InfoBar has room for its icon, and the text of a command bar is beside the icons of its buttons.
    if (auto *frame = qobject_cast<QFrame *>(widget); frame && infoBarSeverity(frame) >= 0) {
        const QMargins m = frame->contentsMargins();
        frame->setContentsMargins(std::max(m.left(), infoBarIconRoom), std::max(m.top(), 10), std::max(m.right(), 12),
                                  std::max(m.bottom(), 10));
    }
    if (auto *bar = qobject_cast<QToolBar *>(widget);
        bar && bar->property("materialToolBar").toString() == QLatin1String("appBar")) {
        bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        bar->setMovable(false); // a command bar has no handle to drag it by
    }
    // A label with the property "fluentText" has the font of that role of the type ramp.
    if (qobject_cast<QLabel *>(widget)) {
        bool known = false;
        const QtPrivate::FluentTextRole role =
            QtPrivate::fluentTextRoleFromName(widget->property("fluentText").toString(), &known);
        if (known)
            widget->setFont(QtPrivate::fluentFont(QApplication::font(), role, QtPrivate::platformTextScaleFactor()));
    }
    if (qobject_cast<QAbstractButton *>(widget) || qobject_cast<QComboBox *>(widget) ||
        qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QAbstractSlider *>(widget) ||
        qobject_cast<QTabBar *>(widget) || qobject_cast<QLineEdit *>(widget))
        widget->setAttribute(Qt::WA_Hover);
}

void QFluentStyle::unpolish(QWidget *widget) {
    // The label has the font of its parent again.
    if (qobject_cast<QLabel *>(widget)) {
        bool known = false;
        QtPrivate::fluentTextRoleFromName(widget->property("fluentText").toString(), &known);
        if (known)
            widget->setFont(QFont());
    }
    QFusionStyle::unpolish(widget);
}

void QFluentStyle::polish(QApplication *application) {
    QFusionStyle::polish(application);
    if (application)
        application->installEventFilter(this);
}

void QFluentStyle::unpolish(QApplication *application) {
    if (application)
        application->removeEventFilter(this);
    m_animator->clear();
    QFusionStyle::unpolish(application);
}

namespace {

// A menu, or a tool tip (which the label of QToolTip says by a property it sets before it shows), that lies inside the window.
bool isAcrylicPopup(const QObject *watched) {
    const auto *widget = qobject_cast<const QWidget *>(watched);
    if (!widget || widget->isWindow() || !widget->parentWidget())
        return false;
    return qobject_cast<const QMenu *>(widget) || widget->property("_nt_materialRichToolTip").isValid();
}

} // namespace

// A menu or a tool tip fades in, in WinUI's 167 ms: an opacity effect that goes when it is done. A fade is not movement, so
// less motion does not stop it; Windows' animation effects off does.
void QFluentStyle::fadeIn(QWidget *popup) const {
    if (!QtPrivate::platformAnimationsEnabled())
        return;
    auto *effect = new QGraphicsOpacityEffect(popup);
    effect->setOpacity(0.0);
    popup->setGraphicsEffect(effect);
    const QPointer<QWidget> guard(popup);
    new QtPrivate::Transition(popup, QStringLiteral("fluentFade"), normalSpring, [guard](double part) {
        if (!guard)
            return false;
        if (part >= 1.0) {
            guard->setGraphicsEffect(nullptr);
            return false;
        }
        if (auto *fading = qobject_cast<QGraphicsOpacityEffect *>(guard->graphicsEffect()))
            fading->setOpacity(std::clamp(part, 0.0, 1.0));
        return true;
    });
}

const QImage *QFluentStyle::backdropOf(const QWidget *popup) const {
    for (const Backdrop &entry : m_backdrops) {
        if (entry.popup == popup)
            return &entry.image;
    }
    return nullptr;
}

void QFluentStyle::forgetBackdrop(const QWidget *popup) const {
    m_backdrops.erase(
        std::remove_if(m_backdrops.begin(), m_backdrops.end(),
                       [popup](const Backdrop &entry) { return entry.popup.isNull() || entry.popup == popup; }),
        m_backdrops.end());
}

void QFluentStyle::captureBackdrop(QWidget *popup) const {
    forgetBackdrop(popup);
    QWidget *host = popup->parentWidget();
    // None where the user turned transparency off, and in high contrast, where nothing is translucent.
    if (!host || !QtPrivate::platformTransparencyEnabled() || QtPrivate::platformHighContrast())
        return;
    const qreal ratio = popup->devicePixelRatio() > 0 ? popup->devicePixelRatio() : 1.0;
    constexpr int margin = 24; // the blur reaches this far from the edges, so they get what is beyond them
    const QRect shown = popup->geometry();
    const QRect area = shown.adjusted(-margin, -margin, margin, margin).intersected(host->rect());
    if (area.isEmpty() || shown.isEmpty())
        return;
    QImage image(QSize(qRound(area.width() * ratio), qRound(area.height() * ratio)),
                 QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(host->palette().color(QPalette::Window));
    // The window as it is without the popup, which is shown but not yet painted: render() leaves out a child that has been
    // hidden, so the popup says that it is for as long as the picture takes.
    auto &data = QtPrivate::WidgetAccess::data(popup);
    const bool before = data.hiddenExplicitly;
    data.hiddenExplicitly = true;
    host->render(&image, -area.topLeft(), QRegion(area));
    data.hiddenExplicitly = before;
    QStyleOption option;
    option.initFrom(popup);
    const FluentColors c = colorsOf(&option);
    const QImage blurred = QtPrivate::fluentAcrylic(image, c.popover, 0.85, std::max(1, qRound(12 * ratio)));
    const QRect part(QPoint(qRound((shown.x() - area.x()) * ratio), qRound((shown.y() - area.y()) * ratio)),
                     QSize(qRound(shown.width() * ratio), qRound(shown.height() * ratio)));
    QImage under = blurred.copy(part);
    under.setDevicePixelRatio(ratio);
    m_backdrops.push_back({popup, under});
}

void QFluentStyle::paintPopover(QPainter *painter, const QRectF &rect, double radius, const QWidget *popup,
                                const QColor &fallback) const {
    const QImage *backdrop = backdropOf(popup);
    const qreal ratio = backdrop && backdrop->devicePixelRatio() > 0 ? backdrop->devicePixelRatio() : 1.0;
    if (backdrop && popup &&
        QSize(qRound(backdrop->width() / ratio), qRound(backdrop->height() / ratio)) == popup->size()) {
        QPainterPath path;
        path.addRoundedRect(rect, radius, radius);
        painter->save();
        painter->setClipPath(path);
        painter->drawImage(QPointF(0, 0), *backdrop);
        painter->restore();
        return;
    }
    fillRounded(painter, rect, radius, fallback);
}

bool QFluentStyle::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::Show && isAcrylicPopup(watched)) {
        captureBackdrop(static_cast<QWidget *>(watched));
        fadeIn(static_cast<QWidget *>(watched));
    } else if (event->type() == QEvent::Hide && isAcrylicPopup(watched))
        forgetBackdrop(static_cast<QWidget *>(watched));
    if (event->type() == QEvent::MouseButtonPress) {
        m_keyboard = false;
    } else if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_Left || key == Qt::Key_Right ||
            key == Qt::Key_Up || key == Qt::Key_Down)
            m_keyboard = true;
    }
    return QFusionStyle::eventFilter(watched, event);
}

void QFluentStyle::drawFocus(const QStyleOption *option, QPainter *painter, const QRectF &rect, double radius) const {
    const FluentColors c = colorsOf(option);
    strokeRounded(painter, rect.adjusted(-2, -2, 2, 2), radius + 2, c.focusOuter, 2);
    strokeRounded(painter, rect, radius, c.focusInner, 1);
}

void QFluentStyle::drawButtonPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const FluentColors c = colorsOf(option);
    const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
    const bool enabled = option->state & State_Enabled;
    const bool down = option->state & State_Sunken;
    const bool on = option->state & State_On;
    const bool hover = enabled && (option->state & State_MouseOver);
    const QString kind = buttonKind(widget);
    const bool accent =
        !isDestructive(widget) && kind != QLatin1String("text") &&
        (kind == QLatin1String("filled") || (button && (button->features & QStyleOptionButton::DefaultButton)));
    // A tool button that raises when the pointer is over it, as those of a tool bar do, has no fill until then.
    const bool flat = kind == QLatin1String("text") || (button && (button->features & QStyleOptionButton::Flat)) ||
                      (option->state & State_AutoRaise);
    const QRectF r(option->rect);
    const double radius = QtPrivate::fluentMetrics().controlRadius;
    // The fill fades to that of the pointer and to that of a press, in 83 ms.
    const double near = animated(widget, HoverChannel, hover ? 1.0 : 0.0, fastSpring, false);
    const double held = animated(widget, PressChannel, (down || on) ? 1.0 : 0.0, fastSpring, false);

    if (accent) {
        QColor fill = c.accentDisabled;
        if (enabled)
            fill = blend(blend(c.accent, c.accentHover, near), c.accentPressed, held);
        fillRounded(painter, r, radius, fill);
        if (c.highContrast) {
            strokeRounded(painter, r, radius, enabled ? c.border : c.disabledText, c.borderWidth);
        } else if (enabled) {
            // The lighter top and the darker bottom of an accent control.
            const bool dark = c.onAccent.lightness() < 128;
            strokeRounded(painter, r, radius,
                          elevation(r, QColor(255, 255, 255, dark ? 24 : 20), QColor(0, 0, 0, dark ? 70 : 102)), 1);
        }
    } else {
        const QColor rest = flat ? c.subtle : c.control;
        const QColor pointer = flat ? c.subtleHover : c.controlHover;
        const QColor pressed = flat ? c.subtlePressed : c.controlPressed;
        const QColor fill =
            !enabled ? (flat ? c.subtle : c.controlDisabled) : blend(blend(rest, pointer, near), pressed, held);
        fillRounded(painter, r, radius, fill);
        if (!flat)
            strokeRounded(painter, r, radius,
                          elevation(r, faded(c, c.controlStroke, enabled), faded(c, c.controlStrokeBottom, enabled)),
                          edgeWidth(c));
    }
    if (showsFocus(option))
        drawFocus(option, painter, r, radius);
}

void QFluentStyle::drawCheck(const QStyleOption *option, QPainter *painter, const QWidget *widget,
                             bool exclusive) const {
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool partly = option->state & State_NoChange;
    const bool set = (option->state & State_On) || partly;
    const bool hover = enabled && (option->state & State_MouseOver);
    const bool down = enabled && (option->state & State_Sunken);
    // In an item view one widget draws many marks, which therefore do not move.
    const QWidget *own = qobject_cast<const QAbstractButton *>(widget) ? widget : nullptr;
    const double shown = animated(own, CheckChannel, set ? 1.0 : 0.0, normalSpring, true);
    const double filled = animated(own, FillChannel, set ? 1.0 : 0.0, fastSpring, false);
    const int size = std::min({QtPrivate::fluentMetrics().indicator, option->rect.width(), option->rect.height()});
    // On whole pixels, so that the edges are sharp.
    const int boxLeft = option->rect.left() + (option->rect.width() - size) / 2;
    const int boxTop = option->rect.top() + (option->rect.height() - size) / 2;
    const QRectF box(boxLeft, boxTop, size, size);
    const double radius = exclusive ? size / 2.0 : 4.0;
    const double unit = size / 20.0;

    const QColor accentFill = !enabled ? c.accentDisabled : down ? c.accentPressed : hover ? c.accentHover : c.accent;
    QColor empty = down ? c.subtleHover : hover ? c.subtlePressed : c.subtle;
    if (empty.alpha() == 0)
        empty = c.subtlePressed;
    fillRounded(painter, box, radius, blend(empty, accentFill, filled));
    if (filled < 1)
        strokeRounded(painter, box, radius, blend(faded(c, c.strongStroke, enabled), accentFill, filled), edgeWidth(c));
    if (shown > 0.01) {
        const QColor mark = enabled ? c.onAccent : c.onAccentDisabled;
        if (exclusive) {
            // The dot grows under the pointer and shrinks while pressed, and grows from nothing when it appears.
            const double dot = (down ? 4.0 : hover ? 6.0 : 5.0) * unit * std::clamp(shown, 0.0, 1.0);
            painter->setPen(Qt::NoPen);
            painter->setBrush(mark);
            painter->drawEllipse(box.center(), dot, dot);
        } else if (partly) {
            const double half = 4.5 * unit * std::clamp(shown, 0.0, 1.0);
            fillRounded(painter, QRectF(box.center().x() - half, box.center().y() - 0.75, 2 * half, 1.5), 0.75, mark);
        } else {
            // The check mark is drawn as a stroke, from its start to its end.
            strokeLines(painter, box.topLeft() + QPointF(5, 10.5) * unit, box.topLeft() + QPointF(8.5, 14) * unit,
                        box.topLeft() + QPointF(15, 6.5) * unit, mark, 1.6 * unit, shown);
        }
    }
    if (showsFocus(option))
        drawFocus(option, painter, box, radius);
}

void QFluentStyle::drawSwitch(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const FluentColors c = colorsOf(option);
    const QtPrivate::FluentMetrics m = QtPrivate::fluentMetrics();
    const bool enabled = option->state & State_Enabled;
    const bool on = option->state & State_On;
    const bool hover = enabled && (option->state & State_MouseOver);
    const bool down = enabled && (option->state & State_Sunken);
    const double position = switchPosition(widget, on);
    const double filled = animated(widget, FillChannel, on ? 1.0 : 0.0, fastSpring, false);
    const double grown = animated(widget, GrowChannel, (hover || down) ? 1.0 : 0.0, fastSpring, true);
    const double stretch = animated(widget, StretchChannel, down ? 1.0 : 0.0, fastSpring, true);
    const QRectF track(option->rect.left(), option->rect.top() + (option->rect.height() - m.switchHeight) / 2.0,
                       m.switchWidth, m.switchHeight);
    const QColor accentFill = !enabled ? c.accentDisabled : down ? c.accentPressed : hover ? c.accentHover : c.accent;
    fillRounded(painter, track, m.switchHeight / 2.0,
                blend(hover && !down ? c.subtleHover : c.subtlePressed, accentFill, filled));
    if (filled < 1)
        strokeRounded(painter, track, m.switchHeight / 2.0,
                      blend(faded(c, c.strongStroke, enabled), accentFill, filled), edgeWidth(c));
    // The knob grows under the pointer, and stretches while pressed.
    const double height = 12 + 2 * std::clamp(grown, 0.0, 1.0);
    const double width = height + 3 * std::clamp(stretch, 0.0, 1.0);
    const double margin = 4;
    const double left = track.left() + margin;
    const double right = track.right() - margin - width;
    const QRectF knob(left + (right - left) * position, track.center().y() - height / 2, width, height);
    const QColor color = blend(faded(c, c.secondaryText, enabled), enabled ? c.onAccent : c.onAccentDisabled, filled);
    fillRounded(painter, knob, height / 2.0, color);
    if (showsFocus(option))
        drawFocus(option, painter, track, m.switchHeight / 2.0);
}

void QFluentStyle::drawField(const QStyleOption *option, QPainter *painter, const QRect &rect, bool focused,
                             bool error) const {
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool hover = enabled && (option->state & State_MouseOver);
    const double radius = QtPrivate::fluentMetrics().controlRadius;
    const QRectF r(rect);
    fillRounded(painter, r, radius,
                !enabled  ? c.controlDisabled
                : focused ? c.fieldFocus
                : hover   ? c.fieldHover
                          : c.field);
    // The sides are light and the bottom is strong; focus makes the bottom the accent, twice as thick.
    strokeRounded(painter, r, radius,
                  elevation(r, faded(c, c.controlStroke, enabled), faded(c, c.strongStroke, enabled)), edgeWidth(c));
    if (focused || error) {
        painter->save();
        painter->setClipRect(QRectF(r.left(), r.bottom() - 2.5, r.width(), 3));
        strokeRounded(painter, r, radius, error ? c.critical : c.accent, 2);
        painter->restore();
    }
}

void QFluentStyle::drawComboBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *combo = static_cast<const QStyleOptionComboBox *>(option);
    const bool enabled = option->state & State_Enabled;
    if (combo->editable) {
        const QWidget *focus = QApplication::focusWidget();
        drawField(option, painter, option->rect,
                  (option->state & State_HasFocus) || (focus && widget && widget->isAncestorOf(focus)), false);
    } else {
        QStyleOption panel = *option;
        if (option->state & State_On)
            panel.state |= State_Sunken;
        panel.state &= ~State(State_On);
        drawButtonPanel(&panel, painter, widget);
    }
    const FluentColors c = colorsOf(option);
    const QPalette::ColorGroup group = enabled ? QPalette::Active : QPalette::Disabled;
    QColor text = option->palette.color(group, QPalette::ButtonText);
    if (c.highContrast && enabled && !combo->editable && (option->state & (State_MouseOver | State_On | State_Sunken)))
        text = c.onHover; // on the highlight
    drawChevron(painter, QPointF(option->rect.right() + 1 - 18, option->rect.center().y() + 0.5),
                enabled ? c.secondaryText : faded(c, c.secondaryText, false));
    painter->setClipRect(option->rect.adjusted(1, 1, -chevronWidth, -1));
    int left = buttonPadding;
    if (!combo->currentIcon.isNull()) {
        const QSize size = combo->iconSize.isValid() ? combo->iconSize : QSize(16, 16);
        combo->currentIcon.paint(
            painter, QRect(option->rect.left() + left, option->rect.top(), size.width(), option->rect.height()),
            Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
        left += size.width() + 6;
    }
    painter->setPen(text);
    painter->drawText(option->rect.adjusted(left, 0, -chevronWidth, 0),
                      Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, combo->currentText);
}

// A field with a button for less and one for more at its right end, which have no frame until the pointer comes.
void QFluentStyle::drawSpinBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *spin = static_cast<const QStyleOptionSpinBox *>(option);
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    drawField(option, painter, option->rect, option->state & State_HasFocus, false);
    if (spin->buttonSymbols == QAbstractSpinBox::NoButtons)
        return;
    const struct {
        SubElement element;
        SubControl control;
        bool up, enabled, pressed;
    } buttons[] = {{SE_SpinBoxUp, SC_SpinBoxUp, true, spin->upEnabled, spin->upPressed},
                   {SE_SpinBoxDown, SC_SpinBoxDown, false, spin->downEnabled, spin->downPressed}};
    for (const auto &b : buttons) {
        const bool usable = enabled && b.enabled;
        const QRectF r(proxy()->subElementRect(b.element, option, widget));
        const bool hover = usable && (spin->activeSubControls & b.control) && (option->state & State_MouseOver);
        if (b.pressed || hover)
            fillRounded(painter, r, 3, b.pressed ? c.subtlePressed : c.subtleHover);
        drawChevron(painter, r.center(),
                    usable ? (c.highContrast && (hover || b.pressed) ? c.onHover : c.secondaryText)
                           : faded(c, c.secondaryText, false),
                    b.up);
    }
}

void QFluentStyle::drawSlider(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *slider = static_cast<const QStyleOptionSlider *>(option);
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool horizontal = slider->orientation == Qt::Horizontal;
    const QRectF groove(proxy()->subElementRect(SE_SliderGroove, option, widget));
    const QRectF handle(proxy()->subElementRect(SE_SliderHandle, option, widget));
    const bool hover = enabled && (option->state & State_MouseOver);
    const bool down = enabled && (option->state & State_Sunken);
    const double track = QtPrivate::fluentMetrics().track;

    fillRounded(painter, groove, track / 2.0, faded(c, c.strongStroke, enabled));
    QRectF filled = groove;
    const QPointF middle = handle.center();
    if (horizontal && !slider->upsideDown)
        filled.setRight(middle.x());
    else if (horizontal)
        filled.setLeft(middle.x());
    else if (!slider->upsideDown)
        filled.setTop(middle.y());
    else
        filled.setBottom(middle.y());
    fillRounded(painter, filled, track / 2.0, enabled ? c.accent : c.accentDisabled);

    // A round thumb with a dot of the accent in it, which grows under the pointer and shrinks while pressed.
    const bool dark = c.onAccent.lightness() < 128;
    const double radius = sliderExtent / 2.0;
    if (c.highContrast) {
        painter->setPen(QPen(QBrush(enabled ? c.border : c.disabledText), c.borderWidth));
        painter->setBrush(c.control);
    } else {
        painter->setPen(QPen(QBrush(dark ? QColor(255, 255, 255, 28) : QColor(0, 0, 0, 24)), 1));
        painter->setBrush(dark ? QColor(0x45, 0x45, 0x45) : QColor(255, 255, 255));
    }
    painter->drawEllipse(middle, radius - 0.5, radius - 0.5);
    const double dot = animated(widget, GrowChannel, down ? 5.0 : hover ? 7.0 : 6.0, fastSpring, false);
    painter->setPen(Qt::NoPen);
    painter->setBrush(enabled ? c.accent : c.accentDisabled);
    painter->drawEllipse(middle, dot, dot);
    if (showsFocus(option)) {
        painter->setPen(QPen(QBrush(c.focusOuter), 2));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(middle, radius + 1, radius + 1);
    }
}

// A thin track with the percentage beside it, as there is no room for text on it.
void QFluentStyle::drawProgressBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *bar = static_cast<const QStyleOptionProgressBar *>(option);
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRect r = option->rect;
    const bool vertical = !(option->state & State_Horizontal) && r.height() > r.width();
    const bool busy = bar->minimum == bar->maximum;
    const bool labelled = bar->textVisible && !bar->text.isEmpty() && !busy;

    QRect room = r;
    QRect label;
    if (labelled) {
        const QFontMetrics &fm = option->fontMetrics;
        if (vertical) {
            label = QRect(r.left(), r.bottom() + 1 - fm.height(), r.width(), fm.height());
            room.setBottom(label.top() - 5);
        } else {
            const int width = std::max(fm.horizontalAdvance(bar->text), fm.horizontalAdvance(QLatin1String("100%")));
            label = QRect(r.right() + 1 - width, r.top(), width, r.height());
            room.setRight(label.left() - 9);
        }
    }
    const int across = ((vertical ? room.width() : room.height()) - progressThickness) / 2;
    const QRectF track = vertical ? QRect(room.left() + across, room.top(), progressThickness, room.height())
                                  : QRect(room.left(), room.top() + across, room.width(), progressThickness);
    fillRounded(painter, track, progressThickness / 2.0, faded(c, c.strongStroke, enabled));

    const double length = vertical ? track.height() : track.width();
    double from = 0, to = 0;
    const bool moves =
        widget && enabled && QtPrivate::platformAnimationsEnabled() && !QtPrivate::platformReducedMotion();
    if (busy && moves) {
        // Two pieces that chase each other along the track, as in WinUI's indeterminate bar, one cycle in two seconds.
        // Timed from the first time that this bar was drawn (kept in a channel that never moves), so that the first
        // picture of it is always the same: both pieces are on the track.
        const double now = m_animator->seconds();
        double started = m_animator->target(widget, BusyChannel, -1.0);
        if (started < 0) {
            m_animator->place(widget, BusyChannel, now);
            started = now;
        }
        const double cycle = std::fmod((now - started) / 2.0 + 0.3, 1.0);
        const auto chase = [&](double delay, double share) {
            const double p = std::fmod(cycle + 1.0 - delay, 1.0);
            const double eased = p * p * (3 - 2 * p);
            const double piece = share * length;
            const double begin = std::max(0.0, -piece + (length + piece) * eased);
            const double end = std::min(length, -piece + (length + piece) * eased + piece);
            if (end - begin < 0.5)
                return;
            const QRectF part = vertical ? QRectF(track.left(), track.top() + begin, track.width(), end - begin)
                                         : QRectF(track.left() + begin, track.top(), end - begin, track.height());
            fillRounded(painter, part, progressThickness / 2.0, c.accent);
        };
        chase(0.0, 0.4);
        chase(0.2, 0.25);
        m_animator->keepPainting(widget);
    } else if (busy) {
        // Where nothing may move, dashes all along the track, since a single piece would read as progress.
        const int dashes = static_cast<int>(std::ceil(length / 20));
        for (int i = 0; i < dashes; ++i) {
            const double at = 20.0 * i;
            const double dash = std::min(10.0, length - at);
            const QRectF piece = vertical ? QRectF(track.left(), track.top() + at, track.width(), dash)
                                          : QRectF(track.left() + at, track.top(), dash, track.height());
            fillRounded(painter, piece, progressThickness / 2.0, enabled ? c.accent : c.accentDisabled);
        }
    } else {
        const qint64 span = static_cast<qint64>(bar->maximum) - bar->minimum;
        const qint64 done =
            std::clamp<qint64>(static_cast<qint64>(bar->progress) - bar->minimum, 0, std::max<qint64>(span, 0));
        const double part = span > 0 ? static_cast<double>(done) / static_cast<double>(span) : 0.0;
        to = length * std::clamp(animated(widget, ValueChannel, part, slowSpring, true), 0.0, 1.0);
    }
    if (to - from > 0.5) {
        const bool backwards = vertical ? !bar->invertedAppearance : bar->invertedAppearance;
        const double start = backwards ? length - to : from;
        const QRectF part = vertical ? QRectF(track.left(), track.top() + start, track.width(), to - from)
                                     : QRectF(track.left() + start, track.top(), to - from, track.height());
        fillRounded(painter, part, progressThickness / 2.0, enabled ? c.accent : c.accentDisabled);
    }
    if (labelled) {
        painter->setPen(option->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
        painter->drawText(label, static_cast<int>(Qt::AlignCenter) | Qt::TextSingleLine, bar->text);
    }
}

// A thin handle without buttons, which widens under the pointer.
void QFluentStyle::drawScrollBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *bar = static_cast<const QStyleOptionSlider *>(option);
    if (bar->maximum <= bar->minimum)
        return;
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool horizontal = bar->orientation == Qt::Horizontal;
    const bool near = enabled && (option->state & (State_MouseOver | State_Sunken));
    const QRectF handle(proxy()->subElementRect(SE_ScrollBarSlider, option, widget));
    const double thickness =
        2 + 4 * std::clamp(animated(widget, HoverChannel, near ? 1.0 : 0.0, normalSpring, true), 0.0, 1.0);
    // It keeps to the outer edge.
    const QRectF thumb =
        horizontal ? QRectF(handle.left() + 2, option->rect.bottom() + 1 - 3 - thickness, handle.width() - 4, thickness)
                   : QRectF(option->rect.right() + 1 - 3 - thickness, handle.top() + 2, thickness, handle.height() - 4);
    fillRounded(painter, thumb, thickness / 2, faded(c, c.strongStroke, enabled));
}

void QFluentStyle::drawMenuItem(const QStyleOption *option, QPainter *painter) const {
    const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
    const FluentColors c = colorsOf(option);
    const QRect r = item->rect;
    if (item->menuItemType == QStyleOptionMenuItem::Separator) {
        painter->fillRect(QRect(r.left(), r.center().y(), r.width(), 1), fluentOver(c.divider, c.popover));
        return;
    }
    const bool enabled = item->state & State_Enabled;
    const bool selected = enabled && (item->state & State_Selected);
    const QPalette::ColorGroup group = enabled ? QPalette::Active : QPalette::Disabled;
    const QColor text = selected && c.highContrast ? c.onHover : item->palette.color(group, QPalette::Text);
    if (selected)
        fillRounded(painter, QRectF(r).adjusted(0, 1, 0, -1), QtPrivate::fluentMetrics().controlRadius, c.subtleHover);
    painter->setFont(item->font);
    const QPointF mark(r.left() + menuLeft / 2.0 - 2, r.top() + r.height() / 2.0);
    if (item->checked && item->checkType == QStyleOptionMenuItem::Exclusive) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(text);
        painter->drawEllipse(mark, 3, 3);
    } else if (item->checked && item->checkType == QStyleOptionMenuItem::NonExclusive) {
        strokeLines(painter, mark + QPointF(-4.5, 0.5), mark + QPointF(-1.5, 3.5), mark + QPointF(4.5, -3.25), text,
                    1.5);
    } else if (!item->icon.isNull()) {
        item->icon.paint(painter, QRect(r.left() + (menuLeft - 16) / 2 - 2, r.top() + (r.height() - 16) / 2, 16, 16),
                         Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
    }
    const bool submenu = item->menuItemType == QStyleOptionMenuItem::SubMenu;
    const QRect textRect = r.adjusted(menuLeft, 0, -(submenu ? menuRight + 12 : menuRight), 0);
    painter->setPen(text);
    QtPrivate::drawMnemonicText(painter, textRect, Qt::AlignLeft | Qt::AlignVCenter, labelOf(item->text), false);
    if (const QString shortcut = shortcutOf(item->text); !shortcut.isEmpty()) {
        painter->setPen(enabled ? c.secondaryText : text);
        painter->drawText(textRect, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, shortcut);
    }
    if (submenu) {
        const QPointF at(r.right() - menuRight - 2, r.top() + r.height() / 2.0);
        strokeLines(painter, at + QPointF(-1.75, -3.5), at + QPointF(1.75, 0), at + QPointF(-1.75, 3.5), text, 1.2);
    }
}

void QFluentStyle::drawMenuBarItem(const QStyleOption *option, QPainter *painter) const {
    const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
    const FluentColors c = colorsOf(option);
    const bool enabled = item->state & State_Enabled;
    if (enabled && (item->state & State_Selected))
        fillRounded(painter, QRectF(item->rect).adjusted(0, 2, 0, -2), QtPrivate::fluentMetrics().controlRadius,
                    (item->state & State_Sunken) ? c.subtlePressed : c.subtleHover);
    painter->setFont(item->font);
    painter->setPen(enabled && c.highContrast && (item->state & State_Selected)
                        ? c.onHover
                        : item->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    QtPrivate::drawMnemonicText(painter, item->rect, Qt::AlignCenter, item->text, false);
}

// A tab of a tab view: the selected one lies on the page as a card with rounded top corners.
void QFluentStyle::drawTab(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *tab = static_cast<const QStyleOptionTab *>(option);
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool selected = option->state & State_Selected;
    const double radius = QtPrivate::fluentMetrics().controlRadius + 4;
    QRectF r(option->rect);
    const bool top = tab->shape == QTabBar::RoundedNorth || tab->shape == QTabBar::TriangularNorth;
    // The top navigation of WinUI: text, a subtle fill under the pointer, and a line of the accent under the selected one.
    if (top && widget && widget->property("materialTabBar").toString() == QLatin1String("navigationBar")) {
        if (enabled && !selected && (option->state & State_MouseOver))
            fillRounded(painter, r.adjusted(4, 4, -4, -7), QtPrivate::fluentMetrics().controlRadius, c.subtleHover);
        // One line slides from the tab that was selected to the one that is. The tab is drawn in its own coordinates, under a
        // painter that is moved to it, so the position in the bar is what the painter has moved by.
        if (selected) {
            const double inBar = painter->transform().dx();
            const double left = animated(widget, TabLineChannel, inBar + 14, normalSpring, true);
            const double width = animated(widget, TabLineChannel + 1, r.width() - 28, normalSpring, true);
            fillRounded(painter, QRectF(left - inBar, r.bottom() - 5, std::max(width, 0.0), 3), 1.5, c.accent);
        }
        if (!tab->text.isEmpty()) {
            const QColor text =
                selected ? option->palette.color(QPalette::Active, QPalette::WindowText)
                         : (c.highContrast && (option->state & State_MouseOver) ? c.onHover : c.secondaryText);
            painter->setPen(enabled ? text : option->palette.color(QPalette::Disabled, QPalette::WindowText));
            QtPrivate::drawMnemonicText(painter, r.adjusted(0, 0, 0, -4).toRect(), Qt::AlignCenter, tab->text, false);
        }
        if (selected && showsFocus(option))
            drawFocus(option, painter, r.adjusted(4, 4, -4, -7), 4);
        return;
    }
    if (selected) {
        // Drawn taller than the tab, so that its bottom corners are hidden by the page it joins.
        const QRectF body = top ? r.adjusted(0, 3, 0, radius + 2) : r.adjusted(0, -radius - 2, 0, -3);
        painter->save();
        painter->setClipRect(r.adjusted(-1, -1, 1, 1));
        fillRounded(painter, body, radius, fluentOver(c.card, c.window));
        strokeRounded(painter, body, radius, fluentOver(c.controlStroke, c.window), 1);
        painter->restore();
    } else if (enabled && (option->state & State_MouseOver)) {
        fillRounded(painter, r.adjusted(2, 5, -2, -3), QtPrivate::fluentMetrics().controlRadius, c.subtleHover);
    }
    if (!tab->text.isEmpty()) {
        const QColor text = selected
                                ? option->palette.color(QPalette::Active, QPalette::WindowText)
                                : (c.highContrast && (option->state & State_MouseOver) ? c.onHover : c.secondaryText);
        painter->setPen(enabled ? text : option->palette.color(QPalette::Disabled, QPalette::WindowText));
        QtPrivate::drawMnemonicText(painter, option->rect.adjusted(0, top ? 2 : -2, 0, 0), Qt::AlignCenter, tab->text,
                                    false);
    }
    if (selected && showsFocus(option))
        drawFocus(option, painter, r.adjusted(4, 6, -4, -4), 4);
}

// A flat header on the surface of its view, with a line under it and between its sections.
void QFluentStyle::drawHeader(const QStyleOption *option, QPainter *painter) const {
    const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
    if (!header)
        return;
    const FluentColors c = colorsOf(option);
    const QRect r = header->rect;
    const bool enabled = header->state & State_Enabled;
    const bool horizontal = header->orientation == Qt::Horizontal;
    const QColor surface = fluentOver(c.card, c.window);
    const QColor line = fluentOver(c.divider, surface);
    painter->fillRect(r, surface);
    if (enabled && (header->state & (State_Sunken | State_MouseOver)))
        painter->fillRect(r, (header->state & State_Sunken) ? c.subtlePressed : c.subtleHover);
    if (horizontal) {
        painter->fillRect(QRect(r.left(), r.bottom(), r.width(), 1), line);
        if (!header->lastSection)
            painter->fillRect(QRect(r.right(), r.top() + 6, 1, std::max(0, r.height() - 13)), line);
    } else {
        painter->fillRect(QRect(r.right(), r.top(), 1, r.height()), line);
        if (!header->lastSection)
            painter->fillRect(QRect(r.left() + 6, r.bottom(), std::max(0, r.width() - 13), 1), line);
    }
    const int margin = proxy()->pixelMetric(PM_HeaderMargin, option, nullptr);
    QRect text = r.adjusted(margin, 0, -margin, -1);
    const QColor color =
        enabled ? (c.highContrast && (header->state & (State_Sunken | State_MouseOver)) ? c.onHover : c.secondaryText)
                : header->palette.color(QPalette::Disabled, QPalette::ButtonText);
    if (header->sortIndicator != QStyleOptionHeader::None && horizontal) {
        const QPointF at(r.right() - margin - 4, r.center().y() + 0.5);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        drawChevron(painter, at, color, header->sortIndicator == QStyleOptionHeader::SortUp);
        painter->restore();
        text.setRight(static_cast<int>(at.x()) - 8);
    }
    painter->setPen(color);
    painter->drawText(text, static_cast<int>(header->textAlignment) | Qt::AlignVCenter | Qt::TextSingleLine,
                      header->fontMetrics.elidedText(header->text, Qt::ElideRight, text.width()));
}

// The title above a card that holds the children.
void QFluentStyle::drawGroupBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *box = static_cast<const QStyleOptionGroupBox *>(option);
    const FluentColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRect title = proxy()->subElementRect(SE_GroupBoxTitle, option, widget);
    const QRect below(option->rect.left(), title.bottom() + 4, option->rect.width(),
                      option->rect.bottom() - title.bottom() - 3);
    const double radius = QtPrivate::fluentMetrics().overlayRadius;
    if (box->features & QStyleOptionFrame::Flat) {
        painter->fillRect(QRect(below.left(), below.top(), below.width(), 1), fluentOver(c.divider, c.window));
    } else {
        fillRounded(painter, QRectF(below), radius, c.card);
        strokeRounded(painter, QRectF(below), radius, fluentOver(c.controlStroke, c.window), 1);
    }
    QRect text = title;
    if (box->checkable) {
        QStyleOption indicator = *option;
        indicator.rect = proxy()->subElementRect(SE_GroupBoxIndicator, option, widget);
        drawCheck(&indicator, painter, nullptr, false);
        text.setLeft(indicator.rect.right() + 8);
    }
    painter->setPen(option->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    QtPrivate::drawMnemonicText(painter, text, Qt::AlignLeft | Qt::AlignVCenter, box->text, false);
}

// The InfoBar: a card of 4 tinted by its severity, with an icon of that severity at its start. It is a QFrame with the
// property "fluentInfoBar"; the style makes room for the icon in the margin of the frame.
bool QFluentStyle::drawFrame(QPainter *painter, const QFrame *frame) const {
    const int severity = infoBarSeverity(frame);
    if (severity < 0)
        return false;
    QStyleOption option;
    option.initFrom(frame);
    const FluentColors c = colorsOf(&option);
    const bool dark = c.onAccent.lightness() < 128;
    const InfoBarColors &colors = infoBarColors[severity];
    const QColor fill = c.highContrast ? c.window : QColor::fromRgb(dark ? colors.darkFill : colors.lightFill);
    const QColor icon = c.highContrast ? c.text : QColor::fromRgb(dark ? colors.darkIcon : colors.lightIcon);
    const QColor mark = c.highContrast ? c.window : c.onAccent;
    const QRectF bar(frame->rect());
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const double radius = QtPrivate::fluentMetrics().controlRadius;
    fillRounded(painter, bar, radius, fill);
    strokeRounded(painter, bar, radius, c.highContrast ? c.border : fluentOver(c.controlStroke, fill), edgeWidth(c));

    // The icon: a disc (a triangle for a warning) with a mark in it, centered on the first line.
    const QPointF at(bar.left() + 16 + 8, bar.top() + std::min(bar.height() / 2, 32.0));
    painter->setPen(Qt::NoPen);
    painter->setBrush(icon);
    if (severity == 2) {
        QPainterPath triangle;
        triangle.moveTo(at + QPointF(0, -8));
        triangle.lineTo(at + QPointF(8, 7));
        triangle.lineTo(at + QPointF(-8, 7));
        triangle.closeSubpath();
        painter->setPen(QPen(QBrush(icon), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPath(triangle);
    } else {
        painter->drawEllipse(at, 8, 8);
    }
    QPen pen(QBrush(mark), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    if (severity == 0) {
        painter->drawLine(at + QPointF(0, -0.5), at + QPointF(0, 4.5));
        painter->setPen(Qt::NoPen);
        painter->setBrush(mark);
        painter->drawEllipse(at + QPointF(0, -3.75), 1.1, 1.1);
    } else if (severity == 1) {
        strokeLines(painter, at + QPointF(-3.75, 0.25), at + QPointF(-1, 3), at + QPointF(3.75, -2.75), mark, 1.6);
    } else if (severity == 2) {
        painter->drawLine(at + QPointF(0, -2.5), at + QPointF(0, 2));
        painter->setPen(Qt::NoPen);
        painter->setBrush(mark);
        painter->drawEllipse(at + QPointF(0, 4.25), 0.9, 0.9);
    } else {
        painter->drawLine(at + QPointF(-3, -3), at + QPointF(3, 3));
        painter->drawLine(at + QPointF(3, -3), at + QPointF(-3, 3));
    }
    painter->restore();
    return true;
}

QColor QFluentStyle::drawSelectedRow(QPainter *painter, const QRect &rect, const QPalette &palette,
                                     const QWidget *view) const {
    QStyleOption option;
    option.palette = palette;
    const FluentColors c = colorsOf(&option);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (isListView(view)) {
        // The row is inset, with rounded corners, and the pill at its start says that it is the selected one.
        const QRectF row = QRectF(rect).adjusted(4, 2, -4, -2);
        fillRounded(painter, row, QtPrivate::fluentMetrics().controlRadius, c.subtleHover);
        fillRounded(painter, QRectF(row.left(), row.center().y() - 8, 3, 16), 1.5, c.accent);
    } else {
        painter->fillRect(rect, c.subtleHover);
    }
    painter->restore();
    return c.highContrast ? c.onHover : palette.color(QPalette::Active, QPalette::Text);
}

// A content dialog: a body a little lighter than the window, and under the buttons a footer, from edge to edge, in the color
// of the window with a hairline above it.
void QFluentStyle::drawDialog(QPainter *painter, const QDialog *dialog) const {
    QStyleOption option;
    option.initFrom(dialog);
    const FluentColors c = colorsOf(&option);
    painter->fillRect(dialog->rect(), c.highContrast ? c.window : fluentOver(c.card, c.window));
    const auto *buttons = dialog->findChild<QDialogButtonBox *>();
    if (!buttons || !buttons->isVisible())
        return;
    // The footer begins in the top margin that polish() gave the button box, so it never covers what is above the box.
    const int top =
        std::max(0, buttons->mapTo(dialog, QPoint(0, 0)).y() + buttons->contentsMargins().top() - footerPadding);
    painter->fillRect(QRect(0, top, dialog->width(), dialog->height() - top), c.window);
    painter->fillRect(QRect(0, top, dialog->width(), 1), fluentOver(c.divider, c.window));
}

// The day of a calendar as WinUI's CalendarView draws it: a disc, in the accent for the selected date, and the ring of the
// accent for today; a day that cannot be chosen is in the color of disabled text.
bool QFluentStyle::drawCalendarDay(QPainter *painter, const QRect &rect, const QCalendarWidget *calendar, int day,
                                   bool selected, bool today, bool usable, const QColor &foreground) const {
    QStyleOption option;
    option.initFrom(calendar);
    const FluentColors c = colorsOf(&option);
    painter->setRenderHint(QPainter::Antialiasing);
    const int diameter = std::max(8, std::min(rect.width(), rect.height()) - 6);
    const QPointF middle = QRectF(rect).center();
    const QRectF disc(middle.x() - diameter / 2.0, middle.y() - diameter / 2.0, diameter, diameter);
    if (selected) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(c.accent);
        painter->drawEllipse(disc);
    } else if (today) {
        painter->setPen(QPen(QBrush(c.accent), 2));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(disc.adjusted(1, 1, -1, -1));
    }
    const QPalette::ColorGroup group = calendar->isEnabled() ? QPalette::Active : QPalette::Disabled;
    QColor color = calendar->palette().color(group, QPalette::Text);
    if (selected)
        color = c.onAccent;
    else if (!usable)
        color = calendar->palette().color(QPalette::Disabled, QPalette::Text);
    else if (foreground.isValid())
        color = foreground;
    painter->setPen(color);
    painter->drawText(rect, Qt::AlignCenter, QString::number(day));
    return true;
}

int QFluentStyle::sidebarRowHeight(const QWidget *view) const { return isSidebar(view) ? paneRowHeight : 0; }

// Text starts further in than the pill at the start of a selected row, in every list.
int QFluentStyle::sidebarPadding(const QWidget *view) const { return isListView(view) ? panePadding : 0; }

QColor QFluentStyle::sidebarBackground(const QWidget *view, const QPalette &palette) const {
    if (!isSidebar(view))
        return QColor();
    QStyleOption option;
    option.palette = palette;
    return colorsOf(&option).window;
}

void QFluentStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                                 const QWidget *widget) const {
    switch (element) {
    case PE_PanelButtonCommand:
    case PE_IndicatorCheckBox:
    case PE_IndicatorRadioButton:
    case PE_PanelLineEdit:
    case PE_FrameLineEdit:
    case PE_PanelMenu:
    case PE_FrameMenu:
    case PE_PanelTipLabel:
    case PE_FrameTabWidget:
    case PE_Frame:
    case PE_PanelStatusBar:
    case PE_FrameStatusBarItem:
    case PE_FrameFocusRect:
    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowDown:
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight:
        break;
    default:
        QFusionStyle::drawPrimitive(element, option, painter, widget);
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const QtPrivate::FluentMetrics m = QtPrivate::fluentMetrics();
    if (element == PE_FrameFocusRect) {
        // The mark of keyboard focus, which shows only to someone who is using the keyboard.
        if (m_keyboard)
            drawFocus(option, painter, QRectF(option->rect).adjusted(3, 3, -3, -3), m.controlRadius);
    } else if (element == PE_PanelMenu) {
        const FluentColors c = colorsOf(option);
        paintPopover(painter, QRectF(option->rect), m.overlayRadius, widget, c.popover);
        strokeRounded(painter, QRectF(option->rect), m.overlayRadius, fluentOver(c.divider, c.popover), 1);
    } else if (element == PE_PanelTipLabel) {
        const FluentColors c = colorsOf(option);
        paintPopover(painter, QRectF(option->rect), m.controlRadius, widget,
                     option->palette.color(QPalette::Active, QPalette::ToolTipBase));
        strokeRounded(painter, QRectF(option->rect), m.controlRadius, fluentOver(c.divider, c.popover), 1);
    } else if (element == PE_IndicatorArrowUp || element == PE_IndicatorArrowDown || element == PE_IndicatorArrowLeft ||
               element == PE_IndicatorArrowRight) {
        const bool enabled = option->state & State_Enabled;
        const QColor color =
            option->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText);
        const double scale = std::min({1.0, option->rect.width() / 10.0, option->rect.height() / 10.0});
        const bool upright = element == PE_IndicatorArrowUp || element == PE_IndicatorArrowDown;
        const double way = element == PE_IndicatorArrowDown || element == PE_IndicatorArrowRight ? 1.0 : -1.0;
        const QPointF at = QRectF(option->rect).center();
        const auto point = [&](double across, double along) {
            return at + (upright ? QPointF(across, along * way) : QPointF(along * way, across)) * scale;
        };
        strokeLines(painter, point(-3.5, -1.75), point(0, 1.75), point(3.5, -1.75), color, 1.2);
    } else if (element == PE_Frame) {
        const FluentColors c = colorsOf(option);
        // The viewport of a scroll area is square and would cover round corners.
        const double radius = qobject_cast<const QAbstractScrollArea *>(widget) ? 0.0 : m.controlRadius;
        strokeRounded(painter, QRectF(option->rect), radius,
                      fluentOver(c.controlStroke, option->palette.color(QPalette::Active, QPalette::Window)), 1);
    } else if (element == PE_PanelStatusBar) {
        const FluentColors c = colorsOf(option);
        painter->fillRect(option->rect, c.window);
        painter->fillRect(QRect(option->rect.left(), option->rect.top(), option->rect.width(), 1),
                          fluentOver(c.divider, c.window));
    } else if (element == PE_FrameTabWidget) {
        const FluentColors c = colorsOf(option);
        fillRounded(painter, QRectF(option->rect), m.overlayRadius, c.card);
        strokeRounded(painter, QRectF(option->rect), m.overlayRadius, fluentOver(c.controlStroke, c.window), 1);
    } else if (element == PE_PanelButtonCommand) {
        drawButtonPanel(option, painter, widget);
    } else if (element == PE_IndicatorCheckBox || element == PE_IndicatorRadioButton) {
        drawCheck(option, painter, widget, element == PE_IndicatorRadioButton);
    } else if (element == PE_PanelLineEdit) {
        // The panel and the frame of a field are drawn as one; PE_FrameLineEdit has nothing to add.
        const QWidget *parent = widget ? widget->parentWidget() : nullptr;
        const bool partOfAnother =
            qobject_cast<const QAbstractSpinBox *>(parent) || qobject_cast<const QComboBox *>(parent);
        const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
        const bool framed = !frame || frame->lineWidth > 0;
        if (framed && !partOfAnother)
            drawField(option, painter, option->rect, option->state & State_HasFocus,
                      widget && widget->property("materialError").toBool());
        else if (!partOfAnother) // such as the editor of a cell, which must hide what is under it
            painter->fillRect(option->rect, option->palette.brush(QPalette::Active, QPalette::Base));
    }
    painter->restore();
}

void QFluentStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                               const QWidget *widget) const {
    switch (element) {
    case CE_PushButtonLabel: {
        // Fusion's label, in the colors of this style and without moving down when pressed.
        QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
        const FluentColors c = colorsOf(option);
        const QString kind = buttonKind(widget);
        const bool accent = kind != QLatin1String("text") &&
                            (kind == QLatin1String("filled") || (label.features & QStyleOptionButton::DefaultButton));
        if (option->state & State_Enabled) {
            if (isDestructive(widget))
                label.palette.setColor(QPalette::ButtonText, c.critical);
            else if (accent)
                label.palette.setColor(QPalette::ButtonText, c.onAccent);
        } else if (accent) {
            label.palette.setColor(QPalette::Disabled, QPalette::ButtonText, c.onAccentDisabled);
        }
        if (c.highContrast && (option->state & State_Enabled) && !accent &&
            (option->state & (State_MouseOver | State_Sunken | State_On)))
            label.palette.setColor(QPalette::ButtonText, c.onHover); // on the highlight
        label.state &= ~State(State_Sunken);
        QFusionStyle::drawControl(element, &label, painter, widget);
        return;
    }
    case CE_CheckBox:
        if (!isSwitch(widget))
            break;
        {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            QStyleOption indicator = *option;
            indicator.rect = proxy()->subElementRect(SE_CheckBoxIndicator, option, widget);
            drawSwitch(&indicator, painter, widget);
            painter->restore();
            QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
            label.rect = proxy()->subElementRect(SE_CheckBoxContents, option, widget);
            proxy()->drawControl(CE_CheckBoxLabel, &label, painter, widget);
        }
        return;
    case CE_CheckBoxLabel:
    case CE_RadioButtonLabel: {
        // The indicator shows the focus, so the label has no line under it.
        QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
        label.state &= ~State(State_HasFocus);
        QFusionStyle::drawControl(element, &label, painter, widget);
        return;
    }
    case CE_Slider:
    case CE_ProgressBar:
    case CE_ScrollBar:
    case CE_MenuItem:
    case CE_MenuBarItem:
    case CE_TabBarTab:
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (element == CE_Slider)
            drawSlider(option, painter, widget);
        else if (element == CE_ProgressBar)
            drawProgressBar(option, painter, widget);
        else if (element == CE_ScrollBar)
            drawScrollBar(option, painter, widget);
        else if (element == CE_MenuItem)
            drawMenuItem(option, painter);
        else if (element == CE_MenuBarItem)
            drawMenuBarItem(option, painter);
        else
            drawTab(option, painter, widget);
        painter->restore();
        return;
    case CE_Header:
    case CE_HeaderSection:
    case CE_HeaderEmptyArea:
        painter->save();
        drawHeader(option, painter);
        painter->restore();
        return;
    case CE_GroupBox:
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        drawGroupBox(option, painter, widget);
        painter->restore();
        return;
    case CE_MenuBarEmptyArea:
        painter->fillRect(option->rect, option->palette.color(QPalette::Active, QPalette::Window));
        return;
    case CE_ComboBox:
    case CE_SpinBox:
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (element == CE_ComboBox)
            drawComboBox(option, painter, widget);
        else
            drawSpinBox(option, painter, widget);
        painter->restore();
        return;
    default:
        break;
    }
    QFusionStyle::drawControl(element, option, painter, widget);
}

QRect QFluentStyle::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const {
    const QRect r = option ? option->rect : QRect();
    const QtPrivate::FluentMetrics m = QtPrivate::fluentMetrics();
    // The title of a group box, its check box included.
    const auto groupTitle = [&]() -> QRect {
        const auto *box = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
        if (!box)
            return QRect();
        const int mark = box->checkable ? m.indicator + 8 : 0;
        const int width =
            std::min(mark + box->fontMetrics.horizontalAdvance(QtPrivate::withoutMnemonics(box->text)) + 8,
                     std::max(0, r.width()));
        int left = r.left();
        if (box->textAlignment & Qt::AlignRight)
            left = r.right() + 1 - width;
        else if (box->textAlignment & Qt::AlignHCenter)
            left = r.left() + (r.width() - width) / 2;
        return QRect(left, r.top(), width, std::max(box->fontMetrics.height(), box->checkable ? m.indicator : 0));
    };
    switch (element) {
    case SE_GroupBoxTitle:
        return groupTitle();
    case SE_GroupBoxIndicator: {
        const QRect title = groupTitle();
        return QRect(title.left(), title.top() + (title.height() - m.indicator) / 2, m.indicator, m.indicator);
    }
    case SE_CheckBoxIndicator:
        if (isSwitch(widget))
            return QRect(r.left(), r.top() + (r.height() - m.switchHeight) / 2, m.switchWidth, m.switchHeight);
        break;
    case SE_CheckBoxContents:
        if (isSwitch(widget)) {
            const int offset = m.switchWidth + proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
            return QRect(r.left() + offset, r.top(), std::max(0, r.width() - offset), r.height());
        }
        break;
    case SE_LineEditContents: {
        const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
        if (frame && frame->lineWidth > 0)
            return r.adjusted(fieldPadding, 2, -fieldPadding, -2);
        break;
    }
    case SE_SliderGroove: {
        const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (!slider)
            break;
        const int inset = (sliderExtent - m.track) / 2;
        if (slider->orientation == Qt::Horizontal)
            return QRect(r.left() + inset, r.center().y() - m.track / 2, r.width() - 2 * inset, m.track);
        return QRect(r.center().x() - m.track / 2, r.top() + inset, m.track, r.height() - 2 * inset);
    }
    case SE_ComboBoxArrow:
        return QRect(r.right() + 1 - chevronWidth, r.top(), chevronWidth, r.height());
    case SE_SpinBoxEditField:
    case SE_SpinBoxUp:
    case SE_SpinBoxDown: {
        const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
        if (spin && spin->buttonSymbols == QAbstractSpinBox::NoButtons) {
            if (element == SE_SpinBoxEditField)
                return r.adjusted(fieldPadding, 2, -fieldPadding, -2);
            return QRect();
        }
        const int height = std::min(24, r.height() - 2 * spinMargin);
        const int top = r.top() + (r.height() - height) / 2;
        if (element == SE_SpinBoxDown)
            return QRect(r.right() + 1 - spinMargin - spinButtonWidth, top, spinButtonWidth, height);
        if (element == SE_SpinBoxUp)
            return QRect(r.right() + 1 - spinMargin - 2 * spinButtonWidth, top, spinButtonWidth, height);
        return QRect(r.left() + fieldPadding, r.top() + 2,
                     std::max(0, r.width() - fieldPadding - 2 * spinButtonWidth - 2 * spinMargin), r.height() - 4);
    }
    default:
        break;
    }
    return QFusionStyle::subElementRect(element, option, widget);
}

// A scroll bar has no buttons: its handle moves along the whole of it.
QRect QFluentStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl subControl,
                                   const QWidget *widget) const {
    if (control == CC_ScrollBar && option) {
        if (subControl == SC_ScrollBarSubLine || subControl == SC_ScrollBarAddLine)
            return QRect();
        if (subControl == SC_ScrollBarGroove)
            return option->rect;
        const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (bar && (subControl == SC_ScrollBarSubPage || subControl == SC_ScrollBarAddPage)) {
            const QRect r = option->rect;
            const QRect handle = proxy()->subElementRect(SE_ScrollBarSlider, option, widget);
            const bool back = subControl == SC_ScrollBarSubPage;
            if (bar->orientation == Qt::Horizontal)
                return back ? QRect(r.left(), r.top(), handle.left() - r.left(), r.height())
                            : QRect(handle.right() + 1, r.top(), r.right() - handle.right(), r.height());
            return back ? QRect(r.left(), r.top(), r.width(), handle.top() - r.top())
                        : QRect(r.left(), handle.bottom() + 1, r.width(), r.bottom() - handle.bottom());
        }
    }
    return QFusionStyle::subControlRect(control, option, subControl, widget);
}

int QFluentStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const {
    const QtPrivate::FluentMetrics m = QtPrivate::fluentMetrics();
    switch (metric) {
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
        return m.indicator;
    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing:
        return 8;
    case PM_ComboBoxArrowWidth:
        return chevronWidth;
    case PM_SpinBoxButtonWidth:
        return spinButtonWidth;
    case PM_SliderLength:
    case PM_SliderThickness:
        return sliderExtent;
    case PM_ScrollBarExtent:
        return m.scrollExtent;
    case PM_ScrollBarSliderMin:
        return 26;
    case PM_ToolTipLabelFrameWidth:
        return 7; // WinUI: 9 by 6, around text that has a margin of its own
    case PM_ToolBarItemSpacing:
        return 2;
    case PM_ToolBarItemMargin:
        return 4;
    case PM_MenuPanelWidth:
        return 1;
    case PM_MenuHMargin:
    case PM_MenuVMargin:
        return menuMargin - 1;
    default:
        return QFusionStyle::pixelMetric(metric, option, widget);
    }
}

QSize QFluentStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contentsSize,
                                     const QWidget *widget) const {
    const QtPrivate::FluentMetrics m = QtPrivate::fluentMetrics();
    const auto tall = [&](int content) { return std::max(m.controlHeight, content + 10); };
    switch (type) {
    case CT_PushButton: {
        const QSize fusion = QFusionStyle::sizeFromContents(type, option, contentsSize, widget);
        const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
        int width = contentsSize.width() + 2 * buttonPadding;
        if (button && !button->icon.isNull())
            width += (button->iconSize.isValid() ? button->iconSize.width() : 16) + 6;
        return QSize(std::max(width, fusion.width()), tall(contentsSize.height()));
    }
    case CT_ToolButton:
        return QSize(std::max(contentsSize.width() + 18, m.controlHeight), tall(contentsSize.height()));
    case CT_LineEdit:
        return QSize(contentsSize.width() + 2 * fieldPadding, tall(contentsSize.height()));
    case CT_ComboBox:
        return QSize(contentsSize.width() + fieldPadding + chevronWidth, tall(contentsSize.height()));
    case CT_SpinBox:
        // A little more than the text: the line edit in the field keeps room for its cursor, and scrolls the first
        // digit out of sight without it.
        return QSize(contentsSize.width() + 4 + fieldPadding + 2 * spinButtonWidth + 2 * spinMargin,
                     tall(contentsSize.height()));
    case CT_MenuItem: {
        const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (item && item->menuItemType == QStyleOptionMenuItem::Separator)
            return QSize(120, 9);
        int width = contentsSize.width() + menuLeft + menuRight;
        if (item && item->text.contains(QLatin1Char('\t')))
            width += item->reservedShortcutWidth;
        if (item && item->menuItemType == QStyleOptionMenuItem::SubMenu)
            width += 16;
        return QSize(std::max(width, 160), std::max(m.menuRow, contentsSize.height() + 8));
    }
    case CT_MenuBarItem:
        return QSize(contentsSize.width() + 20, contentsSize.height() + 10);
    case CT_TabBarTab:
        return QSize(contentsSize.width() + 28, tall(contentsSize.height()) + 2);
    case CT_ProgressBar:
        return QSize(contentsSize.width() + 8, std::max(contentsSize.height() + 4, progressThickness));
    case CT_CheckBox:
    case CT_RadioButton: {
        const bool toggle = type == CT_CheckBox && isSwitch(widget);
        const int mark = toggle ? m.switchWidth : m.indicator;
        const int spacing = proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
        const int height = std::max({toggle ? m.switchHeight : m.indicator, contentsSize.height() + 4}) + 4;
        return QSize(mark + (contentsSize.width() > 0 ? 4 + spacing + contentsSize.width() : 0), height);
    }
    default:
        return QFusionStyle::sizeFromContents(type, option, contentsSize, widget);
    }
}

int QFluentStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                            QStyleHintReturn *returnData) const {
    if (hint == SH_Table_GridLineColor && option) {
        const FluentColors c = colorsOf(option);
        return static_cast<int>(fluentOver(c.divider, fluentOver(c.card, c.window)).rgb());
    }
    // The buttons of a dialog in the order of Windows: the one that accepts first.
    if (hint == SH_DialogButtonLayout)
        return QDialogButtonBox::WinLayout;
    return QFusionStyle::styleHint(hint, option, widget, returnData);
}

QPalette QFluentStyle::standardPalette() const {
    if (QtPrivate::platformHighContrast()) {
        if (const QHighContrastColors theme = QtPrivate::platformHighContrastColors(); theme.isValid())
            return QtPrivate::fluentPalette(QtPrivate::fluentHighContrastColors(theme));
    }
    const QStyleHints *hints = QGuiApplication::styleHints();
    const bool dark = hints && hints->colorScheme() == Qt::ColorScheme::Dark;
    return QtPrivate::fluentPalette(QtPrivate::fluentColors(dark, QtPrivate::platformAccentColor()));
}
