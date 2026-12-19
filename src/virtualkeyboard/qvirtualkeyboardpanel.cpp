// MIT License - see LICENSE
#include "qvirtualkeyboardpanel_p.h"

#include "qvirtualkeyboardinputcontext_p.h"

#include <QtGui/qevent.h>
#include <QtGui/qfont.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qinputmethod.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qscreen.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputcontext.h>
#include <QtVirtualKeyboard/qvirtualkeyboardinputengine.h>
#include <QtVirtualKeyboard/qvirtualkeyboardselectionlistmodel.h>

#include <algorithm>
#include <cmath>

namespace QtVirtualKeyboardPrivate {

namespace {

constexpr int HoldDelay = 500;
constexpr int DoubleTap = 400;
constexpr qreal Gap = 3;     // between the keys
constexpr qreal Padding = 4; // around them

const QColor Background(0x20, 0x21, 0x24);
const QColor CharacterKey(0x3c, 0x40, 0x43);
const QColor FunctionKey(0x2a, 0x2c, 0x2f);
const QColor PressedKey(0x5f, 0x63, 0x68);
const QColor EnterKey(0x1a, 0x73, 0xe8);
const QColor Label(0xff, 0xff, 0xff);
const QColor DimLabel(0xbd, 0xc1, 0xc6);

bool isFunction(KeyKind kind) { return kind != KeyKind::Character && kind != KeyKind::Space && kind != KeyKind::Gap; }

// Keys that act as they are pressed, and repeat while they are held, rather than as they are let go.
bool repeats(KeyKind kind) { return kind == KeyKind::Backspace || kind == KeyKind::Left || kind == KeyKind::Right; }

} // namespace

Panel::Panel(QVirtualKeyboardInputContext *context) : m_context(context) {
    setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowStaysOnTopHint);
    setTitle(QStringLiteral("Nt Virtual Keyboard"));
    m_hold.setSingleShot(true);
    QObject::connect(&m_hold, &QTimer::timeout, this, [this] { openAlternatives(); });
    const auto relayout = [this] {
        rebuild();
        requestUpdate();
    };
    const auto repaint = [this] { requestUpdate(); };
    QVirtualKeyboardInputEngine *engine = context->inputEngine();
    QObject::connect(engine, &QVirtualKeyboardInputEngine::inputModeChanged, this, relayout);
    QObject::connect(context, &QVirtualKeyboardInputContext::localeChanged, this, relayout);
    QObject::connect(context, &QVirtualKeyboardInputContext::activeLocalesChanged, this, relayout);
    QObject::connect(context, &QVirtualKeyboardInputContext::inputMethodHintsChanged, this, [this] {
        resetPage();
        requestUpdate();
    });
    QObject::connect(context, &QVirtualKeyboardInputContext::uppercaseChanged, this, repaint);
    QObject::connect(context, &QVirtualKeyboardInputContext::shiftActiveChanged, this, repaint);
    QObject::connect(context, &QVirtualKeyboardInputContext::capsLockActiveChanged, this, repaint);
    QObject::connect(engine, &QVirtualKeyboardInputEngine::wordCandidateListVisibleHintChanged, this, [this] {
        if (isVisible())
            open(screen());
    });
    QObject::connect(engine->wordCandidateListModel(), &QVirtualKeyboardSelectionListModel::countChanged, this,
                     repaint);
    rebuild();
}

Panel::~Panel() = default;

int Panel::preferredHeight(const QRect &screen) const {
    // A row of about a quarter of a third of the width, as on a phone, but not more than half the screen in all.
    const int rows = std::max<int>(4, static_cast<int>(m_layout.rows.size()));
    const qreal wanted = std::min(screen.width() * 0.32, screen.height() * 0.5);
    const int row = std::clamp(static_cast<int>(wanted / 4), 28, 72);
    return row * rows + static_cast<int>(2 * Padding);
}

void Panel::open(QScreen *screen) {
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    if (this->screen() != screen)
        setScreen(screen);
    m_screen = screen->geometry();
    rebuild();
    int height = std::min(preferredHeight(m_screen), m_screen.height());
    const bool candidates = m_context->inputEngine()->wordCandidateListVisibleHint();
    if (candidates)
        height = std::min(m_screen.height(), height + height / 5);
    const QRect target(m_screen.x(), m_screen.bottom() + 1 - height, m_screen.width(), height);
    if (geometry() != target)
        setGeometry(target);
    place();
    if (!isVisible())
        show();
    raise();
    requestUpdate();
}

