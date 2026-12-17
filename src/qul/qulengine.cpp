// MIT License - see LICENSE
#include <platform/platform.h>
#include <platforminterface/drawingengine.h>
#include <platforminterface/touch.h>
#include <qul/application.h>
#include <qul/eventqueue.h>
#include <qul/private/engine.h>
#include <qul/private/resources.h>
#include <qul/qul.h>
#include <qul/timer.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#if defined(__ZEPHYR__)
#include <zephyr/irq.h>
#endif

namespace Qul {
namespace Private {

using PlatformInterface::Rect;
using PlatformInterface::RectF;
using PlatformInterface::Transform;

// Critical sections for the event queues.

#if defined(__ZEPHYR__)
static unsigned int s_irqKey = 0;
static int s_criticalDepth = 0;

void enterCritical() {
    const unsigned int key = irq_lock();
    if (s_criticalDepth++ == 0)
        s_irqKey = key;
}

void leaveCritical() {
    if (--s_criticalDepth == 0)
        irq_unlock(s_irqKey);
}
#else
static std::atomic_flag s_criticalLock = ATOMIC_FLAG_INIT;

void enterCritical() {
    while (s_criticalLock.test_and_set(std::memory_order_acquire)) {
    }
}

void leaveCritical() { s_criticalLock.clear(std::memory_order_release); }
#endif

// Event queues.

static EventQueueBase *s_firstQueue = nullptr;

EventQueueBase::EventQueueBase() {
    m_next = s_firstQueue;
    if (s_firstQueue)
        s_firstQueue->m_prev = this;
    s_firstQueue = this;
}

EventQueueBase::~EventQueueBase() {
    if (m_prev)
        m_prev->m_next = m_next;
    else
        s_firstQueue = m_next;
    if (m_next)
        m_next->m_prev = m_prev;
}

void EventQueueBase::requestUpdate(bool fromInterrupt) {
    QUL_UNUSED(fromInterrupt);
    if (Platform::PlatformContext *p = Platform::getPlatformInstance())
        p->scheduleEngineUpdate(0);
}

void EventQueueBase::processAll() {
    for (EventQueueBase *q = s_firstQueue; q;) {
        EventQueueBase *next = q->m_next;
        BatchScope batch;
        q->processEvents();
        q = next;
    }
}

// Timers.

static TimerBase *s_firstTimer = nullptr;
static uint64_t s_now = 0;
static bool s_haveNow = false;

TimerBase::TimerBase() {
    m_next = s_firstTimer;
    if (s_firstTimer)
        s_firstTimer->m_prev = this;
    s_firstTimer = this;
}

TimerBase::~TimerBase() {
    if (m_prev)
        m_prev->m_next = m_next;
    else
        s_firstTimer = m_next;
    if (m_next)
        m_next->m_prev = m_prev;
}

void TimerBase::setDueTime(uint64_t time) {
    m_due = time;
    if (time != UINT64_MAX) {
        if (Platform::PlatformContext *p = Platform::getPlatformInstance()) {
            const uint64_t current = now();
            p->scheduleEngineUpdate(time > current ? time - current : 0);
        }
    }
}

uint64_t TimerBase::now() {
    if (s_haveNow)
        return s_now;
    if (Platform::PlatformContext *p = Platform::getPlatformInstance())
        return p->currentTimestamp();
    return 0;
}

void TimerBase::setNow(uint64_t time) {
    s_now = time;
    s_haveNow = true;
}

uint64_t TimerBase::processTimers(uint64_t current) {
    // A timer may stop, start or destroy others as it fires; each round looks for the earliest due timer again.
    for (int guard = 0; guard < 1000; ++guard) {
        TimerBase *due = nullptr;
        for (TimerBase *t = s_firstTimer; t; t = t->m_next) {
            if (t->m_due <= current && (!due || t->m_due < due->m_due))
                due = t;
        }
        if (!due)
            break;
        due->m_due = UINT64_MAX;
        BatchScope batch;
        due->fire(current);
    }
    uint64_t next = UINT64_MAX;
    for (TimerBase *t = s_firstTimer; t; t = t->m_next)
        next = t->m_due < next ? t->m_due : next;
    return next;
}

// Resources.

// Function-local, because the generated resources register themselves from static constructors in other files.
static std::vector<std::pair<const ImageData *, int>> &imageSets() {
    static std::vector<std::pair<const ImageData *, int>> sets;
    return sets;
}

static std::vector<const FontData *> &fontList() {
    static std::vector<const FontData *> list;
    return list;
}

const GlyphData *FontData::glyph(uint32_t codePoint) const {
    int lo = 0, hi = glyphCount - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const uint32_t c = glyphs[mid].codePoint;
        if (c == codePoint)
            return &glyphs[mid];
        if (c < codePoint)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    if (codePoint != 0xfffd && codePoint != '?')
        return glyph('?');
    return nullptr;
}

void registerImages(const ImageData *images, int count) { imageSets().emplace_back(images, count); }

void registerFonts(const FontData *const *fonts, int count) {
    for (int i = 0; i < count; ++i)
        fontList().push_back(fonts[i]);
}

static const char *stripScheme(const char *s) {
    if (std::strncmp(s, "qrc:/", 5) == 0)
        s += 5;
    else if (std::strncmp(s, "qrc:", 4) == 0)
        s += 4;
    while (s[0] == '/' || (s[0] == '.' && s[1] == '/'))
        s += s[0] == '/' ? 1 : 2;
    return s;
}

const ImageData *findImage(const char *source) {
    const char *name = stripScheme(source);
    for (const auto &set : imageSets()) {
        for (int i = 0; i < set.second; ++i) {
            if (std::strcmp(stripScheme(set.first[i].name), name) == 0)
                return &set.first[i];
        }
    }
    return nullptr;
}

const FontData *findFont(const char *family, int pixelSize, bool bold, bool italic) {
    const FontData *best = nullptr;
    int bestScore = 0;
    for (const FontData *f : fontList()) {
        int score = std::abs(f->pixelSize - pixelSize) * 4;
        if (f->bold != bold)
            score += 3;
        if (f->italic != italic)
            score += 2;
        if (family && *family && std::strcmp(f->family, family) != 0)
            score += 1000;
        if (!best || score < bestScore) {
            best = f;
            bestScore = score;
        }
    }
    return best;
}

// The engine.

Engine &Engine::instance() {
    static Engine engine;
    return engine;
}

void Engine::initialize(int screenIndex) {
    m_platform = Platform::getPlatformInstance();
    std::size_t count = 0;
    const PlatformInterface::Screen *screens = m_platform ? m_platform->availableScreens(&count) : nullptr;
    if (screens && count > 0) {
        const std::size_t index = screenIndex >= 0 && std::size_t(screenIndex) < count ? std::size_t(screenIndex) : 0;
        m_screen = &screens[index];
        m_platform->initializeDisplay(m_screen);
    }
    requestFrame();
}

void Engine::setRootItem(Items::Item *root) {
    m_root = root;
    if (root && m_screen) {
        BatchScope batch;
        if (root->width.peek() <= 0 && !root->width.hasBinding())
            root->width.setValue(qreal(m_screen->size().width()));
        if (root->height.peek() <= 0 && !root->height.hasBinding())
            root->height.setValue(qreal(m_screen->size().height()));
    }
    m_dirty = m_screen ? Rect(PlatformInterface::Point(0, 0), m_screen->size()) : Rect();
    requestFrame();
}

void Engine::requestFrame() {
    if (m_framePending)
        return;
    m_framePending = true;
    if (!m_inUpdate && m_platform)
        m_platform->scheduleEngineUpdate(0);
}

void Engine::itemDestroyed(Items::Item *item) {
    if (m_grabber == item)
        m_grabber = nullptr;
    if (m_root == item)
        m_root = nullptr;
    if (!item->m_lastSceneRect.isEmpty())
        m_dirty = m_dirty.united(item->m_lastSceneRect);
}

uint64_t Engine::update(uint64_t timestamp) {
    m_inUpdate = true;
    TimerBase::setNow(timestamp);
    EventQueueBase::processAll();
    uint64_t next = TimerBase::processTimers(timestamp);
    if (m_framePending)
        renderFrame();
    // Something may have changed while painting, such as an implicit size.
    if (m_framePending && next > timestamp + 1)
        next = timestamp + 1;
    m_inUpdate = false;
    if (m_platform && next != UINT64_MAX)
        m_platform->scheduleEngineUpdate(next > timestamp ? next - timestamp : 0);
    return next;
}

void Engine::forgetRects(Items::Item *item) {
    if (!item->m_lastSceneRect.isEmpty())
        m_dirty = m_dirty.united(item->m_lastSceneRect);
    item->m_lastSceneRect = Rect();
    item->m_lastOpacity = -1;
    for (Items::Item *c = item->firstChild(); c; c = c->nextSibling())
        forgetRects(c);
}

void Engine::collectDirty(Items::Item *item, const Transform &parentTransform, qreal parentOpacity,
                          bool parentVisible) {
    if (item->m_visualDirty) {
        item->m_visualDirty = false;
        trackDependencies(&item->m_visualObserver, [item] { item->trackVisualProperties(); });
        item->m_visualDirty = true;
    }
    const bool visible = parentVisible && item->visible.peek();
    const qreal opacity = parentOpacity * item->opacity.peek();
    if (!visible || opacity <= 0.0) {
        item->m_visualDirty = false;
        forgetRects(item);
        return;
    }
    const Transform transform = item->localTransform() * parentTransform;
    if (item->m_visualDirty || item->m_lastOpacity != opacity || !(item->m_lastTransform == transform)) {
        const Rect now = transform.mapRect(item->boundingRect()).toAlignedRect();
        m_dirty = m_dirty.united(item->m_lastSceneRect).united(now);
        item->m_lastSceneRect = now;
        item->m_lastTransform = transform;
        item->m_lastOpacity = opacity;
        item->m_visualDirty = false;
    }
    for (Items::Item *c = item->firstChild(); c; c = c->nextSibling())
        collectDirty(c, transform, opacity, visible);
}

void Engine::renderFrame() {
    m_framePending = false;
    if (!m_root || !m_platform || !m_screen)
        return;
    collectDirty(m_root, Transform(), 1.0, true);
    const Rect screenRect(PlatformInterface::Point(0, 0), m_screen->size());
    Rect paint = m_dirty.intersected(screenRect);
    m_dirty = Rect();
    if (paint.isEmpty())
        return;
    const Platform::FrameBufferingType buffering = m_platform->frameBufferingType(nullptr);
    Rect region = paint;
    if (buffering == Platform::FlippedDoubleBuffering)
        region = paint.united(m_previousDirty).intersected(screenRect);
    m_previousDirty = paint;
    if (buffering == Platform::PartialBuffering) {
        const std::size_t pixels = m_platform->partialBufferPixelCount(nullptr);
        const Rect adjusted = m_platform->adjustedPartialUpdateRect(nullptr, region);
        const int width = adjusted.width() > 0 ? adjusted.width() : 1;
        int rows = pixels > 0 ? int(pixels / std::size_t(width)) : adjusted.height();
        rows = rows < 1 ? 1 : rows;
        for (int y = adjusted.top(); y < adjusted.bottom(); y += rows) {
            const int h = y + rows > adjusted.bottom() ? adjusted.bottom() - y : rows;
            paintRect(Rect(adjusted.x(), y, adjusted.width(), h));
        }
        m_platform->presentFrame(m_screen, adjusted);
        m_lastPainted = adjusted;
    } else {
        paintRect(region);
        m_platform->presentFrame(m_screen, region);
        m_lastPainted = region;
    }
    ++m_frames;
}

void Engine::paintRect(const Rect &rect) {
    PlatformInterface::DrawingDevice *device = m_platform->beginFrame(nullptr, rect);
    if (!device)
        return;
    const PlatformInterface::Point origin = device->origin();
    Items::PaintContext context;
    context.device = device;
    context.clip = rect.translated(-origin.x(), -origin.y()).intersected(Rect(0, 0, device->width(), device->height()));
    PlatformInterface::DrawingEngine *engine = device->drawingEngine();
    if (!engine)
        engine = device->fallbackDrawingEngine();
    engine->blendRect(device, context.clip, m_screen->backgroundColor(),
                      PlatformInterface::DrawingEngine::BlendMode_Source);
    paintItem(m_root, context, Transform::fromTranslation(-float(origin.x()), -float(origin.y())), 1.0, origin);
    m_platform->endFrame(nullptr);
}

void Engine::paintItem(Items::Item *item, Items::PaintContext &context, const Transform &parent, qreal parentOpacity,
                       const PlatformInterface::Point &origin) {
    if (!item->visible.peek())
        return;
    const qreal opacity = parentOpacity * item->opacity.peek();
    if (opacity <= 0.0)
        return;
    const Transform transform = item->localTransform() * parent;
    const Rect itemRect = item->m_lastSceneRect.translated(-origin.x(), -origin.y());
    const Rect savedClip = context.clip;
    if (itemRect.intersects(context.clip)) {
        context.transform = transform;
        context.opacity = int(std::lround(opacity * 256.0));
        item->paint(context);
    }
    if (!item->firstChild())
        return;
    if (item->clip.peek()) {
        const Rect own =
            transform.mapRect(RectF(0, 0, float(item->width.peek()), float(item->height.peek()))).toAlignedRect();
        context.clip = context.clip.intersected(own);
        if (context.clip.isEmpty()) {
            context.clip = savedClip;
            return;
        }
    }
    // Children in the order of z, then of declaration.
    bool sorted = true;
    std::vector<Items::Item *> children;
    for (Items::Item *c = item->firstChild(); c; c = c->nextSibling()) {
        if (!children.empty() && c->z.peek() < children.back()->z.peek())
            sorted = false;
        children.push_back(c);
    }
    if (!sorted)
        std::stable_sort(children.begin(), children.end(),
                         [](const Items::Item *a, const Items::Item *b) { return a->z.peek() < b->z.peek(); });
    for (Items::Item *c : children)
        paintItem(c, context, transform, opacity, origin);
    context.clip = savedClip;
}

Items::Item *Engine::hitTest(Items::Item *item, const Transform &parentTransform, float x, float y) {
    if (!item->visible.peek() || !item->enabled.peek())
        return nullptr;
    const Transform transform = item->localTransform() * parentTransform;
    bool invertible = false;
    const PlatformInterface::PointF local = transform.inverted(&invertible).map(PlatformInterface::PointF(x, y));
    if (!invertible)
        return nullptr;
    if (item->clip.peek() && (local.x() < 0 || local.y() < 0 || qreal(local.x()) >= item->width.peek() ||
                              qreal(local.y()) >= item->height.peek()))
        return nullptr;
    std::vector<Items::Item *> children;
    for (Items::Item *c = item->firstChild(); c; c = c->nextSibling())
        children.push_back(c);
    std::stable_sort(children.begin(), children.end(),
                     [](const Items::Item *a, const Items::Item *b) { return a->z.peek() < b->z.peek(); });
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
        if (Items::Item *hit = hitTest(*it, transform, x, y))
            return hit;
    }
    if (item->acceptsTouchAt(qreal(local.x()), qreal(local.y())))
        return item;
    return nullptr;
}

void Engine::handleTouch(int state, float x, float y) {
    if (!m_root)
        return;
    if (state == PlatformInterface::TouchPoint::Pressed) {
        if (m_grabber)
            m_grabber->touchCancel();
        m_grabber = hitTest(m_root, Transform(), x, y);
    }
    Items::Item *target = m_grabber;
    if (!target)
        return;
    bool invertible = false;
    const PlatformInterface::PointF local =
        target->sceneTransform().inverted(&invertible).map(PlatformInterface::PointF(x, y));
    if (state == PlatformInterface::TouchPoint::Released)
        m_grabber = nullptr;
    target->touchEvent(state, qreal(local.x()), qreal(local.y()));
}

void Engine::cancelTouch() {
    if (m_grabber)
        m_grabber->touchCancel();
    m_grabber = nullptr;
}

} // namespace Private

