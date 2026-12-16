// MIT License - see LICENSE
#include "qglassstyle_p.h"

#include "../gui/qpa/qplatformintegration_p.h"

#include <QtCore/qvariant.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpaintengine.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qstylehints.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qabstractscrollarea.h>
#include <QtWidgets/qabstractslider.h>
#include <QtWidgets/qabstractspinbox.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qcalendarwidget.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qcombobox.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qlistview.h>
#include <QtWidgets/qlistwidget.h>
#include <QtWidgets/qmdiarea.h>
#include <QtWidgets/qmdisubwindow.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qstyleoption.h>
#include <QtWidgets/qtabbar.h>
#include <QtWidgets/qtoolbar.h>
#include <QtWidgets/qtoolbutton.h>
#include <QtWidgets/qtreeview.h>

#include <algorithm>
#include <cmath>
#include <vector>

using QtPrivate::GlassColors;
using QtPrivate::GlassPlatform;

namespace {

enum Channel { HoverChannel, PressChannel, CheckChannel, SwitchChannel, ValueChannel };

constexpr double disabledAlpha = 0.4;

QColor withAlpha(QColor color, double alpha) {
    color.setAlphaF(std::clamp(color.alphaF() * alpha, 0.0, 1.0));
    return color;
}

QColor faded(const QColor &color, bool enabled) { return enabled ? color : withAlpha(color, disabledAlpha); }

QColor blend(const QColor &from, const QColor &to, double part) {
    const double t = std::clamp(part, 0.0, 1.0);
    return QColor::fromRgbF(
        from.redF() + (to.redF() - from.redF()) * t, from.greenF() + (to.greenF() - from.greenF()) * t,
        from.blueF() + (to.blueF() - from.blueF()) * t, from.alphaF() + (to.alphaF() - from.alphaF()) * t);
}

void fillRounded(QPainter *painter, const QRectF &rect, double radius, const QColor &color) {
    if (!color.isValid() || color.alpha() == 0 || rect.isEmpty())
        return;
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(rect, radius, radius);
}

void strokeRounded(QPainter *painter, const QRectF &rect, double radius, const QColor &color, double width) {
    if (!color.isValid() || color.alpha() == 0 || width <= 0)
        return;
    const double half = width / 2;
    painter->setPen(QPen(QBrush(color), width));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(rect.adjusted(half, half, -half, -half), std::max(0.0, radius - half),
                             std::max(0.0, radius - half));
}

void strokeLines(QPainter *painter, const QPointF &a, const QPointF &b, const QPointF &c, const QColor &color,
                 double width) {
    QPainterPath path(a);
    path.lineTo(b);
    path.lineTo(c);
    QPen pen(QBrush(color), width);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(path);
}

// A chevron of `size` (half its width) pointing down at `center`, or up.
void drawChevron(QPainter *painter, const QPointF &center, double size, const QColor &color, bool up, double width) {
    const double way = up ? -1 : 1;
    strokeLines(painter, center + QPointF(-size, -size / 2 * way), center + QPointF(0, size / 2 * way),
                center + QPointF(size, -size / 2 * way), color, width);
}

void drawCheckMark(QPainter *painter, const QRectF &box, const QColor &color, double width) {
    const double u = box.width() / 14.0;
    const QPointF at = box.topLeft();
    strokeLines(painter, at + QPointF(3.4, 7.3) * u, at + QPointF(6.0, 9.9) * u, at + QPointF(10.8, 4.2) * u, color,
                width);
}

// `pixmap` in one color, its shape kept: a template image, as SF Symbols are drawn.
QPixmap tinted(const QPixmap &pixmap, const QColor &color) {
    QPixmap out = pixmap;
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(out.rect(), color);
    p.end();
    return out;
}

void drawCross(QPainter *painter, const QPointF &center, double size, const QColor &color, double width) {
    QPen pen(QBrush(color), width);
    pen.setCapStyle(Qt::RoundCap);
    painter->setPen(pen);
    painter->drawLine(center + QPointF(-size, -size), center + QPointF(size, size));
    painter->drawLine(center + QPointF(size, -size), center + QPointF(-size, size));
}

QString labelOf(const QString &text) {
    const qsizetype at = text.indexOf(QLatin1Char('\t'));
    return at < 0 ? text : text.left(at);
}

QString shortcutOf(const QString &text) {
    const qsizetype at = text.indexOf(QLatin1Char('\t'));
    return at < 0 ? QString() : text.mid(at + 1);
}

QString buttonKind(const QWidget *widget) { return widget ? widget->property("materialButton").toString() : QString(); }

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

bool isSearchField(const QWidget *widget) {
    return qobject_cast<const QLineEdit *>(widget) &&
           widget->property("materialTextField").toString() == QLatin1String("search");
}

bool isSidebar(const QWidget *widget) {
    if (!widget || widget->property("materialList").toString() != QLatin1String("navigationDrawer"))
        return false;
    if (const auto *view = qobject_cast<const QListView *>(widget))
        return view->viewMode() == QListView::ListMode;
    const auto *list = qobject_cast<const QListWidget *>(widget);
    return list && list->viewMode() == QListView::ListMode;
}

// The window under a window of its own (a menu, a tool tip), whose pixels its glass shows: the window it belongs to,
// or the active one.
QWidget *windowUnder(const QWidget *popup) {
    if (!popup || !popup->isWindow())
        return nullptr;
    QWidget *under = popup->parentWidget() ? popup->parentWidget()->window() : nullptr;
    if (!under || under == popup)
        under = QApplication::activeWindow();
    if (!under || under == popup || !under->isVisible())
        return nullptr;
    return under;
}

} // namespace

QGlassStyle::QGlassStyle(GlassPlatform platform)
    : m_platform(platform), m_metrics(QtPrivate::glassMetrics(platform)),
      m_animator(std::make_unique<QtPrivate::Animator>()) {}

QGlassStyle::~QGlassStyle() = default;

int QGlassStyle::inset() const { return m_platform == GlassPlatform::MacOS ? 3 : 2; }

// The colors follow the palette of the widget: dark when its window is darker than its text, with its accent.
GlassColors QGlassStyle::colorsOf(const QStyleOption *option) const {
    const QPalette &palette = option ? option->palette : QApplication::palette();
    const QColor window = palette.color(QPalette::Active, QPalette::Window);
    const QColor text = palette.color(QPalette::Active, QPalette::WindowText);
    const bool dark = window.lightness() < text.lightness();
    QColor accent = palette.color(QPalette::Active, QPalette::Accent);
    if (!accent.isValid() || accent == QtPrivate::glassSystemBlue(!dark))
        accent = QColor();
    return QtPrivate::glassColors(m_platform, dark, accent);
}

double QGlassStyle::animated(const QWidget *widget, int channel, double target, bool moves) const {
    if (!widget)
        return target;
    if (!QtPrivate::platformAnimationsEnabled() || (moves && QtPrivate::platformReducedMotion())) {
        m_animator->place(widget, channel, target);
        return target;
    }
    // Apple gives springs as a response and a damping fraction; the controls move on bouncy ones (about 0.35 s and
    // 0.75), which the fast spatial spring of the motion engine is close to.
    return m_animator->value(widget, channel, target,
                             moves ? QtPrivate::fastSpatialSpring : QtPrivate::defaultEffectsSpring, 0.004);
}

bool QGlassStyle::showsFocus(const QStyleOption *option, const QWidget *widget) const {
    if (!(option->state & State_HasFocus))
        return false;
    // Fields show the focus always on macOS; other controls only while the keyboard is used, as with Full Keyboard
    // Access. iOS shows none but the caret.
    if (m_platform == GlassPlatform::IOS)
        return false;
    const bool field =
        qobject_cast<const QLineEdit *>(widget) || qobject_cast<const QAbstractSpinBox *>(widget) ||
        (qobject_cast<const QComboBox *>(widget) && static_cast<const QComboBox *>(widget)->isEditable());
    return field || m_keyboard || (option->state & State_KeyboardFocusChange);
}

bool QGlassStyle::isSwitch(const QWidget *widget) const {
    const auto *box = qobject_cast<const QCheckBox *>(widget);
    if (!box)
        return false;
    if (widget->property("materialSwitch").toBool())
        return true;
    return m_platform == GlassPlatform::IOS && !box->isTristate();
}

double QGlassStyle::switchPosition(const QWidget *widget, bool on) const {
    return animated(widget, SwitchChannel, on ? 1.0 : 0.0, true);
}

void QGlassStyle::polish(QWidget *widget) {
    QFusionStyle::polish(widget);
    if (qobject_cast<QAbstractButton *>(widget) || qobject_cast<QComboBox *>(widget) ||
        qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QAbstractSlider *>(widget) ||
        qobject_cast<QTabBar *>(widget))
        widget->setAttribute(Qt::WA_Hover);
}

void QGlassStyle::unpolish(QWidget *widget) {
    m_darkContent.remove(widget);
    QFusionStyle::unpolish(widget);
}

void QGlassStyle::polish(QApplication *application) {
    QFusionStyle::polish(application);
    if (!application)
        return;
    application->installEventFilter(this);
    // The system font at the size of body text, as Qt's platform themes for macOS and iOS give it.
    m_savedFont = QApplication::font();
    m_fontSet = true;
    QApplication::setFont(QtPrivate::glassFont(m_platform, m_savedFont));
}

void QGlassStyle::unpolish(QApplication *application) {
    if (application)
        application->removeEventFilter(this);
    if (m_fontSet) {
        QApplication::setFont(m_savedFont);
        m_fontSet = false;
    }
    m_animator->clear();
    m_darkContent.clear();
    QFusionStyle::unpolish(application);
}

bool QGlassStyle::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::MouseButtonPress) {
        m_keyboard = false;
    } else if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab)
            m_keyboard = true;
    }
    return QFusionStyle::eventFilter(watched, event);
}

