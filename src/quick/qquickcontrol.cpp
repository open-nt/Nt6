// MIT License - see LICENSE
#include "qquickcontrol_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainterpath.h>

#include <algorithm>

namespace QQuickControlColors {
QColor window() { return QColor(0xf5, 0xf5, 0xf5); }
QColor windowText() { return QColor(0x1f, 0x1f, 0x1f); }
QColor button() { return QColor(0xe3, 0xe3, 0xe3); }
QColor buttonHovered() { return QColor(0xeb, 0xeb, 0xeb); }
QColor buttonDown() { return QColor(0xc9, 0xc9, 0xc9); }
QColor buttonChecked() { return QColor(0xb4, 0xb4, 0xb4); }
QColor buttonText() { return QColor(0x1f, 0x1f, 0x1f); }
QColor base() { return QColor(0xff, 0xff, 0xff); }
QColor border() { return QColor(0xa8, 0xa8, 0xa8); }
QColor mid() { return QColor(0xd0, 0xd0, 0xd0); }
QColor accent() { return QColor(0x1d, 0x6f, 0xd8); }
QColor accentText() { return QColor(0xff, 0xff, 0xff); }
QColor disabledText() { return QColor(0x9a, 0x9a, 0x9a); }
QColor placeholderText() { return QColor(0x80, 0x80, 0x80); }
} // namespace QQuickControlColors

QQuickControlVisual::QQuickControlVisual(QQuickItem *control, Painter painter, qreal implicitW, qreal implicitH)
    : QQuickPaintedItem(control), m_painter(std::move(painter)) {
    setImplicitSize(implicitW, implicitH);
    setAntialiasing(true);
}

void QQuickControlVisual::paint(QPainter *painter) {
    if (m_painter && width() > 0 && height() > 0)
        m_painter(painter, size());
}

QQuickControl::QQuickControl(QQuickItem *parent) : QQuickItem(parent) { setAcceptHoverEvents(true); }

QQuickControl::~QQuickControl() {
    if (m_background)
        watch(m_background, false);
    if (m_contentItem)
        watch(m_contentItem, false);
}

void QQuickControl::watch(QQuickItem *item, bool on) {
    constexpr int types = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight |
                          QQuickItemChangeListener::Destroyed;
    if (on)
        QQuickItemPrivate::get(item)->addChangeListener(this, types);
    else
        QQuickItemPrivate::get(item)->removeChangeListener(this, types);
}

void QQuickControl::setFont(const QFont &font) {
    m_explicitFont = true;
    if (m_font == font)
        return;
    m_font = font;
    fontChange();
}

void QQuickControl::resetFont() {
    m_explicitFont = false;
    if (m_font == QFont())
        return;
    m_font = QFont();
    fontChange();
}

void QQuickControl::fontChange() {
    if (m_defaultLabel)
        m_defaultLabel->setFont(m_font);
    emit fontChanged();
    updateVisuals();
    updateImplicitSize();
}

qreal QQuickControl::availableWidth() const { return std::max<qreal>(0, width() - leftPadding() - rightPadding()); }

qreal QQuickControl::availableHeight() const { return std::max<qreal>(0, height() - topPadding() - bottomPadding()); }

void QQuickControl::setPadding(qreal padding) {
    if (qFuzzyCompare(m_padding, padding))
        return;
    m_padding = padding;
    emit paddingChanged();
    paddingChange();
}

void QQuickControl::resetPadding() { setPadding(0); }

qreal QQuickControl::topPadding() const { return m_hasTopPadding ? m_topPadding : m_padding; }
qreal QQuickControl::leftPadding() const { return m_hasLeftPadding ? m_leftPadding : m_padding; }
qreal QQuickControl::rightPadding() const { return m_hasRightPadding ? m_rightPadding : m_padding; }
qreal QQuickControl::bottomPadding() const { return m_hasBottomPadding ? m_bottomPadding : m_padding; }

