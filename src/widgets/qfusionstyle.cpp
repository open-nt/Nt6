// MIT License - see LICENSE
#include "qfusionstyle_p.h"

#include "../gui/qpa/qplatformintegration_p.h"
#include <QtGui/qguiapplication.h>
#include <QtGui/qicon.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtGui/qstylehints.h>
#include <QtWidgets/qgroupbox.h>
#include <QtWidgets/qstyleoption.h>
#include <QtWidgets/qwidget.h>

#include <algorithm>
#include <cmath>

namespace QtPrivate {

// Draws `text` with the character after the first '&' underlined; `flags` are the alignment flags.
void drawMnemonicText(QPainter *p, const QRect &rect, int flags, const QString &text, bool underline) {
    QString plain;
    qsizetype mnemonic = -1;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == '&' && i + 1 < text.size()) {
            ++i;
            if (text.at(i) != '&' && mnemonic < 0)
                mnemonic = plain.size();
        }
        plain += text.at(i);
    }
    p->drawText(rect, flags | Qt::TextSingleLine, plain);
    if (mnemonic < 0 || !underline)
        return;
    const QFontMetrics fm(p->font());
    const int total = fm.horizontalAdvance(plain);
    int x = rect.left();
    if (flags & Qt::AlignRight)
        x = rect.right() + 1 - total;
    else if (flags & Qt::AlignHCenter)
        x = rect.left() + (rect.width() - total) / 2;
    const int before = fm.horizontalAdvance(plain.left(mnemonic));
    const int width = fm.horizontalAdvance(plain.at(mnemonic));
    const int baseline = rect.top() + (rect.height() - fm.height()) / 2 + fm.ascent();
    p->drawLine(x + before, baseline + 2, x + before + width - 1, baseline + 2);
}

} // namespace QtPrivate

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


using QtPrivate::drawMnemonicText;

QPalette::ColorGroup groupOf(const QStyleOption *option) {
    return (option->state & QStyle::State_Enabled) ? QPalette::Active : QPalette::Disabled;
}

// Whether a color is dark, as the window of a dark color scheme is.
bool isDark(const QColor &color) { return color.red() + color.green() + color.blue() < 3 * 128; }

// The color of the outlines of controls and frames: darker than the window, in a dark color scheme too.
QColor outlineOf(const QStyleOption *option) {
    return option->palette.color(groupOf(option), QPalette::Window).darker(140);
}

// The faint light line inside the outline of a raised control, tab or pane.
QColor sheenOf(const QStyleOption *option) {
    const bool dark = isDark(option->palette.color(groupOf(option), QPalette::Window));
    return QColor(255, 255, 255, dark ? 30 : 110);
}

// The two ends of the vertical shading of a raised control of color `button`: lifted off a dark window.
std::pair<QColor, QColor> shadesOf(const QStyleOption *option, const QColor &button) {
    if (!isDark(option->palette.color(groupOf(option), QPalette::Window)))
        return {button.lighter(107), button.darker(101)};
    // A button that is already much lighter than a dark window needs little lifting.
    const bool deep = button.red() + button.green() + button.blue() < 3 * 56;
    return deep ? std::pair<QColor, QColor>{button.lighter(145), button.lighter(121)}
                : std::pair<QColor, QColor>{button.lighter(108), button.darker(110)};
}

QBrush verticalShade(const QRect &r, const QColor &top, const QColor &bottom) {
    QLinearGradient gradient(r.left(), r.top(), r.left(), r.bottom() + 1);
    gradient.setColorAt(0, top);
    gradient.setColorAt(1, bottom);
    return QBrush(gradient);
}

// The color of the pages of a tab widget and of the current tab: a little lighter than the window.
QColor tabFrameColor(const QStyleOption *option) {
    const QColor window = option->palette.color(groupOf(option), QPalette::Window);
    return window.lighter(isDark(window) ? 130 : 103);
}

// The frame of a menu: darker than the outlines of the controls.
QColor menuFrameOf(const QStyleOption *option) {
    const QColor window = option->palette.color(groupOf(option), QPalette::Window);
    return isDark(window) ? window.lighter(185) : window.darker(160);
}

QColor mix(const QColor &a, const QColor &b, int percentOfA) {
    auto m = [percentOfA](int x, int y) { return (x * percentOfA + y * (100 - percentOfA)) / 100; };
    return QColor(m(a.red(), b.red()), m(a.green(), b.green()), m(a.blue(), b.blue()));
}

// A box with a one pixel border whose corners are cut, which looks rounded without antialiasing.
void drawBox(QPainter *p, const QRect &r, const QBrush &fill, const QColor &border, const QColor &behind) {
    p->fillRect(r.adjusted(1, 1, -1, -1), fill);
    p->setPen(border);
    p->drawLine(r.left() + 1, r.top(), r.right() - 1, r.top());
    p->drawLine(r.left() + 1, r.bottom(), r.right() - 1, r.bottom());
    p->drawLine(r.left(), r.top() + 1, r.left(), r.bottom() - 1);
    p->drawLine(r.right(), r.top() + 1, r.right(), r.bottom() - 1);
    p->setPen(mix(border, behind, 35));
    p->drawPoint(r.left(), r.top());
    p->drawPoint(r.right(), r.top());
    p->drawPoint(r.left(), r.bottom());
    p->drawPoint(r.right(), r.bottom());
}

// The length of each of the two arrow buttons of a scroll bar; 0 if it is too short to have them.
int scrollButtonLength(const QStyleOptionSlider *bar) {
    const bool horizontal = bar->orientation == Qt::Horizontal;
    const int extent = horizontal ? bar->rect.height() : bar->rect.width();
    const int length = horizontal ? bar->rect.width() : bar->rect.height();
    return length >= 5 * extent ? extent : 0;
}

// A triangle that is wide at the top (pointing down) or at the bottom (pointing up), 7 by 4 pixels around `center`.
void drawArrow(QPainter *p, const QPoint &center, bool down, const QColor &color) {
    p->setPen(color);
    for (int i = 0; i < 4; ++i) {
        const int half = down ? 3 - i : i;
        p->drawLine(center.x() - half, center.y() - 2 + i, center.x() + half, center.y() - 2 + i);
    }
}

// The rectangle of the title of a group box in `r`, the check box included.
QRect groupTitleRect(const QStyleOptionGroupBox *box) {
    const int indicator = box->checkable ? 14 + 4 : 0;
    const int width =
        std::min(indicator + box->fontMetrics.horizontalAdvance(box->text) + 6, std::max(0, box->rect.width()));
    int left = box->rect.left();
    if (box->textAlignment & Qt::AlignRight)
        left = box->rect.right() + 1 - width;
    else if (box->textAlignment & Qt::AlignHCenter)
        left = box->rect.left() + (box->rect.width() - width) / 2;
    // The check box is not cut off by a font smaller than it, as in Qt.
    const int height = box->checkable ? std::max(box->fontMetrics.height(), 14) : box->fontMetrics.height();
    return QRect(left, box->rect.top(), width, height);
}

} // namespace

QFusionStyle::~QFusionStyle() = default;

void QFusionStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                                 const QWidget *widget) const {
    (void)widget;
    const QPalette::ColorGroup group = groupOf(option);
    const QRect r = option->rect;
    painter->save();
    switch (element) {
    // Elements that the default style draws with others, or not at all.
    case PE_PanelButtonTool:
    case PE_PanelButtonBevel:
        if (!(option->state & State_AutoRaise) || (option->state & (State_Sunken | State_On | State_MouseOver)))
            proxy()->drawPrimitive(PE_PanelButtonCommand, option, painter, widget);
        break;
    case PE_IndicatorSpinUp:
    case PE_IndicatorSpinPlus:
        proxy()->drawPrimitive(PE_IndicatorArrowUp, option, painter, widget);
        break;
    case PE_IndicatorSpinDown:
    case PE_IndicatorSpinMinus:
        proxy()->drawPrimitive(PE_IndicatorArrowDown, option, painter, widget);
        break;
    case PE_IndicatorHeaderArrow: {
        const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
        proxy()->drawPrimitive(header && header->sortIndicator == QStyleOptionHeader::SortUp ? PE_IndicatorArrowUp
                                                                                             : PE_IndicatorArrowDown,
                               option, painter, widget);
        break;
    }
    case PE_IndicatorItemViewItemCheck:
    case PE_IndicatorMenuCheckMark:
        proxy()->drawPrimitive(PE_IndicatorCheckBox, option, painter, widget);
        break;
    case PE_IndicatorBranch:
        if (option->state & State_Children)
            proxy()->drawPrimitive(option->state & State_Open ? PE_IndicatorArrowDown : PE_IndicatorArrowRight, option,
                                   painter, widget);
        break;
    case PE_FrameMenu:
        proxy()->drawPrimitive(PE_PanelMenu, option, painter, widget);
        break;
    case PE_IndicatorToolBarHandle: {
        // As Qt's: two lines of six dots across the bar, each a dark pixel with a light edge below and to its right.
        const QRect handle = option->rect;
        const bool horizontal = option->state & State_Horizontal;
        const int across =
            horizontal ? handle.top() + (handle.height() - 1) / 2 - 8 : handle.left() + (handle.width() - 1) / 2 - 6;
        for (int line = 0; line < 2; ++line) {
            for (int dot = 0; dot < 6; ++dot) {
                const int along = (horizontal ? handle.left() : handle.top()) + 5 + 3 * line;
                const QPoint at = horizontal ? QPoint(along, across + 3 * dot) : QPoint(across + 3 * dot, along);
                const QColor light(255, 255, 255, 90);
                painter->fillRect(QRect(at, QSize(1, 1)), QColor(136, 136, 136, 130));
                painter->fillRect(QRect(at + QPoint(1, 0), QSize(1, 2)), light);
                painter->fillRect(QRect(at + QPoint(0, 1), QSize(1, 1)), light);
            }
        }
        break;
    }
    case PE_FrameStatusBarItem:
    case PE_FrameDockWidget:
    case PE_FrameWindow:
        proxy()->drawPrimitive(PE_Frame, option, painter, widget);
        break;
    case PE_PanelItemViewItem:
    case PE_PanelItemViewRow:
        if (option->state & State_Selected)
            painter->fillRect(r, option->palette.color(group, QPalette::Highlight));
        else if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
                 item && item->backgroundBrush.style() != Qt::NoBrush)
            painter->fillRect(r, item->backgroundBrush);
        break;
    case PE_PanelScrollAreaCorner:
        painter->fillRect(r, option->palette.color(group, QPalette::Window));
        break;
    case PE_IndicatorProgressChunk:
        painter->fillRect(r, option->palette.color(group, QPalette::Highlight));
        break;
    case PE_IndicatorTabClose: {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(option->palette.color(group, QPalette::WindowText), 1.5));
        const QRectF x = QRectF(r).adjusted(r.width() * 0.3, r.height() * 0.3, -r.width() * 0.3, -r.height() * 0.3);
        painter->drawLine(x.topLeft(), x.bottomRight());
        painter->drawLine(x.topRight(), x.bottomLeft());
        break;
    }
    default:
        break;
    case PE_PanelButtonCommand: {
        const auto *button =
            option->type == QStyleOption::SO_Button ? static_cast<const QStyleOptionButton *>(option) : nullptr;
        const bool down = option->state & (State_Sunken | State_On);
        const bool flat = button && (button->features & QStyleOptionButton::Flat);
        const QColor window = option->palette.color(group, QPalette::Window);
        QColor fill = option->palette.color(group, QPalette::Button);
        if (down)
            fill = fill.darker(112);
        else if ((option->state & State_MouseOver) && (option->state & State_Enabled))
            fill = fill.lighter(106);
        QColor border = outlineOf(option);
        if (option->state & State_HasFocus)
            border = option->palette.color(group, QPalette::Highlight);
        else if (button && (button->features & QStyleOptionButton::DefaultButton) && (option->state & State_Enabled))
            border = option->palette.color(group, QPalette::Highlight).darker(130);
        if (flat && !down && !(option->state & State_MouseOver)) {
            if (option->state & State_HasFocus) {
                painter->setPen(border);
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(r.adjusted(0, 0, -1, -1));
            }
        } else {
            const auto shades = shadesOf(option, fill);
            drawBox(painter, r, down ? QBrush(fill) : verticalShade(r, shades.first, shades.second), border, window);
            if (!down) {
                painter->setPen(sheenOf(option));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(r.adjusted(1, 1, -2, -2));
            }
        }
        break;
    }
    case PE_FrameFocusRect:
        painter->setPen(option->palette.color(group, QPalette::Highlight));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    case PE_IndicatorCheckBox: {
        const bool down = option->state & State_Sunken;
        QColor fill = option->palette.color(group, QPalette::Base);
        if (down)
            fill = fill.darker(110);
        QColor border = outlineOf(option);
        if (option->state & State_HasFocus)
            border = option->palette.color(group, QPalette::Highlight);
        drawBox(painter, r, fill, border, option->palette.color(group, QPalette::Window));
        if (option->state & State_On) {
            painter->setPen(QPen(QBrush(option->palette.color(group, QPalette::Text)), 2));
            painter->drawLine(r.left() + 3, r.top() + r.height() / 2, r.left() + 5, r.top() + r.height() / 2 + 2);
            painter->drawLine(r.left() + 5, r.top() + r.height() / 2 + 2, r.right() - 3, r.top() + 3);
        } else if (option->state & State_NoChange) {
            painter->fillRect(QRect(r.left() + 3, r.top() + r.height() / 2 - 1, r.width() - 6, 2),
                              option->palette.color(group, QPalette::Text));
        }
        break;
    }
    case PE_IndicatorRadioButton: {
        QColor fill = option->palette.color(group, QPalette::Base);
        if (option->state & State_Sunken)
            fill = fill.darker(110);
        QColor border = outlineOf(option);
        if (option->state & State_HasFocus)
            border = option->palette.color(group, QPalette::Highlight);
        painter->setPen(border);
        painter->setBrush(fill);
        painter->drawEllipse(r.adjusted(0, 0, -1, -1));
        if (option->state & State_On) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(option->palette.color(group, QPalette::Text));
            painter->drawEllipse(r.adjusted(4, 4, -4, -4));
        }
        break;
    }
    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowDown:
        drawArrow(painter, r.center(), element == PE_IndicatorArrowDown,
                  option->palette.color(group, QPalette::ButtonText));
        break;
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight: {
        // The same triangle turned: 4 pixels wide and 7 high.
        painter->setPen(option->palette.color(group, QPalette::ButtonText));
        const QPoint c = r.center();
        for (int i = 0; i < 4; ++i) {
            const int half = element == PE_IndicatorArrowLeft ? i : 3 - i;
            const int x = c.x() - 2 + i;
            painter->drawLine(x, c.y() - half, x, c.y() + half);
        }
        break;
    }
    case PE_PanelMenu:
        painter->fillRect(r, option->palette.color(group, QPalette::Base));
        painter->setPen(menuFrameOf(option));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    case PE_PanelStatusBar:
        painter->fillRect(r, option->palette.color(group, QPalette::Window));
        break;
    case PE_FrameGroupBox:
        painter->setPen(isDark(option->palette.color(group, QPalette::Window)) ? QColor(255, 255, 255, 12)
                                                                               : QColor(0, 0, 0, 20));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    case PE_PanelTipLabel:
        painter->fillRect(r, option->palette.color(group, QPalette::ToolTipBase));
        painter->setPen(option->palette.color(group, QPalette::ToolTipText).lighter(300));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    case PE_FrameTabWidget:
        painter->fillRect(r, tabFrameColor(option));
        painter->setBrush(Qt::NoBrush);
        painter->setPen(sheenOf(option));
        painter->drawRect(r.adjusted(1, 1, -2, -2));
        painter->setPen(outlineOf(option));
        painter->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    case PE_PanelLineEdit:
        painter->fillRect(r, option->palette.color(group, QPalette::Base));
        break;
    case PE_FrameLineEdit:
    case PE_Frame: {
        QColor border = outlineOf(option);
        if ((option->state & State_HasFocus) && element == PE_FrameLineEdit)
            border = option->palette.color(group, QPalette::Highlight);
        painter->setPen(border);
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(r.adjusted(0, 0, -1, -1));
        break;
    }
    }
    painter->restore();
}

void QFusionStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                               const QWidget *widget) const {
    const QPalette::ColorGroup group = groupOf(option);
    switch (element) {
    // Elements that the default style draws with others, or not at all.
    case CE_HeaderSection:
    case CE_HeaderEmptyArea:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option)) {
            // Below the last row there is nothing to head: the column of row numbers ends with the rows.
            if (element == CE_HeaderEmptyArea && header->orientation == Qt::Vertical) {
                painter->fillRect(header->rect, header->palette.color(group, QPalette::Base));
                break;
            }
            QStyleOptionHeader section = *header;
            section.text.clear();
            section.sortIndicator = QStyleOptionHeader::None;
            section.lastSection = element == CE_HeaderEmptyArea || header->lastSection;
            proxy()->drawControl(CE_Header, &section, painter, widget);
        }
        break;
    case CE_HeaderLabel:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option))
            proxy()->drawItemText(painter, header->rect, static_cast<int>(header->textAlignment), header->palette,
                                  header->state & State_Enabled, header->text, QPalette::ButtonText);
        break;
    case CE_ProgressBarGroove:
        proxy()->drawControl(CE_ProgressBar, option, painter, widget);
        break;
    case CE_TabBarTabShape:
        if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option)) {
            QStyleOptionTab shape = *tab;
            shape.text.clear();
            proxy()->drawControl(CE_TabBarTab, &shape, painter, widget);
        }
        break;
    case CE_TabBarTabLabel:
        if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option))
            proxy()->drawItemText(painter, tabTextRect(tab), Qt::AlignCenter, tab->palette,
                                  tab->state & State_Enabled, QtPrivate::withoutMnemonics(tab->text),
                                  QPalette::WindowText);
        break;
    case CE_ComboBoxLabel:
        if (const auto *combo = qstyleoption_cast<const QStyleOptionComboBox *>(option)) {
            const QRect field = proxy()->subControlRect(CC_ComboBox, combo, SC_ComboBoxEditField, widget);
            proxy()->drawItemText(painter, field, static_cast<int>(combo->textAlignment), combo->palette,
                                  combo->state & State_Enabled, combo->currentText, QPalette::ButtonText);
        }
        break;
    case CE_ToolButtonLabel:
        if (const auto *tool = qstyleoption_cast<const QStyleOptionToolButton *>(option))
            proxy()->drawItemText(painter, tool->rect, Qt::AlignCenter, tool->palette, tool->state & State_Enabled,
                                  tool->text, QPalette::ButtonText);
        break;
    case CE_FocusFrame:
        proxy()->drawPrimitive(PE_FrameFocusRect, option, painter, widget);
        break;
    case CE_ShapedFrame:
        proxy()->drawPrimitive(PE_Frame, option, painter, widget);
        break;
    case CE_RubberBand: {
        QColor fill = option->palette.color(group, QPalette::Highlight);
        painter->save();
        painter->setPen(fill);
        fill.setAlpha(60);
        painter->setBrush(fill);
        painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
        painter->restore();
        break;
    }
    case CE_DockWidgetTitle:
        // As Qt's: the title on the window's background, without a frame, cut short with an ellipsis.
        if (const auto *dock = qstyleoption_cast<const QStyleOptionDockWidget *>(option)) {
            const QRect text = dock->rect.adjusted(4, 0, -4, 0);
            proxy()->drawItemText(
                painter, text, Qt::AlignLeft | Qt::AlignVCenter, dock->palette, dock->state & State_Enabled,
                dock->fontMetrics.elidedText(dock->title, Qt::ElideRight, text.width()), QPalette::WindowText);
        }
        break;
    case CE_ToolBar:
        if (const auto *bar = qstyleoption_cast<const QStyleOptionToolBar *>(option)) {
            // As Qt draws it: a gradient across the bar from a little lighter than the window to the window, a dark
            // line with a light one inside it on the side of the window's content, and a light first row on a
            // horizontal bar. Every colour comes from the window's.
            const QRect r = bar->rect;
            const QColor window = bar->palette.color(group, QPalette::Window);
            const bool vertical = bar->toolBarArea == Qt::LeftToolBarArea || bar->toolBarArea == Qt::RightToolBarArea;
            QLinearGradient gradient(QPointF(r.topLeft()),
                                     vertical ? QPointF(r.right() - 2, r.top()) : QPointF(r.left(), r.bottom() - 2));
            gradient.setColorAt(0, window.lighter(104));
            gradient.setColorAt(1, window);
            painter->fillRect(r, gradient);
            const QColor dark(0, 0, 0, 60);
            const QColor light(255, 255, 255, 90);
            // Lines of a pen a pixel wide, on the pixel coordinates: on a screen of twice the density they lie half a
            // pixel earlier than the pixels, as in Qt.
            painter->save();
            const auto line = [painter](const QColor &color, QPoint from, QPoint to) {
                painter->setPen(color);
                painter->drawLine(from, to);
            };
            if (bar->toolBarArea == Qt::LeftToolBarArea) {
                line(dark, r.topRight(), r.bottomRight());
            } else if (bar->toolBarArea == Qt::RightToolBarArea) {
                line(dark, r.topLeft(), r.bottomLeft());
                line(light, r.topLeft() + QPoint(1, 0), r.bottomLeft() + QPoint(1, 0));
            } else {
                line(light, r.topLeft(), r.topRight());
                line(dark, r.bottomLeft() - QPoint(0, 1), r.bottomRight() - QPoint(0, 1));
                line(light, r.bottomLeft(), r.bottomRight());
            }
            painter->restore();
        }
        break;
    case CE_ItemViewItem:
        if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option)) {
            painter->save();
            painter->setClipRect(item->rect);
            proxy()->drawPrimitive(PE_PanelItemViewItem, option, painter, widget);
            if (item->features & QStyleOptionViewItem::HasCheckIndicator) {
                QStyleOptionButton check;
                check.rect = proxy()->subElementRect(SE_ItemViewItemCheckIndicator, option, widget);
                check.palette = item->palette;
                check.state = (item->state & ~QStyle::State(State_Selected | State_HasFocus)) |
                              (item->checkState == Qt::Unchecked ? State_Off : State_On);
                proxy()->drawPrimitive(PE_IndicatorItemViewItemCheck, &check, painter, widget);
            }
            if ((item->features & QStyleOptionViewItem::HasDecoration) && !item->decoration.isNull())
                painter->drawPixmap(proxy()->subElementRect(SE_ItemViewItemDecoration, option, widget),
                                    item->decoration);
            if (item->features & QStyleOptionViewItem::HasDisplay) {
                const QRect text = proxy()->subElementRect(SE_ItemViewItemText, option, widget);
                painter->setFont(item->font);
                painter->setPen(item->palette.color(group, item->state & State_Selected ? QPalette::HighlightedText
                                                                                        : QPalette::Text));
                painter->drawText(text, static_cast<int>(item->displayAlignment) | Qt::TextSingleLine,
                                  QFontMetrics(item->font).elidedText(item->text, item->textElideMode, text.width()));
            }
            if (item->state & State_HasFocus) {
                QStyleOptionFocusRect focus;
                focus.rect = item->rect;
                focus.palette = item->palette;
                focus.state = item->state;
                proxy()->drawPrimitive(PE_FrameFocusRect, &focus, painter, widget);
            }
            painter->restore();
        }
        break;
    default:
        break;
    case CE_PushButton: {
        proxy()->drawControl(CE_PushButtonBevel, option, painter, widget);
        QStyleOptionButton inner = *static_cast<const QStyleOptionButton *>(option);
        inner.rect = proxy()->subElementRect(SE_PushButtonContents, option, widget);
        proxy()->drawControl(CE_PushButtonLabel, &inner, painter, widget);
        break;
    }
    case CE_PushButtonBevel:
        proxy()->drawPrimitive(PE_PanelButtonCommand, option, painter, widget);
        break;
    case CE_PushButtonLabel: {
        const auto *button = static_cast<const QStyleOptionButton *>(option);
        painter->save();
        painter->setPen(option->palette.color(group, QPalette::ButtonText));
        QRect textRect = button->rect;
        if (option->state & State_Sunken)
            textRect.translate(0, 1);
        if (!button->icon.isNull()) {
            // The icon and the text are centered together, the icon first.
            const QSize iconSize = button->iconSize.isValid() ? button->iconSize : QSize(16, 16);
            const int textWidth =
                button->text.isEmpty()
                    ? 0
                    : painter->fontMetrics().horizontalAdvance(QtPrivate::withoutMnemonics(button->text));
            const int gap = button->text.isEmpty() ? 0 : 4;
            const int left = textRect.left() + (textRect.width() - iconSize.width() - gap - textWidth) / 2;
            const QRect iconRect(left, textRect.top() + (textRect.height() - iconSize.height()) / 2, iconSize.width(),
                                 iconSize.height());
            const QIcon::Mode mode = !(option->state & State_Enabled) ? QIcon::Disabled : QIcon::Normal;
            button->icon.paint(painter, iconRect, Qt::AlignCenter, mode,
                               (option->state & State_On) ? QIcon::On : QIcon::Off);
            textRect.setLeft(iconRect.right() + 1 + gap);
            drawMnemonicText(painter, textRect, Qt::AlignLeft | Qt::AlignVCenter, button->text,
                             proxy()->styleHint(SH_UnderlineShortcut, option, widget) != 0);
        } else {
            drawMnemonicText(painter, textRect, static_cast<int>(Qt::AlignCenter), button->text,
                             proxy()->styleHint(SH_UnderlineShortcut, option, widget) != 0);
        }
        painter->restore();
        break;
    }
    case CE_CheckBox: {
        QStyleOptionButton indicator = *static_cast<const QStyleOptionButton *>(option);
        indicator.rect = proxy()->subElementRect(SE_CheckBoxIndicator, option, widget);
        proxy()->drawPrimitive(PE_IndicatorCheckBox, &indicator, painter, widget);
        QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
        label.rect = proxy()->subElementRect(SE_CheckBoxContents, option, widget);
        proxy()->drawControl(CE_CheckBoxLabel, &label, painter, widget);
        break;
    }
    case CE_CheckBoxLabel: {
        const auto *button = static_cast<const QStyleOptionButton *>(option);
        painter->save();
        painter->setPen(option->palette.color(group, QPalette::WindowText));
        drawMnemonicText(painter, button->rect, Qt::AlignLeft | Qt::AlignVCenter, button->text,
                         proxy()->styleHint(SH_UnderlineShortcut, option, widget) != 0);
        painter->restore();
        if (option->state & State_HasFocus) {
            QStyleOption focus;
            focus.state = option->state;
            focus.palette = option->palette;
            const int w = option->fontMetrics.horizontalAdvance(QtPrivate::withoutMnemonics(button->text));
            focus.rect =
                QRect(button->rect.left() - 2, button->rect.center().y() - option->fontMetrics.height() / 2 - 1, w + 4,
                      option->fontMetrics.height() + 2);
            painter->save();
            painter->setPen(QColor(option->palette.color(group, QPalette::Highlight)));
            painter->drawLine(focus.rect.left(), focus.rect.bottom(), focus.rect.right(), focus.rect.bottom());
            painter->restore();
        }
        break;
    }
    case CE_RadioButton: {
        QStyleOptionButton indicator = *static_cast<const QStyleOptionButton *>(option);
        indicator.rect = proxy()->subElementRect(SE_RadioButtonIndicator, option, widget);
        proxy()->drawPrimitive(PE_IndicatorRadioButton, &indicator, painter, widget);
        QStyleOptionButton label = *static_cast<const QStyleOptionButton *>(option);
        label.rect = proxy()->subElementRect(SE_RadioButtonContents, option, widget);
        proxy()->drawControl(CE_RadioButtonLabel, &label, painter, widget);
        break;
    }
    case CE_RadioButtonLabel:
        proxy()->drawControl(CE_CheckBoxLabel, option, painter, widget);
        break;
    case CE_Slider: {
        const auto *slider = static_cast<const QStyleOptionSlider *>(option);
        const QRect groove = proxy()->subElementRect(SE_SliderGroove, option, widget);
        const QRect handle = proxy()->subElementRect(SE_SliderHandle, option, widget);
        const bool horizontal = slider->orientation == Qt::Horizontal;
        const QColor window = option->palette.color(group, QPalette::Window);
        const QColor highlight = option->palette.color(group, QPalette::Highlight);
        painter->save();
        drawBox(painter, groove, option->palette.color(group, QPalette::Base).darker(106), outlineOf(option), window);
        // The part from the end where the slider starts to the handle has the highlight color.
        QRect filled = groove.adjusted(1, 1, -1, -1);
        if (horizontal && !slider->upsideDown)
            filled.setRight(handle.center().x());
        else if (horizontal)
            filled.setLeft(handle.center().x());
        else if (!slider->upsideDown)
            filled.setTop(handle.center().y());
        else
            filled.setBottom(handle.center().y());
        if (slider->tickPosition != 0 && slider->maximum > slider->minimum) {
            // Tick marks at every tick interval, or page step, along the groove, at the sides that have them.
            const int interval = slider->tickInterval > 0 ? slider->tickInterval
                                 : slider->pageStep > 0   ? slider->pageStep
                                                          : std::max(1, (slider->maximum - slider->minimum) / 10);
            const int length = proxy()->pixelMetric(PM_SliderLength, option, widget);
            const int span = (horizontal ? option->rect.width() : option->rect.height()) - length;
            painter->setPen(outlineOf(option));
            for (qint64 v = slider->minimum; v <= slider->maximum; v += interval) {
                qint64 at = v - slider->minimum;
                if (slider->upsideDown)
                    at = slider->maximum - slider->minimum - at;
                const int offset = length / 2 + static_cast<int>(at * span / (slider->maximum - slider->minimum));
                if (horizontal) {
                    const int x = option->rect.left() + offset;
                    if (slider->tickPosition & 1)
                        painter->drawLine(x, option->rect.top(), x, option->rect.top() + 3);
                    if (slider->tickPosition & 2)
                        painter->drawLine(x, option->rect.bottom() - 3, x, option->rect.bottom());
                } else {
                    const int y = option->rect.bottom() - offset;
                    if (slider->tickPosition & 1)
                        painter->drawLine(option->rect.left(), y, option->rect.left() + 3, y);
                    if (slider->tickPosition & 2)
                        painter->drawLine(option->rect.right() - 3, y, option->rect.right(), y);
                }
            }
        }
        if (option->state & State_Enabled)
            painter->fillRect(filled, highlight);
        QColor fill = option->palette.color(group, QPalette::Button);
        if (option->state & State_Sunken)
            fill = fill.darker(112);
        else if (option->state & State_MouseOver)
            fill = fill.lighter(106);
        drawBox(painter, handle, fill, (option->state & State_HasFocus) ? highlight : outlineOf(option), window);
        if (!(option->state & State_Sunken)) {
            painter->setPen(option->palette.color(group, QPalette::Light));
            painter->drawLine(handle.left() + 2, handle.top() + 1, handle.right() - 2, handle.top() + 1);
        }
        painter->restore();
        break;
    }
    case CE_ProgressBar: {
        const auto *bar = static_cast<const QStyleOptionProgressBar *>(option);
        const QRect r = option->rect;
        const QColor window = option->palette.color(group, QPalette::Window);
        painter->save();
        drawBox(painter, r, option->palette.color(group, QPalette::Base), outlineOf(option), window);
        const QRect inner = proxy()->subElementRect(SE_ProgressBarContents, option, widget);
        const qint64 span = static_cast<qint64>(bar->maximum) - bar->minimum;
        // A bar without State_Horizontal that is taller than wide is vertical, and fills from the bottom.
        const bool vertical = !(option->state & State_Horizontal) && r.height() > r.width();
        QRect filled;
        if (span > 0 && bar->progress > bar->minimum) {
            const qint64 done = std::min<qint64>(bar->progress, bar->maximum) - bar->minimum;
            if (vertical) {
                const int h = static_cast<int>(inner.height() * done / span);
                filled = bar->invertedAppearance ? QRect(inner.left(), inner.top(), inner.width(), h)
                                                 : QRect(inner.left(), inner.bottom() + 1 - h, inner.width(), h);
            } else {
                const int w = static_cast<int>(inner.width() * done / span);
                filled = bar->invertedAppearance ? QRect(inner.right() + 1 - w, inner.top(), w, inner.height())
                                                 : QRect(inner.left(), inner.top(), w, inner.height());
            }
            painter->fillRect(filled, option->palette.color(group, QPalette::Highlight));
        }
        if (bar->textVisible && !bar->text.isEmpty()) {
            painter->setClipRect(inner);
            painter->setPen(option->palette.color(group, QPalette::Text));
            painter->drawText(inner, static_cast<int>(Qt::AlignCenter) | Qt::TextSingleLine, bar->text);
            if (!filled.isEmpty()) {
                painter->setClipRect(filled);
                painter->setPen(option->palette.color(group, QPalette::HighlightedText));
                painter->drawText(inner, static_cast<int>(Qt::AlignCenter) | Qt::TextSingleLine, bar->text);
            }
        }
        painter->restore();
        break;
    }
    case CE_Splitter: {
        painter->save();
        // Six small dots in the middle of the handle, along it, over whatever the splitter is on.
        const bool horizontal = option->state & State_Horizontal;
        const bool dark = isDark(option->palette.color(group, QPalette::Window));
        const QColor dot = dark ? QColor(255, 255, 255, 90) : QColor(0, 0, 0, 45);
        const QPoint c = option->rect.center();
        for (int i = 0; i < 6; ++i) {
            const int along = i * 3 - 8;
            const QRect d = horizontal ? QRect(c.x() - 1, c.y() + along, 2, 2) : QRect(c.x() + along, c.y() - 1, 2, 2);
            painter->fillRect(d, dot);
        }
        painter->restore();
        break;
    }
    case CE_MenuItem: {
        const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
        const QRect r = item->rect;
        const bool enabled = item->state & State_Enabled;
        const bool selected = enabled && (item->state & State_Selected);
        const QColor base = item->palette.color(group, QPalette::Base);
        painter->save();
        painter->setFont(item->font);
        if (item->menuItemType == QStyleOptionMenuItem::Separator) {
            painter->setPen(mix(menuFrameOf(item), base, 57));
            painter->drawLine(r.left() + 5, r.top(), r.right() - 5, r.top());
            painter->restore();
            break;
        }
        if (selected)
            painter->fillRect(r, item->palette.color(group, QPalette::Highlight));
        const QColor text = item->palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
        if (!item->icon.isNull() && (item->checkType == QStyleOptionMenuItem::NotCheckable || !item->checked)) {
            const QIcon::Mode mode = !enabled ? QIcon::Disabled : selected ? QIcon::Selected : QIcon::Normal;
            item->icon.paint(painter, QRect(r.left() + 6, r.top() + (r.height() - 16) / 2, 16, 16), Qt::AlignCenter,
                             mode);
        } else if (item->checkType != QStyleOptionMenuItem::NotCheckable) {
            QStyleOption box;
            box.state = (item->state & State_Enabled) | (item->checked ? State_On : State_Off);
            box.palette = item->palette;
            box.rect = QRect(r.left() + 8, r.top() + (r.height() - 14) / 2, 14, 14);
            proxy()->drawPrimitive(PE_IndicatorCheckBox, &box, painter, widget);
        }
        painter->setPen(text);
        const qsizetype tab = item->text.indexOf('\t');
        const QString label = tab < 0 ? item->text : item->text.left(tab);
        drawMnemonicText(painter, QRect(r.left() + 28, r.top(), r.width() - 28, r.height()),
                         Qt::AlignLeft | Qt::AlignVCenter, label);
        if (tab >= 0)
            painter->drawText(QRect(r.left(), r.top(), r.width() - 15, r.height()),
                              Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, item->text.mid(tab + 1));
        if (item->menuItemType == QStyleOptionMenuItem::SubMenu) {
            painter->setPen(mix(text, selected ? item->palette.color(group, QPalette::Highlight) : base, 63));
            const int cy = r.top() + r.height() / 2;
            for (int i = 0; i < 4; ++i)
                painter->drawLine(r.right() - 9 + i, cy - (3 - i), r.right() - 9 + i, cy + (3 - i));
        }
        painter->restore();
        break;
    }
    case CE_MenuBarEmptyArea: {
        const QColor window = option->palette.color(group, QPalette::Window);
        painter->fillRect(option->rect, window);
        painter->setPen(isDark(window) ? window.lighter(112) : window.darker(112));
        painter->drawLine(option->rect.left(), option->rect.bottom(), option->rect.right(), option->rect.bottom());
        break;
    }
    case CE_MenuBarItem: {
        const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
        const bool selected = (item->state & State_Enabled) && (item->state & State_Selected);
        painter->save();
        painter->setFont(item->font);
        if (selected) {
            const QColor highlight = item->palette.color(group, QPalette::Highlight);
            painter->setPen(highlight.darker(125));
            painter->setBrush(highlight);
            painter->drawRect(item->rect.adjusted(0, 0, -1, -1));
        }
        painter->setPen(item->palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text));
        drawMnemonicText(painter, item->rect, Qt::AlignCenter, item->text);
        painter->restore();
        break;
    }
    case CE_Dial: {
        const auto *dial = static_cast<const QStyleOptionSlider *>(option);
        const QRect box = option->rect;
        const int size = std::min(box.width(), box.height());
        const QPoint center = box.center();
        const QColor window = option->palette.color(group, QPalette::Window);
        const QColor highlight = option->palette.color(group, QPalette::Highlight);
        painter->save();
        const qreal pi = 3.14159265358979323846;
        const qint64 range = static_cast<qint64>(dial->maximum) - dial->minimum;
        const qreal fraction =
            range > 0
                ? static_cast<qreal>(std::clamp(dial->sliderPosition, dial->minimum, dial->maximum) - dial->minimum) /
                      static_cast<qreal>(range)
                : 0;
        // A dial that does not wrap spans 270 degrees from the bottom left to the bottom right, one that wraps the full circle
        // from the bottom.
        const qreal span = dial->dialWrapping ? 360.0 : 270.0, start = dial->dialWrapping ? 270.0 : 225.0;
        auto point = [&](qreal degrees, qreal radius) {
            const qreal rad = degrees * pi / 180.0;
            return QPoint(center.x() + static_cast<int>(std::lround(radius * std::cos(rad))),
                          center.y() - static_cast<int>(std::lround(radius * std::sin(rad))));
        };
        const int outer = std::max(2, size / 2 - 3 - (dial->tickMarks ? 4 : 0));
        if (dial->tickMarks) {
            painter->setPen(mix(outlineOf(option), window, 80));
            const int notches = dial->dialWrapping ? 12 : 10;
            for (int i = 0; i <= notches; ++i) {
                if (dial->dialWrapping && i == notches)
                    break;
                const qreal a = start - span * i / notches;
                const int rim = size / 2 - 1;
                painter->drawLine(point(a, rim), point(a, rim - (i % 5 == 0 ? 4 : 2)));
            }
        }
        painter->setPen(outlineOf(option));
        painter->setBrush(option->palette.color(group, QPalette::Button));
        painter->drawEllipse(QRect(center.x() - outer, center.y() - outer, 2 * outer + 1, 2 * outer + 1));
        // The handle: a dot on the face, in the highlight color if the dial is enabled and has the focus
        const qreal angle = start - span * fraction;
        const int hr = std::max(2, outer / 6);
        const QPoint h = point(angle, outer * 0.72);
        painter->setPen((option->state & State_HasFocus) ? highlight : outlineOf(option));
        painter->setBrush(
            (option->state & State_Sunken)
                ? highlight.darker(115)
                : (option->state & State_Enabled ? highlight : option->palette.color(group, QPalette::Mid)));
        painter->drawEllipse(QRect(h.x() - hr, h.y() - hr, 2 * hr + 1, 2 * hr + 1));
        painter->restore();
        break;
    }
    case CE_ScrollBar: {
        const auto *bar = static_cast<const QStyleOptionSlider *>(option);
        const QRect r = option->rect;
        const bool horizontal = bar->orientation == Qt::Horizontal;
        const QColor window = option->palette.color(group, QPalette::Window);
        painter->save();
        painter->fillRect(r, isDark(window) ? window.lighter(112) : window.darker(104));
        painter->setPen(outlineOf(option));
        // The line between the bar and the contents it scrolls
        if (horizontal)
            painter->drawLine(r.left(), r.top(), r.right(), r.top());
        else
            painter->drawLine(r.left(), r.top(), r.left(), r.bottom());
        if (bar->maximum > bar->minimum) {
            const QRect handle = proxy()->subElementRect(SE_ScrollBarSlider, option, widget);
            QColor fill = option->palette.color(group, QPalette::Button);
            if (option->state & State_Sunken)
                fill = fill.darker(112);
            else if (option->state & State_MouseOver)
                fill = fill.lighter(106);
            const auto shades = shadesOf(option, fill);
            QLinearGradient across(handle.topLeft(), horizontal ? handle.bottomLeft() : handle.topRight());
            across.setColorAt(0, shades.first);
            across.setColorAt(1, shades.second);
            drawBox(painter, handle, QBrush(across), outlineOf(option), window);
            if (!(option->state & State_Sunken)) {
                painter->setPen(sheenOf(option));
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(handle.adjusted(1, 1, -2, -2));
            }
        }
        for (const SubControl end : {SC_ScrollBarSubLine, SC_ScrollBarAddLine}) {
            const QRect button = proxy()->subControlRect(CC_ScrollBar, bar, end, widget);
            if (button.isEmpty())
                continue;
            const auto shades = shadesOf(option, option->palette.color(group, QPalette::Button));
            drawBox(painter, button, verticalShade(button, shades.first, shades.second), outlineOf(option), window);
            QStyleOption arrow = *option;
            arrow.rect = button;
            if (bar->maximum <= bar->minimum)
                arrow.state &= ~State(State_Enabled);
            const bool back = end == SC_ScrollBarSubLine;
            proxy()->drawPrimitive(horizontal ? (back ? PE_IndicatorArrowLeft : PE_IndicatorArrowRight)
                                              : (back ? PE_IndicatorArrowUp : PE_IndicatorArrowDown),
                                   &arrow, painter, widget);
        }
        painter->restore();
        break;
    }
    case CE_Header: {
        const auto *header = static_cast<const QStyleOptionHeader *>(option);
        const QRect r = option->rect;
        const bool horizontal = header->orientation == Qt::Horizontal;
        painter->save();
        QColor fill = option->palette.color(group, QPalette::Button);
        if (option->state & State_Sunken)
            fill = fill.darker(108);
        else if (option->state & State_MouseOver)
            fill = fill.lighter(104);
        const bool dark = isDark(option->palette.color(group, QPalette::Window));
        painter->fillRect(r, verticalShade(r, fill.lighter(dark ? 130 : 105), fill.lighter(dark ? 117 : 97)));
        painter->setPen(sheenOf(option));
        painter->drawLine(r.left(), r.top(), r.right() - 1, r.top());
        painter->setPen(outlineOf(option));
        if (horizontal) {
            painter->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
            if (!header->lastSection)
                painter->drawLine(r.right(), r.top(), r.right(), r.bottom());
        } else {
            painter->drawLine(r.right(), r.top(), r.right(), r.bottom());
            if (!header->lastSection)
                painter->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
        }
        const int margin = proxy()->pixelMetric(PM_HeaderMargin, option, widget);
        QRect text = r.adjusted(margin, 0, -margin, -1);
        if (header->sortIndicator != QStyleOptionHeader::None && horizontal) {
            // The arrow of the sort order, at the right end of the section; the text stops before it.
            const QPoint center(r.right() - margin - 4, r.center().y());
            drawArrow(painter, center, header->sortIndicator == QStyleOptionHeader::SortDown,
                      option->palette.color(group, QPalette::ButtonText));
            text.setRight(center.x() - 8);
        }
        if (!header->icon.isNull()) {
            // The icon in the small icon size, aligned in the section as it asks; the text follows it.
            const int size = proxy()->pixelMetric(PM_SmallIconSize, option, widget);
            const QRect icon =
                alignedRect(option->direction, header->iconAlignment | Qt::AlignVCenter, QSize(size, size), text);
            const QIcon::Mode mode = option->state & State_Enabled ? QIcon::Normal : QIcon::Disabled;
            header->icon.paint(painter, icon, Qt::AlignCenter, mode);
            if (header->iconAlignment & Qt::AlignRight)
                text.setRight(icon.left() - margin);
            else
                text.setLeft(icon.right() + 1 + margin);
        }
        painter->setPen(option->palette.color(group, QPalette::ButtonText));
        painter->drawText(text, int(header->textAlignment) | Qt::AlignVCenter | Qt::TextSingleLine,
                          header->fontMetrics.elidedText(header->text, Qt::ElideRight, text.width()));
        painter->restore();
        break;
    }
    case CE_TabBarTab: {
        const auto *tab = static_cast<const QStyleOptionTab *>(option);
        const bool selected = option->state & State_Selected;
        const QColor window = option->palette.color(group, QPalette::Window);
        const bool dark = isDark(window);
        QRect r = option->rect;
        painter->save();
        const QColor border = outlineOf(option);
        if (selected) {
            // Open at the bottom, where it runs into the page.
            const QColor page = tabFrameColor(option);
            const QRect inside = r.adjusted(1, 1, -1, 0);
            painter->fillRect(inside, verticalShade(inside, dark ? page.lighter(105) : page, page));
        } else {
            r.setTop(r.top() + 2);
            const bool hover = (option->state & State_MouseOver) && (option->state & State_Enabled);
            QColor top = dark ? window.lighter(119) : window.darker(102);
            QColor bottom = dark ? window.lighter(115) : window.darker(106);
            if (hover) {
                top = top.lighter(106);
                bottom = bottom.lighter(106);
            }
            const QRect inside = r.adjusted(1, 1, -1, -1);
            painter->fillRect(inside, verticalShade(inside, top, bottom));
            painter->setPen(border);
            painter->drawLine(r.left() + 1, r.bottom(), r.right() - 1, r.bottom());
        }
        const int foot = selected ? r.bottom() : r.bottom() - 1;
        painter->setPen(sheenOf(option));
        painter->drawLine(r.left() + 1, r.top() + 1, r.right() - 1, r.top() + 1);
        painter->drawLine(r.left() + 1, r.top() + 2, r.left() + 1, foot);
        painter->setPen(border);
        painter->drawLine(r.left() + 1, r.top(), r.right() - 1, r.top());
        painter->drawLine(r.left(), r.top() + 1, r.left(), foot);
        painter->drawLine(r.right(), r.top() + 1, r.right(), foot);
        painter->setPen(mix(border, window, 35));
        painter->drawPoint(r.left(), r.top());
        painter->drawPoint(r.right(), r.top());
        // Only for someone who is using the keyboard: a click needs no mark.
        if (selected && (option->state & State_HasFocus) && (option->state & State_KeyboardFocusChange))
            painter->fillRect(r.left() + 2, r.bottom() - 2, r.width() - 4, 1,
                              option->palette.color(group, QPalette::Highlight));
        painter->setPen(option->palette.color(group, QPalette::WindowText));
        drawMnemonicText(painter, r, Qt::AlignCenter, tab->text, false);
        painter->restore();
        break;
    }
    case CE_ComboBox: {
        const auto *combo = static_cast<const QStyleOptionComboBox *>(option);
        QStyleOption bevel = *option;
        if (option->state & State_On)
            bevel.state |= State_Sunken;
        proxy()->drawPrimitive(PE_PanelButtonCommand, &bevel, painter, widget);
        const QRect arrow = proxy()->subElementRect(SE_ComboBoxArrow, option, widget);
        QStyleOption arrowOption = *option;
        arrowOption.rect = arrow;
        proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrowOption, painter, widget);
        painter->save();
        painter->setClipRect(option->rect.adjusted(1, 1, -arrow.width(), -1));
        painter->setPen(option->palette.color(group, QPalette::ButtonText));
        int left = 8;
        if (!combo->currentIcon.isNull()) {
            const QSize size = combo->iconSize.isValid() ? combo->iconSize : QSize(16, 16);
            combo->currentIcon.paint(
                painter, QRect(option->rect.left() + left, option->rect.top(), size.width(), option->rect.height()),
                Qt::AlignCenter, (option->state & State_Enabled) ? QIcon::Normal : QIcon::Disabled);
            left += size.width() + 4;
        }
        painter->drawText(option->rect.adjusted(left, 0, -arrow.width(), 0),
                          Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, combo->currentText);
        painter->restore();
        break;
    }
    case CE_SpinBox: {
        const auto *spin = static_cast<const QStyleOptionSpinBox *>(option);
        QStyleOption frame = *option;
        proxy()->drawPrimitive(PE_PanelLineEdit, &frame, painter, widget);
        proxy()->drawPrimitive(PE_FrameLineEdit, &frame, painter, widget);
        const QColor window = option->palette.color(group, QPalette::Window);
        const struct {
            QRect rect;
            bool up;
            bool enabled;
            bool pressed;
        } buttons[] = {
            {proxy()->subElementRect(SE_SpinBoxUp, option, widget), true, spin->upEnabled, spin->upPressed},
            {proxy()->subElementRect(SE_SpinBoxDown, option, widget), false, spin->downEnabled, spin->downPressed}};
        if (spin->buttonSymbols == 2) // QAbstractSpinBox::NoButtons
            break;
        for (const auto &b : buttons) {
            QColor fill = option->palette.color(group, QPalette::Button);
            if (b.pressed)
                fill = fill.darker(112);
            painter->fillRect(b.rect, fill);
            painter->setPen(mix(outlineOf(option), window, 60));
            painter->drawLine(b.rect.left(), b.rect.top(), b.rect.left(), b.rect.bottom());
            QStyleOption arrow = *option;
            arrow.rect = b.rect;
            if (!b.enabled)
                arrow.state &= ~State(State_Enabled);
            if (spin->buttonSymbols == 1) { // QAbstractSpinBox::PlusMinus: the signs, drawn as lines
                const QPoint c = b.rect.center();
                const int half = std::max(2, std::min(b.rect.width(), b.rect.height()) / 4);
                painter->setPen(QPen(option->palette.color(b.enabled ? group : QPalette::Disabled, QPalette::ButtonText), 1.5));
                painter->drawLine(c.x() - half, c.y(), c.x() + half, c.y());
                if (b.up)
                    painter->drawLine(c.x(), c.y() - half, c.x(), c.y() + half);
            } else {
                proxy()->drawPrimitive(b.up ? PE_IndicatorArrowUp : PE_IndicatorArrowDown, &arrow, painter, widget);
            }
        }
        painter->setPen(mix(outlineOf(option), window, 60));
        painter->drawLine(buttons[1].rect.left(), buttons[1].rect.top(), buttons[1].rect.right(),
                          buttons[1].rect.top());
        break;
    }
    case CE_GroupBox: {
        const auto *box = static_cast<const QStyleOptionGroupBox *>(option);
        const QRect title = proxy()->subElementRect(SE_GroupBoxTitle, option, widget);
        QStyleOption frame = *option;
        frame.rect = QRect(option->rect.left(), title.bottom() + 3, option->rect.width(),
                           option->rect.bottom() - title.bottom() - 2);
        if (box->features & QStyleOptionFrame::Flat) {
            // A flat group box has a line under its title, and no frame.
            painter->save();
            painter->setPen(outlineOf(option));
            painter->drawLine(frame.rect.left(), frame.rect.top(), frame.rect.right(), frame.rect.top());
            painter->restore();
        } else {
            proxy()->drawPrimitive(PE_FrameGroupBox, &frame, painter, widget);
        }
        painter->save();
        QRect text = title;
        if (box->checkable) {
            QStyleOptionButton indicator;
            indicator.state = option->state;
            indicator.palette = option->palette;
            indicator.rect = proxy()->subElementRect(SE_GroupBoxIndicator, option, widget);
            proxy()->drawPrimitive(PE_IndicatorCheckBox, &indicator, painter, widget);
            text.setLeft(title.left() + 14 + 4);
        }
        painter->setPen(option->palette.color(group, QPalette::WindowText));
        painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, box->text);
        painter->restore();
        break;
    }
    }
}

