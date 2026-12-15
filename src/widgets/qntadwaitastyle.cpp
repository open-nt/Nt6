// MIT License - see LICENSE
#include "qntadwaitastyle_p.h"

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
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlistview.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qstyleoption.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtoolbutton.h>

#include <algorithm>
#include <cmath>

using QtPrivate::NtAdwaitaColors;

using QtPrivate::ntAdwaitaOver;

namespace {

// The part of a tab at the top or bottom that its text is centred in: what its buttons leave.
QRect tabTextRect(const QStyleOptionTab *tab) {
    QRect r = tab->rect;
    const bool across = tab->shape == QTabBar::RoundedNorth || tab->shape == QTabBar::RoundedSouth ||
                        tab->shape == QTabBar::TriangularNorth || tab->shape == QTabBar::TriangularSouth;
    if (!across)
        return r;
    if (tab->leftButtonSize.isValid() && tab->leftButtonSize.width() > 0)
        r.setLeft(r.left() + tab->leftButtonSize.width() + 4);
    if (tab->rightButtonSize.isValid() && tab->rightButtonSize.width() > 0)
        r.setRight(r.right() - tab->rightButtonSize.width() - 4);
    return r;
}


// The channels of the animations of a widget.
enum Channel { HoverChannel, CheckChannel, SwitchChannel, StretchChannel, FillChannel, ValueChannel };

constexpr int indicatorSize = 18;
constexpr int switchWidth = 44;
constexpr int switchHeight = 26;
constexpr int switchThumb = 20;
constexpr int padding = 10; // inside a field
constexpr int buttonPadding = 14;
constexpr int chevronWidth = 28;
constexpr int spinGap = 4;
constexpr double disabledAlpha = 0.45;
constexpr int sliderExtent = 22; // the room of the thumb, which grows from 20 to this under the pointer
constexpr int trackThickness = 4;
constexpr int progressThickness = 6;
constexpr int scrollExtent = 14;
constexpr int menuMargin = 6;
constexpr int menuLeft = 30;  // before the text of a menu row: its check mark or icon
constexpr int menuRight = 12; // after its shortcut

bool isSwitch(const QWidget *widget) {
    return qobject_cast<const QCheckBox *>(widget) && widget->property("materialSwitch").toBool();
}

// A line edit marked as a search field ("materialTextField" "search"), with a magnifier at its start.
bool isSearchField(const QWidget *widget) {
    return qobject_cast<const QLineEdit *>(widget) &&
           widget->property("materialTextField").toString() == QLatin1String("search");
}

constexpr int searchRoom = 22; // for the magnifier, in front of the text

// A list marked as a sidebar. In Nt a QListWidget is not a QListView, as it is in Qt, so both are asked for.
bool isSidebar(const QWidget *widget) {
    if (!widget || widget->property("materialList").toString() != QLatin1String("navigationDrawer"))
        return false;
    if (const auto *view = qobject_cast<const QListView *>(widget))
        return view->viewMode() == QListView::ListMode;
    const auto *list = qobject_cast<const QListWidget *>(widget);
    return list && list->viewMode() == QListView::ListMode;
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

QString buttonKind(const QWidget *widget) { return widget ? widget->property("materialButton").toString() : QString(); }

// The color `part` of the way from `from` to `to`, translucency included.
QColor blend(const QColor &from, const QColor &to, double part) {
    const double t = std::clamp(part, 0.0, 1.0);
    const auto mix = [t](int a, int b) { return static_cast<int>(std::lround(a + (b - a) * t)); };
    return QColor(mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue()),
                  mix(from.alpha(), to.alpha()));
}

QColor faded(QColor color, bool enabled) {
    if (!enabled)
        color.setAlpha(static_cast<int>(std::lround(color.alpha() * disabledAlpha)));
    return color;
}

void fillRounded(QPainter *painter, const QRectF &rect, double radius, const QColor &color) {
    if (color.alpha() == 0)
        return;
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(rect, radius, radius);
}

// An outline of `width` that lies inside `rect`.
void strokeRounded(QPainter *painter, const QRectF &rect, double radius, const QColor &color, double width) {
    if (color.alpha() == 0 || width <= 0)
        return;
    const double half = width / 2;
    painter->setPen(QPen(QBrush(color), width));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(rect.adjusted(half, half, -half, -half), std::max(0.0, radius - half),
                             std::max(0.0, radius - half));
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

// The part of a menu row's or tab's text before and after the tab character, which starts the shortcut.
QString labelOf(const QString &text) {
    const qsizetype at = text.indexOf(QLatin1Char('\t'));
    return at < 0 ? text : text.left(at);
}

QString shortcutOf(const QString &text) {
    const qsizetype at = text.indexOf(QLatin1Char('\t'));
    return at < 0 ? QString() : text.mid(at + 1);
}

void drawChevron(QPainter *painter, const QPointF &center, const QColor &color) {
    strokeLines(painter, center + QPointF(-4, -2), center + QPointF(0, 2), center + QPointF(4, -2), color, 1.6);
}

} // namespace

QNtAdwaitaStyle::QNtAdwaitaStyle() : m_animator(std::make_unique<QtPrivate::Animator>()) {}

QNtAdwaitaStyle::~QNtAdwaitaStyle() = default;

QtPrivate::NtAdwaitaMetrics QNtAdwaitaStyle::metrics() const {
    return QtPrivate::ntAdwaitaMetrics(QtPrivate::ntAdwaitaDensity(QCoreApplication::instance()));
}

// The colors go by the palette of the widget, so that an application that sets its own, dark or with another
// highlight, is followed.
NtAdwaitaColors QNtAdwaitaStyle::colorsOf(const QStyleOption *option) const {
    const QColor window = option->palette.color(QPalette::Active, QPalette::Window);
    const QColor text = option->palette.color(QPalette::Active, QPalette::WindowText);
    const bool dark = window.lightness() < text.lightness();
    const bool high = QtPrivate::platformHighContrast();
    const QColor highlight = option->palette.color(QPalette::Active, QPalette::Highlight);
    const NtAdwaitaColors colors = QtPrivate::ntAdwaitaColors(dark, high, QtPrivate::platformAccentColor());
    // A highlight that is not the desktop's accent is the application's own.
    if (colors.accentFill.rgb() != highlight.rgb())
        return QtPrivate::ntAdwaitaColors(dark, high, highlight);
    return colors;
}

double QNtAdwaitaStyle::animated(const QWidget *widget, int channel, double target, bool moves) const {
    if (!widget)
        return target;
    if (!QtPrivate::platformAnimationsEnabled() || (moves && QtPrivate::platformReducedMotion())) {
        m_animator->place(widget, channel, target);
        return target;
    }
    QtPrivate::SpringSpec spring = QtPrivate::defaultEffectsSpring;
    if (moves) {
        const QCoreApplication *app = QCoreApplication::instance();
        const bool expressive = app && app->property("ntMotion").toString() == QLatin1String("expressive");
        spring = expressive ? QtPrivate::fastSpatialSpring : QtPrivate::calmSpatialSpring;
    }
    return m_animator->value(widget, channel, target, spring, 0.004);
}

double QNtAdwaitaStyle::switchPosition(const QWidget *widget, bool on) const {
    return animated(widget, SwitchChannel, on ? 1.0 : 0.0, true);
}

bool QNtAdwaitaStyle::showsFocus(const QStyleOption *option) const {
    return (option->state & State_HasFocus) && (m_keyboard || (option->state & State_KeyboardFocusChange));
}

void QNtAdwaitaStyle::polish(QWidget *widget) {
    QFusionStyle::polish(widget);
    if (qobject_cast<QAbstractButton *>(widget) || qobject_cast<QComboBox *>(widget) ||
        qobject_cast<QAbstractSpinBox *>(widget))
        widget->setAttribute(Qt::WA_Hover);
    if (qobject_cast<QAbstractSlider *>(widget) || qobject_cast<QTabBar *>(widget))
        widget->setAttribute(Qt::WA_Hover);
}

void QNtAdwaitaStyle::polish(QApplication *application) {
    QFusionStyle::polish(application);
    if (application)
        application->installEventFilter(this);
}

void QNtAdwaitaStyle::unpolish(QApplication *application) {
    if (application)
        application->removeEventFilter(this);
    m_animator->clear();
    QFusionStyle::unpolish(application);
}

bool QNtAdwaitaStyle::eventFilter(QObject *watched, QEvent *event) {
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

void QNtAdwaitaStyle::drawButtonPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const NtAdwaitaColors c = colorsOf(option);
    const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
    const bool enabled = option->state & State_Enabled;
    const bool down = option->state & State_Sunken;
    const bool on = option->state & State_On;
    const QString kind = buttonKind(widget);
    const bool suggested =
        !isDestructive(widget) && kind != QLatin1String("text") &&
        (kind == QLatin1String("filled") || (button && (button->features & QStyleOptionButton::DefaultButton)));
    const bool flat = kind == QLatin1String("text") || (button && (button->features & QStyleOptionButton::Flat));
    const double hover =
        animated(widget, HoverChannel, enabled && (option->state & State_MouseOver) ? 1.0 : 0.0, false);

    QColor fill;
    if (suggested && enabled) {
        // A little lighter under the pointer, and darker while held.
        fill = blend(c.accentFill, c.accentFill.lighter(110), hover);
        if (down || on)
            fill = c.accentFill.darker(115);
    } else {
        QColor rest = c.control;
        if (flat)
            rest = QColor(c.control.red(), c.control.green(), c.control.blue(), 0);
        fill = blend(rest, c.controlHover, hover);
        if (down || on) {
            fill = c.controlHover;
            fill.setAlpha(std::min(255, fill.alpha() + (c.borderWidth ? 0 : 12)));
        }
        fill = faded(fill, enabled);
    }
    const QRectF r(option->rect);
    const double radius = metrics().controlRadius;
    fillRounded(painter, r, radius, fill);
    if (!flat)
        strokeRounded(painter, r, radius, faded(c.border, enabled), c.borderWidth);
    if (showsFocus(option)) {
        strokeRounded(painter, r, radius, c.accent, 2);
        if (suggested)
            strokeRounded(painter, r.adjusted(2, 2, -2, -2), radius - 2, c.onAccent, 1);
    }
}

void QNtAdwaitaStyle::drawCheck(const QStyleOption *option, QPainter *painter, const QWidget *widget,
                                bool exclusive) const {
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool partly = option->state & State_NoChange;
    const bool set = (option->state & State_On) || partly;
    const bool hovered = enabled && (option->state & State_MouseOver);
    // In an item view one widget draws many marks, which therefore do not move.
    const QWidget *own = qobject_cast<const QAbstractButton *>(widget) ? widget : nullptr;
    const double shown = animated(own, CheckChannel, set ? 1.0 : 0.0, true);
    const double filled = animated(own, FillChannel, set ? 1.0 : 0.0, false);

    const int size = std::min({indicatorSize, option->rect.width(), option->rect.height()});
    // On whole pixels, so that the edges are sharp.
    const int boxLeft = option->rect.left() + (option->rect.width() - size) / 2;
    const int boxTop = option->rect.top() + (option->rect.height() - size) / 2;
    const QRectF box(boxLeft, boxTop, size, size);
    const double radius = exclusive ? size / 2.0 : 5.0;
    QColor outline = hovered ? c.text : c.secondaryText;
    fillRounded(
        painter, box, radius,
        faded(blend(QColor(c.accentFill.red(), c.accentFill.green(), c.accentFill.blue(), 0), c.accentFill, filled),
              enabled));
    if (filled < 1)
        strokeRounded(painter, box, radius, faded(blend(outline, c.accentFill, filled), enabled), 1.5);
    if (set) {
        const QColor mark = enabled ? c.onAccent : faded(c.onAccent, false);
        const QPointF at = box.topLeft();
        const double unit = size / 18.0;
        if (exclusive) {
            const double dot = 3.5 * unit * std::max(0.0, shown);
            painter->setPen(Qt::NoPen);
            painter->setBrush(mark);
            painter->drawEllipse(box.center(), dot, dot);
        } else if (partly) {
            const double half = 4.5 * unit * std::max(0.0, shown);
            fillRounded(painter, QRectF(box.center().x() - half, box.center().y() - 1.25, 2 * half, 2.5), 1.25, mark);
        } else {
            strokeLines(painter, at + QPointF(4.5, 9.5) * unit, at + QPointF(7.5, 12.5) * unit,
                        at + QPointF(13.5, 5.75) * unit, mark, 2.2 * unit, shown);
        }
    }
    if (showsFocus(option))
        strokeRounded(painter, box.adjusted(-2, -2, 2, 2).intersected(QRectF(option->rect)), radius + 2, c.accent, 2);
}

void QNtAdwaitaStyle::drawSwitch(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool on = option->state & State_On;
    const double position = switchPosition(widget, on);
    const double filled = animated(widget, FillChannel, on ? 1.0 : 0.0, false);
    const double stretch = animated(widget, StretchChannel, option->state & State_Sunken ? 1.0 : 0.0, true);

    const int trackTop = option->rect.top() + (option->rect.height() - switchHeight) / 2;
    const QRectF track(option->rect.left(), trackTop, switchWidth, switchHeight);
    QColor off = c.controlHover;
    if ((option->state & State_MouseOver) && enabled && !c.borderWidth)
        off.setAlpha(std::min(255, off.alpha() + 12));
    fillRounded(painter, track, switchHeight / 2.0, faded(blend(off, c.accent, filled), enabled));
    strokeRounded(painter, track, switchHeight / 2.0, faded(c.border, enabled), c.borderWidth);

    // The thumb grows toward the middle while it is held.
    const double margin = (switchHeight - switchThumb) / 2.0;
    const double width = switchThumb + 4 * std::clamp(stretch, 0.0, 1.0);
    const double travel = switchWidth - 2 * margin - width;
    const QRectF thumb(track.left() + margin + travel * position, track.top() + margin, width, switchThumb);
    fillRounded(painter, thumb.translated(0, 1), switchThumb / 2.0, QColor(0, 0, 0, 40));
    fillRounded(painter, thumb, switchThumb / 2.0, enabled ? c.onAccent : faded(c.onAccent, false));
    if (showsFocus(option))
        strokeRounded(painter, track, switchHeight / 2.0, on ? c.text : c.accent, 2);
}

void QNtAdwaitaStyle::drawField(const QStyleOption *option, QPainter *painter, const QRect &rect, bool focused,
                                bool error) const {
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const double radius = metrics().controlRadius;
    fillRounded(painter, QRectF(rect), radius, faded(c.field, enabled));
    strokeRounded(painter, QRectF(rect), radius, faded(c.border, enabled), c.borderWidth);
    if (error)
        strokeRounded(painter, QRectF(rect), radius, c.destructive, 2);
    else if (focused)
        strokeRounded(painter, QRectF(rect), radius, c.accent, 2);
}

void QNtAdwaitaStyle::drawComboBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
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
    const QPalette::ColorGroup group = enabled ? QPalette::Active : QPalette::Disabled;
    const QColor text = option->palette.color(group, QPalette::ButtonText);
    drawChevron(painter, QPointF(option->rect.right() + 1 - chevronWidth / 2.0, option->rect.center().y() + 0.5), text);
    painter->setClipRect(option->rect.adjusted(1, 1, -chevronWidth, -1));
    int left = padding;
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

// A button with - on the left, one with + on the right, and the value between them.
void QNtAdwaitaStyle::drawSpinBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *spin = static_cast<const QStyleOptionSpinBox *>(option);
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool focused = option->state & State_HasFocus;
    if (spin->buttonSymbols == QAbstractSpinBox::NoButtons) {
        drawField(option, painter, option->rect, focused, false);
        return;
    }
    if (focused)
        strokeRounded(painter, QRectF(proxy()->subElementRect(SE_SpinBoxEditField, option, widget)),
                      metrics().controlRadius, c.accent, 2);
    const struct {
        SubElement element;
        bool up, enabled, pressed;
    } buttons[] = {{SE_SpinBoxDown, false, spin->downEnabled, spin->downPressed},
                   {SE_SpinBoxUp, true, spin->upEnabled, spin->upPressed}};
    for (const auto &b : buttons) {
        const bool usable = enabled && b.enabled;
        const QRectF r(proxy()->subElementRect(b.element, option, widget));
        fillRounded(painter, r, metrics().controlRadius, faded(b.pressed ? c.controlHover : c.control, usable));
        strokeRounded(painter, r, metrics().controlRadius, faded(c.border, usable), c.borderWidth);
        const QColor sign = option->palette.color(usable ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText);
        const QPointF at = r.center();
        QPen pen(QBrush(sign), 1.6);
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        painter->drawLine(at + QPointF(-4.5, 0), at + QPointF(4.5, 0));
        if (b.up)
            painter->drawLine(at + QPointF(0, -4.5), at + QPointF(0, 4.5));
    }
}

