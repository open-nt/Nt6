// MIT License - see LICENSE
#include <QtWidgets/qwidget.h>

#include "gui/qpa/qplatformintegration_p.h"
#include "gui/qpa/qplatformwindow_p.h"
#include "gui/qwindow_p.h"
#include "gui/qaccessible_p.h"
#include "qaccessiblewidgets_p.h"
#include "qlayoutmemo_p.h"
#include "qwidget_p.h"
#include "qwidgetutil_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtGui/qaction.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qinputmethod.h>
#include <QtGui/qpainter.h>
#include <QtWidgets/qmenu.h>
#include <QtWidgets/qscrollarea.h>
#include <QtWidgets/qstackedwidget.h>
#include <QtWidgets/qtabwidget.h>
#include <QtGui/qscreen.h>
#include <QtGui/qwindow.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qgraphicseffect.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qtooltip.h>

#include <algorithm>

namespace {

// The device that render() paints on, while it runs: the widget it started from and where that widget is on the device.
struct RenderContext {
    QPaintDevice *target = nullptr;
    const QWidget *root = nullptr;
    QPoint origin;
};
RenderContext g_render;

} // namespace

namespace QtPrivate {

std::vector<QWidget *> WidgetAccess::childWidgets(const QWidget *w) {
    std::vector<QWidget *> out;
    for (QObject *c : w->children())
        if (auto *cw = dynamic_cast<QWidget *>(c))
            if (!cw->isWindow())
                out.push_back(cw);
    return out;
}

QPoint WidgetAccess::windowOffset(const QWidget *w) {
    QPoint offset;
    while (!w->isWindow()) {
        offset += w->geometry().topLeft();
        w = w->parentWidget();
    }
    return offset;
}

QRect WidgetAccess::visibleRect(const QWidget *w) {
    QRect r(windowOffset(w), w->size());
    for (const QWidget *p = up(w); p; p = up(p))
        r = r.intersected(QRect(windowOffset(p), p->size()));
    return r;
}

bool WidgetAccess::shownSelf(const QWidget *w) {
    if (w->isWindow())
        return w->m_d->shownOffscreen || (w->m_d->window && w->m_d->window->isVisible());
    return !w->m_d->hiddenExplicitly && !w->m_d->pendingShow;
}

QWidget *WidgetAccess::widgetAt(QWidget *root, const QPoint &p) {
    const std::vector<QWidget *> kids = childWidgets(root);
    for (auto it = kids.rbegin(); it != kids.rend(); ++it) {
        QWidget *child = *it;
        if (shownSelf(child) && !data(child).mouseTransparent && child->geometry().contains(p))
            return widgetAt(child, p - child->pos());
    }
    return root;
}

void WidgetAccess::paintRecursive(QWidget *w, const QPoint &origin, const QRect &parentVisible, const QRegion &dirty) {
    const QRect visible = QRect(origin, w->size()).intersected(parentVisible);
    if (visible.isEmpty() || !WidgetAccess::shownSelf(w))
        return;
    QWidget::Data &d = data(w);
    // A widget whose updates are off keeps what is on the screen, and so do its children.
    if (d.updatesDisabled)
        return;
    const QRegion region = dirty.intersected(visible);
    // An opacity effect: the widget and its children are painted into an image, which is drawn translucent.
    if (auto *effect = qobject_cast<QGraphicsOpacityEffect *>(d.graphicsEffect.data());
        effect && effect->isEnabled() && !w->isWindow()) {
        if (region.isEmpty())
            return;
        const qreal ratio = w->devicePixelRatio() > 0 ? w->devicePixelRatio() : 1.0;
        QImage image(QSize(qRound(w->width() * ratio), qRound(w->height() * ratio)),
                     QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);
        image.fill(Qt::transparent);
        w->render(&image);
        d.painting = true;
        d.paintClip = region;
        {
            QPainter painter(w);
            painter.setOpacity(effect->opacity());
            // The Material style grows a snackbar that arrives from a smaller size, about its middle (private).
            if (const double scale = w->property("_nt_effectScale").toDouble(); scale > 0 && scale != 1.0) {
                painter.translate(QPointF(w->width(), w->height()) / 2);
                painter.scale(scale, scale);
                painter.translate(-QPointF(w->width(), w->height()) / 2);
            }
            painter.drawImage(QPointF(0, 0), image);
        }
        d.painting = false;
        d.paintClip = QRegion();
        return;
    }
    // A child that paints every one of its pixels hides what is under it, so the widget leaves that part out, as
    // Qt does: a QOpenGLWidget redrawing 30 times a second then repaints only itself, and the viewport of a
    // scroll area is not painted three times over (window, scroll area, viewport). Such a child either says so
    // (WA_OpaquePaintEvent) or fills its background with an opaque color; one with a mask or an effect does not.
    QRegion own = region;
    for (QWidget *child : childWidgets(w)) {
        if (own.isEmpty())
            break;
        const QWidget::Data &cd = data(child);
        if (child->isWindow() || !shownSelf(child) || !cd.mask.isEmpty() ||
            (cd.graphicsEffect && cd.graphicsEffect->isEnabled()))
            continue;
        const bool fills =
            cd.autoFill && !cd.attributes.test(Qt::WA_NoSystemBackground) && !cd.updatesDisabled &&
            child->palette()
                    .color(child->isEnabled() ? QPalette::Active : QPalette::Disabled, child->backgroundRole())
                    .alpha() == 255;
        if (cd.attributes.test(Qt::WA_OpaquePaintEvent) || fills)
            own -= QRegion(QRect(origin + child->pos(), child->size()));
    }
    if (!own.isEmpty()) {
        d.painting = true;
        d.paintClip = own;
        if ((w->isWindow() || d.autoFill) && !d.attributes.test(Qt::WA_NoSystemBackground) &&
            !d.attributes.test(Qt::WA_OpaquePaintEvent)) {
            QPainter painter(w);
            painter.fillRect(w->rect(), w->palette().color(w->isEnabled() ? QPalette::Active : QPalette::Disabled,
                                                           w->backgroundRole()));
        }
        QtPrivate::paintStyleSheetBox(w);
        QPaintEvent event(own.translated(-origin));
        QCoreApplication::sendEvent(w, &event);
        d.painting = false;
        d.paintClip = QRegion();
    }
    for (QWidget *child : childWidgets(w))
        paintRecursive(child, origin + child->pos(), visible, dirty);
}

void WidgetAccess::renderRecursive(QWidget *w, const QPoint &origin, const QRect &parentVisible, const QRegion &dirty) {
    const QRect visible = QRect(origin, w->size()).intersected(parentVisible);
    if (visible.isEmpty() || (w != g_render.root && data(w).hiddenExplicitly))
        return;
    QWidget::Data &d = data(w);
    const QRegion region = dirty.intersected(visible);
    if (!region.isEmpty()) {
        d.painting = true;
        d.paintClip = region;
        if ((w->isWindow() || d.autoFill) && !d.attributes.test(Qt::WA_NoSystemBackground) &&
            !d.attributes.test(Qt::WA_OpaquePaintEvent)) {
            QPainter painter(w);
            painter.fillRect(w->rect(), w->palette().color(w->isEnabled() ? QPalette::Active : QPalette::Disabled,
                                                           w->backgroundRole()));
        }
        QtPrivate::paintStyleSheetBox(w);
        QPaintEvent event(region.translated(-origin));
        QCoreApplication::sendEvent(w, &event);
        d.painting = false;
        d.paintClip = QRegion();
    }
    for (QWidget *child : childWidgets(w))
        renderRecursive(child, origin + child->pos(), visible, dirty);
}

void WidgetAccess::paintTree(QWidget *top, const QRegion &region) {
    paintRecursive(top, QPoint(0, 0), QRect(QPoint(0, 0), top->size()), region);
}

void WidgetAccess::sendPendingMoveAndResizeEvents(QWidget *w, bool recursive) {
    // The layouts these events run were skipped while hidden; as one pass, each widget is asked its hints once.
    const QtPrivate::LayoutMemo::Scope pass;
    QWidget::Data &d = *w->m_d;
    if (d.pendingMove) {
        d.pendingMove = false;
        QMoveEvent move(d.geometry.topLeft(), QPoint());
        QCoreApplication::sendEvent(w, &move);
    }
    if (d.pendingResize) {
        d.pendingResize = false;
        QResizeEvent resize(d.geometry.size(), QSize());
        QCoreApplication::sendEvent(w, &resize);
    }
    if (recursive) {
        for (QWidget *child : childWidgets(w))
            if (!child->isWindow())
                sendPendingMoveAndResizeEvents(child, true);
    }
}

void WidgetAccess::prepareHiddenForPaint(QWidget *w) {
    if (w->isVisible())
        return;
    activateLayout(w); // it may resize the widget to fit, which is held back as well
    sendPendingMoveAndResizeEvents(w, true);
}

void WidgetAccess::sendShowEvents(QWidget *w) {
    const QtPrivate::LayoutMemo::Scope pass;
    sendPendingMoveAndResizeEvents(w, false);
    QShowEvent event;
    QCoreApplication::sendEvent(w, &event);
    for (QWidget *child : childWidgets(w))
        if (shownSelf(child))
            sendShowEvents(child);
}

void WidgetAccess::sendHideEvents(QWidget *w) {
    for (QWidget *child : childWidgets(w))
        if (shownSelf(child))
            sendHideEvents(child);
    QHideEvent event;
    QCoreApplication::sendEvent(w, &event);
}

bool WidgetAccess::focusable(const QWidget *w) {
    return shownSelf(w) && w->isEnabled() && (w->focusPolicy() & Qt::TabFocus);
}

std::vector<QWidget *> WidgetAccess::tabChain(QWidget *top) { return focusChain(top, true); }

QWidget *WidgetAccess::focusWidgetOf(QWidget *top) { return top->m_d->focusChild; }

// Tells a platform with an on-screen keyboard what `w`, which has the focus, takes.
static void tellInputHints(QPlatformIntegration *integration, const QWidget *w) {
    const int hints = w ? w->inputMethodQuery(Qt::ImHints).toInt() : 0;
    integration->setInputMethodHints(Qt::InputMethodHints(static_cast<Qt::InputMethodHint>(hints)));
}

// How short the contents of the window `top` can be as they are shown. A tab widget and a stacked widget ask for the
// room of their tallest page, whichever is shown; what only a hidden page needs does not count here.
static int leastHeightShown(const QWidget *top) {
    int least = std::max(top->minimumSizeHint().height(), top->minimumHeight());
    if (const QLayout *layout = top->layout(); layout && layout->hasHeightForWidth())
        least = std::max(least, layout->totalMinimumHeightForWidth(top->width()));
    int hidden = 0; // the most that one of them asks for beyond the page that it shows
    const auto beyond = [&](const QWidget *holder, const QWidget *shown, int count, const auto &pageAt) {
        if (!shown || !holder->isVisibleTo(top))
            return;
        int tallest = 0;
        for (int i = 0; i < count; ++i)
            tallest = std::max(tallest, pageAt(i)->minimumSizeHint().height());
        hidden = std::max(hidden, tallest - std::max(0, shown->minimumSizeHint().height()));
    };
    const QList<QTabWidget *> tabs = top->findChildren<QTabWidget *>();
    for (const QTabWidget *holder : tabs)
        beyond(holder, holder->currentWidget(), holder->count(), [holder](int i) { return holder->widget(i); });
    const QList<QStackedWidget *> stacks = top->findChildren<QStackedWidget *>();
    for (const QStackedWidget *holder : stacks)
        beyond(holder, holder->currentWidget(), holder->count(), [holder](int i) { return holder->widget(i); });
    return std::max(0, least - hidden);
}

// Tells a platform with an on-screen keyboard how short the window of `w`, which has the focus, can be, and where in it
// the text goes.
static void tellInputItem(QPlatformIntegration *integration, QWidget *w) {
    if (!w)
        return; // the panel goes, and what was told last does no harm
    QWidget *top = w->window();
    QWindow *window = top->windowHandle();
    if (!window)
        return;
    QRect item;
    if (w->inputMethodQuery(Qt::ImEnabled).toBool()) {
        // A line edit without a size, as in the Material style's time input, stands for the widget that holds it.
        const QWidget *shown = w->width() > 0 && w->height() > 0 ? w : w->parentWidget();
        if (shown) {
            item = QRect(shown->mapTo(top, QPoint(0, 0)), shown->size());
            // Of a large editor, the line with the cursor is what has to be seen.
            constexpr int large = 200;
            if (item.height() > large) {
                const QRect cursor = w->inputMethodQuery(Qt::ImCursorRectangle).toRect();
                if (cursor.isValid())
                    item = cursor.translated(w->mapTo(top, QPoint(0, 0)));
            }
        }
    }
    integration->setInputItem(window, leastHeightShown(top), item);
}

void WidgetAccess::tappedInput(const QWidget *target) {
    QPlatformIntegration *integration = QtPrivate::GuiAccess::integration();
    QWidget *focus = QApplication::focusWidget();
    if (!integration || !integration->hasInputPanel() || !focus || !target ||
        !focus->inputMethodQuery(Qt::ImEnabled).toBool())
        return;
    // On the field itself or on what is inside it, as the viewport of a text edit. Of a line edit without a size, as
    // in the Material style's time input, the widget that holds it is the field; a spin box's buttons are not.
    const bool holder = target == focus->parentWidget() && (focus->width() == 0 || focus->height() == 0);
    if (target != focus && !focus->isAncestorOf(target) && !holder)
        return;
    tellInputItem(integration, focus);
    QGuiApplication::inputMethod()->setVisible(true);
}

void WidgetAccess::inputAreaChanged(const QWidget *top) {
    QPlatformIntegration *integration = QtPrivate::GuiAccess::integration();
    QWidget *focus = QApplication::focusWidget();
    if (!integration || !integration->hasInputPanel() || !focus || focus->window() != top ||
        !focus->inputMethodQuery(Qt::ImEnabled).toBool())
        return;
    for (QWidget *above = focus->parentWidget(); above; above = above->parentWidget()) {
        if (auto *area = qobject_cast<QScrollArea *>(above))
            area->ensureWidgetVisible(focus, 0, 16);
    }
    tellInputItem(integration, focus);
}

void WidgetAccess::inputHintsChanged(const QWidget *w) {
    if (QPlatformIntegration *integration = QtPrivate::GuiAccess::integration();
        integration && integration->hasInputPanel() && w == QApplication::focusWidget())
        tellInputHints(integration, w);
}

// Emits QApplication::focusChanged() if the widget with the focus is another one than when it was last called.
static void notifyFocusChange() {
    static QPointer<QWidget> last;
    QWidget *now = QApplication::focusWidget();
    if (now == last)
        return;
    QWidget *old = last;
    last = now;
    if (auto *app = QApplication::instance())
        emit app->focusChanged(old, now);
    QtPrivate::GuiAccess::focusObjectChanged();
    if (now)
        QtPrivate::notifyAccessibleFocus(now);
    // A platform with an on-screen keyboard shows it for the widgets that take text.
    if (QPlatformIntegration *integration = QtPrivate::GuiAccess::integration();
        integration && integration->hasInputPanel()) {
        tellInputHints(integration, now);
        tellInputItem(integration, now);
        QGuiApplication::inputMethod()->setVisible(now && now->inputMethodQuery(Qt::ImEnabled).toBool());
    }
}

void WidgetAccess::setFocusWidget(QWidget *top, QWidget *w) {
    QWidget *old = top->m_d->focusChild;
    if (old == w)
        return;
    top->m_d->focusChild = w;
    if (top->isActiveWindow()) {
        if (old) {
            QFocusEvent out(QEvent::FocusOut);
            QCoreApplication::sendEvent(old, &out);
        }
        if (w) {
            QFocusEvent in(QEvent::FocusIn);
            QCoreApplication::sendEvent(w, &in);
        }
    }
    notifyFocusChange();
}

void WidgetAccess::windowActivated(QWidget *top, bool active) {
    QWidget *focus = top->m_d->focusChild;
    if (active) {
        if (!focus) {
            const std::vector<QWidget *> chain = tabChain(top);
            if (!chain.empty()) {
                focus = chain.front();
                top->m_d->focusChild = focus;
            }
        }
        QEvent activate(QEvent::WindowActivate);
        QCoreApplication::sendEvent(top, &activate);
        if (focus) {
            QFocusEvent in(QEvent::FocusIn);
            QCoreApplication::sendEvent(focus, &in);
        }
    } else {
        if (focus) {
            QFocusEvent out(QEvent::FocusOut);
            QCoreApplication::sendEvent(focus, &out);
        }
        QEvent deactivate(QEvent::WindowDeactivate);
        QCoreApplication::sendEvent(top, &deactivate);
    }
    notifyFocusChange();
    top->update();
}

void WidgetAccess::setUnderMouse(QWidget *w, bool under) {
    if (w->m_d->underMouse == under)
        return;
    w->m_d->underMouse = under;
    w->update();
}

QString WidgetAccess::shownTitle(const QWidget *w) {
    QString title = data(w).title;
    // Without a title, a window that shows a file is titled with the name of the file.
    if (title.isEmpty() && !data(w).windowFilePath.isEmpty())
        title = data(w).windowFilePath.mid(data(w).windowFilePath.lastIndexOf(QLatin1Char('/')) + 1) +
                QStringLiteral("[*]");
    // "[*]" stands for the mark of unsaved changes; "[*][*]" is a literal "[*]".
    const QString marker = QStringLiteral("[*]");
    QString shown;
    qsizetype from = 0;
    for (;;) {
        const qsizetype at = title.indexOf(marker, from);
        if (at < 0)
            break;
        shown += title.mid(from, at - from);
        if (title.mid(at + marker.size(), marker.size()) == marker) {
            shown += marker;
            from = at + 2 * marker.size();
        } else {
            if (data(w).windowModified)
                shown += QChar('*');
            from = at + marker.size();
        }
    }
    return shown + title.mid(from);
}

bool WidgetAccess::updatesBlocked(const QWidget *w) {
    for (; w; w = up(w)) {
        if (data(w).updatesDisabled)
            return true;
    }
    return false;
}

void WidgetAccess::clearReferences(QWidget *w) {
    QWidget *top = w->window();
    if (top->m_d->focusChild == w)
        top->m_d->focusChild = nullptr;
    if (top->m_d->window)
        top->m_d->window->forget(w);
}

void WidgetAccess::setPopup(QWidget *w, QWidget *popup) {
    QWidget *top = w->window();
    if (top->m_d->window)
        top->m_d->window->setPopup(popup);
}

void WidgetAccess::activateLayout(QWidget *w) {
    if (w->m_d->layout)
        w->m_d->layout->activate();
}

} // namespace QtPrivate

