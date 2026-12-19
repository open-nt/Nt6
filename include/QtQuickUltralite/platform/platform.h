// MIT License - see LICENSE
#pragma once

#include <platforminterface/drawingdevice.h>
#include <platforminterface/layerengine.h>
#include <platforminterface/log.h>
#include <platforminterface/memoryallocator.h>
#include <platforminterface/rect.h>
#include <platforminterface/screen.h>
#include <platforminterface/updateengine.h>

/*!
    \namespace Qul::Platform
    \brief The Qul::Platform namespace holds the interface that a port of Nt Quick Ultralite to a board implements.

    A port derives from PlatformContext and returns its instance from getPlatformInstance().

    \differences
    Nt adds the headless platform of Qul::Platform::Headless, for tests.
    \enddifferences
*/

namespace Qul {
namespace Platform {

/*!
    How the platform buffers the frames of a layer, which decides what the engine redraws.

    \value FlippedDoubleBuffering Two buffers that swap places: what was drawn into a buffer two frames ago is still
        there, so the engine also redraws what changed in the frame before.
    \value SingleBuffering One buffer, or two where the front one is copied to the back one: the last frame is
        still there, so the engine redraws only what changed.
    \value CopyingDoubleBuffering The same as SingleBuffering.
    \value PartialBuffering Each frame is drawn in strips into a small buffer of
        PlatformContext::partialBufferPixelCount() pixels, one beginFrame() and endFrame() for each strip.
    \value OtherBuffering Another kind; Nt redraws what changed, as for SingleBuffering.
*/
enum FrameBufferingType {
    FlippedDoubleBuffering,
    SingleBuffering,
    CopyingDoubleBuffering = SingleBuffering,
    PartialBuffering,
    OtherBuffering
};

/*!
    \class Qul::Platform::FrameStatistics
    \brief What presenting a frame took, as PlatformContext::presentFrame() measures it.

    The platform fills in what it measures and leaves the rest 0.

    \differences
    Nt's engine does not read the statistics.
    \enddifferences
*/
struct FrameStatistics {
    /*! The refresh delta of the frame, if the platform measures it; otherwise 0. */
    int refreshDelta = 0;
    /*! The budget that remained for the frame, if the platform measures it; otherwise 0. */
    int remainingBudget = 0;
};

/*!
    \class Qul::Platform::Config
    \brief The configuration of a platform, which PlatformContext::config() returns.

    \differences
    Nt's engine does not read it.
    \enddifferences
*/
struct Config {
    /*! Whether the platform caches rendered text. */
    bool textCacheEnabled = false;
    /*! The size of the text cache, in bytes. */
    size_t textCacheSize = 0;
};

/*!
    \class Qul::Platform::PerformanceMetrics
    \brief Measurements that a platform may collect, which PlatformContext::performanceMetrics() returns.
*/
struct PerformanceMetrics {
    /*! The most heap memory that was in use. */
    uint64_t maxHeapUsage = 0;
    /*! The most stack that was in use. */
    uint64_t maxStackUsage = 0;
    /*! The load of the processor. */
    float cpuLoad = 0;
};

/*!
    \class Qul::Platform::PlatformContext
    \brief The port of the engine to a platform: its clock, main loop, screens, framebuffers and console.

    A port derives from PlatformContext, implements the pure functions, and the display functions if it has a
    display, and returns its instance from getPlatformInstance(). The engine asks for updates with
    scheduleEngineUpdate(), and the port's update() runs them with PlatformInterface::updateEngine().

    To draw a frame, the engine asks frameBufferingType(), calls beginFrame() for a DrawingDevice, draws into it and
    calls endFrame(), and then presentFrame(). With PartialBuffering it calls beginFrame() and endFrame() once for
    each strip of the frame.

    \differences
    Nt draws every screen into one layer: the functions that take an \c ItemLayer receive null, and layerEngine(),
    memoryAllocator(), waitUntilAsyncReadFinished(), flushCachesForAsyncRead(), config() and performanceMetrics()
    are not called by the engine. The functions that are not pure have defaults for a platform with no display.
    \enddifferences

    \sa Qul::Platform::Headless
*/
class PlatformContext {
public:
    /*! Destroys the platform context. */
    virtual ~PlatformContext() = default;