void Panel::close() {
    cancel();
    if (isVisible())
        hide();
}

QRect Panel::keyboardRect() const { return isVisible() ? geometry() : QRect(); }

void Panel::resetPage() {
    const Page page = pageForHints(m_context->inputMethodHints());
    m_page = page;
    rebuild();
}

void Panel::rebuild() {
    const QVirtualKeyboardInputEngine::InputMode mode = m_context->inputEngine()->inputMode();
    const bool languages = m_context->activeLocales().size() > 1;
    m_layout = layout(m_page, mode, m_context->locale(), m_context->inputMethodHints(), languages);
    cancel();
    place();
}

QRectF Panel::candidateStrip() const {
    if (!m_context->inputEngine()->wordCandidateListVisibleHint())
        return {};
    const qreal strip =
        std::max<qreal>(0, height() - 2 * Padding - m_rowHeight * static_cast<qreal>(m_layout.rows.size()));
    return strip > 0 ? QRectF(Padding, Padding, width() - 2 * Padding, strip) : QRectF();
}

void Panel::place() {
    m_keys.clear();
    const int rows = static_cast<int>(m_layout.rows.size());
    if (rows == 0 || width() <= 0 || height() <= 0)
        return;
    const QRectF strip = candidateStrip();
    const qreal top = Padding + strip.height();
    m_rowHeight = std::max(1, static_cast<int>((height() - top - Padding) / rows));
    const qreal unit = (width() - 2 * Padding) / std::max(1.0, m_layout.units());
    qreal y = top;
    for (const QList<Key> &row : m_layout.rows) {
        qreal span = 0;
        for (const Key &key : row)
            span += key.width;
        qreal x = Padding + (width() - 2 * Padding - span * unit) / 2;
        for (const Key &key : row) {
            const QRectF cell(x, y, key.width * unit, m_rowHeight);
            if (key.kind != KeyKind::Gap)
                m_keys.append(Placed{key, cell.adjusted(Gap / 2, Gap / 2, -Gap / 2, -Gap / 2)});
            x += key.width * unit;
        }
        y += m_rowHeight;
    }
}

void Panel::resizeEvent(QResizeEvent *event) {
    QRasterWindow::resizeEvent(event);
    place();
}

QString Panel::textOf(const Key &key) const {
    if (key.kind == KeyKind::Space)
        return QStringLiteral(" ");
    if (key.kind != KeyKind::Character)
        return {};
    if (m_layout.cased && m_context->isUppercase())
        return key.shifted.isEmpty() ? key.text.toUpper() : key.shifted;
    return key.text;
}

Qt::Key Panel::codeOf(const Key &key, const QString &text) {
    switch (key.kind) {
    case KeyKind::Space:
        return Qt::Key_Space;
    case KeyKind::Backspace:
        return Qt::Key_Backspace;
    case KeyKind::Enter:
        return Qt::Key_Return;
    case KeyKind::Left:
        return Qt::Key_Left;
    case KeyKind::Right:
        return Qt::Key_Right;
    case KeyKind::Character:
        if (text.size() == 1)
            return static_cast<Qt::Key>(text.toUpper().front().unicode());
        return Qt::Key_unknown;
    default:
        return Qt::Key_unknown;
    }
}

int Panel::keyAt(const QPointF &point) const {
    // The nearest key in the row under the point, so that the gaps between keys type too.
    int best = -1;
    qreal nearest = 0;
    for (int i = 0; i < m_keys.size(); ++i) {
        const QRectF cell = m_keys[i].rect.adjusted(-Gap, -Gap, Gap, Gap);
        if (point.y() < cell.top() || point.y() > cell.bottom())
            continue;
        const qreal distance = point.x() < cell.left()    ? cell.left() - point.x()
                               : point.x() > cell.right() ? point.x() - cell.right()
                                                          : 0;
        if (best < 0 || distance < nearest) {
            best = i;
            nearest = distance;
        }
    }
    return best;
}