using QtPrivate::WidgetAccess;

namespace {

// Tells the window of a top-level widget the least and greatest size that the user may give it: the sizes of the
// widget, and the least size of its layout.
void syncSizeLimits(QWidget *w) {
    auto &d = WidgetAccess::data(w);
    const QPlatformIntegration *integration = QtPrivate::GuiAccess::integration();
    if (!d.window || !w->isWindow() || !integration || !integration->usesSizeLimits())
        return;
    QSize least = d.minimumSize;
    if (d.layout)
        least = QtPrivate::expandedTo(least, w->minimumSizeHint());
    d.window->setProperty("_nt_minimumSize", least);
    d.window->setProperty("_nt_maximumSize", d.maximumSize);
    if (QPlatformWindow *platform = QtPrivate::GuiAccess::platformWindow(d.window.get()))
        platform->setSizeLimits(least, d.maximumSize);
}

// Makes the QWindow of the window `w`, if it has none, with the title, flags and screen of the widget.
void ensureWindow(QWidget *w) {
    auto &d = WidgetAccess::data(w);
    if (d.window)
        return;
    d.window = std::make_unique<QWidgetWindow>(w);
    d.window->setTitle(WidgetAccess::shownTitle(w));
    if (!d.icon.isNull())
        d.window->setIcon(d.icon);
    d.window->setFlags(d.windowFlags);
    // Read by the platform when it makes the native window: an alpha channel, so that what the widget does not
    // paint shows what is behind the window.
    if (w->testAttribute(Qt::WA_TranslucentBackground))
        d.window->setProperty("_nt_translucent", true);
    if (d.screen)
        d.window->setScreen(d.screen);
    QtPrivate::GuiAccess::setQuitOnClose(d.window.get(), w->testAttribute(Qt::WA_QuitOnClose));
    // Read by the platform when it makes the native window.
    if (d.modality != Qt::NonModal)
        d.window->setProperty("_nt_modal", true);
    if (d.windowOpacity < 1.0)
        d.window->setProperty("_nt_opacity", d.windowOpacity);
    syncSizeLimits(w);
}

} // namespace

/*!
    \class QWidget
    \brief The QWidget class is the base class of all user interface objects.

    A widget is a rectangle that paints itself and receives events from the window system:
    mouse, keyboard and focus events, and paint events when part of it needs to be drawn. A widget
    without a parent is a window; a widget with a parent is a child that is drawn inside it.

    \code
    QWidget window;
    window.setWindowTitle("Hello");
    QVBoxLayout *layout = new QVBoxLayout(&window);
    layout->addWidget(new QLabel("Hello, widgets"));
    layout->addWidget(new QPushButton("OK"));
    window.show();
    \endcode

    To make your own widget, subclass QWidget and reimplement paintEvent(), which paints with a
    QPainter on the widget, and the event handlers you need. Call update() when the widget has to be
    painted again.

    The widgets of a window are painted into the backing store of one native window, so child widgets
    are not native windows of their own.

    The gallery example: widgets of many kinds, in the light color scheme.

    \image widgets-gallery-light.png The gallery example in the light color scheme

    \differences
    The widget has no window flags (\c Qt::Window, \c Qt::Dialog, \c Qt::Tool and so on), no widget
    attributes (\c setAttribute()), no \c windowIcon(), cursor, tool tip, context menu, actions,
    all of Qt's style sheets (see setStyleSheet()), shortcuts, \c grab(), \c setFocusProxy(), \c toolTipDuration(), \c statusTip(), \c whatsThis(), \c setTabOrder(), \c stackUnder(),
    \c setWindowOpacity() or transparent windows. Only top-level widgets, and the windows that
    createWindowContainer() puts in a widget, are native windows, and
    a widget that is a window has its geometry set on the QWindow without a window frame, so
    \c frameGeometry() is not provided. \c raise() and \c lower() reorder the children of a parent, and
    ask the window system for a top-level widget. Mouse events go to the deepest widget under the mouse and
    to the widget that was pressed until the buttons are released. Focus is per top-level widget and
    tab navigation goes through the children in the order they were created.
    \enddifferences

    \sa QWindow, QPainter, QLayout, QApplication
*/

/*!
    Constructs a widget that is a child of \a parent, or a window if \a parent is \c nullptr or the window flags
    \a f have Qt::Window. A window with a parent, such as a dialog, has a window of its own; it is deleted with its
    parent and the window system keeps it above the window of its parent. A QApplication must exist. The widget is
    hidden until show() is called, or until its parent is shown if it is a child.

    \sa windowFlags()
*/
QWidget::QWidget(QWidget *parent, Qt::WindowFlags f) : QObject(parent), m_d(std::make_unique<Data>()) {
    if (!QApplication::instance())
        qFatal("QWidget: a QApplication must be created before a widget");
    m_d->font = QFont();
    m_d->windowFlags = f;
    if (parent && !(f & Qt::Window)) {
        m_d->geometry = QRect(0, 0, 100, 30);
        m_d->pendingShow = parent->isVisible();
    } else {
        m_d->geometry = QRect(0, 0, 640, 480);
        WidgetAccess::registerTopLevel(this);
    }
}

/*!
    Destroys the widget, its child widgets and its layout. A window is closed without a close event.
*/
QWidget::~QWidget() {
    m_d->destroying = true;
    QtPrivate::notifyAccessible(this, QAccessible::ObjectDestroyed);
    // Deleting a child may delete other children, such as the popup of a combo box, so look at the list afresh each time.
    for (bool found = true; found;) {
        found = false;
        for (QObject *c : children()) {
            if (dynamic_cast<QWidget *>(c)) {
                delete c;
                found = true;
                break;
            }
        }
    }
    if (QWidget *p = WidgetAccess::up(this)) {
        if (p->m_d->layout)
            p->m_d->layout->removeWidget(this);
    }
    if (m_d->modality != Qt::NonModal)
        WidgetAccess::modalHidden(this);
    WidgetAccess::clearReferences(this);
    for (Data::ActionLink &link : m_d->actions) {
        QObject::disconnect(link.changed);
        QObject::disconnect(link.destroyed);
        if (link.action)
            link.action->removeAssociated(this);
    }
    m_d->actions.clear();
    if (m_d->layout) {
        delete m_d->layout;
        m_d->layout = nullptr;
    }
    if (m_d->window) {
        m_d->window->detach();
        m_d->window.reset();
    }
    if (isWindow())
        WidgetAccess::unregisterTopLevel(this);
}

/*!
    \reimp
*/
QPaintEngine *QWidget::paintEngine() const {
    const QWidget *top = window();
    return top->m_d->window ? top->m_d->window->paintEngine() : nullptr;
}

/*!
    \reimp
*/
int QWidget::metric(PaintDeviceMetric m) const {
    switch (m) {
    case PdmWidth:
        return width();
    case PdmHeight:
        return height();
    case PdmDevicePixelRatio:
    case PdmDevicePixelRatioScaled: {
        const QWindow *handle = window()->windowHandle();
        const qreal ratio =
            handle ? handle->devicePixelRatio()
                   : (QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0);
        return m == PdmDevicePixelRatio ? static_cast<int>(ratio) : qRound(ratio * 65536.0);
    }
    default:
        return QPaintDevice::metric(m);
    }
}

/*!
    \reimp
*/
QPaintDevice *QWidget::redirected(QPoint *offset) const {
    // While render() paints a tree of widgets, they paint on the device that it was given.
    if (g_render.target) {
        for (const QWidget *w = this; w; w = WidgetAccess::up(w)) {
            if (w == g_render.root) {
                *offset +=
                    WidgetAccess::windowOffset(this) - WidgetAccess::windowOffset(g_render.root) + g_render.origin;
                return g_render.target;
            }
        }
    }
    const QWidget *top = window();
    if (!top->m_d->window)
        return nullptr;
    *offset += WidgetAccess::windowOffset(this);
    return top->m_d->window.get();
}

/*!
    \reimp
*/
bool QWidget::systemClip(QRegion *region) const {
    if (!m_d->painting)
        return false;
    *region = m_d->paintClip;
    return true;
}

/*!
    Returns the tool tip of the widget: the text that appears next to the mouse when it rests on the widget for a
    moment. It is empty by default, and then the tool tip of the parent applies, if it has one.

    \sa setToolTip(), QToolTip
*/
QString QWidget::toolTip() const { return m_d->toolTip; }

/*!
    Sets the tool tip of the widget to \a text, which may have several lines. An empty text removes it. The tool tip
    is shown for a disabled widget too. A widget can show a tool tip that depends on the position of the mouse if it
    handles the QEvent::ToolTip event.

    \sa toolTip(), QHelpEvent
*/
void QWidget::setToolTip(const QString &text) { m_d->toolTip = text; }