QColor QGlassStyle::drawGlassShape(QPainter *painter, const QRectF &rect, double radius, Glass kind,
                                   const QStyleOption *option, const QWidget *widget, double hover,
                                   double press) const {
    const GlassColors c = colorsOf(option);
    const bool enabled = !option || (option->state & State_Enabled);
    QtPrivate::GlassOptions o;
    o.dark = c.dark;
    const bool mac = m_platform == GlassPlatform::MacOS;
    switch (kind) {
    case Glass::Regular:
        o.tint = c.glassTint;
        o.blur = mac ? 2.5 : 3.5;
        o.lens = std::min(rect.height() / 2, mac ? 9.0 : 14.0);
        o.refraction = 0.6;
        o.rimLight = c.dark ? 0.35 : 0.6;
        o.shadow = withAlpha(c.glassShadow, 0.6);
        o.shadowSpread = mac ? 2 : 3;
        o.shadowDrop = 1;
        break;
    case Glass::Prominent:
        o.tint = withAlpha(c.accent, 0.86);
        o.blur = mac ? 2.5 : 3.5;
        o.lens = std::min(rect.height() / 2, mac ? 9.0 : 14.0);
        o.refraction = 0.6;
        o.rimLight = 0.4;
        o.shadow = withAlpha(c.glassShadow, 0.6);
        o.shadowSpread = mac ? 2 : 3;
        o.shadowDrop = 1;
        break;
    case Glass::Frosted:
        o.tint = c.frostedTint;
        o.blur = 16;
        o.lens = 12;
        o.rimLight = c.dark ? 0.3 : 0.5;
        break;
    case Glass::Lens:
        // A thumb while held: almost clear, so that it reads as a lens over the track.
        o.tint = c.dark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 30);
        o.blur = 1.5;
        o.lens = std::min(rect.height() / 2, 12.0);
        o.refraction = 0.7;
        o.saturation = 1.8;
        o.rimLight = 0.8;
        o.shadow = withAlpha(c.glassShadow, 0.7);
        o.shadowSpread = 4;
        o.shadowDrop = 2;
        break;
    }
    // Lighter under the pointer, and lighter and swollen while held, as the glass glows under a finger.
    if (kind != Glass::Lens && enabled) {
        const double lift = 0.1 * std::clamp(hover, 0.0, 1.0) + 0.14 * std::clamp(press, 0.0, 1.0);
        if (kind == Glass::Prominent)
            o.tint = blend(o.tint, withAlpha(c.accent.lighter(125), 0.9), lift * 3);
        else
            o.tint = blend(o.tint, c.dark ? QColor(255, 255, 255, 70) : QColor(255, 255, 255, 170), lift * 3);
    }
    if (!enabled) {
        o.tint = withAlpha(o.tint, 0.6);
        o.shadow = QColor();
    }
    QRectF shape = rect;
    if (press > 0 && kind != Glass::Frosted) {
        const double grow = std::min(2.0, double(inset())) * std::clamp(press, 0.0, 1.0);
        shape = rect.adjusted(-grow, -grow, grow, grow);
        radius += grow;
    }

    // Menus and tool tips are windows of their own: their glass shows the window they open over.
    QImage backdrop;
    QPoint origin;
    if (kind == Glass::Frosted && widget && widget->isWindow()) {
        if (QWidget *under = windowUnder(widget)) {
            QPainter peek;
            if (!under->paintingActive() && peek.begin(under)) {
                QPaintEngine *engine = peek.paintEngine();
                if (const auto *image = engine ? dynamic_cast<const QImage *>(engine->paintDevice()) : nullptr) {
                    backdrop = image->copy();
                    const qreal ratio = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
                    const QPoint apart = under->mapToGlobal(QPoint(0, 0)) - widget->mapToGlobal(QPoint(0, 0));
                    origin = QPoint(qRound(apart.x() * ratio), qRound(apart.y() * ratio));
                }
                peek.end();
            }
        }
    }
    painter->save();
    const QtPrivate::GlassResult result =
        QtPrivate::drawGlass(painter, shape, radius, o, backdrop.isNull() ? nullptr : &backdrop, origin);
    painter->restore();

    if (kind == Glass::Prominent)
        return faded(c.onAccent, enabled);
    const bool wasDark = widget ? m_darkContent.value(widget, !c.dark) : !c.dark;
    const bool dark = QtPrivate::glassWantsDarkContent(result.luminance, wasDark);
    if (widget) {
        if (m_darkContent.size() > 4096)
            m_darkContent.clear();
        m_darkContent.insert(widget, dark);
    }
    const QColor content = dark ? QColor(0, 0, 0, 224) : QColor(255, 255, 255, 240);
    return faded(content, enabled);
}

void QGlassStyle::drawFocusRing(QPainter *painter, const QRectF &rect, double radius,
                                const QStyleOption *option) const {
    const GlassColors c = colorsOf(option);
    const double grow = inset() - 0.5;
    strokeRounded(painter, rect.adjusted(-grow, -grow, grow, grow), radius + grow, c.focusRing, 3);
}

void QGlassStyle::drawButtonPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const GlassColors c = colorsOf(option);
    const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
    const bool enabled = option->state & State_Enabled;
    const bool down = option->state & State_Sunken;
    const bool checked = option->state & State_On;
    const QString kind = buttonKind(widget);
    const bool flat = kind == QLatin1String("text") || (button && (button->features & QStyleOptionButton::Flat));
    const bool prominent = !flat && !isDestructive(widget) &&
                           (kind == QLatin1String("filled") || checked ||
                            (button && (button->features & QStyleOptionButton::DefaultButton)));
    const double hover =
        animated(widget, HoverChannel, enabled && (option->state & State_MouseOver) ? 1.0 : 0.0, false);
    const double press = animated(widget, PressChannel, enabled && down ? 1.0 : 0.0, true);
    const QRectF shape = QRectF(option->rect).adjusted(inset(), inset(), -inset(), -inset());
    const double radius = shape.height() / 2; // a capsule
    QColor content;
    if (flat) {
        // A plain button: tinted text, and a light fill only under the pointer or while held.
        fillRounded(painter, shape, radius, withAlpha(c.fill, std::max(hover * 0.6, press)));
        content = faded(c.accent, enabled);
    } else {
        content = drawGlassShape(painter, shape, radius, prominent ? Glass::Prominent : Glass::Regular, option, widget,
                                 hover, press);
    }
    if (widget) {
        // The label is drawn next, in this color (CE_PushButtonLabel).
        const_cast<QWidget *>(widget)->setProperty("_nt_glassContent",
                                                   content); // NOLINT(cppcoreguidelines-pro-type-const-cast)
    }
    if (showsFocus(option, widget))
        drawFocusRing(painter, shape, radius, option);
}

void QGlassStyle::drawToolPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    if (drawTitleBarButton(option, painter, widget, false))
        return;
    const bool enabled = option->state & State_Enabled;
    const bool raised = option->state & State_Raised;
    const bool hovered = enabled && (option->state & State_MouseOver);
    const bool down = option->state & (State_Sunken | State_On);
    const auto *tool = qobject_cast<const QToolButton *>(widget);
    const bool autoRaise = (tool && tool->autoRaise()) || !raised;
    const double hover = animated(widget, HoverChannel, hovered ? 1.0 : 0.0, false);
    const double press = animated(widget, PressChannel, enabled && (option->state & State_Sunken) ? 1.0 : 0.0, true);
    auto *own = const_cast<QWidget *>(widget); // NOLINT(cppcoreguidelines-pro-type-const-cast)
    if (widget && qobject_cast<const QToolBar *>(widget->parentWidget())) {
        // On a tool bar the glass is the bar's: a button there is a light fill under the pointer, and tinted when on.
        const GlassColors c = colorsOf(option);
        const QColor bar = widget->property("_nt_barContent").value<QColor>();
        const QColor content = bar.isValid() ? bar : faded(c.label, enabled);
        const bool darkContent = content.lightness() < 128;
        const QRectF shape = QRectF(option->rect).adjusted(inset(), inset(), -inset(), -inset());
        const double light = std::max(hover * 0.5, press);
        if (light > 0.01)
            fillRounded(painter, shape, shape.height() / 2,
                        darkContent ? QColor(0, 0, 0, static_cast<int>(22 * light))
                                    : QColor(255, 255, 255, static_cast<int>(40 * light)));
        const bool on = option->state & State_On;
        if (on)
            fillRounded(painter, shape, shape.height() / 2, withAlpha(c.accent, 0.16));
        if (own)
            own->setProperty("_nt_glassContent", on ? faded(c.accent, enabled) : content);
        return;
    }
    if (autoRaise && !hovered && !down && hover < 0.01 && press < 0.01) {
        if (own)
            own->setProperty("_nt_glassContent", QVariant());
        return;
    }
    const QRectF shape = QRectF(option->rect).adjusted(inset(), inset(), -inset(), -inset());
    const double radius = shape.height() / 2;
    const bool checked = option->state & State_On;
    const QColor content = drawGlassShape(painter, shape, radius, checked ? Glass::Prominent : Glass::Regular, option,
                                          widget, hover, press);
    // The label is drawn next, in this color (CE_ToolButtonLabel).
    if (own)
        own->setProperty("_nt_glassContent", content);
}

void QGlassStyle::drawCheck(const QStyleOption *option, QPainter *painter, const QWidget *widget,
                            bool exclusive) const {
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool partly = option->state & State_NoChange;
    const bool set = (option->state & State_On) || partly;
    const QWidget *own = qobject_cast<const QAbstractButton *>(widget) ? widget : nullptr;
    const double filled = animated(own, CheckChannel, set ? 1.0 : 0.0, false);
    const int size = std::min({metrics().indicatorSize, option->rect.width(), option->rect.height()});
    const QRectF box(option->rect.left() + (option->rect.width() - size) / 2.0,
                     option->rect.top() + (option->rect.height() - size) / 2.0, size, size);
    // iOS marks are circles (as in Reminders and in the selection of a list); on macOS a check box is a rounded square.
    const bool round = exclusive || m_platform == GlassPlatform::IOS;
    const double radius = round ? size / 2.0 : 4.0;
    const QColor off = m_platform == GlassPlatform::MacOS ? (c.dark ? QColor(255, 255, 255, 40) : QColor(255, 255, 255))
                                                          : QColor(0, 0, 0, 0);
    fillRounded(painter, box, radius, faded(blend(off, c.accent, filled), enabled));
    if (filled < 1) {
        const QColor edge = m_platform == GlassPlatform::MacOS ? QColor(0, 0, 0, c.dark ? 0 : 60) : c.tertiaryLabel;
        strokeRounded(painter, box, radius, faded(withAlpha(edge, 1 - filled), enabled),
                      m_platform == GlassPlatform::IOS ? 1.5 : 1.0);
        if (m_platform == GlassPlatform::MacOS && c.dark)
            strokeRounded(painter, box, radius, faded(withAlpha(QColor(255, 255, 255, 60), 1 - filled), enabled), 1);
    }
    if (set) {
        const QColor mark = faded(c.onAccent, enabled);
        if (partly) {
            fillRounded(
                painter,
                QRectF(box.center().x() - size * 0.27, box.center().y() - size * 0.07, size * 0.54, size * 0.14),
                size * 0.07, mark);
        } else if (exclusive) {
            const double dot = size * (m_platform == GlassPlatform::MacOS ? 0.2 : 0.22);
            painter->setPen(Qt::NoPen);
            painter->setBrush(mark);
            painter->drawEllipse(box.center(), dot, dot);
        } else {
            drawCheckMark(painter, box, mark, size / (m_platform == GlassPlatform::MacOS ? 8.0 : 11.0));
        }
    }
    if (showsFocus(option, widget))
        drawFocusRing(painter, box, radius, option);
}