int Panel::candidateAt(const QPointF &point) const {
    const QRectF strip = candidateStrip();
    const QVirtualKeyboardSelectionListModel *model = m_context->inputEngine()->wordCandidateListModel();
    if (!strip.contains(point) || model->count() == 0)
        return -1;
    const int count = std::min(model->count(), 5);
    const int index = static_cast<int>((point.x() - strip.left()) / (strip.width() / count));
    return std::clamp(index, 0, count - 1);
}

QRectF Panel::keyRect(const QString &text) const {
    for (const Placed &placed : m_keys) {
        if (placed.key.kind == KeyKind::Character && (placed.key.text == text || textOf(placed.key) == text))
            return placed.rect;
    }
    return {};
}

QRectF Panel::keyRect(KeyKind kind) const {
    for (const Placed &placed : m_keys) {
        if (placed.key.kind == kind)
            return placed.rect;
    }
    return {};
}

void Panel::press(const QPointF &point) {
    if (m_down >= 0 || m_candidateDown >= 0)
        release(point); // a second finger: the first key is done, as on a phone
    m_candidateDown = candidateAt(point);
    if (m_candidateDown >= 0) {
        requestUpdate();
        return;
    }
    m_down = keyAt(point);
    if (m_down < 0)
        return;
    const Key &key = m_keys[m_down].key;
    if (key.kind == KeyKind::Character || key.kind == KeyKind::Space || repeats(key.kind)) {
        const QString text = repeats(key.kind) ? QString() : textOf(key);
        m_downCharacter =
            m_context->inputEngine()->virtualKeyPress(codeOf(key, text), text, Qt::NoModifier, repeats(key.kind));
        if (key.kind == KeyKind::Character && !key.alternatives.isEmpty())
            m_hold.start(HoldDelay);
    }
    requestUpdate();
}

void Panel::move(const QPointF &point) {
    if (!m_alternatives.isEmpty()) {
        const qreal cell = m_alternativesRect.width() / static_cast<qreal>(m_alternatives.size());
        const int index = static_cast<int>((point.x() - m_alternativesRect.left()) / cell);
        const int chosen = std::clamp(index, 0, static_cast<int>(m_alternatives.size()) - 1);
        if (chosen != m_alternative) {
            m_alternative = chosen;
            requestUpdate();
        }
        return;
    }
    if (m_down < 0 || m_candidateDown >= 0)
        return;
    const int now = keyAt(point);
    if (now == m_down)
        return;
    // The finger slid to another key: that one is pressed now.
    m_hold.stop();
    if (m_downCharacter)
        m_context->inputEngine()->virtualKeyCancel();
    m_downCharacter = false;
    m_down = -1;
    if (now >= 0)
        press(point);
    requestUpdate();
}

void Panel::release(const QPointF &point) {
    m_hold.stop();
    QVirtualKeyboardInputEngine *engine = m_context->inputEngine();
    if (m_candidateDown >= 0) {
        const int index = m_candidateDown;
        m_candidateDown = -1;
        if (candidateAt(point) == index)
            engine->wordCandidateListModel()->selectItem(index);
        requestUpdate();
        return;
    }
    if (!m_alternatives.isEmpty()) {
        const QString chosen = m_alternative >= 0 ? m_alternatives.value(m_alternative) : QString();
        const Key key = m_down >= 0 ? m_keys[m_down].key : Key();
        m_alternatives.clear();
        m_alternative = -1;
        m_down = -1;
        m_downCharacter = false;
        if (!chosen.isEmpty())
            engine->virtualKeyClick(codeOf(key, chosen), chosen, Qt::NoModifier);
        requestUpdate();
        return;
    }
    if (m_down < 0)
        return;
    const int index = m_down;
    m_down = -1;
    const Key key = m_keys[index].key;
    if (m_downCharacter) {
        m_downCharacter = false;
        const QString text = repeats(key.kind) ? QString() : textOf(key);
        engine->virtualKeyRelease(codeOf(key, text), text, Qt::NoModifier);
    } else if (keyAt(point) == index) {
        act(key);
    }
    requestUpdate();
}

void Panel::cancel() {
    m_hold.stop();
    if (m_downCharacter)
        m_context->inputEngine()->virtualKeyCancel();
    m_downCharacter = false;
    m_down = -1;
    m_candidateDown = -1;
    m_alternatives.clear();
    m_alternative = -1;
}