void QQuickControl::setTopPadding(qreal padding) {
    m_hasTopPadding = true;
    m_topPadding = padding;
    paddingChange();
}

void QQuickControl::resetTopPadding() {
    m_hasTopPadding = false;
    paddingChange();
}

void QQuickControl::setLeftPadding(qreal padding) {
    m_hasLeftPadding = true;
    m_leftPadding = padding;
    paddingChange();
}

void QQuickControl::resetLeftPadding() {
    m_hasLeftPadding = false;
    paddingChange();
}

void QQuickControl::setRightPadding(qreal padding) {
    m_hasRightPadding = true;
    m_rightPadding = padding;
    paddingChange();
}

void QQuickControl::resetRightPadding() {
    m_hasRightPadding = false;
    paddingChange();
}

void QQuickControl::setBottomPadding(qreal padding) {
    m_hasBottomPadding = true;
    m_bottomPadding = padding;
    paddingChange();
}

void QQuickControl::resetBottomPadding() {
    m_hasBottomPadding = false;
    paddingChange();
}

void QQuickControl::paddingChange() {
    emit topPaddingChanged();
    emit leftPaddingChanged();
    emit rightPaddingChanged();
    emit bottomPaddingChanged();
    emit availableWidthChanged();
    emit availableHeightChanged();
    layoutParts();
    updateImplicitSize();
}

void QQuickControl::setSpacing(qreal spacing) {
    if (qFuzzyCompare(m_spacing, spacing))
        return;
    m_spacing = spacing;
    emit spacingChanged();
    layoutParts();
    updateImplicitSize();
}

void QQuickControl::resetSpacing() { setSpacing(0); }

void QQuickControl::setHoverEnabled(bool enabled) {
    if (m_hoverEnabled == enabled)
        return;
    m_hoverEnabled = enabled;
    setAcceptHoverEvents(enabled);
    if (!enabled)
        setHovered(false);
    emit hoverEnabledChanged();
}

void QQuickControl::setHovered(bool hovered) {
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    emit hoveredChanged();
    updateVisuals();
}

void QQuickControl::setVisualFocus(bool visualFocus) {
    if (m_visualFocus == visualFocus)
        return;
    m_visualFocus = visualFocus;
    emit visualFocusChanged();
    updateVisuals();
}

void QQuickControl::setFocusPolicy(Qt::FocusPolicy policy) {
    if (m_focusPolicy == policy)
        return;
    m_focusPolicy = policy;
    setActiveFocusOnTab((policy & Qt::TabFocus) != 0);
    emit focusPolicyChanged();
}

void QQuickControl::setBackground(QQuickItem *background) {
    if (m_background == background)
        return;
    QQuickItem *old = m_background;
    if (old) {
        watch(old, false);
        if (m_ownBackground)
            delete old;
    }
    m_background = background;
    m_ownBackground = false;
    if (background) {
        m_backgroundHasWidth = QQuickItemPrivate::get(background)->widthValidFlag;
        m_backgroundHasHeight = QQuickItemPrivate::get(background)->heightValidFlag;
        background->setParentItem(this);
        if (qFuzzyIsNull(background->z()))
            background->setZ(-1);
        watch(background, true);
    }
    layoutParts();
    emit backgroundChanged();
    emit implicitBackgroundWidthChanged();
    emit implicitBackgroundHeightChanged();
    updateImplicitSize();
}

void QQuickControl::setContentItem(QQuickItem *item) {
    if (m_contentItem == item)
        return;
    QQuickItem *old = m_contentItem;
    if (old)
        watch(old, false);
    m_contentItem = item;
    if (item) {
        item->setParentItem(this);
        watch(item, true);
    }
    contentItemChange(item, old);
    if (old && m_ownContent) {
        if (old == m_defaultLabel)
            m_defaultLabel = nullptr;
        delete old;
    }
    m_ownContent = false;
    layoutParts();
    emit contentItemChanged();
    emit implicitContentWidthChanged();
    emit implicitContentHeightChanged();
    updateImplicitSize();
}