void QNtAdwaitaStyle::drawSlider(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *slider = static_cast<const QStyleOptionSlider *>(option);
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool horizontal = slider->orientation == Qt::Horizontal;
    const QRectF groove(proxy()->subElementRect(SE_SliderGroove, option, widget));
    const QRectF handle(proxy()->subElementRect(SE_SliderHandle, option, widget));
    const bool near = enabled && (option->state & (State_MouseOver | State_Sunken));
    const double grown = animated(widget, HoverChannel, near ? 1.0 : 0.0, true);

    const qint64 range = static_cast<qint64>(slider->maximum) - slider->minimum;
    if (slider->tickPosition != 0 && range > 0) {
        const int interval = slider->tickInterval > 0 ? slider->tickInterval
                             : slider->pageStep > 0   ? slider->pageStep
                                                      : static_cast<int>(std::max<qint64>(1, range / 10));
        const int span = (horizontal ? option->rect.width() : option->rect.height()) - sliderExtent;
        // So many marks that they would touch tell nothing, and take long to draw.
        if (range / interval <= std::max(1, span / 3)) {
            painter->setPen(QPen(QBrush(faded(c.secondaryText, false)), 1));
            for (qint64 v = 0; v <= range; v += interval) {
                const qint64 at = slider->upsideDown ? range - v : v;
                const auto along = static_cast<int>(at * span / range); // a whole pixel
                const double offset = sliderExtent / 2.0 + along + 0.5;
                for (int side = 1; side <= 2; ++side) {
                    if (!(slider->tickPosition & side))
                        continue;
                    if (horizontal) {
                        const double y = side == 1 ? option->rect.top() : option->rect.bottom() - 2;
                        painter->drawLine(QPointF(option->rect.left() + offset, y),
                                          QPointF(option->rect.left() + offset, y + 3));
                    } else {
                        const double x = side == 1 ? option->rect.left() : option->rect.right() - 2;
                        painter->drawLine(QPointF(x, option->rect.bottom() + 1 - offset),
                                          QPointF(x + 3, option->rect.bottom() + 1 - offset));
                    }
                }
            }
        }
    }

    fillRounded(painter, groove, trackThickness / 2.0, faded(c.controlHover, enabled));
    // From the end where the slider starts to the thumb.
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
    fillRounded(painter, filled, trackThickness / 2.0, faded(c.accent, enabled));

    const double radius = 10 + std::clamp(grown, 0.0, 1.0);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0, 0, 0, 40));
    painter->drawEllipse(middle + QPointF(0, 0.5), radius, radius);
    painter->setPen(QPen(QBrush(c.borderWidth ? c.border : QColor(0, 0, 0, 40)), 1));
    painter->setBrush(enabled ? c.onAccent : QColor(0xC8, 0xC8, 0xCC));
    painter->drawEllipse(middle, radius - 0.5, radius - 0.5);
    if (showsFocus(option)) {
        painter->setPen(QPen(QBrush(c.accent), 2));
        painter->setBrush(Qt::NoBrush);
        painter->drawEllipse(middle, radius - 1, radius - 1);
    }
}

