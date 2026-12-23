// MIT License - see LICENSE
#pragma once

#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// How the frame of the android platform is made of its windows: the window that fills the screen, and the dialogs over
// it, each with what is below it dimmed. The frame is made in software (QAndroidBackingStore) or, when windows render
// with OpenGL, on the GPU (QAndroidCompositor); both follow this. Kept apart from the platform, which needs the NDK, so
// that the tests can run it on any platform.
namespace QtAndroidPrivate {

// A visible window, as the frame needs it: the window that fills the screen first, then the dialogs over it, the
// topmost last. Sizes and places are in pixels of the screen.
struct LayerWindow {
    QSize image;           // the size of the window's frame
    QPoint corner;         // a dialog: where it is, from the top left corner of the part without the system bars
    double scrim = 0.32;   // a dialog: how dark it makes what is below it (Material's scrim, or what a style asks)
    double radius = 0;     // a dialog: the radius of its corners
    bool sheetBottom = false; // a sheet at the bottom edge: its lower corners are square
    bool sheetDrawer = false; // a drawer at the left edge: its left corners are square
};

// How a window is put in the frame.
struct Layer {
    QPoint at;          // where the top left pixel of its frame goes
    QSize image;        // the size of its frame
    // The part of its frame that is drawn, in its own pixels: columns [left, right), rows [first, last).
    int left = 0, right = 0, first = 0, last = 0;
    double scrim = 0;   // drawn first, over `scrimRect`: black with this opacity (0 for the window that fills it)
    QRect scrimRect;
    double radius = 0;
    bool squareBottom = false;
    bool squareLeft = false;

    bool visible() const { return right > left && last > first; }
};

// The layers of a frame of `buffer` pixels. The windows lie inside the system bars, from `origin`; the one that fills
// the screen is slid up by `slid` pixels (above the keyboard), and does not go over the bar at the top. Dialogs stop at
// `floor`, the top of the bar at the bottom.
inline std::vector<Layer> layoutLayers(const QSize &buffer, const QPoint &origin, int floor, int slid,
                                       const std::vector<LayerWindow> &windows) {
    std::vector<Layer> layers;
    layers.reserve(windows.size());
    const QRect inside(origin, QSize(buffer.width() - origin.x(), buffer.height() - origin.y()));
    for (std::size_t i = 0; i < windows.size(); ++i) {
        const LayerWindow &w = windows[i];
        const bool base = i == 0;
        Layer layer;
        layer.image = w.image;
        layer.at = origin;
        if (base) {
            layer.at.ry() -= slid;
        } else {
            layer.scrim = std::clamp(w.scrim, 0.0, 1.0);
            const int left = std::max(0, inside.left()), top = std::max(0, inside.top());
            layer.scrimRect = QRect(left, top, buffer.width() - left, buffer.height() - top);
            layer.at += w.corner;
            layer.radius = std::min(w.radius, std::min(w.image.width(), w.image.height()) / 2.0);
            layer.squareBottom = w.sheetBottom;
            layer.squareLeft = w.sheetDrawer;
        }
        layer.left = std::max(0, -layer.at.x());
        layer.right = std::min(w.image.width(), buffer.width() - layer.at.x());
        // What is slid up does not go over the bar at the top.
        layer.first = std::max({0, -layer.at.y(), base ? origin.y() - layer.at.y() : 0});
        layer.last = std::min(w.image.height(), (base ? buffer.height() : std::min(buffer.height(), floor)) - layer.at.y());
        layers.push_back(layer);
    }
    return layers;
}

// How much of the pixel (x, y) of a layer's frame (`w` by `h`) its rounded corners leave, from 0 to 1. The corners of a
// sheet that touch its edge of the screen are square.
inline double cornerCoverage(int x, int y, int w, int h, double radius, bool squareBottom, bool squareLeft) {
    if (radius <= 0)
        return 1.0;
    const double dy = radius - (squareBottom ? y + 0.5 : std::min(y + 0.5, h - y - 0.5));
    if (dy <= 0)
        return 1.0;
    const double fromRight = w - x - 0.5;
    const double dx = radius - (squareLeft ? fromRight : std::min(x + 0.5, fromRight));
    if (dx <= 0)
        return 1.0;
    return std::clamp(radius - std::hypot(dx, dy) + 0.5, 0.0, 1.0);
}

} // namespace QtAndroidPrivate