QRect QFusionStyle::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const {
    const QRect r = option->rect;
    switch (element) {
    // Parts that the default style finds from others.
    case SE_PushButtonFocusRect:
        return proxy()->subElementRect(SE_PushButtonContents, option, widget);
    case SE_CheckBoxFocusRect:
        return proxy()->subElementRect(SE_CheckBoxContents, option, widget);
    case SE_RadioButtonFocusRect:
        return proxy()->subElementRect(SE_RadioButtonContents, option, widget);
    case SE_ProgressBarGroove:
    case SE_ProgressBarLabel:
        return proxy()->subElementRect(SE_ProgressBarContents, option, widget);
    case SE_ComboBoxFocusRect:
    case SE_SliderFocusRect:
        return r.adjusted(2, 2, -2, -2);
    case SE_FrameContents:
    case SE_ShapedFrameContents: {
        const int frame = proxy()->pixelMetric(PM_DefaultFrameWidth, option, widget);
        return r.adjusted(frame, frame, -frame, -frame);
    }
    case SE_ItemViewItemCheckIndicator:
    case SE_ItemViewItemDecoration:
    case SE_ItemViewItemText:
    case SE_ItemViewItemFocusRect: {
        // A check box on the left, then the decoration, then the text, as QStyledItemDelegate places them.
        const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        if (!item || element == SE_ItemViewItemFocusRect)
            return r;
        int x = r.left() + 3;
        QRect check, decoration;
        if (item->features & QStyleOptionViewItem::HasCheckIndicator) {
            const int size = proxy()->pixelMetric(PM_IndicatorWidth, option, widget);
            check = QRect(x, r.top() + (r.height() - size) / 2, size, size);
            x += size + 4;
        }
        if (item->features & QStyleOptionViewItem::HasDecoration) {
            const QSize size = item->decorationSize.isValid() && !item->decorationSize.isEmpty()
                                   ? item->decorationSize
                                   : (item->decoration.isNull() ? QSize(16, 16) : item->decoration.size());
            decoration = QRect(QPoint(x, r.top() + (r.height() - size.height()) / 2), size);
            x += size.width() + 4;
        }
        if (element == SE_ItemViewItemCheckIndicator)
            return check;
        if (element == SE_ItemViewItemDecoration)
            return decoration;
        return QRect(x, r.top(), std::max(0, r.right() - 3 - x + 1), r.height());
    }
    case SE_CheckBoxClickRect:
    case SE_RadioButtonClickRect:
    case SE_PushButtonBevel:
    case SE_CheckBoxLayoutItem:
    case SE_ComboBoxLayoutItem:
    case SE_DateTimeEditLayoutItem:
    case SE_LabelLayoutItem:
    case SE_ProgressBarLayoutItem:
    case SE_PushButtonLayoutItem:
    case SE_RadioButtonLayoutItem:
    case SE_SliderLayoutItem:
    case SE_SpinBoxLayoutItem:
    case SE_ToolButtonLayoutItem:
    case SE_FrameLayoutItem:
    case SE_GroupBoxLayoutItem:
    case SE_TabWidgetLayoutItem:
    case SE_HeaderLabel:
    case SE_TabWidgetTabPane:
    case SE_TabBarTabText:
        return r;
    default:
        break;
    case SE_CheckBoxIndicator: {
        const int size = proxy()->pixelMetric(PM_IndicatorWidth, option, widget);
        return QRect(r.left(), r.top() + (r.height() - size) / 2, size, size);
    }
    case SE_CheckBoxContents: {
        const int offset = proxy()->pixelMetric(PM_IndicatorWidth, option, widget) +
                           proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
        return QRect(r.left() + offset, r.top(), std::max(0, r.width() - offset), r.height());
    }
    case SE_PushButtonContents: {
        const int m = proxy()->pixelMetric(PM_ButtonMargin, option, widget);
        return r.adjusted(m, m / 2, -m, -m / 2);
    }
    case SE_RadioButtonIndicator: {
        const int size = proxy()->pixelMetric(PM_ExclusiveIndicatorWidth, option, widget);
        return QRect(r.left(), r.top() + (r.height() - size) / 2, size, size);
    }
    case SE_RadioButtonContents: {
        const int offset = proxy()->pixelMetric(PM_ExclusiveIndicatorWidth, option, widget) +
                           proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
        return QRect(r.left() + offset, r.top(), std::max(0, r.width() - offset), r.height());
    }
    case SE_LineEditContents: {
        const int frame = option->type == QStyleOption::SO_Frame
                              ? static_cast<const QStyleOptionFrame *>(option)->lineWidth
                              : proxy()->pixelMetric(PM_DefaultFrameWidth, option, widget);
        return r.adjusted(frame + 3, frame + 2, -(frame + 3), -(frame + 2));
    }
    case SE_SliderGroove: {
        const auto *slider = static_cast<const QStyleOptionSlider *>(option);
        const int thickness = 5;
        if (slider->orientation == Qt::Horizontal)
            return QRect(r.left(), r.center().y() - thickness / 2, r.width(), thickness);
        return QRect(r.center().x() - thickness / 2, r.top(), thickness, r.height());
    }
    case SE_SliderHandle: {
        const auto *slider = static_cast<const QStyleOptionSlider *>(option);
        const int length = proxy()->pixelMetric(PM_SliderLength, option, widget);
        const int thickness = proxy()->pixelMetric(PM_SliderThickness, option, widget);
        const qint64 range = static_cast<qint64>(slider->maximum) - slider->minimum;
        qint64 done = std::clamp<qint64>(static_cast<qint64>(slider->sliderPosition) - slider->minimum, 0, range);
        if (slider->upsideDown)
            done = range - done;
        if (slider->orientation == Qt::Horizontal) {
            const int span = std::max(0, r.width() - length);
            const int x = range > 0 ? static_cast<int>(done * span / range) : 0;
            return QRect(r.left() + x, r.center().y() - thickness / 2, length, thickness);
        }
        // The smallest value of a vertical slider is at the bottom.
        const int span = std::max(0, r.height() - length);
        const int y = range > 0 ? static_cast<int>(done * span / range) : 0;
        return QRect(r.center().x() - thickness / 2, r.bottom() + 1 - length - y, thickness, length);
    }
    case SE_ScrollBarSlider: {
        const auto *bar = static_cast<const QStyleOptionSlider *>(option);
        const bool horizontal = bar->orientation == Qt::Horizontal;
        const qint64 range = static_cast<qint64>(bar->maximum) - bar->minimum;
        // The groove is what the style in use leaves between its buttons, if it has any, without the line that
        // separates the bar from the contents.
        const QRect between = proxy()->subControlRect(CC_ScrollBar, bar, SC_ScrollBarGroove, widget);
        const QRect groove = horizontal ? between.adjusted(0, 1, 0, 0) : between.adjusted(1, 0, 0, 0);
        const int length = horizontal ? groove.width() : groove.height();
        if (range <= 0)
            return groove;
        const qint64 total = range + std::max(1, bar->pageStep);
        const int handle =
            std::clamp(static_cast<int>(length * std::max(1, bar->pageStep) / total),
                       std::min(length, proxy()->pixelMetric(PM_ScrollBarSliderMin, option, widget)), length);
        const qint64 done = std::clamp<qint64>(static_cast<qint64>(bar->sliderPosition) - bar->minimum, 0, range);
        const int offset = static_cast<int>((length - handle) * done / range);
        if (horizontal)
            return QRect(groove.left() + offset, groove.top(), handle, groove.height()).adjusted(0, 1, 0, -1);
        return QRect(groove.left(), groove.top() + offset, groove.width(), handle).adjusted(1, 0, -1, 0);
    }
    case SE_ProgressBarContents:
        return r.adjusted(1, 1, -1, -1);
    case SE_ComboBoxArrow: {
        const int width = proxy()->pixelMetric(PM_ComboBoxArrowWidth, option, widget);
        return QRect(r.right() - width + 1, r.top(), width, r.height());
    }
    case SE_SpinBoxEditField:
        if (const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option); spin && spin->buttonSymbols == 2)
            return r.adjusted(1, 1, -1, -1);
        return r.adjusted(1, 1, -(proxy()->pixelMetric(PM_SpinBoxButtonWidth, option, widget) + 1), -1);
    case SE_SpinBoxUp: {
        if (const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option); spin && spin->buttonSymbols == 2)
            return QRect();
        const int width = proxy()->pixelMetric(PM_SpinBoxButtonWidth, option, widget);
        return QRect(r.right() - width, r.top() + 1, width, (r.height() - 2) / 2);
    }
    case SE_SpinBoxDown: {
        if (const auto *spin = qstyleoption_cast<const QStyleOptionSpinBox *>(option); spin && spin->buttonSymbols == 2)
            return QRect();
        const int width = proxy()->pixelMetric(PM_SpinBoxButtonWidth, option, widget);
        const int upHeight = (r.height() - 2) / 2;
        return QRect(r.right() - width, r.top() + 1 + upHeight, width, r.height() - 2 - upHeight);
    }
    case SE_GroupBoxTitle:
        return groupTitleRect(static_cast<const QStyleOptionGroupBox *>(option));
    case SE_GroupBoxIndicator: {
        const QRect title = groupTitleRect(static_cast<const QStyleOptionGroupBox *>(option));
        return QRect(title.left(), title.top() + (title.height() - 14) / 2, 14, 14);
    }
    case SE_GroupBoxContents: {
        const QRect title = groupTitleRect(static_cast<const QStyleOptionGroupBox *>(option));
        return r.adjusted(1, title.height() + 3, -1, -1);
    }
    }
    return r;
}

