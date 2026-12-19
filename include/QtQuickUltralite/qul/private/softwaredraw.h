// MIT License - see LICENSE
#pragma once

// Drawing that the software engine does beyond DrawingEngine's interface, for the items.

#include <platforminterface/drawingengine.h>

namespace Qul {
namespace Private {
namespace Software {

// Fills the part of the rounded rectangle outer that is outside the rounded rectangle inner (none if inner is
// empty), within clipRect. Rectangle draws its border with it.
void blendRoundedRing(PlatformInterface::DrawingDevice *device, const PlatformInterface::Rect &outer, float outerRadius,
                      const PlatformInterface::Rect &inner, float innerRadius, const PlatformInterface::Rect &clipRect,
                      PlatformInterface::Rgba32 color, PlatformInterface::DrawingEngine::BlendMode blendMode);

// Draws source's sourceRect into destinationRect mapped by transform, within clipRect; as an alpha map of color
// if alphaMap.
void blendTransformed(PlatformInterface::DrawingDevice *device, const PlatformInterface::Transform &transform,
                      const PlatformInterface::RectF &destinationRect, const PlatformInterface::Texture &source,
                      const PlatformInterface::RectF &sourceRect, const PlatformInterface::Rect &clipRect,
                      int sourceOpacity, bool alphaMap, PlatformInterface::Rgba32 color,
                      PlatformInterface::DrawingEngine::BlendMode blendMode, bool smooth);

} // namespace Software
} // namespace Private
} // namespace Qul