void QQuickControl::contentItemChange(QQuickItem *newItem, QQuickItem *oldItem) {
    Q_UNUSED(newItem)
    Q_UNUSED(oldItem)
}

void QQuickControl::setDefaultBackground(QQuickItem *background) {
    setBackground(background);
    m_ownBackground = true;
}

void QQuickControl::setDefaultContentItem(QQuickItem *content) {
    setContentItem(content);
    m_ownContent = true;
}

QQuickControlVisual *QQuickControl::makeVisual(QQuickControlVisual::Painter painter, qreal implicitW, qreal implicitH) {
    auto *visual = new QQuickControlVisual(this, std::move(painter), implicitW, implicitH);
    m_visuals.append(visual);
    return visual;
}

QQuickText *QQuickControl::makeLabel(const QString &text) {
    auto *label = new QQuickText(this);
    label->setText(text);
    label->setFont(m_font);
    label->setColor(QQuickControlColors::buttonText());
    label->setElideMode(QQuickText::ElideRight);
    m_defaultLabel = label;
    return label;
}

qreal QQuickControl::implicitContentWidth() const { return m_contentItem ? m_contentItem->implicitWidth() : 0; }
qreal QQuickControl::implicitContentHeight() const { return m_contentItem ? m_contentItem->implicitHeight() : 0; }
qreal QQuickControl::implicitBackgroundWidth() const { return m_background ? m_background->implicitWidth() : 0; }
qreal QQuickControl::implicitBackgroundHeight() const { return m_background ? m_background->implicitHeight() : 0; }

void QQuickControl::updateVisuals() {
    for (const QPointer<QQuickControlVisual> &visual : std::as_const(m_visuals))
        if (visual)
            visual->update();
    if (m_defaultLabel)
        m_defaultLabel->setColor(defaultLabelColor());
}

QColor QQuickControl::defaultLabelColor() const {
    return isEnabled() ? QQuickControlColors::buttonText() : QQuickControlColors::disabledText();
}

void QQuickControl::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemEnabledHasChanged)
        updateVisuals();
}

QRectF QQuickControl::contentRect() const {
    return QRectF(leftPadding(), topPadding(), availableWidth(), availableHeight());
}

QSizeF QQuickControl::implicitControlSize() const {
    return QSizeF(std::max(implicitBackgroundWidth(), implicitContentWidth() + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), implicitContentHeight() + topPadding() + bottomPadding()));
}

void QQuickControl::updateImplicitSize() {
    const QSizeF size = implicitControlSize();
    setImplicitSize(size.width(), size.height());
}

void QQuickControl::layoutParts() {
    if (m_inLayout)
        return;
    m_inLayout = true;
    if (m_background) {
        if (!m_backgroundHasWidth) {
            m_background->setX(0);
            m_background->setWidth(width());
        }
        if (!m_backgroundHasHeight) {
            m_background->setY(0);
            m_background->setHeight(height());
        }
    }
    if (m_contentItem) {
        const QRectF rect = contentRect();
        m_contentItem->setPosition(rect.topLeft());
        m_contentItem->setSize(rect.size());
    }
    m_inLayout = false;
}

void QQuickControl::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (!qFuzzyCompare(newGeometry.width(), oldGeometry.width()))
        emit availableWidthChanged();
    if (!qFuzzyCompare(newGeometry.height(), oldGeometry.height()))
        emit availableHeightChanged();
    layoutParts();
}

void QQuickControl::componentComplete() {
    QQuickItem::componentComplete();
    layoutParts();
    updateImplicitSize();
    updateVisuals();
}

void QQuickControl::hoverEnterEvent(QHoverEvent *event) {
    setHovered(m_hoverEnabled);
    event->ignore();
}

void QQuickControl::hoverLeaveEvent(QHoverEvent *event) {
    setHovered(false);
    event->ignore();
}

void QQuickControl::focusInEvent(QFocusEvent *event) {
    QQuickItem::focusInEvent(event);
    const Qt::FocusReason reason = event->reason();
    setVisualFocus(reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason ||
                   reason == Qt::ShortcutFocusReason);
}