QRect QFusionStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl subControl,
                                   const QWidget *widget) const {
    const auto *bar = control == CC_ScrollBar ? qstyleoption_cast<const QStyleOptionSlider *>(option) : nullptr;
    if (!bar)
        return QStyle::subControlRect(control, option, subControl, widget);
    const QRect r = bar->rect;
    const bool horizontal = bar->orientation == Qt::Horizontal;
    const int button = scrollButtonLength(bar);
    const QRect groove = horizontal ? r.adjusted(button, 0, -button, 0) : r.adjusted(0, button, 0, -button);
    // The slider is placed in the groove, so only the parts beside it ask where it is.
    const auto slider = [&] { return proxy()->subElementRect(SE_ScrollBarSlider, option, widget); };
    switch (subControl) {
    case SC_ScrollBarSubLine:
        if (button == 0)
            return QRect();
        return horizontal ? QRect(r.left(), r.top() + 1, button, r.height() - 1)
                          : QRect(r.left() + 1, r.top(), r.width() - 1, button);
    case SC_ScrollBarAddLine:
        if (button == 0)
            return QRect();
        return horizontal ? QRect(r.right() + 1 - button, r.top() + 1, button, r.height() - 1)
                          : QRect(r.left() + 1, r.bottom() + 1 - button, r.width() - 1, button);
    case SC_ScrollBarGroove:
        return groove;
    case SC_ScrollBarSubPage:
        return horizontal ? QRect(groove.left(), r.top(), slider().left() - groove.left(), r.height())
                          : QRect(r.left(), groove.top(), r.width(), slider().top() - groove.top());
    case SC_ScrollBarAddPage:
        return horizontal ? QRect(slider().right() + 1, r.top(), groove.right() - slider().right(), r.height())
                          : QRect(r.left(), slider().bottom() + 1, r.width(), groove.bottom() - slider().bottom());
    default:
        return QStyle::subControlRect(control, option, subControl, widget);
    }
}

int QFusionStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const {
    (void)option;
    switch (metric) {
    case PM_ButtonMargin:
    case PM_CheckBoxLabelSpacing:
    case PM_LayoutHorizontalSpacing:
    case PM_LayoutVerticalSpacing:
    case PM_MenuBarItemSpacing:
    case PM_DialogButtonsSeparator:
    case PM_ToolBarSeparatorExtent:
    case PM_RadioButtonLabelSpacing:
    case PM_DockWidgetSeparatorExtent: // as Qt's: the gap that resizes dock areas
        return 6;
    case PM_DefaultFrameWidth:
    case PM_DockWidgetFrameWidth:
    case PM_MenuPanelWidth:
    case PM_ToolBarFrameWidth:
    case PM_ToolBarItemSpacing:
    case PM_DockWidgetTitleMargin:
    case PM_TabBar_ScrollButtonOverlap:
    case PM_TextCursorWidth:
        return 1;
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
    case PM_ScrollBarExtent:
    case PM_TabBarTabHSpace:
        return 14;
    case PM_LayoutTopMargin:
        // The title of a group box is above the layout inside it.
        if (dynamic_cast<const QGroupBox *>(widget))
            return widget->fontMetrics().height() + 14;
        return widget && widget->isWindow() ? 11 : 9;
    case PM_LayoutLeftMargin:
    case PM_LayoutRightMargin:
    case PM_LayoutBottomMargin:
        // As in Qt, a window has a wider margin than a widget inside it, and a group box has some more for its frame.
        if (dynamic_cast<const QGroupBox *>(widget))
            return 12;
        return widget && widget->isWindow() ? 11 : 9;
    case PM_SliderLength:
    case PM_SpinBoxButtonWidth:
    case PM_TabBarScrollButtonWidth:
    case PM_ListViewIconSize:
    case PM_SmallIconSize:
    case PM_TabBarIconSize:
    case PM_ButtonIconSize:
    case PM_TabCloseIndicatorWidth:
    case PM_TabCloseIndicatorHeight:
    case PM_TitleBarButtonIconSize:
    case PM_LineEditIconSize:
        return 16;
    case PM_SliderThickness:
        return 15;
    case PM_ComboBoxArrowWidth:
    case PM_TreeViewIndentation:
        return 20;
    case PM_ScrollBarSliderMin:
        return 26;
    case PM_HeaderMargin:
    case PM_SplitterWidth:
    case PM_SliderTickmarkOffset:
    case PM_MdiSubWindowFrameWidth:
    case PM_HeaderGripMargin:
    case PM_LineEditIconMargin:
        return 4;
    case PM_HeaderDefaultSectionSizeHorizontal:
        return 100;
    case PM_HeaderDefaultSectionSizeVertical:
    case PM_DialogButtonsButtonHeight:
        return 30;
    case PM_SliderControlThickness:
        return proxy()->pixelMetric(PM_SliderThickness, option, widget);
    case PM_MenuButtonIndicator:
    case PM_ToolBarExtensionExtent:
        return 12;
    case PM_SpinBoxFrameWidth:
        return 3;
    case PM_ComboBoxFrameWidth:
    case PM_ToolBarItemMargin:
    case PM_SpinBoxSliderHeight:
    case PM_FocusFrameVMargin:
    case PM_FocusFrameHMargin:
    case PM_ToolTipLabelFrameWidth:
    case PM_DockWidgetTitleBarButtonMargin:
        return 2;
    case PM_MaximumDragDistance:
    case PM_SubMenuOverlap:
        return -1;
    case PM_DockWidgetHandleExtent:
    case PM_TabBarTabVSpace:
        return 8;
    case PM_ProgressBarChunkWidth:
    case PM_HeaderMarkSize:
    case PM_ToolBarHandleExtent:
        return 9;
    case PM_TitleBarHeight:
    case PM_ToolBarIconSize:
        return 24;
    case PM_MenuScrollerHeight:
    case PM_MenuTearoffHeight:
        return 10;
    case PM_DialogButtonsButtonWidth:
        return 80;
    case PM_MdiSubWindowMinimizedWidth:
        return 196;
    case PM_IconViewIconSize:
    case PM_LargeIconSize:
    case PM_MessageBoxIconSize:
        return 32;
    case PM_SizeGripSize:
        return 13;
    case PM_TitleBarButtonSize:
        return 19;
    default:
        break;
    }
    return 0;
}

