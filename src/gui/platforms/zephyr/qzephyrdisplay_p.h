// MIT License - see LICENSE
#pragma once

#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtGui/qimage.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// What the zephyr platform does to the pixels, the touches and the keys that it is given, kept apart from the
// platform, which needs the headers of Zephyr, so that the tests can run it on any platform. The platform composes
// what the windows show into 32-bit pixels (0xAARRGGBB, as QImage::Format_ARGB32 keeps them), a band of rows at a
// time, and converts the band to the pixel format of the display before it writes it.
namespace QtZephyrPrivate {

// The pixel formats of Zephyr's display API that the platform writes (enum display_pixel_format).
enum class PixelFormat {
    Rgb888,   // bytes B, G, R
    Bgr888,   // bytes R, G, B
    Argb8888, // bytes B, G, R, A
    Xrgb8888, // bytes B, G, R, X
    Abgr8888, // bytes R, G, B, A
    Rgba8888, // bytes A, B, G, R
    Bgra8888, // bytes A, R, G, B
    Rgb565,   // 16 bits, little endian: R in 15..11, G in 10..5, B in 4..0
    Rgb565X,  // the same, big endian
    L8,       // 8 bits of luminance
    Al88,     // luminance, then alpha
    L4,       // 4 bits of luminance, the left pixel in the high nibble
    Mono01,   // 1 bit, 0 black and 1 white
    Mono10,   // 1 bit, 1 black and 0 white
};

// The display: its size in pixels, its format, and how it takes its pixels (struct display_capabilities).
struct DisplayLayout {
    QSize size;
    PixelFormat format = PixelFormat::Argb8888;
    bool monoVtiled = false;   // a byte of a monochrome display is a column of 8 pixels (SCREEN_INFO_MONO_VTILED)
    bool monoMsbFirst = false; // the first pixel of a byte is its high bit (SCREEN_INFO_MONO_MSB_FIRST)
    bool fullWidth = false;    // a write covers whole rows (SCREEN_INFO_X_ALIGNMENT_WIDTH)
};

inline bool isMono(PixelFormat format) { return format == PixelFormat::Mono01 || format == PixelFormat::Mono10; }

// The bits that a pixel of the format takes.
inline int bitsPerPixel(PixelFormat format) {
    switch (format) {
    case PixelFormat::Rgb888:
    case PixelFormat::Bgr888:
        return 24;
    case PixelFormat::Argb8888:
    case PixelFormat::Xrgb8888:
    case PixelFormat::Abgr8888:
    case PixelFormat::Rgba8888:
    case PixelFormat::Bgra8888:
        return 32;
    case PixelFormat::Rgb565:
    case PixelFormat::Rgb565X:
    case PixelFormat::Al88:
        return 16;
    case PixelFormat::L8:
        return 8;
    case PixelFormat::L4:
        return 4;
    case PixelFormat::Mono01:
    case PixelFormat::Mono10:
        return 1;
    }
    return 32;
}

// The rows that a write starts and ends on a multiple of: 8 for a display whose bytes are columns of 8 pixels.
inline int rowUnit(const DisplayLayout &layout) { return isMono(layout.format) && layout.monoVtiled ? 8 : 1; }

// The columns that a write starts on a multiple of, so that it begins with a whole byte.
inline int columnUnit(const DisplayLayout &layout) {
    if (isMono(layout.format) && !layout.monoVtiled)
        return 8;
    return layout.format == PixelFormat::L4 ? 2 : 1;
}

// The part of the display that a write of `rect` covers: `rect` inside the display, widened to whole bytes, to whole
// tiles of rows, and to whole rows where the display needs them. Empty if `rect` is outside it.
inline QRect alignedRect(const QRect &rect, const DisplayLayout &layout) {
    const QRect inside = rect & QRect(QPoint(0, 0), layout.size);
    if (inside.isEmpty())
        return QRect();
    const int columns = columnUnit(layout);
    const int rows = rowUnit(layout);
    int left = inside.left() / columns * columns;
    int right = std::min(layout.size.width(), (inside.right() + columns) / columns * columns);
    if (layout.fullWidth) {
        left = 0;
        right = layout.size.width();
    }
    const int top = inside.top() / rows * rows;
    const int bottom = std::min(layout.size.height(), (inside.bottom() + rows) / rows * rows);
    return QRect(QPoint(left, top), QPoint(right - 1, bottom - 1));
}

// The bytes that `width` x `height` pixels take in the format of the display, packed (the pitch is the width).
inline std::size_t bytesFor(int width, int height, const DisplayLayout &layout) {
    const auto w = static_cast<std::size_t>(std::max(0, width));
    const auto h = static_cast<std::size_t>(std::max(0, height));
    if (isMono(layout.format))
        return layout.monoVtiled ? w * ((h + 7) / 8) : (w + 7) / 8 * h;
    if (layout.format == PixelFormat::L4)
        return (w + 1) / 2 * h;
    return w * h * static_cast<std::size_t>(bitsPerPixel(layout.format)) / 8;
}

// How many rows of `width` 32-bit pixels a band of `bytes` bytes holds: a whole number of tiles, and at least one.
inline int bandRows(int width, std::size_t bytes, const DisplayLayout &layout) {
    const int unit = rowUnit(layout);
    const std::size_t row = static_cast<std::size_t>(std::max(1, width)) * 4;
    const int rows = static_cast<int>(std::min<std::size_t>(bytes / row, 1U << 16));
    return std::max(unit, rows / unit * unit);
}

// The luminance of a pixel, 0 to 255 (the weights of BT.709).
inline int luminance(std::uint32_t pixel) {
    const std::uint32_t r = (pixel >> 16) & 0xffU;
    const std::uint32_t g = (pixel >> 8) & 0xffU;
    const std::uint32_t b = pixel & 0xffU;
    return static_cast<int>((r * 54U + g * 183U + b * 19U) >> 8);
}

// Converts `height` rows of `width` pixels, packed, to the format of the display, in place: the pixels of the display
// start at `pixels` and are packed too, with no gap between rows. Each byte is written after every pixel that it is
// made from has been read, and never past one that is still to be read, so the buffer serves for both. Returns the
// bytes written. A monochrome pixel is white where its luminance is at least half.
inline std::size_t convertInPlace(std::uint32_t *pixels, int width, int height, const DisplayLayout &layout) {
    auto *out = reinterpret_cast<unsigned char *>(pixels);
    const std::size_t count =
        static_cast<std::size_t>(std::max(0, width)) * static_cast<std::size_t>(std::max(0, height));
    const auto byteOf = [](std::uint32_t value, int shift) {
        return static_cast<unsigned char>((value >> shift) & 0xffU);
    };
    switch (layout.format) {
    case PixelFormat::Argb8888:
    case PixelFormat::Xrgb8888:
        // Already the layout of the display on a little-endian processor; the alpha is opaque.
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t p = pixels[i];
            out[i * 4] = byteOf(p, 0);
            out[i * 4 + 1] = byteOf(p, 8);
            out[i * 4 + 2] = byteOf(p, 16);
            out[i * 4 + 3] = 0xff;
        }
        break;
    case PixelFormat::Abgr8888:
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t p = pixels[i];
            out[i * 4] = byteOf(p, 16);
            out[i * 4 + 1] = byteOf(p, 8);
            out[i * 4 + 2] = byteOf(p, 0);
            out[i * 4 + 3] = 0xff;
        }
        break;
    case PixelFormat::Rgba8888:
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t p = pixels[i];
            out[i * 4] = 0xff;
            out[i * 4 + 1] = byteOf(p, 0);
            out[i * 4 + 2] = byteOf(p, 8);
            out[i * 4 + 3] = byteOf(p, 16);
        }
        break;
    case PixelFormat::Bgra8888:
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t p = pixels[i];
            out[i * 4] = 0xff;
            out[i * 4 + 1] = byteOf(p, 16);
            out[i * 4 + 2] = byteOf(p, 8);
            out[i * 4 + 3] = byteOf(p, 0);
        }
        break;
    case PixelFormat::Rgb888:
    case PixelFormat::Bgr888: {
        const bool blueFirst = layout.format == PixelFormat::Rgb888;
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t p = pixels[i];
            out[i * 3] = byteOf(p, blueFirst ? 0 : 16);
            out[i * 3 + 1] = byteOf(p, 8);
            out[i * 3 + 2] = byteOf(p, blueFirst ? 16 : 0);
        }
        break;
    }
    case PixelFormat::Rgb565:
    case PixelFormat::Rgb565X: {
        const bool little = layout.format == PixelFormat::Rgb565;
        for (std::size_t i = 0; i < count; ++i) {
            const std::uint32_t p = pixels[i];
            const std::uint32_t v = ((p >> 8) & 0xf800U) | ((p >> 5) & 0x07e0U) | ((p >> 3) & 0x001fU);
            out[i * 2] = byteOf(v, little ? 0 : 8);
            out[i * 2 + 1] = byteOf(v, little ? 8 : 0);
        }
        break;
    }
    case PixelFormat::L8:
        for (std::size_t i = 0; i < count; ++i)
            out[i] = static_cast<unsigned char>(luminance(pixels[i]));
        break;
    case PixelFormat::Al88:
        for (std::size_t i = 0; i < count; ++i) {
            const int l = luminance(pixels[i]);
            out[i * 2] = static_cast<unsigned char>(l);
            out[i * 2 + 1] = 0xff;
        }
        break;
    case PixelFormat::L4: {
        std::size_t at = 0;
        for (int y = 0; y < height; ++y) {
            const std::uint32_t *row = pixels + static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
            for (int x = 0; x < width; x += 2) {
                const int left = luminance(row[x]) >> 4;
                const int right = x + 1 < width ? luminance(row[x + 1]) >> 4 : 0;
                out[at++] = static_cast<unsigned char>((left << 4) | right);
            }
        }
        return at;
    }
    case PixelFormat::Mono01:
    case PixelFormat::Mono10: {
        const bool whiteIsOne = layout.format == PixelFormat::Mono01;
        const auto bit = [&](std::uint32_t pixel) { return (luminance(pixel) >= 128) == whiteIsOne ? 1U : 0U; };
        const auto place = [&](int index) { return layout.monoMsbFirst ? 7 - index : index; };
        std::size_t at = 0;
        if (layout.monoVtiled) {
            // A byte is a column of 8 rows; the bytes of a tile of 8 rows follow each other across the band.
            for (int top = 0; top < height; top += 8) {
                for (int x = 0; x < width; ++x) {
                    unsigned value = 0;
                    for (int k = 0; k < 8 && top + k < height; ++k)
                        value |= bit(pixels[static_cast<std::size_t>(top + k) * static_cast<std::size_t>(width) +
                                            static_cast<std::size_t>(x)])
                                 << place(k);
                    out[at++] = static_cast<unsigned char>(value);
                }
            }
            return at;
        }
        for (int y = 0; y < height; ++y) {
            const std::uint32_t *row = pixels + static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
            for (int x = 0; x < width; x += 8) {
                unsigned value = 0;
                for (int k = 0; k < 8 && x + k < width; ++k)
                    value |= bit(row[x + k]) << place(k);
                out[at++] = static_cast<unsigned char>(value);
            }
        }
        return at;
    }
    }
    return bytesFor(width, height, layout);
}