void QQuickControl::focusOutEvent(QFocusEvent *event) {
    QQuickItem::focusOutEvent(event);
    setVisualFocus(false);
}

void QQuickControl::mousePressEvent(QMouseEvent *event) {
    if ((m_focusPolicy & Qt::ClickFocus) != 0 && !hasActiveFocus())
        forceActiveFocus(Qt::MouseFocusReason);
    event->accept();
}

void QQuickControl::itemImplicitWidthChanged(QQuickItem *item) {
    if (item == m_background)
        emit implicitBackgroundWidthChanged();
    if (item == m_contentItem)
        emit implicitContentWidthChanged();
    updateImplicitSize();
}

void QQuickControl::itemImplicitHeightChanged(QQuickItem *item) {
    if (item == m_background)
        emit implicitBackgroundHeightChanged();
    if (item == m_contentItem)
        emit implicitContentHeightChanged();
    updateImplicitSize();
}

void QQuickControl::itemDestroyed(QQuickItem *item) {
    if (item == m_background) {
        m_background = nullptr;
        m_ownBackground = false;
    }
    if (item == m_contentItem) {
        m_contentItem = nullptr;
        m_ownContent = false;
    }
}

QQuickLabel::QQuickLabel(QQuickItem *parent) : QQuickText(parent) { setColor(QQuickControlColors::windowText()); }

void QQuickLabel::setBackground(QQuickItem *background) {
    if (m_background == background)
        return;
    delete m_background.data();
    m_background = background;
    if (background) {
        background->setParentItem(this);
        if (qFuzzyIsNull(background->z()))
            background->setZ(-1);
        background->setPosition(QPointF());
        background->setSize(size());
    }
    emit backgroundChanged();
}

void QQuickLabel::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickText::geometryChange(newGeometry, oldGeometry);
    if (m_background)
        m_background->setSize(newGeometry.size());
}

namespace {

void paintPanel(QPainter *painter, const QSizeF &size, const QColor &fill, const QColor &border, qreal radius) {
    painter->setRenderHint(QPainter::Antialiasing);
    const QRectF rect = QRectF(QPointF(), size).adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setPen(border.isValid() ? QPen(border, 1) : QPen(Qt::NoPen));
    painter->setBrush(fill.isValid() ? QBrush(fill) : QBrush(Qt::NoBrush));
    if (radius > 0)
        painter->drawRoundedRect(rect, radius, radius);
    else
        painter->drawRect(rect);
}

} // namespace

QQuickPane::QQuickPane(QQuickItem *parent) : QQuickControl(parent) {
    setPadding(12);
    setAcceptedMouseButtons(Qt::AllButtons);
    setDefaultBackground(makeVisual([](QPainter *painter, const QSizeF &size) {
        paintPanel(painter, size, QQuickControlColors::window(), QColor(), 0);
    }));
    auto *container = new QQuickItem(this);
    setDefaultContentItem(container);
    watchContainer(container, true);
}

QQuickPane::~QQuickPane() {
    watchContainer(contentItem(), false);
    if (m_watchedChild)
        QQuickItemPrivate::get(m_watchedChild)->removeChangeListener(this, -1);
}

void QQuickPane::watchContainer(QQuickItem *container, bool on) {
    if (!container)
        return;
    if (on)
        QQuickItemPrivate::get(container)->addChangeListener(this, QQuickItemChangeListener::Children);
    else
        QQuickItemPrivate::get(container)->removeChangeListener(this, QQuickItemChangeListener::Children);
}

QQuickItem *QQuickPane::contentContainer() const {
    return contentItem() ? contentItem() : const_cast<QQuickPane *>(this);
}

void QQuickPane::contentItemChange(QQuickItem *newItem, QQuickItem *oldItem) {
    watchContainer(oldItem, false);
    if (oldItem && newItem) {
        const QList<QQuickItem *> children = oldItem->childItems();
        for (QQuickItem *child : children)
            child->setParentItem(newItem);
    }
    watchContainer(newItem, true);
    pickWatchedChild();
}