// Application.

static Application *s_application = nullptr;

Application::Application() : Application(ApplicationConfiguration()) {}

Application::Application(const ApplicationConfiguration &config) : m_config(config) {
    s_application = this;
    Private::Engine::instance().initialize(config.screenIndex());
}

Application::~Application() {
    if (s_application == this)
        s_application = nullptr;
}

Application *Application::instance() { return s_application; }

void Application::setRootItem(RootItem *root) {
    Private::Engine::instance().setRootItem(root ? root->rootItemPointer() : nullptr);
}

void Application::exec() {
    if (Platform::PlatformContext *p = Platform::getPlatformInstance())
        p->exec();
}

uint64_t Application::update() {
    Platform::PlatformContext *p = Platform::getPlatformInstance();
    return p ? p->update() : UINT64_MAX;
}

ApplicationSettings &Application::settings() { return m_settings; }

void initHardware() {
    if (Platform::PlatformContext *p = Platform::getPlatformInstance())
        p->initializeHardware();
}

void initPlatform() {
    if (Platform::PlatformContext *p = Platform::getPlatformInstance())
        p->initializePlatform();
}

// The interface that platforms call.

namespace PlatformInterface {

void updateEngine(uint64_t timestamp) { Private::Engine::instance().update(timestamp); }

void handleTouchEvent(const Screen *screen, uint64_t timestamp, const TouchPoint *touchPoints,
                      unsigned int pointCount) {
    QUL_UNUSED(screen);
    QUL_UNUSED(timestamp);
    if (pointCount == 0 || !touchPoints)
        return;
    const TouchPoint &p = touchPoints[0];
    Private::Engine::instance().handleTouch(int(p.state), p.position.x(), p.position.y());
    Private::Engine::instance().requestFrame();
}

void handleTouchCancelEvent(const Screen *screen, uint64_t timestamp) {
    QUL_UNUSED(screen);
    QUL_UNUSED(timestamp);
    Private::Engine::instance().cancelTouch();
}

void vlog(const char *format, va_list args) {
    char buffer[256];
    const int n = std::vsnprintf(buffer, sizeof buffer, format, args);
    Platform::PlatformContext *p = Platform::getPlatformInstance();
    const std::size_t length = n < 0 ? 0 : (std::size_t(n) < sizeof buffer ? std::size_t(n) : sizeof buffer - 1);
    for (std::size_t i = 0; i < length; ++i) {
        if (p)
            p->consoleWrite(buffer[i]);
        else
            std::fputc(buffer[i], stderr);
    }
}

void log(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vlog(format, args);
    va_end(args);
}

void *MemoryAllocator::allocate(size_t size) { return std::malloc(size); }

void MemoryAllocator::free(void *ptr) { std::free(ptr); }

void *MemoryAllocator::reallocate(void *ptr, size_t size) { return std::realloc(ptr, size); }

} // namespace PlatformInterface