/*!
    \since 6.0

    Returns the status tip of the widget.
*/
QString QWidget::statusTip() const { return m_d->statusTip; }

/*!
    \since 6.0

    Sets the status tip of the widget to \a text. Nt keeps it for the application; the status bar does not show it.
*/
void QWidget::setStatusTip(const QString &text) { m_d->statusTip = text; }

/*!
    \since 6.0

    Returns the "What's This?" help of the widget.
*/
QString QWidget::whatsThis() const { return m_d->whatsThis; }

/*!
    \since 6.0

    Sets the "What's This?" help of the widget to \a text. Nt keeps it for the application.
*/
void QWidget::setWhatsThis(const QString &text) { m_d->whatsThis = text; }

/*!
    \since 6.0

    Returns the name of the widget for accessibility tools.
*/
QString QWidget::accessibleName() const { return m_d->accessibleName; }

/*!
    \since 6.0

    Sets the name of the widget for accessibility tools to \a name, and tells them that it changed.
*/
void QWidget::setAccessibleName(const QString &name) {
    if (m_d->accessibleName == name)
        return;
    m_d->accessibleName = name;
    QtPrivate::notifyAccessible(this, QAccessible::NameChanged);
}

/*!
    \since 6.0

    Returns the description of the widget for accessibility tools.
*/
QString QWidget::accessibleDescription() const { return m_d->accessibleDescription; }

/*!
    \since 6.0

    Sets the description of the widget for accessibility tools to \a description, and tells them that it changed.
*/
void QWidget::setAccessibleDescription(const QString &description) {
    if (m_d->accessibleDescription == description)
        return;
    m_d->accessibleDescription = description;
    QtPrivate::notifyAccessible(this, QAccessible::DescriptionChanged);
}

namespace {
QPointer<QWidget> g_mouseGrabber;
QPointer<QWidget> g_keyboardGrabber;
} // namespace

/*!
    \since 6.0

    Gives the widget every mouse event of its window, wherever the mouse is, until releaseMouse(). Only one widget
    grabs the mouse at a time.

    \sa releaseMouse(), mouseGrabber()
*/
void QWidget::grabMouse() { g_mouseGrabber = this; }

/*!
    \overload
    \since 6.0

    Grabs the mouse and shows \a cursor while it is grabbed.
*/
void QWidget::grabMouse(const QCursor &cursor) {
    setCursor(cursor);
    grabMouse();
}

/*!
    \since 6.0

    Releases the mouse if this widget grabbed it.
*/
void QWidget::releaseMouse() {
    if (g_mouseGrabber == this)
        g_mouseGrabber = nullptr;
}

/*!
    \since 6.0

    Gives the widget every key event of its window, wherever the focus is, until releaseKeyboard().
*/
void QWidget::grabKeyboard() { g_keyboardGrabber = this; }

/*!
    \since 6.0

    Releases the keyboard if this widget grabbed it.
*/
void QWidget::releaseKeyboard() {
    if (g_keyboardGrabber == this)
        g_keyboardGrabber = nullptr;
}

/*!
    \since 6.0

    Returns the widget that grabbed the mouse, or \c nullptr.
*/
QWidget *QWidget::mouseGrabber() { return g_mouseGrabber.data(); }

/*!
    \since 6.0

    Returns the widget that grabbed the keyboard, or \c nullptr.
*/
QWidget *QWidget::keyboardGrabber() { return g_keyboardGrabber.data(); }

/*!
    \since 6.0

    Returns the hints to an input method about the text that the widget takes.
*/
Qt::InputMethodHints QWidget::inputMethodHints() const { return m_d->inputMethodHints; }

/*!
    \since 6.0

    Sets the hints to an input method to \a hints. Nt has no input methods, so they only are kept.
*/
void QWidget::setInputMethodHints(Qt::InputMethodHints hints) {
    m_d->inputMethodHints = hints;
    QtPrivate::WidgetAccess::inputHintsChanged(this);
}