// A thin track with the percentage beside it, as there is no room for text on it.
void QNtAdwaitaStyle::drawProgressBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *bar = static_cast<const QStyleOptionProgressBar *>(option);
    const NtAdwaitaColors c = colorsOf(option);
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
    // The track runs along the middle of the room, on whole pixels.
    const int across = ((vertical ? room.width() : room.height()) - progressThickness) / 2;
    const QRectF track = vertical ? QRect(room.left() + across, room.top(), progressThickness, room.height())
                                  : QRect(room.left(), room.top() + across, room.width(), progressThickness);
    fillRounded(painter, track, progressThickness / 2.0, faded(c.control, enabled));

    const double length = vertical ? track.height() : track.width();
    const bool moves =
        widget && enabled && QtPrivate::platformAnimationsEnabled() && !QtPrivate::platformReducedMotion();
    double from = 0, to = 0; // along the track, from where it starts to fill
    if (busy && !moves) {
        // Where nothing may move, dashes all along the track: a single piece would read as progress.
        const int dashes = static_cast<int>(std::ceil(length / 20));
        for (int i = 0; i < dashes; ++i) {
            const double at = 20.0 * i;
            const double dash = std::min(10.0, length - at);
            const QRectF piece = vertical ? QRectF(track.left(), track.top() + at, track.width(), dash)
                                          : QRectF(track.left() + at, track.top(), dash, track.height());
            fillRounded(painter, piece, progressThickness / 2.0, faded(c.accent, enabled));
        }
    } else if (busy) {
        // A piece that goes to and fro.
        const double piece = length * 0.3;
        from = (0.5 - 0.5 * std::cos(m_animator->seconds() * 2.4)) * (length - piece);
        to = from + piece;
        m_animator->keepPainting(widget);
    } else {
        const qint64 span = static_cast<qint64>(bar->maximum) - bar->minimum;
        const qint64 done =
            std::clamp<qint64>(static_cast<qint64>(bar->progress) - bar->minimum, 0, std::max<qint64>(span, 0));
        const double part = span > 0 ? static_cast<double>(done) / static_cast<double>(span) : 0.0;
        to = length * std::clamp(animated(widget, ValueChannel, part, true), 0.0, 1.0);
    }
    if (to - from > 0.5) {
        const bool backwards = vertical ? !bar->invertedAppearance : bar->invertedAppearance;
        const double start = backwards ? length - to : from;
        const QRectF filled = vertical ? QRectF(track.left(), track.top() + start, track.width(), to - from)
                                       : QRectF(track.left() + start, track.top(), to - from, track.height());
        fillRounded(painter, filled, progressThickness / 2.0, faded(c.accent, enabled));
    }
    if (labelled) {
        painter->setPen(option->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
        painter->drawText(label, static_cast<int>(Qt::AlignCenter) | Qt::TextSingleLine, bar->text);
    }
}