void QQuickPane::pickWatchedChild() {
    // From the constructor this reaches QQuickPane's own container, which is the one that exists then; subclasses
    // that move the content elsewhere call this again once they are built.
    QQuickItem *container = contentContainer(); // NOLINT(clang-analyzer-optin.cplusplus.VirtualCall)
    QQuickItem *child = nullptr;
    if (container != this) {
        const QList<QQuickItem *> children = container->childItems();
        if (children.size() == 1)
            child = children.first();
    }
    if (child != m_watchedChild) {
        constexpr int types = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight;
        if (m_watchedChild && m_watchedChild != background())
            QQuickItemPrivate::get(m_watchedChild)->removeChangeListener(this, types);
        m_watchedChild = child;
        if (child)
            QQuickItemPrivate::get(child)->addChangeListener(this, types);
    }
    contentSizeChange();
}

qreal QQuickPane::contentWidth() const {
    if (m_contentWidth >= 0)
        return m_contentWidth;
    return m_watchedChild ? m_watchedChild->implicitWidth() : 0;
}

qreal QQuickPane::contentHeight() const {
    if (m_contentHeight >= 0)
        return m_contentHeight;
    return m_watchedChild ? m_watchedChild->implicitHeight() : 0;
}

void QQuickPane::setContentWidth(qreal width) {
    m_contentWidth = width;
    contentSizeChange();
}

void QQuickPane::resetContentWidth() { setContentWidth(-1); }

void QQuickPane::setContentHeight(qreal height) {
    m_contentHeight = height;
    contentSizeChange();
}

void QQuickPane::resetContentHeight() { setContentHeight(-1); }

void QQuickPane::contentSizeChange() {
    emit contentWidthChanged();
    emit contentHeightChanged();
    updateImplicitSize();
}

QSizeF QQuickPane::implicitControlSize() const {
    return QSizeF(std::max(implicitBackgroundWidth(), contentWidth() + leftPadding() + rightPadding()),
                  std::max(implicitBackgroundHeight(), contentHeight() + topPadding() + bottomPadding()));
}

void QQuickPane::itemImplicitWidthChanged(QQuickItem *item) {
    if (item == m_watchedChild)
        contentSizeChange();
    else
        QQuickControl::itemImplicitWidthChanged(item);
}

void QQuickPane::itemImplicitHeightChanged(QQuickItem *item) {
    if (item == m_watchedChild)
        contentSizeChange();
    else
        QQuickControl::itemImplicitHeightChanged(item);
}

void QQuickPane::itemChildAdded(QQuickItem *item, QQuickItem *child) {
    Q_UNUSED(item)
    Q_UNUSED(child)
    pickWatchedChild();
    emit contentChildrenChanged();
}

void QQuickPane::itemChildRemoved(QQuickItem *item, QQuickItem *child) {
    if (child == m_watchedChild) {
        constexpr int types = QQuickItemChangeListener::ImplicitWidth | QQuickItemChangeListener::ImplicitHeight;
        QQuickItemPrivate::get(child)->removeChangeListener(this, types);
        m_watchedChild = nullptr;
    }
    Q_UNUSED(item)
    pickWatchedChild();
    emit contentChildrenChanged();
}

QQmlListProperty<QObject> QQuickPane::contentData() {
    return QQmlListProperty<QObject>(this, nullptr, contentDataAppend, contentDataCount, contentDataAt,
                                     contentDataClear);
}

void QQuickPane::contentDataAppend(QQmlListProperty<QObject> *prop, QObject *object) {
    auto *pane = static_cast<QQuickPane *>(prop->object);
    if (!object)
        return;
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        item->setParentItem(pane->contentContainer());
        return;
    }
    QQmlListProperty<QObject> resources = pane->resources();
    resources.append(&resources, object);
}