// A window as the screen shows it, from the bottom up.
struct Layer {
    const QImage *image = nullptr; // its contents, 32-bit, premultiplied
    QPoint at;                     // where its top left corner is, in pixels of the display
    std::uint32_t scrim = 0;       // how much of 256 black is laid over what is below it first (a dialog's)
    double radius = 0;             // the radius of its corners, in pixels
    bool squareBottom = false;     // its bottom corners are square (a sheet at the bottom of the screen)
    bool squareLeft = false;       // its left corners are square (a drawer)
};

// Mixes two opaque pixels: `amount` of 256 of the second.
inline std::uint32_t mixPixels(std::uint32_t below, std::uint32_t above, std::uint32_t amount) {
    const std::uint32_t rest = 256 - amount;
    const std::uint32_t outer = (((below & 0x00ff00ffU) * rest + (above & 0x00ff00ffU) * amount) >> 8) & 0x00ff00ffU;
    const std::uint32_t green = (((below & 0x0000ff00U) * rest + (above & 0x0000ff00U) * amount) >> 8) & 0x0000ff00U;
    return 0xff000000U | outer | green;
}

// A premultiplied pixel over an opaque one.
inline std::uint32_t overPixel(std::uint32_t below, std::uint32_t above) {
    const std::uint32_t alpha = above >> 24;
    if (alpha == 0xffU)
        return above;
    if (alpha == 0)
        return below;
    const std::uint32_t rest = 255 - alpha;
    const std::uint32_t outer = ((below & 0x00ff00ffU) * rest / 255) & 0x00ff00ffU;
    const std::uint32_t green = ((below & 0x0000ff00U) * rest / 255) & 0x0000ff00U;
    return 0xff000000U | (((above & 0x00ff00ffU) + outer) & 0x00ff00ffU) |
           (((above & 0x0000ff00U) + green) & 0x0000ff00U);
}