void Panel::openAlternatives() {
    if (m_down < 0)
        return;
    const Placed &placed = m_keys[m_down];
    m_context->inputEngine()->virtualKeyCancel();
    m_downCharacter = false;
    QStringList choices{textOf(placed.key)};
    for (const QString &alternative : placed.key.alternatives) {
        const QString shown = m_layout.cased && m_context->isUppercase() ? alternative.toUpper() : alternative;
        if (!choices.contains(shown))
            choices.append(shown);
    }
    m_alternatives = choices;
    // Over the row of the key, centred on it as far as the panel lets it be.
    const qreal cell = placed.rect.width() + Gap;
    const qreal span = std::min<qreal>(cell * static_cast<qreal>(choices.size()), width() - 2 * Padding);
    const qreal left = std::clamp(placed.rect.center().x() - cell / 2, Padding, width() - Padding - span);
    m_alternativesRect = QRectF(left, placed.rect.top(), span, placed.rect.height());
    m_alternative = 0;
    requestUpdate();
}

void Panel::tapShift() {
    QVirtualKeyboardInputContextPrivate *d = QVirtualKeyboardInputContextPrivate::get(m_context);
    if (d->capsLock) {
        d->setCapsLockActive(false);
        return;
    }
    if (d->shift && m_shiftTapped.isValid() && m_shiftTapped.elapsed() < DoubleTap) {
        d->setCapsLockActive(true);
        m_shiftTapped.invalidate();
        return;
    }
    d->setShiftActive(!d->shift);
    m_shiftTapped.start();
}

void Panel::act(const Key &key) {
    QVirtualKeyboardInputContextPrivate *d = QVirtualKeyboardInputContextPrivate::get(m_context);
    switch (key.kind) {
    case KeyKind::Shift:
        tapShift();
        break;
    case KeyKind::Symbols:
        m_page = Page::Symbols;
        rebuild();
        break;
    case KeyKind::MoreSymbols:
        m_page = m_page == Page::MoreSymbols ? Page::Symbols : Page::MoreSymbols;
        rebuild();
        break;
    case KeyKind::Letters:
        m_page = Page::Letters;
        rebuild();
        break;
    case KeyKind::Mode:
        d->setLatinMode(!d->latinMode);
        m_page = Page::Letters;
        rebuild();
        break;
    case KeyKind::Language: {
        const QStringList active = m_context->activeLocales();
        const qsizetype at = active.indexOf(m_context->locale());
        m_context->setLocale(active.value((at + 1) % std::max<qsizetype>(1, active.size())));
        m_page = Page::Letters;
        rebuild();
        break;
    }
    case KeyKind::Enter: {
        m_context->inputEngine()->virtualKeyClick(Qt::Key_Return, QStringLiteral("\n"), Qt::NoModifier);
        if (!(m_context->inputMethodHints() & Qt::ImhMultiLine))
            QGuiApplication::inputMethod()->hide();
        break;
    }
    case KeyKind::Hide:
        QGuiApplication::inputMethod()->hide();
        break;
    default:
        break;
    }
}

void Panel::touchEvent(QTouchEvent *event) {
    event->accept();
    for (const QEventPoint &point : event->points()) {
        switch (point.state()) {
        case QEventPoint::Pressed:
            m_touch = point.id();
            press(point.position());
            break;
        case QEventPoint::Updated:
            if (point.id() == m_touch)
                move(point.position());
            break;
        case QEventPoint::Released:
            if (point.id() == m_touch) {
                release(point.position());
                m_touch = -1;
            }
            break;
        default:
            break;
        }
    }
    if (event->type() == QEvent::TouchCancel) {
        cancel();
        m_touch = -1;
        requestUpdate();
    }
}

void Panel::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton)
        press(event->position());
    event->accept();
}

void Panel::mouseMoveEvent(QMouseEvent *event) {
    if (event->buttons() & Qt::LeftButton)
        move(event->position());
    event->accept();
}

void Panel::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton)
        release(event->position());
    event->accept();
}

void Panel::paintEvent(QPaintEvent *event) {
    (void)event;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(QRect(0, 0, width(), height()), Background);
    drawCandidates(painter);
    for (int i = 0; i < m_keys.size(); ++i)
        drawKey(painter, m_keys[i], i == m_down);
    drawAlternatives(painter);
}