/*!
    \since 6.0

    Returns a picture of \a rectangle of the widget, and of its children, as render() paints it; an invalid width or
    height of \a rectangle reaches to the edge of the widget. The picture has the device pixel ratio of the screen.

    \sa render()
*/
QPixmap QWidget::grab(const QRect &rectangle) {
    WidgetAccess::prepareHiddenForPaint(this);
    QRect r = rectangle;
    if (r.width() < 0)
        r.setWidth(width() - r.x());
    if (r.height() < 0)
        r.setHeight(height() - r.y());
    r = r.intersected(rect());
    if (r.isEmpty())
        return QPixmap();
    const qreal ratio = devicePixelRatio() > 0 ? devicePixelRatio() : 1.0;
    QImage image(QSize(qRound(r.width() * ratio), qRound(r.height() * ratio)), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    render(&image, -r.topLeft(), QRegion(r));
    return QPixmap::fromImage(image);
}

/*!
    \since 6.0

    Returns the graphics effect of the widget, or \c nullptr.
*/
QGraphicsEffect *QWidget::graphicsEffect() const { return m_d->graphicsEffect.data(); }

/*!
    \since 6.0

    Sets the graphics effect of the widget to \a effect, which the widget takes ownership of, and deletes the effect
    it had. \c nullptr removes it.

    A QGraphicsOpacityEffect makes the widget and its children translucent; the other effects are kept but not
    drawn on widgets.
*/
void QWidget::setGraphicsEffect(QGraphicsEffect *effect) {
    if (effect == m_d->graphicsEffect)
        return;
    delete m_d->graphicsEffect.data();
    m_d->graphicsEffect = effect;
    if (effect)
        effect->setParent(this);
    update();
}

/*!
    \since 6.0

    Sets the margins around the contents of the widget to \a left, \a top, \a right and \a bottom. The layout of the
    widget lays its items out inside them.

    \sa contentsRect()
*/
void QWidget::setContentsMargins(int left, int top, int right, int bottom) {
    setContentsMargins(QMargins(left, top, right, bottom));
}

/*!
    \overload
    \since 6.0

    Sets the margins around the contents of the widget to \a margins.
*/
void QWidget::setContentsMargins(const QMargins &margins) {
    if (margins == m_d->contentsMargins)
        return;
    m_d->contentsMargins = margins;
    if (m_d->layout)
        m_d->layout->invalidate();
    updateGeometry();
    update();
}

/*!
    \since 6.0

    Returns the margins around the contents of the widget.
*/
QMargins QWidget::contentsMargins() const { return m_d->contentsMargins; }

/*!
    \since 6.0

    Returns the rectangle of the widget inside its contents margins.
*/
QRect QWidget::contentsRect() const { return rect().marginsRemoved(m_d->contentsMargins); }

/*!
    \enum QWidget::RenderFlag
    \since 6.0

    This enum tells render() what to draw.

    \value DrawWindowBackground The background of the window or of a widget that fills it is drawn.
    \value DrawChildren The children of the widget are drawn.
    \value IgnoreMask Kept for Qt code: render() does not clip to the mask().
*/

/*!
    \overload
    \since 6.0

    Renders the widget, as render() does on a device, with \a painter: through its transformation, at
    \a targetOffset, the part \a sourceRegion of the widget or all of it if that is empty. The widget is
    painted into an image first, at the device pixel ratio of the painter's device, which the painter then draws.
    The \a renderFlags are passed on to render() on a device, which does not use them.
*/
void QWidget::render(QPainter *painter, const QPoint &targetOffset, const QRegion &sourceRegion,
                     RenderFlags renderFlags) {
    if (!painter || !painter->isActive() || size().isEmpty())
        return;
    WidgetAccess::prepareHiddenForPaint(this);
    const QPaintDevice *device = painter->device();
    const qreal ratio = device && device->devicePixelRatio() > 0 ? device->devicePixelRatio() : 1.0;
    QImage image(QSize(qRound(width() * ratio), qRound(height() * ratio)), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        return;
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    render(&image, QPoint(), sourceRegion, renderFlags);
    painter->drawImage(QPointF(targetOffset), image);
}

/*!
    Paints the widget and its visible children on \a target, with the top left corner of the widget at
    \a targetOffset. Only \a sourceRegion of the widget is painted if it is not empty. The widget need not be
    shown: it is painted as it would look, at its current size, with its layout done, and a widget that is hidden
    with hide() is left out. A window has its background painted first.

    The pixels of \a target are those of the device, so a QImage with a device pixel ratio of 2 gets a picture with
    twice as many pixels. Use it to take a picture of a widget:

    \code
    QImage image(widget->size() * 2, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(2.0);
    widget->render(&image);
    \endcode

    The \a renderFlags are accepted for Qt code and not used: the background of a window and the visible
    children are always painted.

    \sa QPainter, QImage::setDevicePixelRatio()
*/
void QWidget::render(QPaintDevice *target, const QPoint &targetOffset, const QRegion &sourceRegion,
                     RenderFlags renderFlags) {
    (void)renderFlags;
    if (!target || target->paintingActive() || g_render.target)
        return;
    WidgetAccess::prepareHiddenForPaint(this);
    WidgetAccess::activateLayout(this);
    const QRegion source = sourceRegion.isEmpty() ? QRegion(rect()) : sourceRegion.intersected(rect());
    g_render = {target, this, targetOffset};
    WidgetAccess::renderRecursive(this, targetOffset, QRect(targetOffset, size()), source.translated(targetOffset));
    g_render = RenderContext();
}

/*!
    Returns the geometry of the widget. For a child widget it is relative to the parent; for a window it is
    in screen coordinates and excludes the window frame.

    \sa setGeometry(), rect()
*/
QRect QWidget::geometry() const { return m_d->geometry; }

/*!
    \fn QRect QWidget::rect() const

    Returns the rectangle of the widget in its own coordinates: its size, with the top left corner at the origin.
*/

/*!
    \fn QSize QWidget::size() const

    Returns the size of the widget.

    \sa resize()
*/

/*!
    \fn int QWidget::x() const

    Returns the x coordinate of the widget in its parent.
*/

/*!
    \fn int QWidget::y() const

    Returns the y coordinate of the widget in its parent.
*/

/*!
    \fn int QWidget::width() const

    Returns the width of the widget.
*/

/*!
    \fn int QWidget::height() const

    Returns the height of the widget.
*/

namespace QtPrivate {

void WidgetAccess::applyLocalGeometry(QWidget *w, const QRect &rect) {
    QWidget::Data &d = *w->m_d;
    const QRect old = d.geometry;
    if (rect == old)
        return;
    d.geometry = rect;
    d.geometrySet = true;
    // As in Qt, a widget that is not visible gets no move or resize event now: they are sent when it shows. A widget
    // resized in its own constructor (setMinimumWidth() does) so does not run its resizeEvent() before it is built.
    const bool deliver = w->isVisible() || (w->window()->m_d->showing && w->isVisibleTo(w->window()));
    if (rect.topLeft() != old.topLeft()) {
        if (deliver && !d.pendingMove) {
            QMoveEvent move(rect.topLeft(), old.topLeft());
            QCoreApplication::sendEvent(w, &move);
        } else {
            d.pendingMove = true;
        }
    }
    if (rect.size() != old.size()) {
        if (deliver && !d.pendingResize) {
            QResizeEvent resize(rect.size(), old.size());
            QCoreApplication::sendEvent(w, &resize);
        } else {
            d.pendingResize = true;
        }
        if (QWidget *parent = up(w)) {
            if (parent->m_d->childChanged)
                parent->m_d->childChanged(w);
        }
    }
    if (QWidget *parent = up(w)) {
        if (shownSelf(w))
            parent->update(old.united(rect));
    }
}

} // namespace QtPrivate

/*!
    Sets the geometry of the widget to \a rect, in the coordinates of the parent, or on the screen for a
    window. The size is kept between minimumSize() and maximumSize(). The widget receives a move and
    a resize event for what changed.

    \sa geometry(), move(), resize()
*/
void QWidget::setGeometry(const QRect &rect) {
    QRect r = rect.normalized();
    r.setSize(QtPrivate::boundedTo(QtPrivate::expandedTo(r.size(), m_d->minimumSize), m_d->maximumSize));
    m_d->geometrySet = true;
    m_d->framePositionPending = false;
    if (isWindow() && m_d->window) {
        m_d->window->setGeometry(r);
        return;
    }
    WidgetAccess::applyLocalGeometry(this, r);
}

/*!
    \fn void QWidget::setGeometry(int x, int y, int w, int h)
    \overload

    Sets the geometry to the rectangle at (\a x, \a y) of \a w by \a h pixels.
*/

/*!
    Moves the widget to \a pos in its parent, or on the screen for a window.

    \sa pos(), setGeometry()
*/
void QWidget::move(const QPoint &pos) {
    if (!isWindow()) {
        setGeometry(QRect(pos, size()));
        return;
    }
    // The position of a window is that of its frame, as pos() returns it; the geometry is inside the frame.
    QPlatformWindow *platform = m_d->window ? QtPrivate::GuiAccess::platformWindow(m_d->window.get()) : nullptr;
    if (platform) {
        const QMargins frame = platform->frameMargins();
        setGeometry(QRect(pos + QPoint(frame.left(), frame.top()), size()));
        return;
    }
    // The frame is not known before there is a native window: the platform moves the window by it then.
    setGeometry(QRect(pos, size()));
    m_d->framePositionPending = true;
}

/*!
    \fn void QWidget::move(int x, int y)
    \overload

    Moves the widget to (\a x, \a y).
*/

/*!
    Resizes the widget to \a size, within its minimum and maximum size.

    \sa size(), setGeometry()
*/
void QWidget::resize(const QSize &size) {
    // Not a move: a position that move() gave before the window was shown stays one of the frame.
    const bool framePosition = m_d->framePositionPending;
    setGeometry(QRect(geometry().topLeft(), size));
    m_d->framePositionPending = framePosition;
}

/*!
    \fn void QWidget::resize(int w, int h)
    \overload

    Resizes the widget to \a w by \a h pixels.
*/

/*!
    Returns the minimum size that was set with setMinimumSize(), (0, 0) by default. A layout never makes
    the widget smaller than its minimum size.

    \sa minimumSizeHint()
*/
QSize QWidget::minimumSize() const { return m_d->minimumSize; }

/*!
    Returns the maximum size that was set with setMaximumSize(). It is very large by default.
*/
QSize QWidget::maximumSize() const { return m_d->maximumSize; }

/*!
    Sets the minimum size of the widget to \a size. The widget grows if it is smaller.

    \sa minimumSize()
*/
void QWidget::setMinimumSize(const QSize &size) {
    m_d->minimumSize = size;
    syncSizeLimits(this);
    if (width() < size.width() || height() < size.height())
        resize(QtPrivate::expandedTo(this->size(), size));
    updateGeometry();
}

/*!
    \fn void QWidget::setMinimumSize(int minw, int minh)
    \overload

    Sets the minimum size to \a minw by \a minh pixels.
*/

/*!
    Sets the maximum size of the widget to \a size. The widget shrinks if it is larger.

    \sa maximumSize()
*/
void QWidget::setMaximumSize(const QSize &size) {
    m_d->maximumSize = size;
    syncSizeLimits(this);
    if (width() > size.width() || height() > size.height())
        resize(QtPrivate::boundedTo(this->size(), size));
    updateGeometry();
}

/*!
    \fn void QWidget::setMaximumSize(int maxw, int maxh)
    \overload

    Sets the maximum size to \a maxw by \a maxh pixels.
*/

/*!
    Sets both the minimum and the maximum size to \a size, so that the widget has exactly this size.
*/
void QWidget::setFixedSize(const QSize &size) {
    m_d->minimumSize = size;
    m_d->maximumSize = size;
    syncSizeLimits(this);
    resize(size);
    updateGeometry();
}

/*!
    \fn void QWidget::setFixedSize(int w, int h)
    \overload

    Sets the size to exactly \a w by \a h pixels.
*/

/*!
    Sets the minimum and the maximum width to \a w.
*/
void QWidget::setFixedWidth(int w) {
    m_d->minimumSize.setWidth(w);
    m_d->maximumSize.setWidth(w);
    syncSizeLimits(this);
    resize(w, height());
    updateGeometry();
}

/*!
    Sets the minimum width to \a minw, and keeps the minimum height.

    \sa setMinimumSize()
*/
void QWidget::setMinimumWidth(int minw) { setMinimumSize(QSize(minw, minimumSize().height())); }

/*!
    Sets the minimum height to \a minh, and keeps the minimum width.

    \sa setMinimumSize()
*/
void QWidget::setMinimumHeight(int minh) { setMinimumSize(QSize(minimumSize().width(), minh)); }

/*!
    Sets the maximum width to \a maxw, and keeps the maximum height.

    \sa setMaximumSize()
*/
void QWidget::setMaximumWidth(int maxw) { setMaximumSize(QSize(maxw, maximumSize().height())); }

/*!
    \fn int QWidget::minimumWidth() const
    \since 6.0

    Returns the smallest width of the widget.
*/

/*!
    \fn int QWidget::minimumHeight() const
    \since 6.0

    Returns the smallest height of the widget.
*/

/*!
    \fn int QWidget::maximumWidth() const
    \since 6.0

    Returns the largest width of the widget.
*/

/*!
    \fn int QWidget::maximumHeight() const
    \since 6.0

    Returns the largest height of the widget.
*/

/*!
    Sets the maximum height to \a maxh, and keeps the maximum width.

    \sa setMaximumSize()
*/
void QWidget::setMaximumHeight(int maxh) { setMaximumSize(QSize(maximumSize().width(), maxh)); }

/*!
    Sets the minimum and the maximum height to \a h.
*/
void QWidget::setFixedHeight(int h) {
    m_d->minimumSize.setHeight(h);
    m_d->maximumSize.setHeight(h);
    syncSizeLimits(this);
    resize(width(), h);
    updateGeometry();
}

/*!
    Returns the size that the widget would like to have. Layouts use it, together with
    sizePolicy(). The default is the size hint of the widget's layout, or an invalid size if there
    is none. Reimplement it in a custom widget.

    \sa minimumSizeHint(), updateGeometry()
*/
QSize QWidget::sizeHint() const {
    if (!m_d->layout)
        return QSize(-1, -1);
    const QMargins &m = m_d->contentsMargins;
    const QWidget *bar = m_d->layout->menuBar();
    const int barHeight = bar && !bar->isHidden() ? bar->sizeHint().height() : 0;
    return m_d->layout->sizeHint() + QSize(m.left() + m.right(), m.top() + m.bottom() + barHeight);
}

/*!
    Returns the smallest size at which the widget is still usable. The default is the minimum size of
    the widget's layout, or an invalid size if there is none.

    \sa sizeHint()
*/
QSize QWidget::minimumSizeHint() const {
    if (!m_d->layout)
        return QSize(-1, -1);
    const QMargins &m = m_d->contentsMargins;
    const QWidget *bar = m_d->layout->menuBar();
    const int barHeight = bar && !bar->isHidden() ? bar->sizeHint().height() : 0;
    return m_d->layout->minimumSize() + QSize(m.left() + m.right(), m.top() + m.bottom() + barHeight);
}

/*!
    Returns the size policy, which tells layouts how the widget may be resized. The default is
    Preferred in both directions.

    \sa setSizePolicy()
*/
QSizePolicy QWidget::sizePolicy() const { return m_d->sizePolicy; }

/*!
    Sets the size policy to \a policy.

    \sa sizePolicy()
*/
void QWidget::setSizePolicy(QSizePolicy policy) {
    if (m_d->sizePolicy == policy)
        return;
    m_d->sizePolicy = policy;
    updateGeometry();
}

/*!
    \fn void QWidget::setSizePolicy(QSizePolicy::Policy horizontal, QSizePolicy::Policy vertical)
    \overload

    Sets the size policy to \a horizontal and \a vertical.
*/

/*!
    Resizes the widget to its size hint (at least its minimum size hint). Nothing happens if the widget has no size hint.

    \sa sizeHint()
*/
void QWidget::adjustSize() {
    QSize s = sizeHint();
    if (!s.isValid())
        return;
    const QSize minimum = minimumSizeHint();
    if (minimum.isValid())
        s = QtPrivate::expandedTo(s, minimum);
    if (hasHeightForWidth()) {
        if (const int height = heightForWidth(s.width()); height >= 0)
            s.setHeight(std::max(height, std::max(0, minimum.height())));
    }
    resize(s);
}

/*!
    Tells the layout that contains the widget that its size hint, minimum size or size policy
    changed, so that the layout does its work again.
*/
void QWidget::updateGeometry() {
    QtPrivate::LayoutMemo::forget(); // a layout pass under way asked for hints that this changes
    if (m_d->destroying)
        return;
    if (QWidget *p = WidgetAccess::up(this); p && !p->m_d->destroying) {
        if (p->m_d->layout)
            p->m_d->layout->invalidate();
        if (p->m_d->childChanged)
            p->m_d->childChanged(this);
    }
}

/*!
    Returns \a pos, a point in the widget, as a point on the screen.

    \sa mapFromGlobal()
*/
QPoint QWidget::mapToGlobal(const QPoint &pos) const {
    const QWidget *top = window();
    return pos + WidgetAccess::windowOffset(this) + top->geometry().topLeft();
}

/*!
    Returns \a pos, a point on the screen, as a point in the widget.

    \sa mapToGlobal()
*/
QPoint QWidget::mapFromGlobal(const QPoint &pos) const {
    const QWidget *top = window();
    return pos - WidgetAccess::windowOffset(this) - top->geometry().topLeft();
}

/*!
    \overload
*/
QPointF QWidget::mapToGlobal(const QPointF &pos) const {
    const QWidget *top = window();
    return pos + QPointF(WidgetAccess::windowOffset(this) + top->geometry().topLeft());
}

/*!
    \overload
*/
QPointF QWidget::mapFromGlobal(const QPointF &pos) const {
    const QWidget *top = window();
    return pos - QPointF(WidgetAccess::windowOffset(this) + top->geometry().topLeft());
}

/*!
    \fn QPoint QWidget::mapToParent(const QPoint &pos) const

    Returns \a pos, a point in the widget, as a point in its parent.
*/

/*!
    \fn QPoint QWidget::mapFromParent(const QPoint &pos) const

    Returns \a pos, a point in the parent, as a point in the widget.
*/

/*!
    Returns \a pos, a point in the widget, as a point in \a parent, which must be an ancestor.
*/
QPoint QWidget::mapTo(const QWidget *parent, const QPoint &pos) const {
    QPoint p = pos;
    for (const QWidget *w = this; w && w != parent; w = w->parentWidget())
        p += w->geometry().topLeft();
    return p;
}

/*!
    Returns \a pos, a point in \a parent, which must be an ancestor, as a point in the widget.
*/
QPoint QWidget::mapFrom(const QWidget *parent, const QPoint &pos) const {
    QPoint p = pos;
    for (const QWidget *w = this; w && w != parent; w = w->parentWidget())
        p -= w->geometry().topLeft();
    return p;
}

/*!
    Returns the visible child widget at \a pos, in the coordinates of the widget. It is the deepest one that
    contains the point. Returns \c nullptr if there is none.
*/
QWidget *QWidget::childAt(const QPoint &pos) const {
    QWidget *found = WidgetAccess::widgetAt(const_cast<QWidget *>(this), pos);
    return found == this ? nullptr : found;
}

/*!
    \fn QWidget *QWidget::childAt(int x, int y) const
    \overload

    Returns the child widget at (\a x, \a y).
*/

/*!
    Returns the parent widget, or \c nullptr for a window.

    \sa window()
*/
QWidget *QWidget::parentWidget() const { return dynamic_cast<QWidget *>(parent()); }

/*!
    Makes \a parent the parent of the widget, or makes the widget a window if \a parent is \c nullptr. The
    widget becomes hidden; call show() to show it again. As in Qt the kind of window is dropped from the window
    flags, so a dialog given a parent this way becomes a child widget; setParent() with flags keeps it a window.
*/
void QWidget::setParent(QWidget *parent) {
    setParent(parent, m_d->windowFlags & ~Qt::WindowFlags(Qt::WindowType_Mask));
}

/*!
    \overload

    Makes \a parent the parent of the widget and sets the window flags to \a f. With Qt::Window in \a f the widget is
    a window of its own, with a parent.

    \sa windowFlags()
*/
void QWidget::setParent(QWidget *parent, Qt::WindowFlags f) {
    if (parent == parentWidget() && f == m_d->windowFlags)
        return;
    const bool wasWindow = isWindow();
    if (QWidget *old = WidgetAccess::up(this)) {
        if (old->m_d->layout)
            old->m_d->layout->removeWidget(this);
    }
    if (m_d->modality != Qt::NonModal)
        WidgetAccess::modalHidden(this);
    WidgetAccess::clearReferences(this);
    if (m_d->window) {
        m_d->window->detach();
        m_d->window.reset();
    }
    if (wasWindow)
        WidgetAccess::unregisterTopLevel(this);
    bool wasShown = isVisible();
    QObject::setParent(parent);
    m_d->windowFlags = f;
    if (isWindow())
        WidgetAccess::registerTopLevel(this);
    m_d->hiddenExplicitly = false;
    m_d->pendingShow = !isWindow() && parent->isVisible();
    if (wasShown && !isWindow())
        update();
    if (!isWindow() && parent->m_d->layout)
        parent->m_d->layout->invalidate();
    if (QtPrivate::styleSheetsInUse() && m_d->polished)
        WidgetAccess::polishStyleSheetTree(this);
    QEvent change(QEvent::ParentChange);
    QCoreApplication::sendEvent(this, &change);
}

/*!
    Returns the window that contains the widget: its top-level ancestor, or the widget itself if it is a window.

    \sa isWindow()
*/
QWidget *QWidget::window() const {
    const QWidget *w = this;
    while (!w->isWindow())
        w = w->parentWidget();
    return const_cast<QWidget *>(w);
}

/*!
    Returns \c true if the widget is a window: it has no parent, or its window flags have Qt::Window.

    \sa window(), windowFlags()
*/
bool QWidget::isWindow() const { return !parentWidget() || (m_d->windowFlags & Qt::Window); }

/*!
    Returns \c true if \a child is a descendant of this widget within the same window; otherwise returns
    \c false. A widget is not its own ancestor.
*/
bool QWidget::isAncestorOf(const QWidget *child) const {
    while (child) {
        if (child->isWindow())
            return false;
        child = child->parentWidget();
        if (child == this)
            return true;
    }
    return false;
}

/*!
    Returns the window flags of the widget: the kind of window it is and the hints for its decoration. A widget has
    none, Qt::Widget, unless they were given to the constructor, setParent() or setWindowFlags().

    \sa setWindowFlags(), windowType()
*/
Qt::WindowFlags QWidget::windowFlags() const { return m_d->windowFlags; }

/*!
    Turns the window \a flag on if \a on is \c true, or off, keeping the other flags; see setWindowFlags().

    \sa windowFlags()
*/
void QWidget::setWindowFlag(Qt::WindowType flag, bool on) {
    const Qt::WindowFlags flags = windowFlags();
    setWindowFlags(on ? flags | flag : flags & ~Qt::WindowFlags(flag));
}

/*!
    Sets the window flags of the widget to \a type. Making a child widget a window, or a window with a parent a
    child, hides it, as setParent() does; call show() to show it again.

    \sa windowFlags()
*/
void QWidget::setWindowFlags(Qt::WindowFlags type) {
    if (QWidget *p = parentWidget(); p && bool(type & Qt::Window) != bool(m_d->windowFlags & Qt::Window)) {
        setParent(p, type);
        return;
    }
    m_d->windowFlags = type;
    if (m_d->window)
        m_d->window->setFlags(type);
}

/*!
    Returns the style sheet set with setStyleSheet().

    \sa setStyleSheet()
*/
QString QWidget::styleSheet() const { return m_d->styleSheet; }

/*!
    Sets the style sheet of the widget to \a styleSheet and sends a StyleChange event. Declarations without a
    selector apply to the widget and everything in it; rules choose by class, \c{#objectName}, ancestor and the
    states \c :hover, \c :pressed, \c :checked, \c :disabled, \c :enabled and \c :focus.

    \code
    label->setStyleSheet("QLabel { color: white; background-color: #DC3545;"
                         " padding: 3px 8px; border-radius: 3px; font-weight: bold; }");
    \endcode

    Nt understands \c color, \c background and \c background-color (a color), \c border, \c border-color,
    \c border-width, \c border-radius, \c padding, \c font-family, \c font-size, \c font-style and
    \c font-weight, and ignores other properties, sub-controls (\c ::item) and attribute selectors. Backgrounds and
    borders are drawn for plain widgets, frames and labels, push buttons, dialogs, main windows, status bars and
    widgets with Qt::WA_StyledBackground. Colors, fonts and margins are given to a widget when its sheet or parent
    changes, or when it is first shown, so a later change of its object name does not count.

    \sa styleSheet()
*/
void QWidget::setStyleSheet(const QString &styleSheet) {
    if (m_d->styleSheet == styleSheet)
        return;
    m_d->styleSheet = styleSheet;
    QtPrivate::noteStyleSheet(styleSheet);
    if (QtPrivate::styleSheetsInUse())
        WidgetAccess::polishStyleSheetTree(this);
    QEvent event(QEvent::StyleChange);
    QCoreApplication::sendEvent(this, &event);
}

/*!
    Returns the kind of window the widget is: the part of windowFlags() that Qt::WindowType_Mask selects.

    \sa windowFlags()
*/
Qt::WindowType QWidget::windowType() const {
    return static_cast<Qt::WindowType>(static_cast<int>(m_d->windowFlags & Qt::WindowType_Mask));
}

/*!
    Returns which windows the widget blocks the input of while it is a window that is shown. The default is
    Qt::NonModal.

    \sa setWindowModality(), isModal()
*/
Qt::WindowModality QWidget::windowModality() const { return m_d->modality; }

/*!
    Sets which windows the widget blocks the input of while it is a window that is shown to \a windowModality. A
    modal window blocks the mouse, the keyboard and closing for the windows it blocks; they are still painted.

    \sa windowModality(), QApplication::activeModalWidget()
*/
void QWidget::setWindowModality(Qt::WindowModality windowModality) {
    if (m_d->modality == windowModality)
        return;
    const bool shown = isWindow() && isVisible();
    if (shown && m_d->modality != Qt::NonModal)
        WidgetAccess::modalHidden(this);
    m_d->modality = windowModality;
    if (m_d->window) {
        m_d->window->setProperty("_nt_modal", windowModality != Qt::NonModal);
        if (QPlatformWindow *platform = QtPrivate::GuiAccess::platformWindow(m_d->window.get()))
            platform->setModal(windowModality != Qt::NonModal);
    }
    if (shown && windowModality != Qt::NonModal)
        WidgetAccess::modalShown(this);
}

/*!
    \fn bool QWidget::isModal() const

    Returns \c true if windowModality() is not Qt::NonModal.

    \sa setWindowModality()
*/

/*!
    Returns the QWindow of the window that contains the widget, or \c nullptr if it has not been shown yet.
*/
QWindow *QWidget::windowHandle() const { return window()->m_d->window.get(); }

/*!
    Returns the native handle of the widget's window, making the native window if it has none yet. Nt has no
    native child widgets, so a child returns the handle of its window. Returns 0 without a window system.

    \sa windowHandle()
*/
WId QWidget::winId() const {
    QWidget *top = window();
    if (top->m_d->proxyUpdate)
        return 0;
    ensureWindow(top);
    top->m_d->window->create();
    return top->m_d->window->winId();
}

/*!
    Returns the screen the widget is on: the one set with setScreen(), or the screen of its window, or the
    primary screen.

    \sa setScreen()
*/
QScreen *QWidget::screen() const {
    const QWidget *top = window();
    if (top->m_d->window)
        return top->m_d->window->screen();
    return top->m_d->screen ? top->m_d->screen : QGuiApplication::primaryScreen();
}

/*!
    Puts the window of the widget on \a screen. For a window that is not shown yet, it is shown there.

    \sa screen()
*/
void QWidget::setScreen(QScreen *screen) {
    QWidget *top = window();
    top->m_d->screen = screen;
    if (top->m_d->window)
        top->m_d->window->setScreen(screen);
}

/*!
    Returns \c true if the widget is a window that showFullScreen() made cover its screen.

    \sa showFullScreen(), showNormal()
*/
bool QWidget::isFullScreen() const { return isWindow() && m_d->window && m_d->window->isFullScreen(); }

/*!
    Shows the widget, a window, covering its screen. A child widget is just shown.

    \sa showNormal(), isFullScreen()
*/
void QWidget::showFullScreen() {
    if (isWindow() && !m_d->proxyUpdate) {
        if (!(windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)))
            m_d->normalGeometry = geometry();
        ensureWindow(this);
        QtPrivate::GuiAccess::setFullScreen(m_d->window.get(), true);
    }
    show();
}

/*!
    Shows the widget, leaving full screen, maximized or minimized if it was in one of them.

    \sa showFullScreen(), showMaximized()
*/
void QWidget::showNormal() {
    if (isWindow() && m_d->window)
        QtPrivate::GuiAccess::setWindowStates(m_d->window.get(), Qt::WindowNoState);
    show();
}

/*!
    Shows the widget, a window, maximized: taking the room of its screen that the panels of the desktop leave. A
    child widget is just shown.

    \sa showNormal(), isMaximized()
*/
void QWidget::showMaximized() {
    setWindowState(Qt::WindowMaximized);
    show();
}

/*!
    Shows the widget, a window, minimized, where the platform can minimize windows. A child widget is just shown.

    \sa showNormal(), isMinimized()
*/
void QWidget::showMinimized() {
    setWindowState(Qt::WindowMinimized);
    show();
}

/*!
    Returns \c true if the widget is a window that is maximized.

    \sa showMaximized(), windowState()
*/
bool QWidget::isMaximized() const { return windowState().testFlag(Qt::WindowMaximized); }

/*!
    Returns \c true if the widget is a window that is minimized.

    \sa showMinimized(), windowState()
*/
bool QWidget::isMinimized() const { return windowState().testFlag(Qt::WindowMinimized); }

/*!
    Returns the state of the widget's window: minimized, maximized or full screen, or Qt::WindowNoState. A child
    widget has no state.

    \sa setWindowState()
*/
Qt::WindowStates QWidget::windowState() const {
    return isWindow() && m_d->window ? m_d->window->windowStates() : Qt::WindowStates(Qt::WindowNoState);
}

/*!
    Sets the state of the widget, a window, to \a state, which takes effect now if it is shown and otherwise when it
    is shown. A child widget has no state.

    \sa windowState(), showMaximized()
*/
void QWidget::setWindowState(Qt::WindowStates state) {
    if (!isWindow() || m_d->proxyUpdate)
        return;
    if (!(windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)) &&
        (state & (Qt::WindowMaximized | Qt::WindowFullScreen)))
        m_d->normalGeometry = geometry();
    ensureWindow(this);
    QtPrivate::GuiAccess::setWindowStates(m_d->window.get(), state);
}