// A thin handle without buttons, which widens under the pointer.
void QNtAdwaitaStyle::drawScrollBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *bar = static_cast<const QStyleOptionSlider *>(option);
    if (bar->maximum <= bar->minimum)
        return;
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool horizontal = bar->orientation == Qt::Horizontal;
    const bool near = enabled && (option->state & (State_MouseOver | State_Sunken));
    const double grown = std::clamp(animated(widget, HoverChannel, near ? 1.0 : 0.0, true), 0.0, 1.0);
    const QRectF handle(proxy()->subElementRect(SE_ScrollBarSlider, option, widget));
    const double thickness = 4 + 4 * grown;
    // It keeps to the outer edge.
    const QRectF thumb =
        horizontal ? QRectF(handle.left() + 2, option->rect.bottom() + 1 - 3 - thickness, handle.width() - 4, thickness)
                   : QRectF(option->rect.right() + 1 - 3 - thickness, handle.top() + 2, thickness, handle.height() - 4);
    QColor color = c.secondaryText;
    color.setAlphaF((option->state & State_Sunken) ? 0.9 : 0.5 + 0.25 * grown);
    fillRounded(painter, thumb, thickness / 2, faded(color, enabled));
}

void QNtAdwaitaStyle::drawMenuItem(const QStyleOption *option, QPainter *painter) const {
    const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
    const NtAdwaitaColors c = colorsOf(option);
    const QRect r = item->rect;
    if (item->menuItemType == QStyleOptionMenuItem::Separator) {
        painter->fillRect(QRect(r.left() + menuMargin, r.center().y(), r.width() - 2 * menuMargin, 1),
                          ntAdwaitaOver(c.hairline, c.popover));
        return;
    }
    const bool enabled = item->state & State_Enabled;
    const bool selected = enabled && (item->state & State_Selected);
    const QPalette::ColorGroup group = enabled ? QPalette::Active : QPalette::Disabled;
    const QColor text = item->palette.color(group, QPalette::Text);
    if (selected) {
        fillRounded(painter, QRectF(r), metrics().controlRadius - 1, c.controlHover);
        strokeRounded(painter, QRectF(r), metrics().controlRadius - 1, c.border, c.borderWidth);
    }
    painter->setFont(item->font);
    const QPointF mark(r.left() + menuLeft / 2.0, r.top() + r.height() / 2.0);
    if (item->checked && item->checkType == QStyleOptionMenuItem::Exclusive) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(text);
        painter->drawEllipse(mark, 3.5, 3.5);
    } else if (item->checked && item->checkType == QStyleOptionMenuItem::NonExclusive) {
        strokeLines(painter, mark + QPointF(-4.5, 0.5), mark + QPointF(-1.5, 3.5), mark + QPointF(4.5, -3.25), text,
                    1.8);
    } else if (!item->icon.isNull()) {
        item->icon.paint(painter, QRect(r.left() + (menuLeft - 16) / 2, r.top() + (r.height() - 16) / 2, 16, 16),
                         Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
    }
    const bool submenu = item->menuItemType == QStyleOptionMenuItem::SubMenu;
    const QRect textRect = r.adjusted(menuLeft, 0, -(submenu ? menuRight + 12 : menuRight), 0);
    painter->setPen(text);
    QtPrivate::drawMnemonicText(painter, textRect, Qt::AlignLeft | Qt::AlignVCenter, labelOf(item->text));
    if (const QString shortcut = shortcutOf(item->text); !shortcut.isEmpty()) {
        painter->setPen(enabled ? c.secondaryText : text);
        painter->drawText(textRect, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, shortcut);
    }
    if (submenu) {
        const QPointF at(r.right() - menuRight - 2, r.top() + r.height() / 2.0);
        strokeLines(painter, at + QPointF(-2, -4), at + QPointF(2, 0), at + QPointF(-2, 4), text, 1.6);
    }
}