void Panel::drawKey(QPainter &painter, const Placed &placed, bool down) const {
    const Key &key = placed.key;
    const QVirtualKeyboardInputContextPrivate *d = QVirtualKeyboardInputContextPrivate::get(m_context);
    QColor fill = isFunction(key.kind) ? FunctionKey : CharacterKey;
    if (key.kind == KeyKind::Enter)
        fill = EnterKey;
    if (key.kind == KeyKind::Shift && (d->shift || d->capsLock))
        fill = PressedKey;
    if (down)
        fill = PressedKey;
    const qreal radius = std::max<qreal>(2, placed.rect.height() * 0.12);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawRoundedRect(placed.rect, radius, radius);

    switch (key.kind) {
    case KeyKind::Backspace:
    case KeyKind::Enter:
    case KeyKind::Shift:
    case KeyKind::Hide:
    case KeyKind::Language:
    case KeyKind::Left:
    case KeyKind::Right:
        drawIcon(painter, key.kind, placed.rect, Label);
        return;
    default:
        break;
    }

    QString label = key.label;
    if (key.kind == KeyKind::Mode && label.isEmpty()) {
        const QString locale = m_context->locale();
        label = d->latinMode ? QtVirtualKeyboardPrivate::language(locale).modeLabel : QStringLiteral("ABC");
    }
    if (label.isEmpty())
        label = textOf(key);
    if (label.isEmpty() || label == QLatin1String(" "))
        return;
    const bool small = key.kind != KeyKind::Character || label.size() > 2;
    QFont font = painter.font();
    font.setPixelSize(std::max(8, static_cast<int>(placed.rect.height() * (small ? 0.3 : 0.45))));
    painter.setFont(font);
    painter.setPen(key.kind == KeyKind::Space ? DimLabel : Label);
    painter.drawText(placed.rect, Qt::AlignCenter, label);
    // A dot in the corner says that holding the key down offers more.
    if (key.kind == KeyKind::Character && !key.alternatives.isEmpty()) {
        const qreal dot = std::max<qreal>(1.5, placed.rect.height() * 0.04);
        painter.setPen(Qt::NoPen);
        painter.setBrush(DimLabel);
        painter.drawEllipse(QPointF(placed.rect.right() - 3 * dot, placed.rect.top() + 3 * dot), dot, dot);
    }
}

void Panel::drawIcon(QPainter &painter, KeyKind kind, const QRectF &rect, const QColor &color) const {
    const qreal size = std::min(rect.width(), rect.height()) * 0.42;
    const QPointF c = rect.center();
    const qreal h = size / 2;
    QPainterPath path;
    switch (kind) {
    case KeyKind::Backspace: {
        // A key with a point at its left and a cross in it.
        path.moveTo(c.x() - h * 1.2, c.y());
        path.lineTo(c.x() - h * 0.5, c.y() - h * 0.75);
        path.lineTo(c.x() + h * 1.1, c.y() - h * 0.75);
        path.lineTo(c.x() + h * 1.1, c.y() + h * 0.75);
        path.lineTo(c.x() - h * 0.5, c.y() + h * 0.75);
        path.closeSubpath();
        path.moveTo(c.x() - h * 0.05, c.y() - h * 0.35);
        path.lineTo(c.x() + h * 0.65, c.y() + h * 0.35);
        path.moveTo(c.x() + h * 0.65, c.y() - h * 0.35);
        path.lineTo(c.x() - h * 0.05, c.y() + h * 0.35);
        break;
    }
    case KeyKind::Enter: {
        // An arrow that goes down and to the left.
        path.moveTo(c.x() + h, c.y() - h * 0.8);
        path.lineTo(c.x() + h, c.y() + h * 0.3);
        path.lineTo(c.x() - h, c.y() + h * 0.3);
        path.moveTo(c.x() - h * 0.45, c.y() - h * 0.25);
        path.lineTo(c.x() - h, c.y() + h * 0.3);
        path.lineTo(c.x() - h * 0.45, c.y() + h * 0.85);
        break;
    }
    case KeyKind::Shift: {
        // An arrow up; filled while shift is on, and underlined with caps lock.
        const QVirtualKeyboardInputContextPrivate *d = QVirtualKeyboardInputContextPrivate::get(m_context);
        path.moveTo(c.x(), c.y() - h);
        path.lineTo(c.x() + h, c.y());
        path.lineTo(c.x() + h * 0.45, c.y());
        path.lineTo(c.x() + h * 0.45, c.y() + h * 0.7);
        path.lineTo(c.x() - h * 0.45, c.y() + h * 0.7);
        path.lineTo(c.x() - h * 0.45, c.y());
        path.lineTo(c.x() - h, c.y());
        path.closeSubpath();
        if (d->shift || d->capsLock)
            painter.fillPath(path, color);
        if (d->capsLock) {
            path.moveTo(c.x() - h * 0.45, c.y() + h * 1.05);
            path.lineTo(c.x() + h * 0.45, c.y() + h * 1.05);
        }
        break;
    }
    case KeyKind::Hide: {
        // A keyboard, and a chevron down under it.
        path.addRoundedRect(QRectF(c.x() - h, c.y() - h * 0.9, 2 * h, h * 1.1), h * 0.15, h * 0.15);
        path.moveTo(c.x() - h * 0.35, c.y() + h * 0.55);
        path.lineTo(c.x(), c.y() + h * 0.9);
        path.lineTo(c.x() + h * 0.35, c.y() + h * 0.55);
        break;
    }
    case KeyKind::Language: {
        // A globe.
        path.addEllipse(c, h, h);
        path.addEllipse(c, h * 0.45, h);
        path.moveTo(c.x() - h, c.y());
        path.lineTo(c.x() + h, c.y());
        break;
    }
    case KeyKind::Left:
        path.moveTo(c.x() + h * 0.4, c.y() - h * 0.7);
        path.lineTo(c.x() - h * 0.4, c.y());
        path.lineTo(c.x() + h * 0.4, c.y() + h * 0.7);
        break;
    case KeyKind::Right:
        path.moveTo(c.x() - h * 0.4, c.y() - h * 0.7);
        path.lineTo(c.x() + h * 0.4, c.y());
        path.lineTo(c.x() - h * 0.4, c.y() + h * 0.7);
        break;
    default:
        return;
    }
    QPen pen(color);
    pen.setWidthF(std::max<qreal>(1.2, size * 0.09));
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(pen);
    painter.drawPath(path);
}