/*!
    \since 6.0

    Returns the icon of the window of the widget: the one setWindowIcon() set on it, or else the icon of the
    application.

    \sa setWindowIcon(), QGuiApplication::windowIcon()
*/
QIcon QWidget::windowIcon() const {
    const QWidget *top = window();
    return top->m_d->icon.isNull() ? QGuiApplication::windowIcon() : top->m_d->icon;
}

/*!
    \since 6.0

    Sets the icon of the window of the widget to \a icon, which the window system shows in the task bar and title
    bar.
*/
void QWidget::setWindowIcon(const QIcon &icon) {
    QWidget *top = window();
    top->m_d->icon = icon;
    if (top->m_d->window)
        top->m_d->window->setIcon(icon);
    QEvent change(QEvent::WindowIconChange);
    QCoreApplication::sendEvent(top, &change);
    emit top->windowIconChanged(icon);
}

/*!
    Returns the window title of the widget, which is only used when the widget is a window.

    \sa setWindowTitle()
*/
QString QWidget::windowTitle() const { return m_d->title; }

/*!
    Sets the window title to \a title.

    \sa windowTitle()
*/
void QWidget::setWindowTitle(const QString &title) {
    if (m_d->title == title)
        return;
    m_d->title = title;
    if (m_d->window)
        m_d->window->setTitle(WidgetAccess::shownTitle(this));
    QEvent change(QEvent::WindowTitleChange);
    QCoreApplication::sendEvent(this, &change);
    emit windowTitleChanged(title);
    if (isWindow())
        QtPrivate::notifyAccessible(this, QAccessible::NameChanged);
}

/*!
    Returns \c true if the window that contains the widget is the active window.

    \sa activateWindow()
*/
bool QWidget::isActiveWindow() const {
    const QWidget *top = window();
    return top->m_d->window && top->m_d->window->isActive();
}

/*!
    Asks the window system to make the window that contains the widget the active window.

    \sa isActiveWindow()
*/
void QWidget::activateWindow() {
    QWidget *top = window();
    if (top->m_d->window)
        top->m_d->window->requestActivate();
}

/*!
    Returns \c true if the widget is shown: it, and all its ancestors, are shown, and the window is visible.

    \sa isHidden(), setVisible()
*/
bool QWidget::isVisible() const {
    if (isWindow()) {
        if (m_d->proxyUpdate)
            return !m_d->hiddenExplicitly;
        if (m_d->shownOffscreen)
            return true;
        return m_d->window && m_d->window->isVisible();
    }
    return !m_d->hiddenExplicitly && !m_d->pendingShow && parentWidget()->isVisible();
}

/*!
    \since 6.0

    Returns \c true if the widget would show when \a ancestor shows: no widget between it and \a ancestor is
    hidden. A widget that is not inside \a ancestor returns \c false; with a \c nullptr \a ancestor, the widget
    asks about its window.

    \sa isVisible(), isHidden()
*/
bool QWidget::isVisibleTo(const QWidget *ancestor) const {
    for (const QWidget *w = this; w; w = w->parentWidget()) {
        if (w == ancestor)
            return true;
        if (w->isHidden())
            return false;
        if (w->isWindow())
            return ancestor == nullptr;
    }
    return ancestor == nullptr;
}

/*!
    Returns \c true if the widget is hidden: hide() was called, or it was not shown yet.
    This is not the same as the opposite of isVisible(), because a widget under a hidden parent is not visible but not hidden.

    \sa isVisible()
*/
bool QWidget::isHidden() const {
    if (isWindow() && m_d->proxyUpdate)
        return m_d->hiddenExplicitly;
    if (isWindow())
        return !(m_d->window && m_d->window->isVisible());
    return m_d->hiddenExplicitly || m_d->pendingShow;
}

/*!
    Makes sure that the style has polished the widget and its children: calls QStyle::polish() for each of them that
    it has not polished yet and sends it a QEvent::Polish. The widget does this itself before it is first shown, so
    call it only to see the polished widget earlier, for example to read its size hint.

    \sa QStyle::polish()
*/
void QWidget::ensurePolished() const {
    auto *self = const_cast<QWidget *>(this); // NOLINT(cppcoreguidelines-pro-type-const-cast): Qt's signature
    if (!m_d->polished) {
        m_d->polished = true;
        style()->polish(self);
        if (QtPrivate::styleSheetsInUse())
            WidgetAccess::polishStyleSheet(self);
        QEvent polish(QEvent::Polish);
        QCoreApplication::sendEvent(self, &polish);
    }
    for (QObject *child : children()) {
        if (auto *w = qobject_cast<QWidget *>(child); w && !w->isWindow())
            w->ensurePolished();
    }
}

/*!
    Shows the widget if \a visible is \c true, and hides it otherwise. Showing a window creates the native
    window the first time and gives it its size hint as the size if no size was set.

    \sa show(), hide()
*/