void QGlassStyle::drawSwitch(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const GlassColors c = colorsOf(option);
    const QtPrivate::GlassMetrics &m = metrics();
    const bool enabled = option->state & State_Enabled;
    const bool on = option->state & State_On;
    const double position = switchPosition(widget, on);
    const double held = animated(widget, PressChannel, enabled && (option->state & State_Sunken) ? 1.0 : 0.0, true);
    const QRectF track(option->rect.left(), option->rect.top() + (option->rect.height() - m.switchHeight) / 2.0,
                       m.switchWidth, m.switchHeight);
    // UISwitch is green when on; NSSwitch takes the accent.
    const QColor onColor = m_platform == GlassPlatform::IOS ? c.green : c.accent;
    fillRounded(painter, track, track.height() / 2, faded(blend(c.fill, onColor, position), enabled));

    const double margin = (m.switchHeight - m.switchThumbHeight) / 2.0;
    const double travel = m.switchWidth - 2 * margin - m.switchThumbWidth;
    QRectF thumb(track.left() + margin + travel * position, track.top() + margin, m.switchThumbWidth,
                 m.switchThumbHeight);
    if (held > 0.02) {
        // Held, the thumb becomes a lens of glass that grows over the track (the design of iOS 26 and macOS 26).
        const double grow = 4 * held;
        thumb.adjust(-grow * 1.4, -grow, grow * 1.4, grow);
        drawGlassShape(painter, thumb, thumb.height() / 2, Glass::Lens, option, widget, 0, held);
    } else {
        fillRounded(painter, thumb.translated(0, 1), thumb.height() / 2, QColor(0, 0, 0, enabled ? 40 : 15));
        fillRounded(painter, thumb, thumb.height() / 2, enabled ? QColor(255, 255, 255) : QColor(240, 240, 240));
    }
    if (showsFocus(option, widget))
        drawFocusRing(painter, track, track.height() / 2, option);
}

void QGlassStyle::drawField(const QStyleOption *option, QPainter *painter, const QWidget *widget,
                            const QRect &rect) const {
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRectF shape = QRectF(rect).adjusted(inset(), inset(), -inset(), -inset());
    if (isSearchField(widget)) {
        // A search field is a capsule of glass with a magnifier.
        const QColor content = drawGlassShape(painter, shape, shape.height() / 2, Glass::Regular, option, widget);
        const QPointF glass(shape.left() + metrics().fieldPadding + 6, shape.center().y() - 1);
        QPen pen(QBrush(withAlpha(content, 0.6)), m_platform == GlassPlatform::IOS ? 2.0 : 1.5);
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        const double lens = m_platform == GlassPlatform::IOS ? 6 : 4.5;
        painter->drawEllipse(glass, lens, lens);
        painter->drawLine(glass + QPointF(lens * 0.72, lens * 0.72), glass + QPointF(lens * 1.5, lens * 1.5));
        return;
    }
    const double radius = metrics().fieldRadius;
    if (m_platform == GlassPlatform::IOS) {
        fillRounded(painter, shape, radius, faded(c.content, enabled));
        strokeRounded(painter, shape, radius, c.separator, 1);
    } else {
        fillRounded(painter, shape, radius, faded(c.content, enabled));
        strokeRounded(painter, shape, radius, c.dark ? QColor(255, 255, 255, 38) : QColor(0, 0, 0, 40), 1);
        if (showsFocus(option, widget))
            drawFocusRing(painter, shape, radius, option);
    }
}

void QGlassStyle::drawComboBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *combo = static_cast<const QStyleOptionComboBox *>(option);
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRectF shape = QRectF(option->rect).adjusted(inset(), inset(), -inset(), -inset());
    const double arrow = proxy()->pixelMetric(PM_ComboBoxArrowWidth, option, widget);
    QColor content;
    if (combo->editable) {
        drawField(option, painter, widget, option->rect);
        // The arrow is a small round button of glass at the end of the field.
        const QRectF button(shape.right() - shape.height() + 2, shape.top() + 2, shape.height() - 4,
                            shape.height() - 4);
        content = drawGlassShape(painter, button, button.height() / 2, Glass::Regular, option, nullptr);
        drawChevron(painter, button.center() + QPointF(0, 1), 3.5, content, false, 1.6);
    } else {
        const double hover =
            animated(widget, HoverChannel, enabled && (option->state & State_MouseOver) ? 1.0 : 0.0, false);
        const double press = animated(widget, PressChannel, enabled && (option->state & State_On) ? 1.0 : 0.0, true);
        content = drawGlassShape(painter, shape, shape.height() / 2, Glass::Regular, option, widget, hover, press);
        // Two chevrons, up and down, as a pop-up button has.
        const QPointF at(option->rect.right() + 1 - inset() - arrow / 2.0, shape.center().y());
        const double s = m_platform == GlassPlatform::IOS ? 4.0 : 3.0;
        drawChevron(painter, at + QPointF(0, -s * 0.9), s, withAlpha(content, 0.8), true, 1.5);
        drawChevron(painter, at + QPointF(0, s * 0.9), s, withAlpha(content, 0.8), false, 1.5);
        if (showsFocus(option, widget))
            drawFocusRing(painter, shape, shape.height() / 2, option);
    }
    if (combo->editable)
        return;
    painter->setClipRect(option->rect.adjusted(inset(), inset(), -static_cast<int>(arrow) - inset(), -inset()));
    int left = inset() + metrics().fieldPadding + 4;
    if (!combo->currentIcon.isNull()) {
        const QSize size = combo->iconSize.isValid() ? combo->iconSize : QSize(16, 16);
        combo->currentIcon.paint(
            painter, QRect(option->rect.left() + left, option->rect.top(), size.width(), option->rect.height()),
            Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
        left += size.width() + 6;
    }
    painter->setPen(content);
    painter->drawText(option->rect.adjusted(left, 0, -static_cast<int>(arrow) - inset(), 0),
                      Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, combo->currentText);
    (void)c;
}

// macOS: a field with a stepper of glass beside it, one half up and one down. iOS: the value in a field and a stepper
// of glass, - and +, after it.
void QGlassStyle::drawSpinBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *spin = static_cast<const QStyleOptionSpinBox *>(option);
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    QStyleOption field = *option;
    field.rect = spin->buttonSymbols == QAbstractSpinBox::NoButtons
                     ? option->rect
                     : proxy()
                           ->subElementRect(SE_SpinBoxEditField, option, widget)
                           .adjusted(-inset() - metrics().fieldPadding, -inset() - 2, inset() + metrics().fieldPadding,
                                     inset() + 2)
                           .intersected(option->rect);
    drawField(&field, painter, widget, field.rect);
    if (spin->buttonSymbols == QAbstractSpinBox::NoButtons)
        return;
    const QRectF up(proxy()->subElementRect(SE_SpinBoxUp, option, widget));
    const QRectF down(proxy()->subElementRect(SE_SpinBoxDown, option, widget));
    const QRectF stepper = up.united(down).adjusted(inset(), inset(), -inset(), -inset());
    const double radius = m_platform == GlassPlatform::IOS ? stepper.height() / 2 : std::min(stepper.width() / 2, 6.0);
    const QColor content = drawGlassShape(painter, stepper, radius, Glass::Regular, option, nullptr, 0,
                                          (spin->upPressed || spin->downPressed) ? 0.5 : 0);
    const QColor upColor = faded(content, enabled && spin->upEnabled);
    const QColor downColor = faded(content, enabled && spin->downEnabled);
    if (m_platform == GlassPlatform::IOS) {
        painter->fillRect(
            QRectF(stepper.center().x() - 0.5, stepper.top() + stepper.height() * 0.25, 1, stepper.height() * 0.5),
            withAlpha(content, 0.25));
        QPen pen(QBrush(downColor), 2);
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        const QPointF minus = down.center();
        painter->drawLine(minus + QPointF(-6, 0), minus + QPointF(6, 0));
        pen.setColor(upColor);
        painter->setPen(pen);
        const QPointF plus = up.center();
        painter->drawLine(plus + QPointF(-6, 0), plus + QPointF(6, 0));
        painter->drawLine(plus + QPointF(0, -6), plus + QPointF(0, 6));
    } else {
        drawChevron(painter, up.center() + QPointF(0, 1.5), 3, upColor, true, 1.4);
        drawChevron(painter, down.center() + QPointF(0, -1.5), 3, downColor, false, 1.4);
    }
    (void)c;
}