// What the screen shows in `rect` (in pixels of the display), as opaque pixels, packed in rows of rect.width(): black,
// and on it the layers from the bottom up, each over the scrim that it brings.
inline void compose(const std::vector<Layer> &layers, const QRect &rect, std::uint32_t *out) {
    const auto width = static_cast<std::size_t>(std::max(0, rect.width()));
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        std::uint32_t *row = out + static_cast<std::size_t>(y - rect.top()) * width;
        std::fill(row, row + width, 0xff000000U);
        for (const Layer &layer : layers) {
            if (layer.scrim > 0) {
                for (std::size_t x = 0; x < width; ++x)
                    row[x] = mixPixels(row[x], 0xff000000U, std::min<std::uint32_t>(layer.scrim, 256));
            }
            if (!layer.image || layer.image->isNull())
                continue;
            const QImage &image = *layer.image;
            const int line = y - layer.at.y();
            if (line < 0 || line >= image.height())
                continue;
            const int first = std::max(rect.left(), layer.at.x());
            const int last = std::min(rect.right() + 1, layer.at.x() + image.width());
            if (first >= last)
                continue;
            const auto *source = reinterpret_cast<const std::uint32_t *>(image.constScanLine(line));
            const double radius = std::min(layer.radius, std::min(image.width(), image.height()) / 2.0);
            const double dy =
                radius - (layer.squareBottom ? line + 0.5 : std::min(line + 0.5, image.height() - line - 0.5));
            for (int x = first; x < last; ++x) {
                const int column = x - layer.at.x();
                std::uint32_t &target = row[x - rect.left()];
                const std::uint32_t pixel = overPixel(target, source[column]);
                if (dy <= 0) {
                    target = pixel;
                    continue;
                }
                // How far into a rounded corner this row and column are.
                const double fromRight = image.width() - column - 0.5;
                const double dx = radius - (layer.squareLeft ? fromRight : std::min(column + 0.5, fromRight));
                if (dx <= 0) {
                    target = pixel;
                    continue;
                }
                const double covered = std::clamp(radius - std::hypot(dx, dy) + 0.5, 0.0, 1.0);
                target = mixPixels(target, pixel, static_cast<std::uint32_t>(covered * 256));
            }
        }
    }
}