void QWidget::setVisible(bool visible) {
    if (visible)
        ensurePolished();
    if (isWindow() && m_d->proxyUpdate) {
        const bool was = !m_d->hiddenExplicitly;
        m_d->hiddenExplicitly = !visible;
        if (visible && !was) {
            WidgetAccess::activateLayout(this);
            WidgetAccess::sendShowEvents(this);
        }
        m_d->proxyUpdate(QRegion(rect()));
        return;
    }
    if (isWindow() && (m_d->shownOffscreen || (visible && testAttribute(Qt::WA_DontShowOnScreen)))) {
        // Shown to the application only: show events and layout, but no window on the screen.
        m_d->hiddenExplicitly = !visible;
        if (visible == m_d->shownOffscreen)
            return;
        m_d->shownOffscreen = visible;
        if (visible) {
            if (!m_d->geometrySet)
                adjustSize();
            WidgetAccess::activateLayout(this);
            WidgetAccess::sendShowEvents(this);
        } else {
            WidgetAccess::sendHideEvents(this);
        }
        return;
    }
    if (isWindow()) {
        if (visible) {
            m_d->hiddenExplicitly = false;
            ensureWindow(this);
            // A window with a parent, such as a dialog, is kept above the window of its parent.
            if (QWidget *p = parentWidget())
                m_d->window->setTransientParent(p->window()->windowHandle());
            if (m_d->window->isVisible())
                return;
            // As in Qt, the window is visible to its widgets from here: what show events and layouts change
            // reaches them now, not later.
            m_d->showing = true;
            if (!m_d->geometrySet)
                adjustSize();
            syncSizeLimits(this); // the layout has its widgets by now
            QtPrivate::GuiAccess::setFramePosition(m_d->window.get(), m_d->framePositionPending);
            m_d->framePositionPending = false;
            m_d->window->setGeometry(m_d->geometry);
            WidgetAccess::activateLayout(this);
            WidgetAccess::sendShowEvents(this);
            m_d->window->show();
            m_d->showing = false;
        } else {
            m_d->hiddenExplicitly = true;
            if (m_d->window)
                m_d->window->hide();
        }
        return;
    }
    // Showing a widget that is shown, or hiding one that is hidden, changes nothing, as in Qt. A layout that shows its
    // widgets each time it places them (QMainWindow does, for the tabs of its dock widgets) would otherwise ask for
    // itself again, and repaint, without end.
    if (visible ? !m_d->hiddenExplicitly && !m_d->pendingShow : m_d->hiddenExplicitly)
        return;
    const bool wasVisible = isVisible();
    if (visible) {
        m_d->hiddenExplicitly = false;
        m_d->pendingShow = false;
        if (!wasVisible && isVisible())
            WidgetAccess::sendShowEvents(this);
        update();
    } else {
        m_d->hiddenExplicitly = true;
        if (wasVisible) {
            // A hidden widget cannot keep the keyboard focus.
            QWidget *top = window();
            for (QWidget *f = top->m_d->focusChild; f; f = WidgetAccess::up(f)) {
                if (f == this) {
                    WidgetAccess::setFocusWidget(top, nullptr);
                    break;
                }
            }
            WidgetAccess::sendHideEvents(this);
            parentWidget()->update(geometry());
        }
    }
    updateGeometry();
}

/*!
    Shows the widget. This is the same as \c{setVisible(true)}.

    \sa hide()
*/
void QWidget::show() { setVisible(true); }

/*!
    Hides the widget. This is the same as \c{setVisible(false)}.

    \sa show()
*/
void QWidget::hide() { setVisible(false); }

/*!
    Closes the widget. For a window this sends a close event, which the window can ignore, and returns
    whether the window closed. A child widget is hidden. The application quits when its last window is closed
    (see QGuiApplication::quitOnLastWindowClosed()).

    \sa closeEvent()
*/
bool QWidget::close() {
    if (!isWindow()) {
        hide();
        if (testAttribute(Qt::WA_DeleteOnClose))
            deleteLater();
        return true;
    }
    if (m_d->window)
        return m_d->window->close();
    // A window that was never shown has nothing to close, but is still deleted if it asks for that.
    if (testAttribute(Qt::WA_DeleteOnClose))
        deleteLater();
    return true;
}

/*!
    Raises the widget above its siblings, or asks the window system to put a window in front of the others.

    \sa lower()
*/
void QWidget::raise() {
    if (QWidget *p = WidgetAccess::up(this)) {
        QObject::setParent(nullptr);
        QObject::setParent(p);
        // An open popup, a menu with its submenus, is part of its window in Nt: it stays above the widget that was
        // raised, as a popup window does (a main window raises the tabs of its dock widgets when it lays them out).
        const QWidget *top = window();
        QWidget *popup = top->m_d->window ? top->m_d->window->popup() : nullptr;
        const auto inPopup = [popup](const QWidget *w) {
            for (; w; w = w->m_d->popupParent.data())
                if (w == popup)
                    return true;
            return false;
        };
        if (popup && popup->isVisible() && !inPopup(this)) {
            const QObjectList siblings = p->children(); // a copy: the order changes below
            for (QObject *child : siblings) {
                auto *w = dynamic_cast<QWidget *>(child);
                if (w && w != this && w->isVisible() && inPopup(w)) {
                    w->QObject::setParent(nullptr);
                    w->QObject::setParent(p);
                    w->update();
                }
            }
        }
        update();
    } else if (m_d->window) {
        m_d->window->raise();
    }
}

/*!
    Lowers the widget below its siblings. Nothing happens for a window.

    \sa raise()
*/
void QWidget::lower() {
    QWidget *p = WidgetAccess::up(this);
    if (!p)
        return;
    const QObjectList siblings = p->children();
    for (QObject *c : siblings) {
        if (c != this && dynamic_cast<QWidget *>(c)) {
            c->setParent(nullptr);
            c->setParent(p);
        }
    }
    update();
}

/*!
    Returns \c true if the widget is enabled, which it is unless setEnabled(false) was called on it or
    on an ancestor. A disabled widget does not get mouse and keyboard events and is drawn with the disabled colors.

    \sa setEnabled()
*/
bool QWidget::isEnabled() const {
    for (const QWidget *w = this; w; w = WidgetAccess::up(w))
        if (w->m_d->disabled)
            return false;
    return true;
}

/*!
    Enables the widget if \a enabled is \c true, and disables it, with its children, otherwise.

    \sa isEnabled()
*/
void QWidget::setEnabled(bool enabled) {
    if (m_d->disabled == !enabled)
        return;
    m_d->disabled = !enabled;
    std::vector<QWidget *> all{this};
    for (std::size_t i = 0; i < all.size(); ++i)
        for (QWidget *c : WidgetAccess::childWidgets(all[i]))
            all.push_back(c);
    for (QWidget *w : all) {
        QEvent change(QEvent::EnabledChange);
        QCoreApplication::sendEvent(w, &change);
    }
    if (QAccessible::isActive()) {
        QAccessible::State changed;
        changed.disabled = true;
        QAccessibleStateChangeEvent event(this, changed);
        QAccessible::updateAccessibility(&event);
    }
}

/*!
    \fn void QWidget::setDisabled(bool disable)

    Disables the widget if \a disable is \c true, and enables it otherwise.

    \sa setEnabled()
*/

/*!
    Returns the palette of the widget: the one set with setPalette(), or else the one of its parent, or the
    application palette.

    \sa setPalette()
*/
const QPalette &QWidget::palette() const {
    for (const QWidget *w = this; w; w = WidgetAccess::up(w))
        if (w->m_d->paletteSet)
            return w->m_d->palette;
    m_d->palette = QApplication::palette();
    return m_d->palette;
}

/*!
    Sets the palette of the widget to \a palette. Children that have no palette of their own use it too.

    \sa palette()
*/
void QWidget::setPalette(const QPalette &palette) {
    m_d->palette = palette;
    m_d->paletteSet = true;
    std::vector<QWidget *> all{this};
    for (std::size_t i = 0; i < all.size(); ++i)
        for (QWidget *c : WidgetAccess::childWidgets(all[i]))
            if (!c->m_d->paletteSet)
                all.push_back(c);
    for (QWidget *w : all) {
        QEvent change(QEvent::PaletteChange);
        QCoreApplication::sendEvent(w, &change);
    }
}

/*!
    Returns the font of the widget: the one set with setFont(), or else the one of its parent, or the
    application font.

    \sa setFont()
*/
const QFont &QWidget::font() const {
    for (const QWidget *w = this; w; w = WidgetAccess::up(w))
        if (w->m_d->fontSet)
            return w->m_d->font;
    m_d->font = QGuiApplication::font();
    return m_d->font;
}

/*!
    Sets the font of the widget to \a font. Children that have no font of their own use it too.

    \sa font()
*/
void QWidget::setFont(const QFont &font) {
    m_d->font = font;
    m_d->fontSet = true;
    std::vector<QWidget *> all{this};
    for (std::size_t i = 0; i < all.size(); ++i)
        for (QWidget *c : WidgetAccess::childWidgets(all[i]))
            if (!c->m_d->fontSet)
                all.push_back(c);
    for (QWidget *w : all) {
        QEvent change(QEvent::FontChange);
        QCoreApplication::sendEvent(w, &change);
    }
}

/*!
    \fn QFontMetrics QWidget::fontMetrics() const

    Returns the metrics of the widget's font.
*/

/*!
    Returns the style that draws the widget: the one set with setStyle() or the application style.

    \sa setStyle()
*/
QStyle *QWidget::style() const { return m_d->style ? m_d->style : QApplication::style(); }

/*!
    Sets the style of the widget to \a style, which the widget does not own and which must outlive it. A
    \c nullptr restores the application style. The style of the children is not changed.

    \sa style()
*/
void QWidget::setStyle(QStyle *style) {
    QStyle *old = this->style();
    if (m_d->polished)
        old->unpolish(this);
    m_d->style = style;
    if (m_d->polished)
        this->style()->polish(this);
    QEvent change(QEvent::StyleChange);
    QCoreApplication::sendEvent(this, &change);
}

/*!
    Returns whether the widget paints its background with the Window color of its palette before painting itself. It
    is always done for windows. The default is \c false.

    \sa setAutoFillBackground()
*/
bool QWidget::autoFillBackground() const { return m_d->autoFill; }

/*!
    Sets whether the widget fills its background to \a enabled.

    \sa autoFillBackground()
*/
void QWidget::setAutoFillBackground(bool enabled) {
    m_d->autoFill = enabled;
    update();
}

/*!
    Returns the focus policy of the widget, which is Qt::NoFocus by default.

    \sa setFocusPolicy()
*/
Qt::FocusPolicy QWidget::focusPolicy() const { return m_d->focusPolicy; }

/*!
    Sets the focus policy to \a policy, which says how the widget gets the keyboard focus.

    \sa focusPolicy()
*/
void QWidget::setFocusPolicy(Qt::FocusPolicy policy) { m_d->focusPolicy = policy; }

/*!
    Returns \c true if the widget has the keyboard focus: it is the focus widget of an active window.

    \sa setFocus()
*/
bool QWidget::hasFocus() const {
    const QWidget *w = this;
    while (w->m_d->focusProxy)
        w = w->m_d->focusProxy.data();
    const QWidget *top = w->window();
    return top->m_d->focusChild == w && top->isActiveWindow();
}

/*!
    Returns the widget that has the focus in the window that contains this widget, or \c nullptr.
*/
QWidget *QWidget::focusWidget() const { return window()->m_d->focusChild; }

/*!
    Gives the keyboard focus to the widget. If the window is not active, the widget gets the focus when the window is
    activated. The widget receives a focus-in event, and the widget that had the focus a focus-out event.

    \sa hasFocus(), clearFocus()
*/
void QWidget::setFocus() {
    QWidget *w = this;
    while (w->m_d->focusProxy)
        w = w->m_d->focusProxy.data();
    WidgetAccess::setFocusWidget(w->window(), w);
}

/*!
    Takes the keyboard focus away from the widget, if it has it.

    \sa setFocus()
*/
void QWidget::clearFocus() {
    QWidget *top = window();
    if (top->m_d->focusChild == this)
        WidgetAccess::setFocusWidget(top, nullptr);
}

/*!
    Moves the focus to the next widget in the window that accepts focus by tabbing, or to the previous one if \a next is
    \c false, and returns \c true if it did. The order is the one in which the widgets were created.
    The focus wraps around.
*/
bool QWidget::focusNextPrevChild(bool next) {
    QWidget *top = window();
    const std::vector<QWidget *> chain = WidgetAccess::tabChain(top);
    if (chain.empty())
        return false;
    QWidget *current = top->m_d->focusChild ? top->m_d->focusChild.data() : this;
    const auto it = std::find(chain.begin(), chain.end(), current);
    std::size_t index = 0;
    if (it != chain.end()) {
        const std::size_t at = static_cast<std::size_t>(it - chain.begin());
        index = next ? (at + 1) % chain.size() : (at + chain.size() - 1) % chain.size();
    } else if (!next) {
        index = chain.size() - 1;
    }
    if (chain[index] == current)
        return false;
    chain[index]->setFocus();
    return true;
}

/*!
    \fn bool QWidget::focusNextChild()

    Moves the focus to the next widget; see focusNextPrevChild().
*/

/*!
    \fn bool QWidget::focusPreviousChild()

    Moves the focus to the previous widget; see focusNextPrevChild().
*/

/*!
    Sets whether the widget gets mouse move events when no mouse button is down to \a enable. Without it, the
    widget only gets them while a button is pressed.

    \sa hasMouseTracking()
*/
void QWidget::setMouseTracking(bool enable) {
    m_d->mouseTracking = enable;
    QEvent change(QEvent::MouseTrackingChange);
    QCoreApplication::sendEvent(this, &change);
}

/*!
    Returns whether mouse tracking is on.

    \sa setMouseTracking()
*/
bool QWidget::hasMouseTracking() const { return m_d->mouseTracking; }

/*!
    Returns \c true if the mouse is over the widget and no other visible widget on top of it.
*/
bool QWidget::underMouse() const { return m_d->underMouse; }

/*!
    Returns the cursor that shows while the mouse is over the widget: its
    own if setCursor() gave it one, otherwise that of the nearest ancestor
    that has one, and the standard arrow if none has.

    \sa setCursor(), unsetCursor()
*/
QCursor QWidget::cursor() const {
    for (const QWidget *w = this; w; w = WidgetAccess::up(w)) {
        if (w->m_d->cursorSet)
            return w->m_d->cursor;
    }
    return QCursor();
}