void QGlassStyle::drawSlider(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *slider = static_cast<const QStyleOptionSlider *>(option);
    const GlassColors c = colorsOf(option);
    const QtPrivate::GlassMetrics &m = metrics();
    const bool enabled = option->state & State_Enabled;
    const bool horizontal = slider->orientation == Qt::Horizontal;
    const QRectF groove(proxy()->subElementRect(SE_SliderGroove, option, widget));
    const QRectF handle(proxy()->subElementRect(SE_SliderHandle, option, widget));
    const bool held = enabled && (option->state & State_Sunken) && (slider->activeSubControls & SC_SliderHandle);
    const double press = animated(widget, PressChannel, held ? 1.0 : 0.0, true);

    // Tick marks (macOS has them; iOS sliders have none, but an application may ask).
    const qint64 range = static_cast<qint64>(slider->maximum) - slider->minimum;
    if (slider->tickPosition != 0 && range > 0) {
        const int interval = slider->tickInterval > 0 ? slider->tickInterval
                             : slider->pageStep > 0   ? slider->pageStep
                                                      : static_cast<int>(std::max<qint64>(1, range / 10));
        const double from = horizontal ? groove.left() + groove.height() / 2 : groove.top() + groove.width() / 2;
        const double span = (horizontal ? groove.width() - groove.height() : groove.height() - groove.width());
        if (static_cast<double>(range) / interval <= std::max(1.0, span / 3)) {
            painter->setPen(QPen(QBrush(faded(c.tertiaryLabel, enabled)), 1));
            for (qint64 v = 0; v <= range; v += interval) {
                const double along =
                    from + static_cast<double>(slider->upsideDown ? range - v : v) * span / static_cast<double>(range);
                if (horizontal)
                    painter->drawLine(QPointF(along, option->rect.bottom() - 4), QPointF(along, option->rect.bottom()));
                else
                    painter->drawLine(QPointF(option->rect.right() - 4, along), QPointF(option->rect.right(), along));
            }
        }
    }

    const double thickness = m.sliderTrack;
    fillRounded(painter, groove, thickness / 2, faded(c.fill, enabled));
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
    fillRounded(painter, filled, thickness / 2, faded(c.accent, enabled));

    // The thumb is a white capsule; held, it becomes a lens of glass over the track.
    const double w = horizontal ? m.sliderThumbWidth : m.sliderThumbHeight;
    const double h = horizontal ? m.sliderThumbHeight : m.sliderThumbWidth;
    QRectF thumb(middle.x() - w / 2, middle.y() - h / 2, w, h);
    if (press > 0.02) {
        const double grow = 4 * press;
        thumb.adjust(-grow * (horizontal ? 1.4 : 1), -grow * (horizontal ? 1 : 1.4), grow * (horizontal ? 1.4 : 1),
                     grow * (horizontal ? 1 : 1.4));
        drawGlassShape(painter, thumb, std::min(thumb.width(), thumb.height()) / 2, Glass::Lens, option, widget, 0,
                       press);
    } else {
        const double radius = std::min(w, h) / 2;
        fillRounded(painter, thumb.translated(0, 1), radius, QColor(0, 0, 0, enabled ? 38 : 12));
        fillRounded(painter, thumb.adjusted(-0.5, -0.5, 0.5, 0.5), radius + 0.5, QColor(0, 0, 0, enabled ? 20 : 8));
        fillRounded(painter, thumb, radius, enabled ? QColor(255, 255, 255) : QColor(242, 242, 242));
    }
    if (showsFocus(option, widget))
        drawFocusRing(painter, thumb, std::min(w, h) / 2, option);
}

void QGlassStyle::drawProgressBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *bar = static_cast<const QStyleOptionProgressBar *>(option);
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRect r = option->rect;
    const bool vertical = !(option->state & State_Horizontal) && r.height() > r.width();
    const bool busy = bar->minimum == bar->maximum;
    const double thickness = metrics().progressTrack;
    const QRectF track = vertical ? QRectF(r.center().x() - thickness / 2 + 0.5, r.top(), thickness, r.height())
                                  : QRectF(r.left(), r.center().y() - thickness / 2 + 0.5, r.width(), thickness);
    fillRounded(painter, track, thickness / 2, faded(c.fill, enabled));
    const double length = vertical ? track.height() : track.width();
    double from = 0, to = 0;
    const bool moves =
        widget && enabled && QtPrivate::platformAnimationsEnabled() && !QtPrivate::platformReducedMotion();
    if (busy) {
        const double piece = length * 0.3;
        from = moves ? (0.5 - 0.5 * std::cos(m_animator->seconds() * 2.4)) * (length - piece) : 0;
        to = moves ? from + piece : length;
        if (moves)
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
        const QRectF part = vertical ? QRectF(track.left(), track.top() + start, track.width(), to - from)
                                     : QRectF(track.left() + start, track.top(), to - from, track.height());
        fillRounded(painter, part, thickness / 2, faded(c.accent, enabled));
    }
}

// An overlay scroller: a thin capsule that widens under the pointer.
void QGlassStyle::drawScrollBar(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *bar = static_cast<const QStyleOptionSlider *>(option);
    if (bar->maximum <= bar->minimum)
        return;
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool horizontal = bar->orientation == Qt::Horizontal;
    const bool near = enabled && (option->state & (State_MouseOver | State_Sunken));
    const double grown = std::clamp(animated(widget, HoverChannel, near ? 1.0 : 0.0, true), 0.0, 1.0);
    const QRectF handle(proxy()->subElementRect(SE_ScrollBarSlider, option, widget));
    const double thickness = metrics().scrollBarWidth - 2 + 4 * grown;
    const QRectF thumb =
        horizontal ? QRectF(handle.left() + 2, option->rect.bottom() + 1 - 2 - thickness, handle.width() - 4, thickness)
                   : QRectF(option->rect.right() + 1 - 2 - thickness, handle.top() + 2, thickness, handle.height() - 4);
    QColor color = c.dark ? QColor(255, 255, 255) : QColor(0, 0, 0);
    color.setAlphaF((option->state & State_Sunken) ? 0.55 : 0.32 + 0.15 * grown);
    fillRounded(painter, thumb, thickness / 2, faded(color, enabled));
}

void QGlassStyle::drawMenuPanel(const QStyleOption *option, QPainter *painter, const QWidget *widget,
                                double radius) const {
    drawGlassShape(painter, QRectF(option->rect), radius, Glass::Frosted, option, widget);
    const GlassColors c = colorsOf(option);
    strokeRounded(painter, QRectF(option->rect), radius, c.dark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 22), 1);
}

void QGlassStyle::drawMenuItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
    const GlassColors c = colorsOf(option);
    const QRect r = item->rect;
    const bool mac = m_platform == GlassPlatform::MacOS;
    const int side = mac ? 6 : 10;
    if (item->menuItemType == QStyleOptionMenuItem::Separator) {
        painter->fillRect(QRectF(r.left() + side + 4, r.center().y(), r.width() - 2 * side - 8, 1), c.separator);
        return;
    }
    const bool enabled = item->state & State_Enabled;
    const bool selected = enabled && (item->state & State_Selected);
    QColor text = enabled ? item->palette.color(QPalette::Active, QPalette::Text)
                          : item->palette.color(QPalette::Disabled, QPalette::Text);
    QColor secondary = withAlpha(text, 0.55);
    if (selected) {
        const QRectF row = QRectF(r).adjusted(side - 1, 0, -(side - 1), 0);
        if (mac) {
            // macOS highlights the row with the accent and draws its text white.
            fillRounded(painter, row, 6, c.accent);
            text = c.onAccent;
            secondary = withAlpha(c.onAccent, 0.8);
        } else {
            fillRounded(painter, row, 12, c.fill);
        }
    }
    painter->setFont(item->font);
    const int lead = mac ? 22 : 36;
    const QPointF mark(r.left() + side + lead / 2.0 - (mac ? 2 : 4), r.center().y() + 0.5);
    if (item->checked) {
        if (item->checkType == QStyleOptionMenuItem::Exclusive) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(text);
            painter->drawEllipse(mark, 3, 3);
        } else {
            drawCheckMark(painter, QRectF(mark.x() - 7, mark.y() - 7, 14, 14), text, 1.7);
        }
    } else if (!item->icon.isNull()) {
        item->icon.paint(painter, QRect(static_cast<int>(mark.x()) - 8, r.top() + (r.height() - 16) / 2, 16, 16),
                         Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
    }
    const bool submenu = item->menuItemType == QStyleOptionMenuItem::SubMenu;
    const QRect textRect = r.adjusted(side + lead, 0, -(side + (submenu ? 22 : 10)), 0);
    painter->setPen(text);
    QtPrivate::drawMnemonicText(painter, textRect, Qt::AlignLeft | Qt::AlignVCenter, labelOf(item->text));
    if (const QString shortcut = shortcutOf(item->text); !shortcut.isEmpty()) {
        painter->setPen(secondary);
        painter->drawText(textRect, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, shortcut);
    }
    if (submenu) {
        const QPointF at(r.right() - side - 10, r.center().y() + 0.5);
        strokeLines(painter, at + QPointF(-2, -4), at + QPointF(2, 0), at + QPointF(-2, 4), text, 1.6);
    }
    (void)widget;
}

void QGlassStyle::drawMenuBarItem(const QStyleOption *option, QPainter *painter) const {
    const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
    const GlassColors c = colorsOf(option);
    const bool enabled = item->state & State_Enabled;
    if (enabled && (item->state & State_Selected))
        fillRounded(painter, QRectF(item->rect).adjusted(1, 2, -1, -2), 6, c.fill);
    painter->setFont(item->font);
    painter->setPen(item->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText));
    QtPrivate::drawMnemonicText(painter, item->rect, Qt::AlignCenter, item->text);
}

// A tab bar is a segmented control: a capsule track with the selected segment of glass on it.
void QGlassStyle::drawTab(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *tab = static_cast<const QStyleOptionTab *>(option);
    if (isTabBarAtBottom(tab->shape))
        return; // the bar is one capsule of glass, drawn with the labels (drawTabLabel)
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const QRectF r(option->rect);
    const bool across = tab->shape == QTabBar::RoundedNorth || tab->shape == QTabBar::RoundedSouth ||
                        tab->shape == QTabBar::TriangularNorth || tab->shape == QTabBar::TriangularSouth;
    const double thick = across ? r.height() : r.width();
    const QRectF band =
        across ? QRectF(r.left(), r.center().y() - metrics().segmentHeight / 2.0, r.width(), metrics().segmentHeight)
               : QRectF(r.center().x() - metrics().segmentHeight / 2.0, r.top(), metrics().segmentHeight, r.height());
    (void)thick;
    // The track: rounded at the outer ends only, so that the tabs join into one capsule.
    const bool first = tab->position == QStyleOptionTab::Beginning || tab->position == QStyleOptionTab::OnlyOneTab;
    const bool last = tab->position == QStyleOptionTab::End || tab->position == QStyleOptionTab::OnlyOneTab;
    const double radius = metrics().segmentHeight / 2.0;
    QRectF track = band;
    if (across) {
        if (!first)
            track.setLeft(track.left() - radius * 2);
        if (!last)
            track.setRight(track.right() + radius * 2);
    } else {
        if (!first)
            track.setTop(track.top() - radius * 2);
        if (!last)
            track.setBottom(track.bottom() + radius * 2);
    }
    painter->save();
    painter->setClipRect(band);
    fillRounded(painter, track, radius,
                c.tertiaryFill.alpha() ? (c.dark ? QColor(118, 118, 128, 61) : QColor(118, 118, 128, 31)) : c.fill);
    painter->restore();
    QColor text = option->palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
    if (option->state & State_Selected) {
        const QRectF segment = band.adjusted(2, 2, -2, -2);
        text = drawGlassShape(painter, segment,
                              segment.height() / 2 < segment.width() / 2 ? segment.height() / 2 : segment.width() / 2,
                              Glass::Regular, option, widget);
        // The selected segment of a segmented control is opaque enough to read as the control's thumb.
        if (!c.dark)
            fillRounded(painter, segment, std::min(segment.height(), segment.width()) / 2, QColor(255, 255, 255, 120));
        text = enabled ? (c.dark ? QColor(255, 255, 255) : QColor(0, 0, 0)) : faded(text, false);
    } else if (enabled && (option->state & State_MouseOver)) {
        fillRounded(painter, band.adjusted(2, 2, -2, -2), (metrics().segmentHeight - 4) / 2.0, c.tertiaryFill);
    }
    if (!tab->text.isEmpty()) {
        painter->setPen(text);
        QFont font = painter->font();
        if (option->state & State_Selected)
            font.setWeight(QFont::DemiBold);
        painter->setFont(font);
        QtPrivate::drawMnemonicText(painter, option->rect, Qt::AlignCenter, tab->text, false);
    }
}