void Panel::drawAlternatives(QPainter &painter) const {
    if (m_alternatives.isEmpty())
        return;
    const qreal radius = std::max<qreal>(2, m_alternativesRect.height() * 0.12);
    painter.setPen(Qt::NoPen);
    painter.setBrush(FunctionKey);
    painter.drawRoundedRect(m_alternativesRect.adjusted(-Gap, -Gap, Gap, Gap), radius, radius);
    const qreal cell = m_alternativesRect.width() / static_cast<qreal>(m_alternatives.size());
    QFont font = painter.font();
    font.setPixelSize(std::max(8, static_cast<int>(m_alternativesRect.height() * 0.42)));
    painter.setFont(font);
    for (int i = 0; i < m_alternatives.size(); ++i) {
        const QRectF rect(m_alternativesRect.left() + i * cell, m_alternativesRect.top(), cell,
                          m_alternativesRect.height());
        if (i == m_alternative) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(EnterKey);
            painter.drawRoundedRect(rect.adjusted(Gap / 2, Gap / 2, -Gap / 2, -Gap / 2), radius, radius);
        }
        painter.setPen(Label);
        painter.drawText(rect, Qt::AlignCenter, m_alternatives[i]);
    }
}

void Panel::drawCandidates(QPainter &painter) const {
    const QRectF strip = candidateStrip();
    const QVirtualKeyboardSelectionListModel *model = m_context->inputEngine()->wordCandidateListModel();
    if (strip.isEmpty() || model->count() == 0)
        return;
    const int count = std::min(model->count(), 5);
    const qreal cell = strip.width() / count;
    QFont font = painter.font();
    font.setPixelSize(std::max(8, static_cast<int>(strip.height() * 0.45)));
    painter.setFont(font);
    for (int i = 0; i < count; ++i) {
        const QRectF rect(strip.left() + i * cell, strip.top(), cell, strip.height());
        if (i == m_candidateDown) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(PressedKey);
            painter.drawRoundedRect(rect.adjusted(Gap, Gap, -Gap, -Gap), 4, 4);
        }
        painter.setPen(Label);
        painter.drawText(rect, Qt::AlignCenter, model->dataAt(i).toString());
    }
}

} // namespace QtVirtualKeyboardPrivate