/*!
    Sets the cursor that shows while the mouse is over the widget, and
    over its children that have no cursor of their own, to \a cursor. A
    text field has an I-beam and a link a pointing hand:

    \code
    link->setCursor(Qt::PointingHandCursor);
    \endcode

    An override cursor of the application shows instead for as long as
    there is one; see QGuiApplication::setOverrideCursor().

    \sa cursor(), unsetCursor(), Qt::WA_SetCursor
*/
void QWidget::setCursor(const QCursor &cursor) {
    m_d->cursor = cursor;
    m_d->cursorSet = true;
    QWidget *top = window();
    if (top->m_d->window)
        top->m_d->window->updateCursor();
    QEvent change(QEvent::CursorChange);
    QCoreApplication::sendEvent(this, &change);
}

/*!
    Takes the cursor of the widget away, so that the widget shows the
    cursor of its parent again.

    \sa setCursor()
*/
void QWidget::unsetCursor() {
    if (!m_d->cursorSet)
        return;
    m_d->cursorSet = false;
    m_d->cursor = QCursor();
    QWidget *top = window();
    if (top->m_d->window)
        top->m_d->window->updateCursor();
    QEvent change(QEvent::CursorChange);
    QCoreApplication::sendEvent(this, &change);
}

/*!
    Sets the attribute \a attribute of the widget if \a on is \c true, and
    clears it otherwise. Qt::WidgetAttribute lists the attributes and what
    they do. Several of them are other names for a property of the widget:
    setting Qt::WA_Disabled, Qt::WA_MouseTracking, Qt::WA_UpdatesDisabled or
    Qt::WA_WindowModified is the same as calling the function for it.

    \code
    auto *about = new AboutDialog(this);
    about->setAttribute(Qt::WA_DeleteOnClose);
    about->show();
    \endcode

    \sa testAttribute()
*/
void QWidget::setAttribute(Qt::WidgetAttribute attribute, bool on) {
    if (attribute < 0 || attribute >= Qt::WA_AttributeCount)
        return;
    switch (attribute) {
    case Qt::WA_Disabled:
        setEnabled(!on);
        return;
    case Qt::WA_MouseTracking:
        setMouseTracking(on);
        return;
    case Qt::WA_UpdatesDisabled:
        setUpdatesEnabled(!on);
        return;
    case Qt::WA_WindowModified:
        setWindowModified(on);
        return;
    case Qt::WA_TransparentForMouseEvents:
        m_d->mouseTransparent = on;
        return;
    case Qt::WA_UnderMouse:
        return; // only Nt knows where the mouse is
    case Qt::WA_SetPalette:
        m_d->paletteSet = on;
        return;
    case Qt::WA_SetFont:
        m_d->fontSet = on;
        return;
    case Qt::WA_SetCursor:
        if (!on)
            unsetCursor();
        else if (!m_d->cursorSet)
            setCursor(m_d->cursor);
        return;
    case Qt::WA_SetStyle:
        if (!on)
            setStyle(nullptr);
        return;
    case Qt::WA_TranslucentBackground:
        // As in Qt: a translucent widget paints no background of its own, so what is behind it shows.
        m_d->attributes.set(attribute, on);
        if (on)
            setAttribute(Qt::WA_NoSystemBackground);
        update();
        return;
    case Qt::WA_QuitOnClose:
        m_d->quitOnClose = on ? 1 : 0;
        if (m_d->window)
            QtPrivate::GuiAccess::setQuitOnClose(m_d->window.get(), on);
        return;
    default:
        m_d->attributes.set(attribute, on);
        if (attribute == Qt::WA_NoSystemBackground || attribute == Qt::WA_OpaquePaintEvent)
            update();
        return;
    }
}

/*!
    Returns \c true if the attribute \a attribute of the widget is set;
    otherwise returns \c false.

    \sa setAttribute()
*/
bool QWidget::testAttribute(Qt::WidgetAttribute attribute) const {
    if (attribute < 0 || attribute >= Qt::WA_AttributeCount)
        return false;
    switch (attribute) {
    case Qt::WA_Disabled:
        return !isEnabled();
    case Qt::WA_MouseTracking:
        return m_d->mouseTracking;
    case Qt::WA_UpdatesDisabled:
        return WidgetAccess::updatesBlocked(this);
    case Qt::WA_WindowModified:
        return m_d->windowModified;
    case Qt::WA_TransparentForMouseEvents:
        return m_d->mouseTransparent;
    case Qt::WA_UnderMouse:
        return m_d->underMouse;
    case Qt::WA_SetPalette:
        return m_d->paletteSet;
    case Qt::WA_SetFont:
        return m_d->fontSet;
    case Qt::WA_SetCursor:
        return m_d->cursorSet;
    case Qt::WA_SetStyle:
        return m_d->style != nullptr;
    case Qt::WA_QuitOnClose: {
        if (m_d->quitOnClose >= 0)
            return m_d->quitOnClose == 1;
        // The windows that a user thinks of as windows keep the application running; tool tips, popups,
        // tool windows and splash screens do not.
        const Qt::WindowType type = windowType();
        return isWindow() && (type == Qt::Window || type == Qt::Dialog || type == Qt::Widget);
    }
    default:
        return m_d->attributes.test(attribute);
    }
}

/*!
    Returns whether the widget is repainted when it is asked to. It is
    not if setUpdatesEnabled() turned that off for it or for one of its
    ancestors.

    \sa setUpdatesEnabled()
*/
bool QWidget::updatesEnabled() const { return !WidgetAccess::updatesBlocked(this); }

/*!
    Turns the repainting of the widget and its children on if \a enable is
    \c true, and off otherwise. While it is off, update() and repaint() do
    nothing and the screen keeps what it shows. This avoids flicker while a
    lot is changed at once:

    \code
    list->setUpdatesEnabled(false);
    fillWithManyItems(list);
    list->setUpdatesEnabled(true);
    \endcode

    Turning it on again repaints the widget.

    \sa updatesEnabled(), update()
*/
void QWidget::setUpdatesEnabled(bool enable) {
    if (m_d->updatesDisabled == !enable)
        return;
    m_d->updatesDisabled = !enable;
    if (enable)
        update();
}

/*!
    Returns whether the window has changes that are not saved.

    \sa setWindowModified()
*/
bool QWidget::isWindowModified() const { return m_d->windowModified; }

/*!
    Sets whether the window has changes that are not saved to \a modified.
    The title of the window shows it, if windowTitle() has the placeholder
    \c{[*]}: an asterisk is shown in its place while the window is
    modified, and nothing otherwise. Write \c{[*][*]} for a literal
    \c{[*]}.

    \code
    editor->setWindowTitle("notes.txt[*] - Editor");
    editor->setWindowModified(true);   // shows "notes.txt* - Editor"
    \endcode

    \sa isWindowModified(), setWindowTitle()
*/
void QWidget::setWindowModified(bool modified) {
    if (m_d->windowModified == modified)
        return;
    m_d->windowModified = modified;
    if (m_d->window)
        m_d->window->setTitle(WidgetAccess::shownTitle(this));
    QEvent change(QEvent::ModifiedChange);
    QCoreApplication::sendEvent(this, &change);
}

/*!
    Returns the layout that manages the children of the widget, or \c nullptr.

    \sa setLayout()
*/
QLayout *QWidget::layout() const { return m_d->layout; }

/*!
    Makes \a layout the layout of the widget, which takes ownership of it. The widgets in the layout become
    children of this widget. A widget can have one layout; setting another when there is one does nothing but print a warning.

    \sa layout()
*/
void QWidget::setLayout(QLayout *layout) {
    if (!layout)
        return;
    if (m_d->layout && m_d->layout != layout) {
        qWarning("QWidget::setLayout: attempting to set a layout on a widget that already has one");
        return;
    }
    if (layout->parent() && layout->parent() != this) {
        qWarning("QWidget::setLayout: the layout already has a parent");
        return;
    }
    layout->QObject::setParent(this);
    m_d->layout = layout;
    // The widgets that were added before the layout had a parent widget are adopted now.
    layout->reparentChildWidgets();
    layout->invalidate();
}

/*!
    Updates the whole widget. The paint event is delivered from the event loop, and several calls are merged into one.

    \sa repaint()
*/
void QWidget::update() { update(QRegion(rect())); }

/*!
    \overload

    Updates \a rect of the widget.
*/
void QWidget::update(const QRect &rect) { update(QRegion(rect)); }

/*!
    \overload

    Updates \a region of the widget.
*/
void QWidget::update(const QRegion &region) {
    if (!isVisible() || WidgetAccess::updatesBlocked(this))
        return;
    QWidget *top = window();
    const QRegion mapped =
        region.translated(WidgetAccess::windowOffset(this)).intersected(WidgetAccess::visibleRect(this));
    if (top->m_d->proxyUpdate) {
        if (!mapped.isEmpty())
            top->m_d->proxyUpdate(mapped);
        return;
    }
    if (!top->m_d->window)
        return;
    if (!mapped.isEmpty())
        top->m_d->window->update(mapped);
}

/*!
    Paints the whole widget now, instead of from the event loop.

    \sa update()
*/
void QWidget::repaint() { repaint(rect()); }

/*!
    \overload

    Paints \a rect of the widget now.
*/
void QWidget::repaint(const QRect &rect) {
    update(rect);
    QWidget *top = window();
    if (top->m_d->window)
        QCoreApplication::sendPostedEvents(top->m_d->window.get(), QEvent::UpdateRequest);
}

/*!
    Subscribes the widget to the gestures of the \a type, with the \a flags. Nt does not recognize gestures itself, so
    the widget gets a QGestureEvent only from a recognizer of the application; the subscription is only kept.

    \sa ungrabGesture()
*/
void QWidget::grabGesture(Qt::GestureType type, Qt::GestureFlags flags) {
    (void)flags;
    if (!m_gestures.contains(type))
        m_gestures.append(type);
}

/*!
    Unsubscribes the widget from the gestures of the \a type.

    \sa grabGesture()
*/
void QWidget::ungrabGesture(Qt::GestureType type) { m_gestures.removeAll(type); }