bool QGlassStyle::drawFrame(QPainter *painter, const QFrame *frame) const {
    const QString card = frame->property("materialCard").toString();
    const bool isCard =
        card == QLatin1String("filled") || card == QLatin1String("elevated") || card == QLatin1String("outlined");
    const QFrame::Shape shape = frame->frameShape();
    if (!isCard && shape != QFrame::HLine && shape != QFrame::VLine)
        return false;
    QStyleOption option;
    option.initFrom(frame);
    const GlassColors c = colorsOf(&option);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (isCard) {
        fillRounded(painter, QRectF(frame->rect()), metrics().cardRadius, c.content);
    } else if (shape == QFrame::HLine) {
        painter->fillRect(QRectF(0, frame->height() / 2.0, frame->width(), 1), c.separator);
    } else {
        painter->fillRect(QRectF(frame->width() / 2.0, 0, 1, frame->height()), c.separator);
    }
    painter->restore();
    return true;
}

QColor QGlassStyle::drawSelectedRow(QPainter *painter, const QRect &rect, const QPalette &palette,
                                    const QWidget *view) const {
    QStyleOption option;
    option.palette = palette;
    const GlassColors c = colorsOf(&option);
    const bool focused = view && view->hasFocus();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    QColor text;
    if (m_platform == GlassPlatform::MacOS) {
        // A rounded selection inside the row, in the accent while the view has the focus.
        const QColor fill = focused || !view ? c.selection : c.unfocusedSelection;
        QRect row = rect;
        if (const auto *tree = qobject_cast<const QTreeView *>(view)) {
            // A tree draws a row a cell at a time: each draws its part of one rounded selection across the row.
            row = QRect(0, rect.top(), tree->viewport()->width(), rect.height());
            painter->setClipRect(rect, Qt::IntersectClip);
        }
        fillRounded(painter, QRectF(row).adjusted(isSidebar(view) ? 8 : 4, 1, isSidebar(view) ? -8 : -4, -1), 5, fill);
        text = focused || !view ? c.onAccent : palette.color(QPalette::Active, QPalette::Text);
    } else {
        painter->fillRect(rect, c.selection);
        text = palette.color(QPalette::Active, QPalette::Text);
    }
    painter->restore();
    return text;
}

int QGlassStyle::sidebarRowHeight(const QWidget *view) const {
    return isSidebar(view) ? (m_platform == GlassPlatform::MacOS ? 28 : 44) : 0;
}

int QGlassStyle::sidebarPadding(const QWidget *view) const {
    return isSidebar(view) ? (m_platform == GlassPlatform::MacOS ? 16 : 20) : 0;
}

QColor QGlassStyle::sidebarBackground(const QWidget *view, const QPalette &palette) const {
    if (!isSidebar(view))
        return QColor();
    QStyleOption option;
    option.palette = palette;
    const GlassColors c = colorsOf(&option);
    return c.dark ? c.content : c.window.darker(103);
}

void QGlassStyle::drawHeader(const QStyleOption *option, QPainter *painter) const {
    const GlassColors c = colorsOf(option);
    painter->fillRect(option->rect, option->palette.color(QPalette::Active, QPalette::Base));
    painter->fillRect(QRect(option->rect.left(), option->rect.bottom(), option->rect.width(), 1), c.separator);
    const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
    if (!header)
        return;
    if (header->position != QStyleOptionHeader::End && header->position != QStyleOptionHeader::OnlyOneSection &&
        header->orientation == Qt::Horizontal)
        painter->fillRect(QRect(option->rect.right(), option->rect.top() + 4, 1, option->rect.height() - 8),
                          c.separator);
    QFont font = painter->font();
    font.setWeight(QFont::DemiBold);
    painter->setFont(font);
    const QColor text = option->palette.color(QPalette::Active, QPalette::Text);
    const bool across = header->orientation == Qt::Horizontal;
    QRect room = option->rect.adjusted(across ? 8 : 2, 0, across ? -8 : -2, 0);
    if (header->sortIndicator != QStyleOptionHeader::None && across) {
        // A small chevron at the end of the section: up for the ascending order, as on macOS.
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QPointF middle(room.right() - 4, room.center().y() + 0.5);
        drawChevron(painter, middle, 3.5, withAlpha(text, 0.6), header->sortIndicator == QStyleOptionHeader::SortDown,
                    1.5);
        painter->restore();
        room.setRight(room.right() - 14);
    }
    painter->setPen(withAlpha(text, 0.6));
    painter->drawText(room,
                      static_cast<int>(across ? header->textAlignment : Qt::AlignCenter) | Qt::AlignVCenter |
                          Qt::TextSingleLine,
                      header->text);
}

// iOS: an inset grouped section, with its title above it. macOS: a box of a light fill with its title above it.
void QGlassStyle::drawGroupBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *box = static_cast<const QStyleOptionGroupBox *>(option);
    const GlassColors c = colorsOf(option);
    const QRect title = proxy()->subElementRect(SE_GroupBoxTitle, option, widget);
    QRectF frame(option->rect);
    frame.setTop(title.bottom() + 5);
    if (!(box->features & QStyleOptionFrame::Flat)) {
        if (m_platform == GlassPlatform::IOS)
            fillRounded(painter, frame, metrics().cardRadius, c.content);
        else
            fillRounded(painter, frame, metrics().cardRadius, c.dark ? QColor(255, 255, 255, 13) : QColor(0, 0, 0, 10));
    }
    if (box->checkable) {
        QStyleOptionButton check;
        check.QStyleOption::operator=(*option);
        check.rect = proxy()->subElementRect(SE_GroupBoxIndicator, option, widget);
        check.state = (box->state & ~State_On & ~State_Off) | ((box->state & State_On) ? State_On : State_Off);
        drawCheck(&check, painter, nullptr, false);
    }
    QRect text = title;
    if (box->checkable)
        text.setLeft(text.left() + metrics().indicatorSize + 6);
    QFont font = painter->font();
    if (m_platform == GlassPlatform::IOS) {
        font.setPixelSize(13);
        painter->setPen(withAlpha(option->palette.color(QPalette::Active, QPalette::WindowText), 0.6));
    } else {
        font.setWeight(QFont::DemiBold);
        painter->setPen(option->palette.color(option->state & State_Enabled ? QPalette::Active : QPalette::Disabled,
                                              QPalette::WindowText));
    }
    painter->setFont(font);
    QtPrivate::drawMnemonicText(painter, text, Qt::AlignLeft | Qt::AlignVCenter,
                                m_platform == GlassPlatform::IOS ? box->text.toUpper() : box->text, false);
}

void QGlassStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                                const QWidget *widget) const {
    switch (element) {
    case PE_PanelButtonCommand:
    case PE_PanelButtonTool:
    case PE_IndicatorCheckBox:
    case PE_IndicatorRadioButton:
    case PE_IndicatorItemViewItemCheck:
    case PE_PanelLineEdit:
    case PE_FrameLineEdit:
    case PE_PanelMenu:
    case PE_FrameMenu:
    case PE_PanelTipLabel:
    case PE_FrameTabWidget:
    case PE_FrameTabBarBase:
    case PE_FrameFocusRect:
    case PE_FrameGroupBox:
    case PE_PanelStatusBar:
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
    const GlassColors c = colorsOf(option);
    switch (element) {
    case PE_PanelButtonCommand:
        // A button on a tool bar, and the buttons of a window's title, are tool buttons there; any other is a button.
        if (widget && qobject_cast<const QToolButton *>(widget) &&
            (qobject_cast<const QToolBar *>(widget->parentWidget()) ||
             widget->objectName().startsWith(QLatin1String("qt_mdi_")) ||
             widget->objectName().startsWith(QLatin1String("qt_dockwidget_"))))
            drawToolPanel(option, painter, widget);
        else
            drawButtonPanel(option, painter, widget);
        break;
    case PE_PanelButtonTool:
        drawToolPanel(option, painter, widget);
        break;
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck:
        drawCheck(option, painter, element == PE_IndicatorCheckBox ? widget : nullptr, false);
        break;
    case PE_IndicatorRadioButton:
        drawCheck(option, painter, widget, true);
        break;
    case PE_PanelLineEdit: {
        const QWidget *parent = widget ? widget->parentWidget() : nullptr;
        const bool partOfAnother =
            qobject_cast<const QAbstractSpinBox *>(parent) || qobject_cast<const QComboBox *>(parent);
        const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
        const bool framed = !frame || frame->lineWidth > 0;
        if (framed && !partOfAnother)
            drawField(option, painter, widget, option->rect);
        else if (!partOfAnother)
            painter->fillRect(option->rect, option->palette.brush(QPalette::Active, QPalette::Base));
        break;
    }
    case PE_PanelMenu:
        drawMenuPanel(option, painter, widget, metrics().menuRadius);
        break;
    case PE_PanelTipLabel:
        drawMenuPanel(option, painter, widget, metrics().tooltipRadius);
        break;
    case PE_FrameTabWidget:
        fillRounded(painter, QRectF(option->rect), metrics().cardRadius,
                    m_platform == GlassPlatform::IOS ? c.content
                                                     : (c.dark ? QColor(255, 255, 255, 13) : QColor(0, 0, 0, 10)));
        break;
    case PE_FrameFocusRect:
        if (m_platform == GlassPlatform::MacOS && (option->state & State_KeyboardFocusChange))
            strokeRounded(painter, QRectF(option->rect), 5, c.focusRing, 2);
        break;
    case PE_PanelStatusBar:
        painter->fillRect(option->rect, c.window);
        painter->fillRect(QRect(option->rect.left(), option->rect.top(), option->rect.width(), 1), c.separator);
        break;
    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowDown:
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight: {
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
        strokeLines(painter, point(-4, -2), point(0, 2), point(4, -2), color, 1.7);
        break;
    }
    default: // the frames that the panels above draw already
        break;
    }
    painter->restore();
}

void QGlassStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                              const QWidget *widget) const {
    switch (element) {
    case CE_PushButtonLabel: {
        // Fusion's label, in the color that the glass under it asks for.
        QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
        const GlassColors c = colorsOf(option);
        QColor text;
        if (widget)
            text = widget->property("_nt_glassContent").value<QColor>();
        if (isDestructive(widget) && (option->state & State_Enabled))
            text = c.red;
        if (text.isValid()) {
            label.palette.setColor(QPalette::Active, QPalette::ButtonText, text);
            label.palette.setColor(QPalette::Inactive, QPalette::ButtonText, text);
            label.palette.setColor(QPalette::Disabled, QPalette::ButtonText, text);
        }
        label.state &= ~State(State_Sunken);
        QFusionStyle::drawControl(element, &label, painter, widget);
        return;
    }
    case CE_Dial:
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        drawDial(option, painter, widget);
        painter->restore();
        return;
    case CE_ToolButtonLabel:
        if (drawTitleBarButton(option, painter, widget, true))
            return;
        if (const QColor text = widget ? widget->property("_nt_glassContent").value<QColor>() : QColor();
            text.isValid() && qobject_cast<const QToolButton *>(widget)) {
            QStyleOptionToolButton label = *static_cast<const QStyleOptionToolButton *>(option);
            for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
                label.palette.setColor(group, QPalette::ButtonText, text);
                label.palette.setColor(group, QPalette::WindowText, text);
            }
            QFusionStyle::drawControl(element, &label, painter, widget);
            return;
        }
        break;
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
        QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
        label.state &= ~State(State_HasFocus);
        QFusionStyle::drawControl(element, &label, painter, widget);
        return;
    }
    case CE_Slider:
    case CE_ProgressBar:
    case CE_ProgressBarGroove:
    case CE_ProgressBarContents:
    case CE_ScrollBar:
    case CE_MenuItem:
    case CE_MenuBarItem:
    case CE_TabBarTab:
    case CE_TabBarTabShape:
    case CE_ComboBox:
    case CE_SpinBox:
    case CE_GroupBox:
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (element == CE_Slider)
            drawSlider(option, painter, widget);
        else if (element == CE_ProgressBar || element == CE_ProgressBarGroove || element == CE_ProgressBarContents)
            drawProgressBar(option, painter, widget);
        else if (element == CE_ScrollBar)
            drawScrollBar(option, painter, widget);
        else if (element == CE_MenuItem)
            drawMenuItem(option, painter, widget);
        else if (element == CE_MenuBarItem)
            drawMenuBarItem(option, painter);
        else if (element == CE_ComboBox)
            drawComboBox(option, painter, widget);
        else if (element == CE_SpinBox)
            drawSpinBox(option, painter, widget);
        else if (element == CE_GroupBox)
            drawGroupBox(option, painter, widget);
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
    case CE_MenuBarEmptyArea:
        painter->fillRect(option->rect, option->palette.color(QPalette::Active, QPalette::Window));
        return;
    case CE_DockWidgetTitle:
        if (const auto *dock = qstyleoption_cast<const QStyleOptionDockWidget *>(option)) {
            const GlassColors c = colorsOf(option);
            painter->fillRect(dock->rect, c.window);
            painter->fillRect(QRect(dock->rect.left(), dock->rect.bottom(), dock->rect.width(), 1), c.separator);
            QFont font = painter->font();
            font.setWeight(QFont::DemiBold);
            painter->setFont(font);
            proxy()->drawItemText(painter, dock->rect.adjusted(10, 0, -10, 0), Qt::AlignLeft | Qt::AlignVCenter,
                                  dock->palette, dock->state & State_Enabled, dock->title, QPalette::WindowText);
        }
        return;
    default:
        break;
    }
    QFusionStyle::drawControl(element, option, painter, widget);
}

QRect QGlassStyle::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const {
    const QRect r = option ? option->rect : QRect();
    const QtPrivate::GlassMetrics &m = metrics();
    switch (element) {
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
        if (frame && frame->lineWidth > 0) {
            const int lead = isSearchField(widget) ? (m_platform == GlassPlatform::IOS ? 22 : 18) : 0;
            return r.adjusted(inset() + m.fieldPadding + lead, inset(), -inset() - m.fieldPadding, -inset());
        }
        break;
    }
    case SE_SliderGroove: {
        const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option);
        if (!slider)
            break;
        const int along = m.sliderThumbWidth / 2;
        if (slider->orientation == Qt::Horizontal)
            return QRect(r.left() + along - m.sliderTrack / 2, r.center().y() - m.sliderTrack / 2 + 1,
                         r.width() - 2 * along + m.sliderTrack, m.sliderTrack);
        return QRect(r.center().x() - m.sliderTrack / 2 + 1, r.top() + along - m.sliderTrack / 2, m.sliderTrack,
                     r.height() - 2 * along + m.sliderTrack);
    }
    case SE_SpinBoxEditField:
    case SE_SpinBoxUp:
    case SE_SpinBoxDown: {
        const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
        if (spin && spin->buttonSymbols == QAbstractSpinBox::NoButtons) {
            if (element == SE_SpinBoxEditField)
                return r.adjusted(inset() + m.fieldPadding, inset(), -inset() - m.fieldPadding, -inset());
            return QRect();
        }
        if (m_platform == GlassPlatform::IOS) {
            // A stepper of 94 by 32 points (its size in UIKit), at the height of the control.
            const int width = std::min(94 + 2 * inset(), r.width() / 2);
            const QRect stepper(r.right() + 1 - width, r.top(), width, r.height());
            if (element == SE_SpinBoxDown)
                return QRect(stepper.left(), stepper.top(), width / 2, stepper.height());
            if (element == SE_SpinBoxUp)
                return QRect(stepper.left() + width / 2, stepper.top(), width - width / 2, stepper.height());
            return QRect(r.left() + inset() + m.fieldPadding, r.top() + inset(),
                         std::max(0, stepper.left() - 8 - r.left() - 2 * (inset() + m.fieldPadding)),
                         r.height() - 2 * inset());
        }
        const int width = std::min(14 + 2 * inset(), r.width() / 3);
        const QRect stepper(r.right() + 1 - width, r.top(), width, r.height());
        if (element == SE_SpinBoxUp)
            return QRect(stepper.left(), stepper.top(), width, stepper.height() / 2);
        if (element == SE_SpinBoxDown)
            return QRect(stepper.left(), stepper.top() + stepper.height() / 2, width,
                         stepper.height() - stepper.height() / 2);
        return QRect(r.left() + inset() + m.fieldPadding, r.top() + inset(),
                     std::max(0, stepper.left() - 4 - r.left() - 2 * (inset() + m.fieldPadding)),
                     r.height() - 2 * inset());
    }
    case SE_PushButtonFocusRect:
        return r;
    default:
        break;
    }
    return QFusionStyle::subElementRect(element, option, widget);
}

QRect QGlassStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl subControl,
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
    if (control == CC_ComboBox && option && subControl == SC_ComboBoxEditField) {
        const int arrow = proxy()->pixelMetric(PM_ComboBoxArrowWidth, option, widget);
        return option->rect.adjusted(inset() + metrics().fieldPadding + 4, inset(), -arrow - inset(), -inset());
    }
    return QFusionStyle::subControlRect(control, option, subControl, widget);
}

int QGlassStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const {
    const QtPrivate::GlassMetrics &m = metrics();
    switch (metric) {
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
        return m.indicatorSize;
    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing:
        return m_platform == GlassPlatform::IOS ? 12 : 6;
    case PM_ComboBoxArrowWidth:
        return m_platform == GlassPlatform::IOS ? 32 : 22;
    case PM_SliderLength:
        return m.sliderThumbWidth;
    case PM_SliderThickness:
        return std::max(m.sliderThumbHeight + 10, m.minimumTarget);
    case PM_ScrollBarExtent:
        return m.scrollBarWidth + 6;
    case PM_ScrollBarSliderMin:
        return 26;
    case PM_ButtonShiftHorizontal:
    case PM_ButtonShiftVertical:
    case PM_MenuPanelWidth:
    case PM_MenuHMargin:
        return 0;
    case PM_MenuVMargin:
        return m_platform == GlassPlatform::IOS ? 8 : 5;
    default:
        break;
    }
    return QFusionStyle::pixelMetric(metric, option, widget);
}