// The defaults of PlatformContext.

namespace Platform {

void PlatformContext::initializeHardware() {}

void PlatformContext::exec() {
    for (;;)
        update();
}

void PlatformContext::consoleWrite(char character) { std::fputc(character, stdout); }

PlatformInterface::Screen *PlatformContext::availableScreens(size_t *screenCount) const {
    *screenCount = 0;
    return nullptr;
}

void PlatformContext::initializeDisplay(const PlatformInterface::Screen *screen) { QUL_UNUSED(screen); }

FrameBufferingType PlatformContext::frameBufferingType(const PlatformInterface::LayerEngine::ItemLayer *layer) const {
    QUL_UNUSED(layer);
    return SingleBuffering;
}

PlatformInterface::DrawingDevice *PlatformContext::beginFrame(const PlatformInterface::LayerEngine::ItemLayer *layer,
                                                              const PlatformInterface::Rect &rect,
                                                              int refreshInterval) {
    QUL_UNUSED(layer);
    QUL_UNUSED(rect);
    QUL_UNUSED(refreshInterval);
    return nullptr;
}

void PlatformContext::endFrame(const PlatformInterface::LayerEngine::ItemLayer *layer) { QUL_UNUSED(layer); }

FrameStatistics PlatformContext::presentFrame(const PlatformInterface::Screen *screen,
                                              const PlatformInterface::Rect &rect) {
    QUL_UNUSED(screen);
    QUL_UNUSED(rect);
    return FrameStatistics();
}

size_t PlatformContext::partialBufferPixelCount(const PlatformInterface::LayerEngine::ItemLayer *layer) const {
    QUL_UNUSED(layer);
    return 0;
}

PlatformInterface::Rect
PlatformContext::adjustedPartialUpdateRect(const PlatformInterface::LayerEngine::ItemLayer *layer,
                                           const PlatformInterface::Rect &rect) const {
    QUL_UNUSED(layer);
    return rect;
}

PlatformInterface::LayerEngine *PlatformContext::layerEngine() { return nullptr; }

PlatformInterface::MemoryAllocator *
PlatformContext::memoryAllocator(PlatformInterface::MemoryAllocator::AllocationType type) {
    QUL_UNUSED(type);
    static PlatformInterface::MemoryAllocator allocator;
    return &allocator;
}

void PlatformContext::waitUntilAsyncReadFinished(const void *begin, const void *end) {
    QUL_UNUSED(begin);
    QUL_UNUSED(end);
}

void PlatformContext::flushCachesForAsyncRead(const void *address, size_t length) {
    QUL_UNUSED(address);
    QUL_UNUSED(length);
}

Config PlatformContext::config() const { return Config(); }

PerformanceMetrics *PlatformContext::performanceMetrics() { return nullptr; }

} // namespace Platform
} // namespace Qul

int qul_printf(const char *format, ...) {
    va_list args;
    va_start(args, format);
    Qul::PlatformInterface::vlog(format, args);
    va_end(args);
    return 0;
}

void *qul_malloc(size_t size) { return std::malloc(size); }

void qul_free(void *ptr) { std::free(ptr); }

void *qul_realloc(void *ptr, size_t size) { return std::realloc(ptr, size); }