/*!
    \reimp
*/
bool QWidget::event(QEvent *e) {
    switch (e->type()) {
    case QEvent::Paint:
        paintEvent(static_cast<QPaintEvent *>(e));
        return true;
    case QEvent::Resize:
        resizeEvent(static_cast<QResizeEvent *>(e));
        if (m_d->layout)
            m_d->layout->setGeometry(rect());
        return true;
    case QEvent::Move:
        moveEvent(static_cast<QMoveEvent *>(e));
        return true;
    case QEvent::Show:
        showEvent(static_cast<QShowEvent *>(e));
        QtPrivate::notifyAccessible(this, QAccessible::ObjectShow);
        return true;
    case QEvent::Hide:
        hideEvent(static_cast<QHideEvent *>(e));
        QtPrivate::notifyAccessible(this, QAccessible::ObjectHide);
        return true;
    case QEvent::DragEnter:
        dragEnterEvent(static_cast<QDragEnterEvent *>(e));
        return true;
    case QEvent::DragMove:
        dragMoveEvent(static_cast<QDragMoveEvent *>(e));
        return true;
    case QEvent::DragLeave:
        dragLeaveEvent(static_cast<QDragLeaveEvent *>(e));
        return true;
    case QEvent::Drop:
        dropEvent(static_cast<QDropEvent *>(e));
        return true;
    case QEvent::ContextMenu: {
        auto *menu = static_cast<QContextMenuEvent *>(e);
        switch (m_d->contextMenuPolicy) {
        case Qt::DefaultContextMenu:
            contextMenuEvent(menu);
            break;
        case Qt::CustomContextMenu:
            emit customContextMenuRequested(menu->pos());
            menu->accept();
            break;
        case Qt::ActionsContextMenu:
            if (!actions().isEmpty()) {
                auto *popup = new QMenu(this);
                popup->setAttribute(Qt::WA_DeleteOnClose);
                popup->addActions(actions());
                popup->popup(menu->globalPos());
                menu->accept();
            } else {
                menu->ignore();
            }
            break;
        case Qt::PreventContextMenu:
            menu->accept();
            break;
        case Qt::NoContextMenu:
            menu->ignore();
            break;
        }
        return true;
    }
    case QEvent::ActionAdded:
    case QEvent::ActionRemoved:
    case QEvent::ActionChanged:
        actionEvent(static_cast<QActionEvent *>(e));
        return true;
    case QEvent::Close:
        closeEvent(static_cast<QCloseEvent *>(e));
        return true;
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        // A widget that takes touch events reimplements event() and accepts them.
        e->ignore();
        return false;
    case QEvent::MouseButtonPress:
        mousePressEvent(static_cast<QMouseEvent *>(e));
        return true;
    case QEvent::MouseButtonRelease:
        mouseReleaseEvent(static_cast<QMouseEvent *>(e));
        return true;
    case QEvent::MouseButtonDblClick:
        mouseDoubleClickEvent(static_cast<QMouseEvent *>(e));
        return true;
    case QEvent::MouseMove:
        mouseMoveEvent(static_cast<QMouseEvent *>(e));
        return true;
    case QEvent::Wheel:
        wheelEvent(static_cast<QWheelEvent *>(e));
        return true;
    case QEvent::KeyPress: {
        auto *k = static_cast<QKeyEvent *>(e);
        if (!(k->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
            bool moved = false;
            if (k->key() == Qt::Key_Backtab || (k->key() == Qt::Key_Tab && (k->modifiers() & Qt::ShiftModifier)))
                moved = focusNextPrevChild(false);
            else if (k->key() == Qt::Key_Tab)
                moved = focusNextPrevChild(true);
            if (moved) {
                k->accept();
                return true;
            }
        }
        keyPressEvent(k);
        return true;
    }
    case QEvent::KeyRelease:
        keyReleaseEvent(static_cast<QKeyEvent *>(e));
        return true;
    case QEvent::InputMethod:
        inputMethodEvent(static_cast<QInputMethodEvent *>(e));
        return true;
    case QEvent::InputMethodQuery: {
        auto *query = static_cast<QInputMethodQueryEvent *>(e);
        const auto queries = static_cast<unsigned>(query->queries());
        for (unsigned bit = 0; bit < 32; ++bit) {
            const unsigned one = queries & (1U << bit);
            if (one == 0)
                continue;
            const auto q = static_cast<Qt::InputMethodQuery>(one);
            // A disabled widget takes no text, whatever it says.
            query->setValue(q, q == Qt::ImEnabled && !isEnabled() ? QVariant(false) : inputMethodQuery(q));
        }
        query->accept();
        return true;
    }
    case QEvent::FocusIn:
        focusInEvent(static_cast<QFocusEvent *>(e));
        update();
        return true;
    case QEvent::FocusOut:
        focusOutEvent(static_cast<QFocusEvent *>(e));
        update();
        return true;
    case QEvent::Enter:
        enterEvent(static_cast<QEnterEvent *>(e));
        return true;
    case QEvent::Leave:
        leaveEvent(e);
        return true;
    case QEvent::ToolTip:
        // The tool tip of the widget; a widget that has none leaves the event to its parent.
        if (!m_d->toolTip.isEmpty()) {
            QToolTip::showText(static_cast<QHelpEvent *>(e)->globalPos(), m_d->toolTip, this);
            e->accept();
        } else {
            e->ignore();
        }
        return true;
    case QEvent::LayoutRequest:
        if (m_d->layout) {
            m_d->layout->clearPendingRequest();
            m_d->layout->activate();
            if (QWidget *p = WidgetAccess::up(this); p && p->m_d->childChanged)
                p->m_d->childChanged(this);
        }
        return true;
    case QEvent::EnabledChange:
    case QEvent::FontChange:
    case QEvent::PaletteChange:
    case QEvent::StyleChange:
    case QEvent::ParentChange:
    case QEvent::WindowTitleChange:
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
    case QEvent::MouseTrackingChange:
    case QEvent::LayoutDirectionChange:
    case QEvent::LocaleChange:
    case QEvent::WindowIconChange:
    case QEvent::IconTextChange:
    case QEvent::WindowStateChange:
        changeEvent(e);
        return true;
    case QEvent::LanguageChange: {
        // The widget first, then its children, each through its own event() so that event filters see it.
        changeEvent(e);
        std::vector<QPointer<QWidget>> children;
        for (QWidget *child : WidgetAccess::childWidgets(this))
            children.emplace_back(child);
        for (const QPointer<QWidget> &child : children) {
            if (!child)
                continue; // deleted by an earlier sibling's handler
            QEvent childEvent(QEvent::LanguageChange);
            QCoreApplication::sendEvent(child.data(), &childEvent);
        }
        return true;
    }
    default:
        return QObject::event(e);
    }
}

/*!
    Handles a paint event: paint the widget with a QPainter, at least the part that \a event names. Painting
    outside the widget or its visible part has no effect. The default does nothing.

    \sa update()
*/
void QWidget::paintEvent(QPaintEvent *event) { (void)event; }

/*!
    Handles the resize \a event. The default does nothing; layouts are updated by the widget itself.

    \sa resize()
*/
void QWidget::resizeEvent(QResizeEvent *event) { (void)event; }

/*!
    Handles the move \a event. The default does nothing.

    \sa move()
*/
void QWidget::moveEvent(QMoveEvent *event) { (void)event; }

/*!
    Handles the show \a event: the widget has been, or is about to be, shown. The default does nothing.
*/
void QWidget::showEvent(QShowEvent *event) { (void)event; }

/*!
    Handles the hide \a event: the widget has been hidden. The default does nothing.
*/
void QWidget::hideEvent(QHideEvent *event) { (void)event; }

/*!
    \since 6.0

    Handles a drag that comes over the widget, \a event. A widget that accepts drops reimplements it to accept the
    event if it can take the data; the default ignores it.

    \sa setAcceptDrops(), dropEvent(), QDrag
*/
void QWidget::dragEnterEvent(QDragEnterEvent *event) { event->ignore(); }

/*!
    \since 6.0

    Handles a drag that moves over the widget after it accepted it in dragEnterEvent(), \a event. Accept or ignore
    it to say whether a drop at its position is taken. The default leaves it as it is.
*/
void QWidget::dragMoveEvent(QDragMoveEvent *event) { (void)event; }

/*!
    \since 6.0

    Handles a drag that left the widget, \a event. The default does nothing.
*/
void QWidget::dragLeaveEvent(QDragLeaveEvent *event) { (void)event; }

/*!
    \since 6.0

    Handles the drop of a drag on the widget, \a event: read QDropEvent::mimeData() and accept the event. The default
    ignores it.
*/
void QWidget::dropEvent(QDropEvent *event) { event->ignore(); }

/*!
    \since 6.0

    Returns \c true if drags can be dropped on the widget: Qt::WA_AcceptDrops is set.

    \sa setAcceptDrops()
*/
bool QWidget::acceptDrops() const { return testAttribute(Qt::WA_AcceptDrops); }

/*!
    \since 6.0

    Lets drags be dropped on the widget if \a on is \c true: it then gets dragEnterEvent() and the events that
    follow. For a scroll area, such as an item view, the drags come over its viewport and go to its handlers.
*/
void QWidget::setAcceptDrops(bool on) { setAttribute(Qt::WA_AcceptDrops, on); }

/*!
    \since 6.0

    Handles a request for a context menu, \a event, for a widget whose contextMenuPolicy() is
    Qt::DefaultContextMenu. Reimplement it to open a menu at QContextMenuEvent::globalPos(); the default ignores the
    event, which then goes to the parent.

    \sa setContextMenuPolicy(), QMenu::popup()
*/
void QWidget::contextMenuEvent(QContextMenuEvent *event) { event->ignore(); }

/*!
    \since 6.0

    Returns what the widget does when the user asks for a context menu. The default is Qt::DefaultContextMenu.

    \sa setContextMenuPolicy(), contextMenuEvent(), customContextMenuRequested()
*/
Qt::ContextMenuPolicy QWidget::contextMenuPolicy() const { return m_d->contextMenuPolicy; }

/*!
    \since 6.0

    Sets what the widget does when the user asks for a context menu, with the right mouse button or the Menu key,
    to \a policy.
*/
void QWidget::setContextMenuPolicy(Qt::ContextMenuPolicy policy) { m_d->contextMenuPolicy = policy; }

/*!
    Handles the action \a event: an action of the widget has been added, removed or changed. The default does nothing;
    QMenu and QMenuBar update what they show. When an action is deleted, the event has no action.

    \sa addAction(), QActionEvent
*/
void QWidget::actionEvent(QActionEvent *event) { (void)event; }

/*!
    Returns the actions that the widget has, in order. A menu shows them, and an action with a shortcut works when the
    window of the widget has the focus.

    \sa addAction(), insertAction(), removeAction()
*/
QList<QAction *> QWidget::actions() const {
    QList<QAction *> list;
    for (const Data::ActionLink &link : m_d->actions)
        if (link.action)
            list.append(link.action.data());
    return list;
}

/*!
    Adds \a action at the end of the actions of the widget. The widget does not own the action.

    \sa insertAction(), removeAction(), actions()
*/
void QWidget::addAction(QAction *action) { insertAction(nullptr, action); }

/*!
    Adds all the \a actions at the end of the actions of the widget.

    \sa addAction()
*/
void QWidget::addActions(const QList<QAction *> &actions) {
    for (QAction *action : actions)
        insertAction(nullptr, action);
}

/*!
    Adds \a action in front of the action \a before, or at the end if \a before is \c nullptr or is not an action of the
    widget. An action that the widget has already is moved. The widget gets a QEvent::ActionAdded.

    \sa addAction(), removeAction()
*/
void QWidget::insertAction(QAction *before, QAction *action) {
    if (!action)
        return;
    removeAction(action);
    auto at = m_d->actions.end();
    for (auto it = m_d->actions.begin(); it != m_d->actions.end(); ++it)
        if (it->action == before && before) {
            at = it;
            break;
        }
    Data::ActionLink link;
    link.action = action;
    link.raw = action;
    link.changed = QObject::connect(action, &QAction::changed, this, [this, action] {
        QActionEvent event(QEvent::ActionChanged, action);
        QCoreApplication::sendEvent(this, &event);
    });
    link.destroyed = QObject::connect(action, &QObject::destroyed, this, [this](QObject *object) {
        for (auto it = m_d->actions.begin(); it != m_d->actions.end(); ++it)
            if (it->raw == object) {
                m_d->actions.erase(it);
                break;
            }
        QActionEvent event(QEvent::ActionRemoved, nullptr);
        QCoreApplication::sendEvent(this, &event);
    });
    m_d->actions.insert(at, std::move(link));
    action->addAssociated(this);
    QActionEvent event(QEvent::ActionAdded, action, before);
    QCoreApplication::sendEvent(this, &event);
}

/*!
    Adds all the \a actions in front of the action \a before.

    \sa insertAction()
*/
void QWidget::insertActions(QAction *before, const QList<QAction *> &actions) {
    for (QAction *action : actions)
        insertAction(before, action);
}

/*!
    Removes \a action from the actions of the widget. The widget gets a QEvent::ActionRemoved.

    \sa addAction()
*/
void QWidget::removeAction(QAction *action) {
    for (auto it = m_d->actions.begin(); it != m_d->actions.end(); ++it) {
        if (it->action != action)
            continue;
        QObject::disconnect(it->changed);
        QObject::disconnect(it->destroyed);
        m_d->actions.erase(it);
        action->removeAssociated(this);
        QActionEvent event(QEvent::ActionRemoved, action);
        QCoreApplication::sendEvent(this, &event);
        return;
    }
}

/*!
    Handles the close event \a event, sent when a window is asked to close. Call
    \c{event->ignore()} to keep it open. The default accepts the event.

    \sa close()
*/
void QWidget::closeEvent(QCloseEvent *event) { event->accept(); }

/*!
    Handles the mouse press \a event. If the widget does not use the event, it should ignore it, which the default does,
    so that the parent gets it.
*/
void QWidget::mousePressEvent(QMouseEvent *event) { event->ignore(); }

/*!
    Handles the mouse release \a event. The default ignores it.
*/
void QWidget::mouseReleaseEvent(QMouseEvent *event) { event->ignore(); }

/*!
    Handles the double click \a event. The default calls mousePressEvent().
*/
void QWidget::mouseDoubleClickEvent(QMouseEvent *event) { mousePressEvent(event); }

/*!
    Handles the mouse move \a event. The default ignores it. The widget gets it when a button is down, and when
    mouse tracking is on.

    \sa setMouseTracking()
*/
void QWidget::mouseMoveEvent(QMouseEvent *event) { event->ignore(); }

/*!
    Handles the wheel \a event. The default ignores it.
*/
void QWidget::wheelEvent(QWheelEvent *event) { event->ignore(); }

/*!
    Handles the key press \a event. Only the widget that has the focus gets it. The default ignores the
    event, so that the parent gets it.
*/
void QWidget::keyPressEvent(QKeyEvent *event) { event->ignore(); }

/*!
    Handles the key release \a event. The default ignores it.
*/
void QWidget::keyReleaseEvent(QKeyEvent *event) { event->ignore(); }

/*!
    Handles the focus-in \a event: the widget got the keyboard focus. The default does nothing but repaint.
*/
void QWidget::focusInEvent(QFocusEvent *event) { (void)event; }

/*!
    Handles the focus-out \a event: the widget lost the keyboard focus. The default does nothing but repaint.
*/
void QWidget::focusOutEvent(QFocusEvent *event) { (void)event; }

/*!
    Handles the enter \a event: the mouse entered the widget. The default does nothing but repaint.

    \sa leaveEvent()
*/
void QWidget::enterEvent(QEnterEvent *event) {
    (void)event;
    update();
}

/*!
    Handles the leave \a event: the mouse left the widget. The default does nothing but repaint.

    \sa enterEvent()
*/
void QWidget::leaveEvent(QEvent *event) {
    (void)event;
    update();
}

/*!
    Handles the change \a event, which is of the type EnabledChange, FontChange, PaletteChange, StyleChange,
    ParentChange, WindowTitleChange, WindowActivate, WindowDeactivate, MouseTrackingChange, LayoutDirectionChange,
    LocaleChange, WindowIconChange, IconTextChange, WindowStateChange (a QWindowStateChangeEvent) or LanguageChange. The
    default repaints the widget, and lays it out again if its size hint may have changed.

    A LanguageChange arrives after a translator is installed or removed (see
    QCoreApplication::installTranslator()); the widget gets it first, then its children. A form made with
    \c ntuic sets its texts again there:

    \code
    void MainWindow::changeEvent(QEvent *event) {
        if (event->type() == QEvent::LanguageChange)
            ui.retranslateUi(this);
        QMainWindow::changeEvent(event);
    }
    \endcode
*/
void QWidget::changeEvent(QEvent *event) {
    switch (event->type()) {
    case QEvent::FontChange:
    case QEvent::StyleChange:
    case QEvent::LayoutDirectionChange:
        updateGeometry();
        update();
        break;
    case QEvent::EnabledChange:
    case QEvent::PaletteChange:
        update();
        break;
    default:
        break;
    }
}