QSize QGlassStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contentsSize,
                                    const QWidget *widget) const {
    const QtPrivate::GlassMetrics &m = metrics();
    const int outer = 2 * inset();
    const auto tall = [&](int content) { return std::max(m.controlHeight, content + 6) + outer; };
    switch (type) {
    case CT_PushButton: {
        const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
        int width = contentsSize.width() + 2 * m.buttonPadding + outer;
        if (button && !button->icon.isNull())
            width += (button->iconSize.isValid() ? button->iconSize.width() : 16) + 6;
        // A capsule is never narrower than it is high, and macOS gives a push button a width of at least 70.
        const int height = tall(contentsSize.height());
        return QSize(std::max({width, height, m_platform == GlassPlatform::MacOS ? 70 + outer : 0}), height);
    }
    case CT_ToolButton: {
        const int height = tall(contentsSize.height());
        return QSize(std::max(contentsSize.width() + 2 * (m.buttonPadding / 2) + outer, height), height);
    }
    case CT_LineEdit: {
        const int lead = isSearchField(widget) ? 22 : 0;
        return QSize(contentsSize.width() + 2 * m.fieldPadding + lead + outer, tall(contentsSize.height()));
    }
    case CT_ComboBox:
        return QSize(contentsSize.width() + 2 * m.fieldPadding + 8 + proxy()->pixelMetric(PM_ComboBoxArrowWidth) +
                         outer,
                     tall(contentsSize.height()));
    case CT_SpinBox: {
        const int stepper = m_platform == GlassPlatform::IOS ? 94 + outer + 8 : 14 + outer + 4;
        return QSize(contentsSize.width() + 2 * m.fieldPadding + stepper + outer, tall(contentsSize.height()));
    }
    case CT_MenuItem: {
        const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        const int side = m_platform == GlassPlatform::MacOS ? 6 : 10;
        if (item && item->menuItemType == QStyleOptionMenuItem::Separator)
            return QSize(120, m_platform == GlassPlatform::MacOS ? 11 : 17);
        int width = contentsSize.width() + 2 * side + (m_platform == GlassPlatform::MacOS ? 22 + 16 : 36 + 20);
        if (item && item->text.contains(QLatin1Char('\t')))
            width += item->reservedShortcutWidth + 24;
        if (item && item->menuItemType == QStyleOptionMenuItem::SubMenu)
            width += 16;
        return QSize(std::max(width, m_platform == GlassPlatform::MacOS ? 180 : 250),
                     std::max(m.menuRowHeight, contentsSize.height() + 6));
    }
    case CT_MenuBarItem:
        return QSize(contentsSize.width() + 20, contentsSize.height() + 8);
    case CT_TabBarTab:
        if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option); tab && isTabBarAtBottom(tab->shape)) {
            // A tab of an iOS tab bar: its symbol over a small label.
            QFont small = widget ? widget->font() : QFont();
            small.setPixelSize(10);
            const int label = QFontMetrics(small).horizontalAdvance(QtPrivate::withoutMnemonics(tab->text));
            const QSize icon = tab->iconSize.isValid() ? tab->iconSize : QSize(22, 22);
            return QSize(std::max({label, icon.width(), 36}) + 28, std::max(56, icon.height() + 34));
        }
        return QSize(contentsSize.width() + (m_platform == GlassPlatform::IOS ? 40 : 28),
                     std::max(m.segmentHeight, contentsSize.height()) + 8);
    case CT_ProgressBar:
        return QSize(contentsSize.width(), std::max(m.progressTrack + 8, 12));
    case CT_Slider: {
        const QSize fusion = QFusionStyle::sizeFromContents(type, option, contentsSize, widget);
        return fusion.expandedTo(
            QSize(m.sliderThumbWidth * 2, proxy()->pixelMetric(PM_SliderThickness, option, widget)));
    }
    case CT_CheckBox:
    case CT_RadioButton: {
        const bool toggle = type == CT_CheckBox && isSwitch(widget);
        const int mark = toggle ? m.switchWidth : m.indicatorSize;
        const int spacing = proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
        const int height = std::max(
            {toggle ? m.switchHeight + outer : m.indicatorSize + outer, contentsSize.height() + 4, m.minimumTarget});
        return QSize(mark + (contentsSize.width() > 0 ? spacing + contentsSize.width() : 0) + inset(), height);
    }
    case CT_GroupBox: {
        const QSize fusion = QFusionStyle::sizeFromContents(type, option, contentsSize, widget);
        return fusion + QSize(m.cardRadius / 2, m.cardRadius / 2);
    }
    default:
        break;
    }
    return QFusionStyle::sizeFromContents(type, option, contentsSize, widget);
}

int QGlassStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                           QStyleHintReturn *returnData) const {
    switch (hint) {
    case SH_DialogButtonLayout:
        return 1; // QDialogButtonBox::MacLayout, as Qt's style for macOS has it
    case SH_DialogButtonBox_ButtonsHaveIcons:
        return 0;
    case SH_ScrollBar_Transient:
        return 1;
    case SH_Menu_FlashTriggeredItem:
        return m_platform == GlassPlatform::MacOS ? 1 : 0;
    case SH_Table_GridLineColor:
        if (option)
            return static_cast<int>(colorsOf(option).dark ? 0xFF2C2C2EU : 0xFFE5E5EAU);
        break;
    default:
        break;
    }
    return QFusionStyle::styleHint(hint, option, widget, returnData);
}

QPalette QGlassStyle::standardPalette() const {
    const QStyleHints *hints = QGuiApplication::styleHints();
    const bool dark = hints && hints->colorScheme() == Qt::ColorScheme::Dark;
    return QtPrivate::glassPalette(m_platform,
                                   QtPrivate::glassColors(m_platform, dark, QtPrivate::platformAccentColor()));
}

bool QGlassStyle::isTabBarAtBottom(int shape) const {
    return m_platform == GlassPlatform::IOS && (shape == QTabBar::RoundedSouth || shape == QTabBar::TriangularSouth);
}

bool QGlassStyle::drawCalendarDay(QPainter *painter, const QRect &rect, const QCalendarWidget *calendar, int day,
                                  bool selected, bool today, bool usable, const QColor &foreground) const {
    QStyleOption option;
    option.initFrom(calendar);
    const GlassColors c = colorsOf(&option);
    const bool enabled = calendar->isEnabled();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const double diameter = std::max(8, std::min(rect.width(), rect.height()) - 4);
    const QPointF middle = QRectF(rect).center();
    const QRectF disc(middle.x() - diameter / 2, middle.y() - diameter / 2, diameter, diameter);
    // As in the date pickers of iOS and macOS: a circle for the selected day, filled in the accent when it is today,
    // and today's number in the accent.
    QColor color = foreground.isValid() ? foreground : calendar->palette().color(QPalette::Active, QPalette::Text);
    QFont font = painter->font();
    if (selected && today) {
        fillRounded(painter, disc, diameter / 2, faded(c.accent, enabled));
        color = c.onAccent;
        font.setWeight(QFont::DemiBold);
    } else if (selected) {
        fillRounded(painter, disc, diameter / 2, withAlpha(c.accent, 0.16));
        color = c.accent;
        font.setWeight(QFont::DemiBold);
    } else if (today) {
        color = c.accent;
        font.setWeight(QFont::DemiBold);
    } else if (!usable) {
        color = c.secondaryLabel;
    }
    painter->setFont(font);
    painter->setPen(faded(color, enabled));
    painter->drawText(rect, Qt::AlignCenter, QString::number(day));
    painter->restore();
    return true;
}

