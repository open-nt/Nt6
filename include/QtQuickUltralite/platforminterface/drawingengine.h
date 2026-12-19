// MIT License - see LICENSE
#pragma once

#include <platforminterface/drawingdevice.h>
#include <platforminterface/rect.h>
#include <platforminterface/rgba32.h>
#include <platforminterface/texture.h>
#include <platforminterface/transform.h>

namespace Qul {
namespace PlatformInterface {

struct PathData;
struct Brush;
struct StrokeProperties;

/*!
    How a path is filled where its outline crosses itself.

    \value PathOddEvenFill A point is inside if a line from it crosses the outline an odd number of times.
    \value PathWindingFill A point is inside if the outline winds around it a number of times other than 0.
*/
enum PathFillRule { PathOddEvenFill, PathWindingFill };

/*!
    \class Qul::PlatformInterface::DrawingEngine
    \brief Draws rectangles, images and text into a DrawingDevice.

    This class draws everything in software, into RGB16, RGB888, BGR888, RGB32, ARGB32 and ARGB32_Premultiplied
    devices. A platform with a GPU or a pixel engine derives from it, does what its hardware can, and calls the base
    class for the rest.

    Colors are Rgba32, not premultiplied. Opacities go from 0 (transparent) to 256 (opaque). Every operation is
    clipped to the device.

    \differences
    Nt draws with this software engine unless a platform derives its own. The software engine draws no paths:
    allocatePath() returns null, and blendPath() draws nothing.
    \enddifferences
*/
class DrawingEngine {
public:
    /*!
        How the engine combines what it draws with the pixels already in the device.

        \value BlendMode_SourceOver Draws over the pixels, blended by the alpha of what is drawn.
        \value BlendMode_Source Replaces the pixels with what is drawn.
    */
    enum BlendMode { BlendMode_SourceOver = 0, BlendMode_Source = 1 };

    /*!
        \class Qul::PlatformInterface::DrawingEngine::Path
        \brief A path that allocatePath() prepared for blendPath(). The software engine makes none.
    */
    struct Path {
        /*! Destroys the path. */
        virtual ~Path() = default;
    };

    /*! Constructs the software drawing engine. */
    DrawingEngine() = default;
    /*! Destroys the drawing engine. */
    virtual ~DrawingEngine() = default;
    DrawingEngine(const DrawingEngine &) = delete;
    DrawingEngine &operator=(const DrawingEngine &) = delete;

    /*! Fills \a rect of \a drawingDevice with \a color, combined as \a blendMode says. */
    virtual void blendRect(DrawingDevice *drawingDevice, const Rect &rect, Rgba32 color,
                           BlendMode blendMode = BlendMode_SourceOver);

    /*!
        Fills \a rect of \a drawingDevice with \a color, combined as \a blendMode says, with all four corners
        rounded by \a radius, clipped to \a clipRect. The corners are antialiased if the device has the hint
        RenderHint_Antialiasing.
    */
    virtual void blendRoundedRect(DrawingDevice *drawingDevice, const Rect &rect, const Rect &clipRect, Rgba32 color,
                                  int radius, BlendMode blendMode = BlendMode_SourceOver);

    /*!
        Draws the part \a sourceRect of the image \a source into \a drawingDevice with its top left at \a pos,
        with the opacity \a sourceOpacity, combined as \a blendMode says.
    */
    virtual void blendImage(DrawingDevice *drawingDevice, const Point &pos, const Texture &source,
                            const Rect &sourceRect, int sourceOpacity, BlendMode blendMode = BlendMode_SourceOver);

    /*!
        Draws \a color through the part \a sourceRect of the alpha map \a source into \a drawingDevice, with its
        top left at \a pos, combined as \a blendMode says. Text is drawn this way.
    */
    virtual void blendAlphaMap(DrawingDevice *drawingDevice, const Point &pos, const Texture &source,
                               const Rect &sourceRect, Rgba32 color, BlendMode blendMode = BlendMode_SourceOver);

    /*!
        Draws the part \a sourceRect of the image \a source into \a destinationRect of \a drawingDevice,
        transformed by \a transform and clipped to \a clipRect, with the opacity \a sourceOpacity, combined as
        \a blendMode says. The image is filtered if the device has the hint RenderHint_SmoothImageTransform.
    */
    virtual void blendTransformedImage(DrawingDevice *drawingDevice, const Transform &transform,
                                       const RectF &destinationRect, const Texture &source, const RectF &sourceRect,
                                       const Rect &clipRect, int sourceOpacity,
                                       BlendMode blendMode = BlendMode_SourceOver);

    /*!
        Draws \a color through the part \a sourceRect of the alpha map \a source into \a destinationRect of
        \a drawingDevice, transformed by \a transform and clipped to \a clipRect, combined as \a blendMode says.
    */
    virtual void blendTransformedAlphaMap(DrawingDevice *drawingDevice, const Transform &transform,
                                          const RectF &destinationRect, const Texture &source, const RectF &sourceRect,
                                          const Rect &clipRect, Rgba32 color,
                                          BlendMode blendMode = BlendMode_SourceOver);

    /*!
        Prepares the path \a pathData, filled by the rule \a fillRule, for blendPath(). Returns null if the engine
        draws no paths, as the software engine does not.
    */
    virtual Path *allocatePath(const PathData *pathData, PathFillRule fillRule);
    /*! Sets how \a path is stroked to \a strokeProperties. The software engine does nothing. */
    virtual void setStrokeProperties(Path *path, const StrokeProperties &strokeProperties);
    /*!
        Draws \a path into \a drawingDevice, transformed by \a transform and clipped to \a clipRect: filled
        with \a fillBrush and stroked with \a strokeBrush, either of which may be null, with the opacity
        \a sourceOpacity, combined as \a blendMode says. The software engine draws nothing.
    */
    virtual void blendPath(DrawingDevice *drawingDevice, Path *path, const Transform &transform, const Rect &clipRect,
                           const Brush *fillBrush, const Brush *strokeBrush, int sourceOpacity,
                           BlendMode blendMode = BlendMode_SourceOver);

    /*! Returns the render hints that the engine follows. The software engine follows both. */
    virtual RenderHints supportedRenderHints() const;

    /*!
        Waits until the hardware has finished drawing into \a rect of \a drawingDevice, so that the processor can
        use those pixels. The software engine draws at once and returns at once.
    */
    virtual void synchronizeForCpuAccess(DrawingDevice *drawingDevice, const Rect &rect);
};

} // namespace PlatformInterface
} // namespace Qul