    /*!
        Sets up the clocks, pins and memories that the engine needs; Qul::initHardware() calls it. The default does
        nothing.
    */
    virtual void initializeHardware();
    /*! Sets up the rest of the platform; Qul::initPlatform() calls it. */
    virtual void initializePlatform() = 0;
    /*! Returns the time since start-up in milliseconds. */
    virtual uint64_t currentTimestamp() = 0;
    /*!
        Asks for an update of the engine \a timestamp milliseconds from now; 0 asks for one as soon as possible.
        The port keeps the earliest update that was asked for. It may be called from an interrupt.
    */
    virtual void scheduleEngineUpdate(uint64_t timestamp) = 0;
    /*!
        Updates the engine with PlatformInterface::updateEngine() if an update is due, and returns the time of
        currentTimestamp() at which the next one is due, or \c UINT64_MAX if none is.
    */
    virtual uint64_t update() = 0;
    /*!
        Runs the platform's main loop, which normally never returns. The default calls update() for ever; a port
        sleeps until the next update is due.
    */
    virtual void exec();
    /*! Returns a uniformly distributed random number in [0, 1). */
    virtual double rand() = 0;
    /*!
        Writes \a character, one character of the log, to the platform's console. The default writes it to the
        standard output.
    */
    virtual void consoleWrite(char character);

    /*!
        Returns the screens of the platform, and their number in \a screenCount. The default has none.
    */
    virtual PlatformInterface::Screen *availableScreens(size_t *screenCount) const;
    /*! Switches the display of \a screen on; the engine calls it when the Application is constructed. */
    virtual void initializeDisplay(const PlatformInterface::Screen *screen);
    /*! Returns how the frames of \a layer are buffered. The default is SingleBuffering. */
    virtual FrameBufferingType frameBufferingType(const PlatformInterface::LayerEngine::ItemLayer *layer) const;
    /*!
        Returns the device to draw the rectangle \a rect of the next frame of \a layer into, or null if no frame
        can be drawn now. \a refreshInterval is the number of display refreshes between frames that the engine asks
        for; Nt's engine passes 1. The default returns null.
    */
    virtual PlatformInterface::DrawingDevice *beginFrame(const PlatformInterface::LayerEngine::ItemLayer *layer,
                                                         const PlatformInterface::Rect &rect, int refreshInterval = 1);
    /*! Ends drawing into the device that beginFrame() returned for \a layer. The default does nothing. */
    virtual void endFrame(const PlatformInterface::LayerEngine::ItemLayer *layer);
    /*!
        Shows the frame on \a screen; \a rect is the part of the screen that changed. Returns what presenting
        the frame took. The default does nothing.
    */
    virtual FrameStatistics presentFrame(const PlatformInterface::Screen *screen, const PlatformInterface::Rect &rect);
    /*!
        Returns the number of pixels of the partial framebuffer of \a layer under PartialBuffering, or 0. The
        default returns 0.
    */
    virtual size_t partialBufferPixelCount(const PlatformInterface::LayerEngine::ItemLayer *layer) const;
    /*!
        Returns the rectangle of \a layer that the platform wants redrawn in place of \a rect, under
        PartialBuffering. The default returns \a rect.
    */
    virtual PlatformInterface::Rect adjustedPartialUpdateRect(const PlatformInterface::LayerEngine::ItemLayer *layer,
                                                              const PlatformInterface::Rect &rect) const;
    /*! Returns the engine of the hardware layers, or null, the default, if the platform has none. */
    virtual PlatformInterface::LayerEngine *layerEngine();
    /*!
        Returns the allocator for memory of the kind \a type. The default returns an allocator that uses the
        C heap for every kind.
    */
    virtual PlatformInterface::MemoryAllocator *
    memoryAllocator(PlatformInterface::MemoryAllocator::AllocationType type);
    /*! Waits until no DMA transfer reads from the memory from \a begin up to \a end. The default returns at once. */
    virtual void waitUntilAsyncReadFinished(const void *begin, const void *end);
    /*!
        Writes back the caches over the \a length bytes at \a address before a DMA transfer reads them. The
        default does nothing.
    */
    virtual void flushCachesForAsyncRead(const void *address, size_t length);
    /*! Returns the platform's configuration. The default is a Config with no text cache. */
    virtual Config config() const;
    /*! Returns the platform's measurements, or null, the default, if it collects none. */
    virtual PerformanceMetrics *performanceMetrics();
};

/*!
    Returns the platform that the engine runs on. Every port defines it, returning one instance of its
    PlatformContext.
*/
PlatformContext *getPlatformInstance();

} // namespace Platform
} // namespace Qul