// What a touch point did since the report before.
enum class TouchState { Pressed, Moved, Stationary, Released };

struct TouchPoint {
    int id = 0;
    TouchState state = TouchState::Stationary;
    QPoint position; // in pixels of the display
};

// The fingers of a touch screen, from the events of Zephyr's input subsystem. A driver reports, for each finger that
// changed, its slot (INPUT_ABS_MT_SLOT, where the screen tells fingers apart), its position (INPUT_ABS_X and
// INPUT_ABS_Y) and whether it touches (INPUT_BTN_TOUCH), and then marks the end of the report (sync). A driver of a
// single finger gives no slot. A finger keeps touching, as it moves, until it is reported up.
class TouchTracker {
public:
    static constexpr int kMaxSlots = 10;

    void slot(int index) { m_current = std::clamp(index, 0, kMaxSlots - 1); }
    void position(int axis, int value) {
        Slot &s = current();
        (axis == 0 ? s.next.rx() : s.next.ry()) = value;
    }
    void contact(bool down) { current().wantDown = down; }

    // At the end of a report: every finger that changed, and the ones that stay down as Stationary; empty if nothing
    // changed.
    std::vector<TouchPoint> sync() {
        std::vector<TouchPoint> points;
        bool changed = false;
        for (std::size_t i = 0; i < m_slots.size(); ++i) {
            Slot &s = m_slots[i];
            if (!s.down && !s.wantDown) {
                s.position = s.next;
                continue;
            }
            TouchPoint point;
            point.id = static_cast<int>(i);
            if (!s.down) {
                point.state = TouchState::Pressed;
            } else if (!s.wantDown) {
                point.state = TouchState::Released;
            } else {
                point.state = s.next != s.position ? TouchState::Moved : TouchState::Stationary;
            }
            point.position = s.next;
            changed = changed || point.state != TouchState::Stationary;
            s.down = s.wantDown;
            s.position = s.next;
            points.push_back(point);
        }
        if (!changed)
            points.clear();
        return points;
    }
    bool anyDown() const {
        return std::any_of(m_slots.begin(), m_slots.end(), [](const Slot &s) { return s.down; });
    }

private:
    struct Slot {
        bool down = false;     // as last reported
        bool wantDown = false; // as this report has it
        QPoint position;       // as last reported
        QPoint next;           // as this report has it
    };
    Slot &current() {
        if (static_cast<std::size_t>(m_current) >= m_slots.size())
            m_slots.resize(static_cast<std::size_t>(m_current) + 1);
        return m_slots[static_cast<std::size_t>(m_current)];
    }