QSize QFusionStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &contentsSize,
                                     const QWidget *widget) const {
    switch (type) {
    case CT_ItemViewItem:
    case CT_HeaderSection:
        return contentsSize + QSize(8, 6);
    default:
        break;
    case CT_PushButton: {
        const int m = proxy()->pixelMetric(PM_ButtonMargin, option, widget);
        const int frame = 2 * proxy()->pixelMetric(PM_DefaultFrameWidth, option, widget);
        const auto *button = option && option->type == QStyleOption::SO_Button
                                 ? static_cast<const QStyleOptionButton *>(option)
                                 : nullptr;
        const bool hasText = button && !button->text.isEmpty();
        QSize contents = contentsSize;
        if (button && !button->icon.isNull()) {
            const QSize icon = button->iconSize.isValid() ? button->iconSize : QSize(16, 16);
            contents.setWidth(contents.width() + icon.width() + (hasText ? 4 : 0));
            contents.setHeight(std::max(contents.height(), icon.height()));
        }
        const int width = contents.width() + m + frame + 6;
        return QSize(hasText ? std::max(80, width) : width, contents.height() + m + frame);
    }
    case CT_CheckBox: {
        const int indicator = proxy()->pixelMetric(PM_IndicatorWidth, option, widget);
        const int spacing = proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
        // The label has 4 pixels of margin besides the spacing; the height is one more than the contents need.
        return QSize(indicator + (contentsSize.width() > 0 ? 4 + spacing + contentsSize.width() : 0),
                     std::max(indicator, contentsSize.height() + 4) + 1);
    }
    case CT_LineEdit: {
        const int frame = proxy()->pixelMetric(PM_DefaultFrameWidth, option, widget);
        return QSize(contentsSize.width() + 2 * (frame + 3), contentsSize.height() + 2 * (frame + 3));
    }
    case CT_RadioButton: {
        const int indicator = proxy()->pixelMetric(PM_ExclusiveIndicatorWidth, option, widget);
        const int spacing = proxy()->pixelMetric(PM_CheckBoxLabelSpacing, option, widget);
        return QSize(indicator + (contentsSize.width() > 0 ? 4 + spacing + contentsSize.width() : 0),
                     std::max(indicator, contentsSize.height() + 4) + 1);
    }
    case CT_ProgressBar:
        return QSize(contentsSize.width() + 8, contentsSize.height() + 8);
    case CT_TabBarTab:
        return QSize(contentsSize.width() + 26, contentsSize.height() + 12);
    case CT_ComboBox: {
        const int m = proxy()->pixelMetric(PM_ButtonMargin, option, widget);
        return QSize(contentsSize.width() + 8 + proxy()->pixelMetric(PM_ComboBoxArrowWidth, option, widget),
                     contentsSize.height() + m + 2 * proxy()->pixelMetric(PM_DefaultFrameWidth, option, widget));
    }
    case CT_ToolButton: {
        // As Qt's: 8 by 7 pixels around the contents, and 8 more across when there is a text.
        const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
        const int text = button && !button->text.isEmpty() ? 8 : 0;
        return QSize(contentsSize.width() + 8 + text, contentsSize.height() + 7);
    }
    case CT_MenuItem: {
        const auto *item = static_cast<const QStyleOptionMenuItem *>(option);
        if (item->menuItemType == QStyleOptionMenuItem::Separator)
            return QSize(120, 2);
        int width = contentsSize.width() + 51;
        if (item->text.contains('\t'))
            width += item->reservedShortcutWidth;
        if (item->menuItemType == QStyleOptionMenuItem::SubMenu)
            width += 12;
        return QSize(std::max(width, 120), contentsSize.height() + 8);
    }
    case CT_MenuBarItem:
        return QSize(contentsSize.width() + 9, contentsSize.height() + 5);
    case CT_SpinBox: {
        const int frame = proxy()->pixelMetric(PM_DefaultFrameWidth, option, widget);
        return QSize(contentsSize.width() + 2 * (frame + 3) +
                         proxy()->pixelMetric(PM_SpinBoxButtonWidth, option, widget) + 3,
                     contentsSize.height() + 2 * (frame + 2) + 3);
    }
    }
    return contentsSize;
}