void QNtAdwaitaStyle::drawMenuBarItem(const QStyleOption *option, QPainter *painter) const {
    const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = item->state & State_Enabled;
    if (enabled && (item->state & State_Selected))
        fillRounded(painter, QRectF(item->rect).adjusted(0, 1, 0, -1), metrics().controlRadius - 2, c.controlHover);
    painter->setFont(item->font);
    painter->setPen(item->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    QtPrivate::drawMnemonicText(painter, item->rect, Qt::AlignCenter, item->text);
}

// A tab is a part of a view switcher: the selected one is a rounded segment.
void QNtAdwaitaStyle::drawTab(const QStyleOption *option, QPainter *painter) const {
    const auto *tab = static_cast<const QStyleOptionTab *>(option);
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRectF segment = QRectF(option->rect).adjusted(2, 3, -2, -3);
    const double radius = metrics().controlRadius - 1;
    if (option->state & State_Selected) {
        fillRounded(painter, segment, radius, c.controlHover);
        strokeRounded(painter, segment, radius, c.border, c.borderWidth);
    } else if (enabled && (option->state & State_MouseOver)) {
        fillRounded(painter, segment, radius, c.control);
    }
    if ((option->state & State_Selected) && showsFocus(option))
        strokeRounded(painter, segment, radius, c.accent, 2);
    if (!tab->text.isEmpty()) {
        painter->setPen(option->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
        QtPrivate::drawMnemonicText(painter, tabTextRect(tab), Qt::AlignCenter, tab->text, false);
    }
}

bool QNtAdwaitaStyle::drawFrame(QPainter *painter, const QFrame *frame) const {
    const QString card = frame->property("materialCard").toString();
    const bool isCard =
        card == QLatin1String("filled") || card == QLatin1String("elevated") || card == QLatin1String("outlined");
    const QFrame::Shape shape = frame->frameShape();
    const bool sidebar = isSidebar(frame) && shape != QFrame::NoFrame;
    // The light and dark edges of a raised or sunken frame would be lost on these surfaces; the design is flat.
    const bool bevelled = (shape == QFrame::Box || shape == QFrame::Panel) && frame->frameShadow() != QFrame::Plain;
    if (!isCard && !sidebar && !bevelled && shape != QFrame::HLine && shape != QFrame::VLine)
        return false;
    QStyleOption option;
    option.initFrom(frame);
    const NtAdwaitaColors c = colorsOf(&option);
    const QColor line = c.borderWidth ? c.border : c.hairline;
    painter->save();
    if (sidebar) {
        // A surface of its own, with a line between it and the content beside it, and no box.
        painter->fillRect(option.rect, c.sidebar);
        painter->fillRect(QRect(option.rect.right(), option.rect.top(), 1, option.rect.height()), line);
    } else if (isCard) {
        // The design has one kind of card: a surface and a hairline, without a shadow.
        painter->setRenderHint(QPainter::Antialiasing);
        const double radius = metrics().cardRadius;
        fillRounded(painter, QRectF(option.rect), radius, c.card);
        strokeRounded(painter, QRectF(option.rect), radius, line, std::max(1, c.borderWidth));
    } else if (bevelled) {
        painter->setRenderHint(QPainter::Antialiasing);
        // The viewport of a scroll area is square and would cover round corners.
        const double radius = qobject_cast<const QAbstractScrollArea *>(frame) ? 0.0 : metrics().controlRadius;
        strokeRounded(painter, QRectF(frame->frameRect()), radius, line, std::max(1, c.borderWidth));
    } else if (shape == QFrame::HLine) {
        painter->fillRect(QRect(option.rect.left(), option.rect.center().y(), option.rect.width(), 1), line);
    } else {
        painter->fillRect(QRect(option.rect.center().x(), option.rect.top(), 1, option.rect.height()), line);
    }
    painter->restore();
    return true;
}

// A tint of the accent behind the text, which keeps its own color; in a sidebar it is rounded, and the text takes the
// accent.
QColor QNtAdwaitaStyle::drawSelectedRow(QPainter *painter, const QRect &rect, const QPalette &palette,
                                        const QWidget *view) const {
    QStyleOption option;
    option.palette = palette;
    const NtAdwaitaColors c = colorsOf(&option);
    const bool sidebar = isSidebar(view);
    painter->save();
    if (sidebar) {
        painter->setRenderHint(QPainter::Antialiasing);
        const QRectF row = QRectF(rect).adjusted(4, 1, -4, -1);
        fillRounded(painter, row, metrics().controlRadius, c.selection);
        strokeRounded(painter, row, metrics().controlRadius, c.border, c.borderWidth);
    } else {
        painter->fillRect(rect, c.selection);
    }
    painter->restore();
    return sidebar ? c.accentText : palette.color(QPalette::Active, QPalette::Text);
}

int QNtAdwaitaStyle::sidebarRowHeight(const QWidget *view) const {
    // The row, and a pixel above and below the part that is tinted.
    return isSidebar(view) ? metrics().controlHeight + 2 : 0;
}

int QNtAdwaitaStyle::sidebarPadding(const QWidget *view) const { return isSidebar(view) ? 16 : 0; }

QColor QNtAdwaitaStyle::sidebarBackground(const QWidget *view, const QPalette &palette) const {
    if (!isSidebar(view))
        return QColor();
    QStyleOption option;
    option.palette = palette;
    return colorsOf(&option).sidebar;
}

// A flat header on the surface of its view, with a line under it and between its sections.
void QNtAdwaitaStyle::drawHeader(const QStyleOption *option, QPainter *painter) const {
    const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
    if (!header)
        return;
    const NtAdwaitaColors c = colorsOf(option);
    const QRect r = header->rect;
    const bool enabled = header->state & State_Enabled;
    const bool horizontal = header->orientation == Qt::Horizontal;
    const QColor line = ntAdwaitaOver(c.borderWidth ? c.border : c.hairline, c.card);
    painter->fillRect(r, c.card);
    if (enabled && (header->state & (State_Sunken | State_MouseOver)))
        painter->fillRect(r, (header->state & State_Sunken) ? c.controlHover : c.control);
    // The line toward the cells runs on; those between sections are short.
    if (horizontal) {
        painter->fillRect(QRect(r.left(), r.bottom(), r.width(), 1), line);
        if (!header->lastSection)
            painter->fillRect(QRect(r.right(), r.top() + 4, 1, std::max(0, r.height() - 9)), line);
    } else {
        painter->fillRect(QRect(r.right(), r.top(), 1, r.height()), line);
        if (!header->lastSection)
            painter->fillRect(QRect(r.left() + 4, r.bottom(), std::max(0, r.width() - 9), 1), line);
    }
    const int margin = proxy()->pixelMetric(PM_HeaderMargin, option, nullptr);
    QRect text = r.adjusted(margin, 0, -margin, -1);
    const QColor color = enabled ? c.secondaryText : header->palette.color(QPalette::Disabled, QPalette::ButtonText);
    if (header->sortIndicator != QStyleOptionHeader::None && horizontal) {
        // At the right end, and the text stops before it.
        const QPointF at(r.right() - margin - 4, r.center().y() + 0.5);
        const double tip = header->sortIndicator == QStyleOptionHeader::SortDown ? 2 : -2;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        strokeLines(painter, at + QPointF(-4, -tip), at + QPointF(0, tip), at + QPointF(4, -tip), color, 1.6);
        painter->restore();
        text.setRight(static_cast<int>(at.x()) - 8);
    }
    painter->setPen(color);
    painter->drawText(text, static_cast<int>(header->textAlignment) | Qt::AlignVCenter | Qt::TextSingleLine,
                      header->fontMetrics.elidedText(header->text, Qt::ElideRight, text.width()));
}

// The title above a card that holds the children.
void QNtAdwaitaStyle::drawGroupBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *box = static_cast<const QStyleOptionGroupBox *>(option);
    const NtAdwaitaColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRect title = proxy()->subElementRect(SE_GroupBoxTitle, option, widget);
    const QRect below(option->rect.left(), title.bottom() + 3, option->rect.width(),
                      option->rect.bottom() - title.bottom() - 2);
    const QColor line = c.borderWidth ? c.border : c.hairline;
    if (box->features & QStyleOptionFrame::Flat) {
        painter->fillRect(QRect(below.left(), below.top(), below.width(), 1), line);
    } else {
        fillRounded(painter, QRectF(below), metrics().cardRadius, c.card);
        strokeRounded(painter, QRectF(below), metrics().cardRadius, line, std::max(1, c.borderWidth));
    }
    QRect text = title;
    if (box->checkable) {
        QStyleOption indicator = *option;
        indicator.rect = proxy()->subElementRect(SE_GroupBoxIndicator, option, widget);
        drawCheck(&indicator, painter, nullptr, false);
        text.setLeft(indicator.rect.right() + 7);
    }
    painter->setPen(option->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    QtPrivate::drawMnemonicText(painter, text, Qt::AlignLeft | Qt::AlignVCenter, box->text, false);
}

void QNtAdwaitaStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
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
    if (element == PE_PanelMenu) {
        // Menus and tool tips lie inside the window of the application, which shows through their corners.
        const NtAdwaitaColors c = colorsOf(option);
        const double radius = metrics().cardRadius;
        fillRounded(painter, QRectF(option->rect), radius, c.popover);
        strokeRounded(painter, QRectF(option->rect), radius,
                      ntAdwaitaOver(c.borderWidth ? c.border : c.hairline, c.popover), std::max(1, c.borderWidth));
    } else if (element == PE_PanelTipLabel) {
        fillRounded(painter, QRectF(option->rect), metrics().tooltipRadius,
                    option->palette.color(QPalette::Active, QPalette::ToolTipBase));
    } else if (element == PE_IndicatorArrowUp || element == PE_IndicatorArrowDown || element == PE_IndicatorArrowLeft ||
               element == PE_IndicatorArrowRight) {
        // A chevron that points the way, smaller where there is little room.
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
        strokeLines(painter, point(-4, -2), point(0, 2), point(4, -2), color, 1.6);
    } else if (element == PE_Frame) {
        const NtAdwaitaColors c = colorsOf(option);
        const QColor line = c.borderWidth ? c.border : c.hairline;
        // The viewport of a scroll area is square and would cover round corners.
        const double radius = qobject_cast<const QAbstractScrollArea *>(widget) ? 0.0 : metrics().controlRadius;
        strokeRounded(painter, QRectF(option->rect), radius, line, std::max(1, c.borderWidth));
    } else if (element == PE_PanelStatusBar) {
        const NtAdwaitaColors c = colorsOf(option);
        painter->fillRect(option->rect, c.window);
        painter->fillRect(QRect(option->rect.left(), option->rect.top(), option->rect.width(), 1),
                          c.borderWidth ? c.border : c.hairline);
    } else if (element == PE_FrameTabWidget) {
        const NtAdwaitaColors c = colorsOf(option);
        fillRounded(painter, QRectF(option->rect), metrics().cardRadius, c.card);
        strokeRounded(painter, QRectF(option->rect), metrics().cardRadius, c.borderWidth ? c.border : c.hairline, 1);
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
        if (framed && !partOfAnother) {
            drawField(option, painter, option->rect, option->state & State_HasFocus,
                      widget && widget->property("materialError").toBool());
            if (isSearchField(widget)) {
                const NtAdwaitaColors c = colorsOf(option);
                const QPointF glass(option->rect.left() + padding + 6, option->rect.center().y() + 0.5 - 1);
                QPen pen(QBrush(faded(c.secondaryText, option->state & State_Enabled)), 1.6);
                pen.setCapStyle(Qt::RoundCap);
                painter->setPen(pen);
                painter->setBrush(Qt::NoBrush);
                painter->drawEllipse(glass, 4.6, 4.6);
                painter->drawLine(glass + QPointF(3.4, 3.4), glass + QPointF(7, 7));
            }
        } else if (!partOfAnother) // such as the editor of a cell, which must hide what is under it
            painter->fillRect(option->rect, option->palette.brush(QPalette::Active, QPalette::Base));
    }
    painter->restore();
}

void QNtAdwaitaStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                                  const QWidget *widget) const {
    switch (element) {
    case CE_PushButtonLabel: {
        // Fusion's label, in the colors of this style and without moving down when pressed.
        QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
        const NtAdwaitaColors c = colorsOf(option);
        const QString kind = buttonKind(widget);
        if (option->state & State_Enabled) {
            if (isDestructive(widget))
                label.palette.setColor(QPalette::ButtonText, c.destructive);
            else if (kind != QLatin1String("text") &&
                     (kind == QLatin1String("filled") || (label.features & QStyleOptionButton::DefaultButton)))
                label.palette.setColor(QPalette::ButtonText, c.onAccent);
        }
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
    case CE_CheckBoxLabel: {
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
            drawTab(option, painter);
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
    case CE_DockWidgetTitle:
        if (const auto *dock = qstyleoption_cast<const QStyleOptionDockWidget *>(option)) {
            const NtAdwaitaColors c = colorsOf(option);
            painter->fillRect(dock->rect, c.sidebar);
            painter->fillRect(QRect(dock->rect.left(), dock->rect.bottom(), dock->rect.width(), 1),
                              c.borderWidth ? c.border : c.hairline);
            proxy()->drawItemText(painter, dock->rect.adjusted(padding, 0, -padding, 0),
                                  Qt::AlignLeft | Qt::AlignVCenter, dock->palette, dock->state & State_Enabled,
                                  dock->title, QPalette::WindowText);
        }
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

QRect QNtAdwaitaStyle::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const {
    const QRect r = option ? option->rect : QRect();
    // The title of a group box, its check box included.
    const auto groupTitle = [&]() -> QRect {
        const auto *box = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
        if (!box)
            return QRect();
        const int mark = box->checkable ? indicatorSize + 6 : 0;
        const int width =
            std::min(mark + box->fontMetrics.horizontalAdvance(QtPrivate::withoutMnemonics(box->text)) + 8,
                     std::max(0, r.width()));
        int left = r.left();
        if (box->textAlignment & Qt::AlignRight)
            left = r.right() + 1 - width;
        else if (box->textAlignment & Qt::AlignHCenter)
            left = r.left() + (r.width() - width) / 2;
        return QRect(left, r.top(), width, std::max(box->fontMetrics.height(), box->checkable ? indicatorSize : 0));
    };
    switch (element) {
    case SE_GroupBoxTitle:
        return groupTitle();
    case SE_GroupBoxIndicator: {
        const QRect title = groupTitle();
        return QRect(title.left(), title.top() + (title.height() - indicatorSize) / 2, indicatorSize, indicatorSize);
    }
    case SE_CheckBoxIndicator:
        if (isSwitch(widget))
            return QRect(r.left(), r.top() + (r.height() - switchHeight) / 2, switchWidth, switchHeight);
        break;
    case SE_CheckBoxContents:
        if (isSwitch(widget)) {
            const int offset = switchWidth + proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
            return QRect(r.left() + offset, r.top(), std::max(0, r.width() - offset), r.height());
        }
        break;
    case SE_LineEditContents: {
        const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
        if (frame && frame->lineWidth > 0)
            return r.adjusted(padding + (isSearchField(widget) ? searchRoom : 0), 2, -padding, -2);
        break;
    }
    case SE_SliderGroove: {
        const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (!slider)
            break;
        // From the middle of the thumb at one end to its middle at the other, and half the track beyond.
        const int inset = (sliderExtent - trackThickness) / 2;
        if (slider->orientation == Qt::Horizontal)
            return QRect(r.left() + inset, r.center().y() - trackThickness / 2, r.width() - 2 * inset, trackThickness);
        return QRect(r.center().x() - trackThickness / 2, r.top() + inset, trackThickness, r.height() - 2 * inset);
    }
    case SE_ComboBoxArrow:
        return QRect(r.right() + 1 - chevronWidth, r.top(), chevronWidth, r.height());
    case SE_SpinBoxEditField:
    case SE_SpinBoxUp:
    case SE_SpinBoxDown: {
        const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
        if (spin && spin->buttonSymbols == QAbstractSpinBox::NoButtons) {
            if (element == SE_SpinBoxEditField)
                return r.adjusted(padding, 2, -padding, -2);
            return QRect();
        }
        const int width = std::min(proxy()->pixelMetric(PM_SpinBoxButtonWidth, option, widget), r.width() / 3);
        if (element == SE_SpinBoxDown)
            return QRect(r.left(), r.top(), width, r.height());
        if (element == SE_SpinBoxUp)
            return QRect(r.right() + 1 - width, r.top(), width, r.height());
        return QRect(r.left() + width + spinGap, r.top(), std::max(0, r.width() - 2 * (width + spinGap)), r.height());
    }
    default:
        break;
    }
    return QFusionStyle::subElementRect(element, option, widget);
}

// A scroll bar has no buttons: its handle moves along the whole of it.
QRect QNtAdwaitaStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl subControl,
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

int QNtAdwaitaStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const {
    switch (metric) {
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
        return indicatorSize;
    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing:
        return 8;
    case PM_ComboBoxArrowWidth:
        return chevronWidth;
    case PM_SpinBoxButtonWidth:
        return metrics().controlHeight;
    case PM_SliderLength:
    case PM_SliderThickness:
        return sliderExtent;
    case PM_ScrollBarExtent:
        return scrollExtent;
    case PM_ScrollBarSliderMin:
        // QScrollBar asks for room for this and two buttons of its extent, which this style has none of: kept short,
        // so that a bar does not ask for more than it does in Fusion.
        return 26;
    case PM_MenuPanelWidth:
    case PM_MenuHMargin:
    case PM_MenuVMargin:
        return metric == PM_MenuPanelWidth ? 1 : menuMargin - 1;
    default:
        return QFusionStyle::pixelMetric(metric, option, widget);
    }
}

QSize QNtAdwaitaStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contentsSize,
                                        const QWidget *widget) const {
    const QtPrivate::NtAdwaitaMetrics m = metrics();
    const auto tall = [&](int content) { return std::max(m.controlHeight, content + 8); };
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
        return QSize(std::max(contentsSize.width() + 20, m.controlHeight), tall(contentsSize.height()));
    case CT_LineEdit:
        return QSize(contentsSize.width() + 2 * padding + (isSearchField(widget) ? searchRoom : 0),
                     tall(contentsSize.height()));
    case CT_ComboBox:
        return QSize(contentsSize.width() + 2 * padding + chevronWidth, tall(contentsSize.height()));
    case CT_SpinBox:
        return QSize(contentsSize.width() + 2 * (m.controlHeight + spinGap + padding), tall(contentsSize.height()));
    case CT_MenuItem: {
        const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        if (item && item->menuItemType == QStyleOptionMenuItem::Separator)
            return QSize(120, 9);
        int width = contentsSize.width() + menuLeft + menuRight;
        if (item && item->text.contains(QLatin1Char('\t')))
            width += item->reservedShortcutWidth;
        if (item && item->menuItemType == QStyleOptionMenuItem::SubMenu)
            width += 16;
        const int row = m.controlHeight >= 44 ? 44 : m.controlHeight >= 34 ? 32 : 28;
        return QSize(std::max(width, 160), std::max(row, contentsSize.height() + 8));
    }
    case CT_MenuBarItem:
        return QSize(contentsSize.width() + 18, contentsSize.height() + 8);
    case CT_TabBarTab:
        return QSize(contentsSize.width() + 36, tall(contentsSize.height()) + 4);
    case CT_ProgressBar:
        return QSize(contentsSize.width() + 8, std::max(contentsSize.height() + 4, progressThickness));
    case CT_CheckBox:
    case CT_RadioButton: {
        const bool toggle = type == CT_CheckBox && isSwitch(widget);
        const int mark = toggle ? switchWidth : indicatorSize;
        const int spacing = proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
        // A row that a finger can hit.
        const int height = std::max({toggle ? switchHeight : indicatorSize, contentsSize.height() + 4,
                                     m.controlHeight >= 44 ? m.controlHeight : 0}) +
                           2;
        return QSize(mark + (contentsSize.width() > 0 ? 4 + spacing + contentsSize.width() : 0), height);
    }
    default:
        return QFusionStyle::sizeFromContents(type, option, contentsSize, widget);
    }
}

int QNtAdwaitaStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                               QStyleHintReturn *returnData) const {
    // The lines of a table are hairlines, as every other line is.
    if (hint == SH_Table_GridLineColor && option) {
        const NtAdwaitaColors c = colorsOf(option);
        return static_cast<int>(ntAdwaitaOver(c.borderWidth ? c.border : c.hairline, c.card).rgb());
    }
    return QFusionStyle::styleHint(hint, option, widget, returnData);
}

QPalette QNtAdwaitaStyle::standardPalette() const {
    const QStyleHints *hints = QGuiApplication::styleHints();
    const bool dark = hints && hints->colorScheme() == Qt::ColorScheme::Dark;
    return QtPrivate::ntAdwaitaPalette(
        QtPrivate::ntAdwaitaColors(dark, QtPrivate::platformHighContrast(), QtPrivate::platformAccentColor()));
}