qsizetype QQuickPane::contentDataCount(QQmlListProperty<QObject> *prop) {
    auto *pane = static_cast<QQuickPane *>(prop->object);
    return pane->contentContainer()->childItems().size();
}

QObject *QQuickPane::contentDataAt(QQmlListProperty<QObject> *prop, qsizetype index) {
    auto *pane = static_cast<QQuickPane *>(prop->object);
    return pane->contentContainer()->childItems().value(index);
}

void QQuickPane::contentDataClear(QQmlListProperty<QObject> *prop) {
    auto *pane = static_cast<QQuickPane *>(prop->object);
    const QList<QQuickItem *> children = pane->contentContainer()->childItems();
    for (QQuickItem *child : children)
        child->setParentItem(nullptr);
}

QQmlListProperty<QQuickItem> QQuickPane::contentChildren() {
    return QQmlListProperty<QQuickItem>(this, nullptr, nullptr, contentChildrenCount, contentChildrenAt, nullptr);
}

qsizetype QQuickPane::contentChildrenCount(QQmlListProperty<QQuickItem> *prop) {
    return static_cast<QQuickPane *>(prop->object)->contentContainer()->childItems().size();
}

QQuickItem *QQuickPane::contentChildrenAt(QQmlListProperty<QQuickItem> *prop, qsizetype index) {
    return static_cast<QQuickPane *>(prop->object)->contentContainer()->childItems().value(index);
}

QQuickFrame::QQuickFrame(QQuickItem *parent) : QQuickPane(parent) {
    setDefaultBackground(makeVisual([](QPainter *painter, const QSizeF &size) {
        paintPanel(painter, size, QColor(), QQuickControlColors::border(), 2);
    }));
}

QQuickGroupBox::QQuickGroupBox(QQuickItem *parent) : QQuickFrame(parent) {
    m_defaultTitle = makeLabel(QString());
    m_defaultTitle->setColor(QQuickControlColors::windowText());
    m_label = m_defaultTitle.data();
    setTopPadding(12 + QFontMetricsF(font()).height());
    setDefaultBackground(makeVisual([this](QPainter *painter, const QSizeF &size) {
        const qreal top = m_label ? m_label->height() / 2 : 0;
        painter->translate(0, top);
        paintPanel(painter, QSizeF(size.width(), std::max<qreal>(0, size.height() - top)), QColor(),
                   QQuickControlColors::border(), 2);
        painter->translate(0, -top);
        if (m_label && m_label->width() > 0) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QQuickControlColors::window());
            painter->drawRect(QRectF(m_label->x() - 4, 0, m_label->width() + 8, top + 2));
        }
    }));
    layoutLabel();
}

void QQuickGroupBox::setTitle(const QString &title) {
    if (m_title == title)
        return;
    m_title = title;
    if (m_defaultTitle)
        m_defaultTitle->setText(title);
    layoutLabel();
    emit titleChanged();
}

void QQuickGroupBox::setLabel(QQuickItem *label) {
    if (m_label == label)
        return;
    if (m_label == m_defaultTitle) {
        if (m_defaultLabel == m_defaultTitle)
            m_defaultLabel = nullptr;
        delete m_defaultTitle.data();
    }
    m_label = label;
    if (label)
        label->setParentItem(this);
    layoutLabel();
    emit labelChanged();
}

void QQuickGroupBox::layoutLabel() {
    if (!m_label)
        return;
    m_label->setPosition(QPointF(leftPadding(), 0));
    m_label->setSize(QSizeF(std::min(m_label->implicitWidth(), availableWidth()), m_label->implicitHeight()));
    updateVisuals();
}

void QQuickGroupBox::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickFrame::geometryChange(newGeometry, oldGeometry);
    layoutLabel();
}

QSizeF QQuickGroupBox::implicitControlSize() const {
    QSizeF size = QQuickFrame::implicitControlSize();
    if (m_label)
        size.setWidth(std::max(size.width(), m_label->implicitWidth() + leftPadding() + rightPadding()));
    return size;
}