namespace {

// The buttons of a title bar as Qt's Fusion draws them, at 10 by 10 pixels: a frame with rounded corners around a
// cross for close or a window for restore, in one colour at these opacities, whatever the palette.
constexpr int kTitleButtonSize = 10;
constexpr unsigned char kTitleButtonClose[kTitleButtonSize][kTitleButtonSize] = {
    {25, 102, 102, 102, 102, 102, 102, 102, 102, 25}, {96, 94, 54, 51, 51, 51, 51, 54, 94, 96},
    {96, 57, 192, 116, 0, 0, 115, 192, 57, 96},       {96, 54, 113, 255, 122, 113, 255, 121, 54, 96},
    {96, 54, 0, 113, 255, 255, 121, 0, 54, 96},       {96, 54, 0, 113, 255, 255, 121, 0, 54, 96},
    {96, 54, 113, 255, 121, 113, 255, 121, 54, 96},   {96, 57, 192, 115, 0, 0, 115, 192, 57, 96},
    {96, 94, 54, 51, 51, 51, 51, 54, 94, 96},         {25, 102, 102, 102, 102, 102, 102, 102, 102, 25},
};
constexpr unsigned char kTitleButtonRestore[kTitleButtonSize][kTitleButtonSize] = {
    {25, 102, 102, 102, 102, 102, 102, 102, 102, 25}, {96, 94, 51, 51, 51, 51, 51, 51, 94, 96},
    {96, 54, 0, 129, 136, 136, 136, 138, 54, 96},     {96, 54, 129, 196, 199, 199, 180, 137, 54, 96},
    {96, 54, 137, 0, 0, 0, 200, 137, 54, 96},         {96, 54, 137, 0, 0, 0, 200, 137, 54, 96},
    {96, 54, 137, 0, 0, 0, 202, 139, 54, 96},         {96, 54, 146, 136, 136, 136, 135, 0, 54, 96},
    {96, 94, 51, 51, 51, 51, 51, 51, 94, 96},         {25, 102, 102, 102, 102, 102, 102, 102, 102, 25},
};

// The same at 20 by 20 pixels, for a screen of twice the density: a clear pixel around a frame of two pixels, and the
// glyph in the 14 by 14 inside.
constexpr int kTitleButtonSize2x = 20;
constexpr unsigned char kTitleButtonClose2x[14][14] = {
    {0, 0, 16, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0},
    {0, 41, 230, 107, 0, 0, 0, 0, 0, 0, 100, 233, 46, 0},
    {16, 233, 255, 254, 104, 0, 0, 0, 0, 104, 254, 255, 233, 16},
    {0, 100, 253, 255, 254, 107, 0, 0, 100, 253, 255, 254, 107, 0},
    {0, 0, 100, 253, 255, 254, 107, 100, 253, 255, 254, 107, 0, 0},
    {0, 0, 0, 100, 253, 255, 254, 254, 255, 254, 107, 0, 0, 0},
    {0, 0, 0, 0, 100, 254, 255, 255, 254, 107, 0, 0, 0, 0},
    {0, 0, 0, 0, 100, 254, 255, 255, 254, 107, 0, 0, 0, 0},
    {0, 0, 0, 100, 253, 255, 254, 254, 255, 254, 107, 0, 0, 0},
    {0, 0, 100, 253, 255, 254, 107, 100, 253, 255, 254, 107, 0, 0},
    {0, 100, 253, 255, 254, 107, 0, 0, 100, 253, 255, 254, 107, 0},
    {16, 233, 255, 254, 104, 0, 0, 0, 0, 104, 254, 255, 233, 16},
    {0, 41, 230, 107, 0, 0, 0, 0, 0, 0, 100, 233, 45, 0},
    {0, 0, 16, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0},
};
constexpr unsigned char kTitleButtonRestore2x[14][14] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 39, 153, 153, 153, 153, 153, 153, 153, 153, 59, 0},
    {0, 0, 0, 122, 200, 119, 119, 119, 119, 119, 119, 182, 154, 0},
    {0, 37, 119, 184, 226, 182, 182, 182, 182, 181, 36, 119, 154, 0},
    {0, 159, 198, 169, 214, 214, 214, 214, 214, 249, 180, 119, 154, 0},
    {0, 159, 114, 0, 0, 0, 0, 0, 0, 216, 181, 119, 154, 0},
    {0, 159, 114, 0, 0, 0, 0, 0, 0, 216, 181, 119, 154, 0},
    {0, 159, 114, 0, 0, 0, 0, 0, 0, 216, 181, 119, 154, 0},
    {0, 159, 114, 0, 0, 0, 0, 0, 0, 216, 181, 119, 154, 0},
    {0, 159, 114, 0, 0, 0, 0, 0, 0, 216, 220, 191, 154, 0},
    {0, 159, 114, 0, 0, 0, 0, 0, 0, 173, 191, 136, 46, 0},
    {0, 159, 170, 102, 102, 102, 102, 102, 102, 195, 118, 0, 0, 0},
    {0, 76, 187, 187, 187, 187, 187, 187, 187, 186, 47, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
};

QIcon titleButtonIcon(const unsigned char (&glyph)[kTitleButtonSize][kTitleButtonSize],
                      const unsigned char (&glyph2x)[14][14]) {
    // The glyph's ink, #6c6a67, at the given alpha.
    const auto withAlpha = [](int alpha) { return qRgba(108, 106, 103, alpha); };
    QImage image(kTitleButtonSize, kTitleButtonSize, QImage::Format_ARGB32);
    for (int y = 0; y < kTitleButtonSize; ++y) {
        for (int x = 0; x < kTitleButtonSize; ++x)
            image.setPixel(x, y, withAlpha(glyph[y][x]));
    }
    QImage image2x(kTitleButtonSize2x, kTitleButtonSize2x, QImage::Format_ARGB32);
    for (int y = 0; y < kTitleButtonSize2x; ++y) {
        for (int x = 0; x < kTitleButtonSize2x; ++x) {
            const int ring = std::min({x, y, kTitleButtonSize2x - 1 - x, kTitleButtonSize2x - 1 - y});
            const bool corner = (x == 1 || x == kTitleButtonSize2x - 2) && (y == 1 || y == kTitleButtonSize2x - 2);
            const bool innerCorner = (x == 2 || x == kTitleButtonSize2x - 3) && (y == 2 || y == kTitleButtonSize2x - 3);
            const bool across = y == ring; // the top or bottom edge of its ring, rather than a side
            const bool bottom = y == kTitleButtonSize2x - 1 - ring;
            int alpha = 0;
            if (ring == 1)
                alpha = corner ? 99 : (across || bottom) ? 187 : 191;
            else if (ring == 2)
                alpha = innerCorner ? 167 : (across || bottom) ? 102 : 108;
            else if (ring >= 3)
                alpha = glyph2x[y - 3][x - 3];
            image2x.setPixel(x, y, withAlpha(alpha));
        }
    }
    QIcon icon(QPixmap::fromImage(image));
    icon.addPixmap(QPixmap::fromImage(image2x));
    return icon;
}

} // namespace

QIcon QFusionStyle::standardIcon(StandardPixmap standardIcon, const QStyleOption *option, const QWidget *widget) const {
    // The styles built on Fusion keep the common icons.
    if (QtPrivate::fusionStyle(this) != this)
        return QStyle::standardIcon(standardIcon, option, widget);
    switch (standardIcon) {
    case SP_TitleBarCloseButton:
    case SP_DockWidgetCloseButton:
        return titleButtonIcon(kTitleButtonClose, kTitleButtonClose2x);
    case SP_TitleBarNormalButton:
        return titleButtonIcon(kTitleButtonRestore, kTitleButtonRestore2x);
    default:
        return QStyle::standardIcon(standardIcon, option, widget);
    }
}

QPalette QFusionStyle::standardPalette() const {
    const QStyleHints *hints = QGuiApplication::styleHints();
    const QColor accent = QtPrivate::platformAccentColor();
    QPalette palette;
    if (accent.isValid())
        palette.setColor(QPalette::Highlight, accent);
    if (!hints || hints->colorScheme() != Qt::ColorScheme::Dark)
        return palette;
    // The neutral grays that Qt's Fusion style shows with a dark GNOME desktop.
    const std::pair<QPalette::ColorRole, QRgb> dark[] = {
        {QPalette::Window, 0x2a2a2a},       {QPalette::WindowText, 0xffffff},      {QPalette::Base, 0x2a2a2a},
        {QPalette::AlternateBase, 0x272727}, {QPalette::Text, 0xffffff},            {QPalette::Button, 0x2a2a2a},
        {QPalette::ButtonText, 0xffffff},    {QPalette::Light, 0x343434},           {QPalette::Midlight, 0x2f2f2f},
        {QPalette::Mid, 0x2f2f2f},           {QPalette::Dark, 0x252525},            {QPalette::Shadow, 0x020202},
        {QPalette::Highlight, 0x308cc6},     {QPalette::HighlightedText, 0xffffff}, {QPalette::Link, 0x308cc6},
        {QPalette::PlaceholderText, 0x9b9b9b}};
    for (const auto &[role, rgb] : dark)
        palette.setColor(role, QColor::fromRgb(rgb));
    if (accent.isValid())
        palette.setColor(QPalette::Highlight, accent);
    for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::ButtonText, QPalette::Text})
        palette.setColor(QPalette::Disabled, role, QColor(0x94, 0x94, 0x94));
    // The text of an inactive window is dimmed, as the title of a dock widget shows.
    palette.setColor(QPalette::Inactive, QPalette::WindowText, QColor(0xff, 0xff, 0xff, 0xa6));
    return palette;
}