bool QGlassStyle::drawToolBar(QPainter *painter, const QToolBar *bar, const QWidget *separator) const {
    if (separator)
        return true; // a gap between two groups of glass
    QStyleOption option;
    option.initFrom(bar);
    const bool across = bar->orientation() == Qt::Horizontal;
    // The buttons that sit side by side share one capsule of glass; anything else between them starts a new one.
    std::vector<QWidget *> children;
    for (QObject *object : bar->children()) {
        auto *child = qobject_cast<QWidget *>(object);
        if (child && !child->isWindow() && child->isVisible())
            children.push_back(child);
    }
    std::sort(children.begin(), children.end(),
              [across](const QWidget *a, const QWidget *b) { return across ? a->x() < b->x() : a->y() < b->y(); });
    std::vector<std::vector<QWidget *>> groups;
    bool open = false;
    for (QWidget *child : children) {
        const bool button = qobject_cast<QToolButton *>(child) != nullptr &&
                            child->objectName() != QLatin1String("qt_toolbar_ext_button");
        if (!button) {
            open = false;
            continue;
        }
        if (!open)
            groups.emplace_back();
        groups.back().push_back(child);
        open = true;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    for (const std::vector<QWidget *> &group : groups) {
        QRect united;
        for (const QWidget *button : group)
            united = united.united(button->geometry());
        const QRectF shape = QRectF(united).adjusted(across ? 0 : inset(), across ? inset() : 0, across ? 0 : -inset(),
                                                     across ? -inset() : 0);
        const QColor content = drawGlassShape(painter, shape, std::min(shape.width(), shape.height()) / 2,
                                              Glass::Regular, &option, group.front());
        for (QWidget *button : group)
            button->setProperty("_nt_barContent", content);
    }
    painter->restore();
    return true;
}

bool QGlassStyle::drawSubWindow(QPainter *painter, const QWidget *window, const QRect &title, bool active) const {
    QStyleOption option;
    option.initFrom(window);
    const GlassColors c = colorsOf(&option);
    const double radius = m_platform == GlassPlatform::MacOS ? 10 : 14;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    // A window of its own color, with rounded corners and a hairline, as a window on macOS 26 has.
    const QRectF frame = QRectF(window->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    fillRounded(painter, frame, radius, c.window);
    strokeRounded(painter, frame, radius, c.dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 46), 1);
    // The title, centered over the whole window and kept clear of the buttons at the start.
    QFont font = painter->font();
    font.setWeight(QFont::DemiBold);
    painter->setFont(font);
    int lead = 0; // past the buttons
    for (const QObject *child : window->children())
        if (const auto *button = qobject_cast<const QWidget *>(child);
            button && button->isVisible() && button->objectName().startsWith(QLatin1String("qt_mdi_")))
            lead = std::max(lead, button->geometry().right() + 6 - title.left());
    const int room = std::max(0, title.width() - 2 * lead);
    const QRect centered(title.center().x() - room / 2, title.top(), room, title.height());
    painter->setPen(active ? c.label : c.secondaryLabel);
    painter->drawText(centered, static_cast<int>(Qt::AlignCenter) | Qt::TextSingleLine,
                      painter->fontMetrics().elidedText(window->windowTitle(), Qt::ElideRight, room));
    painter->restore();
    return true;
}

bool QGlassStyle::drawSizeGrip(QPainter *painter, const QWidget *grip) const {
    // Windows on macOS and iOS are resized from their edges and corners; there is nothing to draw.
    (void)painter;
    (void)grip;
    return true;
}

bool QGlassStyle::drawTitleBarButton(const QStyleOption *option, QPainter *painter, const QWidget *widget,
                                     bool label) const {
    if (!widget)
        return false;
    const QString name = widget->objectName();
    const bool mdi = name.startsWith(QLatin1String("qt_mdi_"));
    const bool dock = name.startsWith(QLatin1String("qt_dockwidget_"));
    if (!mdi && !dock)
        return false;
    if (label)
        return true; // the mark is drawn with the panel
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const bool hovered = enabled && (option->state & State_MouseOver);
    const bool down = option->state & State_Sunken;
    const QPointF middle = QRectF(option->rect).center();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (mdi) {
        // The traffic lights: close, minimize and zoom, gray in a window that is not the active one.
        const auto *sub = qobject_cast<const QMdiSubWindow *>(widget->parentWidget());
        const bool active = sub && sub->mdiArea() && sub->mdiArea()->activeSubWindow() == sub;
        QColor light = name == QLatin1String("qt_mdi_close")      ? QColor(0xFF, 0x5F, 0x57)
                       : name == QLatin1String("qt_mdi_minimize") ? QColor(0xFE, 0xBC, 0x2E)
                                                                  : QColor(0x28, 0xC8, 0x40);
        if (!active && !hovered)
            light = c.dark ? QColor(0x4D, 0x4D, 0x4F) : QColor(0xD1, 0xD1, 0xD6);
        if (down)
            light = light.darker(120);
        const double size = 12;
        const QRectF disc(middle.x() - size / 2, middle.y() - size / 2, size, size);
        fillRounded(painter, disc, size / 2, light);
        strokeRounded(painter, disc.adjusted(0.25, 0.25, -0.25, -0.25), size / 2, QColor(0, 0, 0, 30), 0.5);
        if (hovered) {
            const QColor mark(0, 0, 0, 150);
            QPen pen(QBrush(mark), 1.2);
            pen.setCapStyle(Qt::RoundCap);
            painter->setPen(pen);
            if (name == QLatin1String("qt_mdi_close")) {
                drawCross(painter, middle, 2.5, mark, 1.2);
            } else if (name == QLatin1String("qt_mdi_minimize")) {
                painter->drawLine(middle + QPointF(-3, 0), middle + QPointF(3, 0));
            } else {
                painter->setPen(Qt::NoPen);
                painter->setBrush(mark);
                painter->drawPolygon(
                    QPolygonF({middle + QPointF(-3, -1), middle + QPointF(-3, 3), middle + QPointF(1, 3)}));
                painter->drawPolygon(
                    QPolygonF({middle + QPointF(3, 1), middle + QPointF(3, -3), middle + QPointF(-1, -3)}));
            }
        }
    } else {
        // A dock's buttons: a symbol, and a round fill under the pointer.
        const double size = std::min(option->rect.width(), option->rect.height()) - 4;
        const QRectF disc(middle.x() - size / 2, middle.y() - size / 2, size, size);
        if (hovered || down)
            fillRounded(painter, disc, size / 2, down ? c.fill : c.tertiaryFill);
        const QColor mark = faded(c.secondaryLabel, enabled);
        if (name == QLatin1String("qt_dockwidget_closebutton")) {
            drawCross(painter, middle, 3.5, mark, 1.5);
        } else {
            // Two overlapping windows: the dock comes out into a window of its own.
            strokeRounded(painter, QRectF(middle.x() - 4.5, middle.y() - 1.5, 6, 6), 1.5, mark, 1.3);
            strokeRounded(painter, QRectF(middle.x() - 1.5, middle.y() - 4.5, 6, 6), 1.5, mark, 1.3);
        }
    }
    painter->restore();
    return true;
}

void QGlassStyle::drawDial(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *dial = static_cast<const QStyleOptionSlider *>(option);
    const GlassColors c = colorsOf(option);
    const bool enabled = option->state & State_Enabled;
    const double pi = 3.14159265358979323846;
    const QRectF box(option->rect);
    const double size = std::min(box.width(), box.height());
    const QPointF center = box.center();
    const double track = 4;
    const double thumb = std::min(size / 4, 22.0);
    const double ring = size / 2 - thumb / 2 - inset() - (dial->tickMarks ? 5 : 0);
    if (ring <= 2)
        return;
    const qint64 range = static_cast<qint64>(dial->maximum) - dial->minimum;
    const double fraction =
        range > 0
            ? static_cast<double>(std::clamp(dial->sliderPosition, dial->minimum, dial->maximum) - dial->minimum) /
                  static_cast<double>(range)
            : 0;
    // The angles of QDial: 270 degrees from the bottom left to the bottom right, or the whole circle when it wraps.
    const double span = dial->dialWrapping ? 360.0 : 270.0;
    const double start = dial->dialWrapping ? 270.0 : 225.0;
    const auto point = [&](double degrees, double radius) {
        const double rad = degrees * pi / 180.0;
        return QPointF(center.x() + radius * std::cos(rad), center.y() - radius * std::sin(rad));
    };
    const QRectF circle(center.x() - ring, center.y() - ring, 2 * ring, 2 * ring);
    QPen pen(QBrush(c.fill), track);
    pen.setCapStyle(Qt::RoundCap);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawArc(circle, static_cast<int>(start * 16), static_cast<int>(-span * 16));
    if (fraction > 0) {
        pen.setColor(faded(c.accent, enabled));
        painter->setPen(pen);
        painter->drawArc(circle, static_cast<int>(start * 16), static_cast<int>(-span * fraction * 16));
    }
    if (dial->tickMarks) {
        QPen notch(QBrush(c.secondaryLabel), 1);
        notch.setCapStyle(Qt::RoundCap);
        painter->setPen(notch);
        const int notches = dial->dialWrapping ? 12 : 10;
        for (int i = 0; i <= notches; ++i) {
            if (dial->dialWrapping && i == notches)
                break;
            const double a = start - span * i / notches;
            const double rim = size / 2 - inset();
            painter->drawLine(point(a, rim), point(a, rim - (i % 5 == 0 ? 4 : 2)));
        }
    }
    // The thumb: a disc of glass on the ring, at the value.
    const bool held = option->state & State_Sunken;
    const double press = animated(widget, PressChannel, enabled && held ? 1.0 : 0.0, true);
    const double hover =
        animated(widget, HoverChannel, enabled && (option->state & State_MouseOver) ? 1.0 : 0.0, false);
    const QPointF at = point(start - span * fraction, ring);
    const QRectF disc(at.x() - thumb / 2, at.y() - thumb / 2, thumb, thumb);
    drawGlassShape(painter, disc, thumb / 2, press > 0.5 ? Glass::Lens : Glass::Regular, option, widget, hover, press);
    if (showsFocus(option, widget))
        drawFocusRing(painter, disc, thumb / 2, option);
}

bool QGlassStyle::drawTabLabel(QPainter *painter, const QTabBar *bar, const QStyleOptionTab &option) const {
    if (!isTabBarAtBottom(option.shape))
        return false;
    const GlassColors c = colorsOf(&option);
    const bool enabled = option.state & State_Enabled;
    const bool selected = option.state & State_Selected;
    const int index = option.tabIndex;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    // The bar: one capsule of glass under all the tabs, drawn with the first tab that the bar draws (the current tab
    // is drawn last).
    const int current = bar->currentIndex();
    int first = -1;
    for (int i = 0; i < bar->count() && first < 0; ++i)
        if (i != current && bar->isTabVisible(i))
            first = i;
    if (first < 0)
        first = current;
    const QPoint origin = bar->tabRect(index).topLeft();
    QRect all;
    for (int i = 0; i < bar->count(); ++i)
        if (bar->isTabVisible(i))
            all = all.united(bar->tabRect(i));
    const QRectF capsule = QRectF(all.translated(-origin)).adjusted(inset() + 2, 4, -inset() - 2, -4);
    QColor content = bar->property("_nt_glassContent").value<QColor>();
    if (index == first || !content.isValid()) {
        painter->save();
        painter->setClipping(false);
        content = drawGlassShape(painter, capsule, capsule.height() / 2, Glass::Regular, &option, bar);
        painter->restore();
        const_cast<QTabBar *>(bar)->setProperty("_nt_glassContent", // NOLINT(cppcoreguidelines-pro-type-const-cast)
                                                content);
    }
    const QRectF tab = QRectF(option.rect).intersected(capsule);
    if (selected) {
        // The selected tab: a lighter bubble inside the bar, and its symbol and label in the accent.
        const QRectF bubble = tab.adjusted(index == 0 ? 3 : 0, 3, -3, -3);
        fillRounded(painter, bubble, bubble.height() / 2, c.dark ? QColor(255, 255, 255, 36) : QColor(0, 0, 0, 16));
    } else if (enabled && (option.state & State_MouseOver)) {
        const QRectF bubble = tab.adjusted(3, 3, -3, -3);
        fillRounded(painter, bubble, bubble.height() / 2, c.dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 8));
    }
    const QColor ink = faded(selected ? c.accent : content, enabled);
    QFont small = bar->font();
    small.setPixelSize(10);
    small.setWeight(QFont::Medium);
    const QSize icon = option.iconSize.isValid() ? option.iconSize : QSize(22, 22);
    const QFontMetrics metrics(small);
    const double total = icon.height() + 2 + metrics.height();
    double y = tab.center().y() - total / 2;
    if (!option.icon.isNull()) {
        const QPixmap pixmap = option.icon.pixmap(icon, enabled ? QIcon::Normal : QIcon::Disabled);
        const QPixmap mark = tinted(pixmap, ink);
        painter->drawPixmap(QPointF(tab.center().x() - icon.width() / 2.0, y), mark);
        y += icon.height() + 2;
    } else {
        y = tab.center().y() - metrics.height() / 2.0;
    }
    painter->setFont(small);
    painter->setPen(ink);
    const QString text =
        metrics.elidedText(QtPrivate::withoutMnemonics(option.text), Qt::ElideRight, static_cast<int>(tab.width()) - 8);
    painter->drawText(QRectF(tab.left(), y, tab.width(), metrics.height()),
                      static_cast<int>(Qt::AlignCenter) | Qt::TextSingleLine, text);
    painter->restore();
    return true;
}

QColor QGlassStyle::toolButtonInk(const QWidget *button) const {
    const QString name = button->objectName();
    if (name.startsWith(QLatin1String("qt_mdi_")) || name.startsWith(QLatin1String("qt_dockwidget_")))
        return QColor(Qt::transparent);
    // A symbol, as SF Symbols are, and the text: in the color that the glass under them asks for.
    return button->property("_nt_glassContent").value<QColor>();
}