QQuickToolBar::QQuickToolBar(QQuickItem *parent) : QQuickPane(parent) {
    setPadding(6);
    setDefaultBackground(makeVisual(
        [](QPainter *painter, const QSizeF &size) {
            painter->fillRect(QRectF(QPointF(), size), QQuickControlColors::button());
        },
        0, 40));
}

void QQuickToolBar::setPosition(Position position) {
    if (m_position == position)
        return;
    m_position = position;
    emit positionChanged();
}

QQuickPage::QQuickPage(QQuickItem *parent) : QQuickPane(parent) { setPadding(0); }

QQuickPage::~QQuickPage() {
    for (const QPointer<QQuickItem> &bar : {m_header, m_footer})
        if (bar)
            QQuickItemPrivate::get(bar)->removeChangeListener(this, -1);
}

void QQuickPage::setTitle(const QString &title) {
    if (m_title == title)
        return;
    m_title = title;
    emit titleChanged();
}

void QQuickPage::setBar(QPointer<QQuickItem> &bar, QQuickItem *item) {
    constexpr int types = QQuickItemChangeListener::ImplicitHeight | QQuickItemChangeListener::Geometry;
    if (bar)
        QQuickItemPrivate::get(bar)->removeChangeListener(this, types);
    bar = item;
    if (item) {
        item->setParentItem(this);
        QQuickItemPrivate::get(item)->addChangeListener(this, types);
    }
    layoutBars();
    layoutParts();
    updateImplicitSize();
}

void QQuickPage::setHeader(QQuickItem *header) {
    if (m_header == header)
        return;
    setBar(m_header, header);
    emit headerChanged();
}

void QQuickPage::setFooter(QQuickItem *footer) {
    if (m_footer == footer)
        return;
    setBar(m_footer, footer);
    emit footerChanged();
}

void QQuickPage::layoutBars() {
    if (m_header) {
        m_header->setPosition(QPointF());
        m_header->setWidth(width());
        if (!QQuickItemPrivate::get(m_header)->heightValidFlag)
            m_header->setHeight(m_header->implicitHeight());
    }
    if (m_footer) {
        if (!QQuickItemPrivate::get(m_footer)->heightValidFlag)
            m_footer->setHeight(m_footer->implicitHeight());
        m_footer->setPosition(QPointF(0, height() - m_footer->height()));
        m_footer->setWidth(width());
    }
}

QRectF QQuickPage::contentRect() const {
    const qreal top = (m_header && m_header->isVisible()) ? m_header->height() : 0;
    const qreal bottom = (m_footer && m_footer->isVisible()) ? m_footer->height() : 0;
    return QRectF(leftPadding(), top + topPadding(), availableWidth(),
                  std::max<qreal>(0, height() - top - bottom - topPadding() - bottomPadding()));
}

QSizeF QQuickPage::implicitControlSize() const {
    QSizeF size = QQuickPane::implicitControlSize();
    qreal bars = 0;
    qreal widest = size.width();
    for (const QPointer<QQuickItem> &bar : {m_header, m_footer}) {
        if (bar && bar->isVisible()) {
            bars += bar->implicitHeight();
            widest = std::max(widest, bar->implicitWidth());
        }
    }
    return QSizeF(widest, size.height() + bars);
}

void QQuickPage::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickPane::geometryChange(newGeometry, oldGeometry);
    layoutBars();
    layoutParts();
}

void QQuickPage::itemGeometryChanged(QQuickItem *item, const QRectF &oldGeometry) {
    QQuickPane::itemGeometryChanged(item, oldGeometry);
    if (item && (item == m_header || item == m_footer) && !qFuzzyCompare(item->height(), oldGeometry.height())) {
        layoutBars();
        layoutParts();
    }
}

void QQuickPage::itemImplicitHeightChanged(QQuickItem *item) {
    if (item == m_header || item == m_footer) {
        layoutBars();
        layoutParts();
        updateImplicitSize();
        return;
    }
    QQuickPane::itemImplicitHeightChanged(item);
}