    std::vector<Slot> m_slots;
    int m_current = 0;
};

// The Qt key, and the text it types on a US keyboard, for a key code of Zephyr's input subsystem (INPUT_KEY_*, the
// codes of Linux's evdev). Qt::Key_unknown for a code that it does not know.
inline int qtKeyForCode(int code, bool shift, QString *text) {
    const auto typed = [text](char c) { *text = QString(QChar(static_cast<char16_t>(c))); };
    // The rows of letters begin at Q (16), A (30) and Z (44).
    static const char rows[][11] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const int starts[] = {16, 30, 44};
    for (int r = 0; r < 3; ++r) {
        const int index = code - starts[r];
        const auto length = static_cast<int>(std::char_traits<char>::length(rows[r]));
        if (index >= 0 && index < length) {
            const char letter = rows[r][index];
            typed(static_cast<char>(shift ? letter - 'a' + 'A' : letter));
            return Qt::Key_A + (letter - 'a');
        }
    }
    // 1 to 9 are 2 to 10, and 0 is 11.
    if (code >= 2 && code <= 11) {
        static const char shifted[] = "!@#$%^&*()";
        const int digit = code == 11 ? 0 : code - 1;
        typed(shift ? shifted[code - 2] : static_cast<char>('0' + digit));
        return Qt::Key_0 + digit;
    }
    // F1 to F10 are 59 to 68.
    if (code >= 59 && code <= 68)
        return Qt::Key_F1 + (code - 59);
    struct Punctuation {
        int code;
        char plain;
        char shifted;
        int key;
        int shiftedKey;
    };
    static const Punctuation punctuation[] = {
        {12, '-', '_', Qt::Key_Minus, Qt::Key_Underscore},
        {13, '=', '+', Qt::Key_Equal, Qt::Key_Plus},
        {26, '[', '{', Qt::Key_BracketLeft, Qt::Key_BraceLeft},
        {27, ']', '}', Qt::Key_BracketRight, Qt::Key_BraceRight},
        {39, ';', ':', Qt::Key_Semicolon, Qt::Key_Colon},
        {40, '\'', '"', Qt::Key_Apostrophe, Qt::Key_QuoteDbl},
        {41, '`', '~', Qt::Key_QuoteLeft, Qt::Key_AsciiTilde},
        {43, '\\', '|', Qt::Key_Backslash, Qt::Key_Bar},
        {51, ',', '<', Qt::Key_Comma, Qt::Key_Less},
        {52, '.', '>', Qt::Key_Period, Qt::Key_Greater},
        {53, '/', '?', Qt::Key_Slash, Qt::Key_Question},
    };
    for (const Punctuation &p : punctuation) {
        if (p.code == code) {
            typed(shift ? p.shifted : p.plain);
            return shift ? p.shiftedKey : p.key;
        }
    }
    switch (code) {
    case 1:
        return Qt::Key_Escape;
    case 14:
        return Qt::Key_Backspace;
    case 15:
        typed('\t');
        return Qt::Key_Tab;
    case 28:
    case 96:
        typed('\r');
        return Qt::Key_Return;
    case 57:
        typed(' ');
        return Qt::Key_Space;
    case 29:
    case 97:
        return Qt::Key_Control;
    case 42:
    case 54:
        return Qt::Key_Shift;
    case 56:
    case 100:
        return Qt::Key_Alt;
    case 125:
    case 126:
        return Qt::Key_Meta;
    case 58:
        return Qt::Key_CapsLock;
    case 87:
        return Qt::Key_F11;
    case 88:
        return Qt::Key_F12;
    case 102:
        return Qt::Key_Home;
    case 103:
        return Qt::Key_Up;
    case 104:
        return Qt::Key_PageUp;
    case 105:
        return Qt::Key_Left;
    case 106:
        return Qt::Key_Right;
    case 107:
        return Qt::Key_End;
    case 108:
        return Qt::Key_Down;
    case 109:
        return Qt::Key_PageDown;
    case 110:
        return Qt::Key_Insert;
    case 111:
        return Qt::Key_Delete;
    case 139:
        return Qt::Key_Menu;
    case 158:
        return Qt::Key_Back;
    default:
        return Qt::Key_unknown;
    }
}

} // namespace QtZephyrPrivate
