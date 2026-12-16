// MIT License - see LICENSE
//
// Svgbob drawings (see qdiagram_p.h): ASCII art traced on its grid of characters and drawn with QPainter. Lines
// (- _ = | : / \), corners (. , ' `), junctions (+ * o) and arrowheads (> < ^ v) become strokes where they meet
// other lines; every other character, and a line character inside a word, is text in a fixed-width font on the
// same grid. Written from Svgbob's description of its characters (https://github.com/ivanceras/svgbob), without its
// code.

#include "qdiagram_p.h"
#include "qmermaid_p.h"

#include <QtCore/qlist.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpen.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr qsizetype MaxCells = 1000; // the most rows, and characters in a row
constexpr qreal MaxSize = 16384;     // the largest side of an image, in pixels
constexpr qreal MaxPixels = 40e6;    // and the most pixels (160 MB)

// The eight directions from a cell, clockwise from up.
enum Dir { N, NE, E, SE, S, SW, W, NW, DirCount };

constexpr int RowStep[DirCount] = {-1, -1, 0, 1, 1, 1, 0, -1};
constexpr int ColStep[DirCount] = {0, 1, 1, 1, 0, -1, -1, -1};

Dir opposite(Dir d) { return static_cast<Dir>((d + 4) % DirCount); }

bool isJunction(char32_t c) { return c == U'+' || c == U'*' || c == U'o'; }
bool isCorner(char32_t c) { return c == U'.' || c == U',' || c == U'\'' || c == U'`'; }
bool isLine(char32_t c) {
    return c == U'-' || c == U'_' || c == U'=' || c == U'|' || c == U':' || c == U'/' || c == U'\\';
}
bool isArrow(char32_t c) { return c == U'>' || c == U'<' || c == U'^' || c == U'v' || c == U'V'; }

bool isWordCharacter(char32_t c) {
    return (c >= U'0' && c <= U'9') || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c > 0x7F;
}

class Drawing {
public:
    explicit Drawing(const QString &source);
    bool empty() const { return m_rows.isEmpty(); }
    qsizetype rows() const { return m_rows.size(); }
    qsizetype columns() const { return m_columns; }
    void trace();
    void paint(QPainter &p, const QFont &font, qreal cw, qreal ch, const QColor &line, const QColor &text) const;

private:
    char32_t at(qsizetype r, qsizetype c) const {
        if (r < 0 || r >= m_rows.size() || c < 0 || c >= m_rows.at(r).size())
            return U' ';
        return m_rows.at(r).at(c);
    }
    // The directions a line character reaches out in, whatever is around it.
    static unsigned linePorts(char32_t c);

    enum class Kind : unsigned char { Space, Text, Line, Junction, Corner, Arrow };
    QList<QList<char32_t>> m_rows;
    QList<QList<Kind>> m_kind;
    QList<QList<unsigned>> m_ports; // for junctions, corners and arrowheads: the directions they join lines in
    qsizetype m_columns = 0;
};

Drawing::Drawing(const QString &source) {
    QStringList lines = source.split(QChar('\n'));
    while (!lines.isEmpty() && lines.constLast().trimmed().isEmpty())
        lines.removeLast();
    while (!lines.isEmpty() && lines.constFirst().trimmed().isEmpty())
        lines.removeFirst();
    for (const QString &line : std::as_const(lines)) {
        QList<char32_t> row;
        for (const char32_t c : line.toUcs4()) {
            if (c == U'\r')
                continue;
            if (c == U'\t') {
                do
                    row.append(U' ');
                while (row.size() % 8 != 0);
                continue;
            }
            row.append(c);
        }
        while (!row.isEmpty() && row.constLast() == U' ')
            row.removeLast();
        m_columns = std::max(m_columns, row.size());
        m_rows.append(row);
    }
}

unsigned Drawing::linePorts(char32_t c) {
    switch (c) {
    case U'-':
    case U'_':
    case U'=':
        return 1U << W | 1U << E;
    case U'|':
    case U':':
        return 1U << N | 1U << S;
    case U'/':
        return 1U << NE | 1U << SW;
    case U'\\':
        return 1U << NW | 1U << SE;
    default:
        return 0;
    }
}

void Drawing::trace() {
    // First: which characters are lines. A line character with a letter or a digit on both sides is part of a word
    // (and/or, e-mail, snake_case); a lone = or : is punctuation.
    m_kind.clear();
    m_ports.clear();
    for (qsizetype r = 0; r < m_rows.size(); ++r) {
        QList<Kind> kinds;
        for (qsizetype c = 0; c < m_rows.at(r).size(); ++c) {
            const char32_t ch = at(r, c);
            const bool inWord = isWordCharacter(at(r, c - 1)) && isWordCharacter(at(r, c + 1));
            Kind kind = Kind::Text;
            if (ch == U' ') {
                kind = Kind::Space;
            } else if (inWord && ch != U'+') {
                kind = Kind::Text;
            } else if (ch == U'=') {
                const char32_t l = at(r, c - 1);
                const char32_t rt = at(r, c + 1);
                kind = l == U'=' || rt == U'=' || isJunction(l) || isJunction(rt) ? Kind::Line : Kind::Text;
            } else if (ch == U':') {
                const char32_t up = at(r - 1, c);
                const char32_t down = at(r + 1, c);
                kind = up == U':' || down == U':' || up == U'|' || down == U'|' || up == U'+' || down == U'+'
                           ? Kind::Line
                           : Kind::Text;
            } else if (isLine(ch)) {
                kind = Kind::Line;
            } else if (isJunction(ch)) {
                kind = Kind::Junction; // until it is found to join nothing
            } else if (isCorner(ch)) {
                kind = Kind::Corner;
            } else if (isArrow(ch)) {
                kind = Kind::Arrow;
            }
            kinds.append(kind);
        }
        m_kind.append(kinds);
        m_ports.append(QList<unsigned>(m_rows.at(r).size(), 0));
    }
    // Then: what junctions, corners and arrowheads join. A neighbour joins if it reaches back; junctions and
    // corners join each other only along rows and columns, and corners never join corners (".." is text).
    const auto lineReaches = [this](qsizetype r, qsizetype c, Dir d) {
        return m_kind.at(r).at(c) == Kind::Line && (linePorts(at(r, c)) & (1U << d)) != 0;
    };
    for (qsizetype r = 0; r < m_rows.size(); ++r) {
        for (qsizetype c = 0; c < m_rows.at(r).size(); ++c) {
            const Kind kind = m_kind.at(r).at(c);
            if (kind != Kind::Junction && kind != Kind::Corner && kind != Kind::Arrow)
                continue;
            const char32_t ch = at(r, c);
            unsigned ports = 0;
            for (int i = 0; i < DirCount; ++i) {
                const Dir d = static_cast<Dir>(i);
                const qsizetype nr = r + RowStep[d];
                const qsizetype nc = c + ColStep[d];
                if (nr < 0 || nr >= m_rows.size() || nc < 0 || nc >= m_rows.at(nr).size())
                    continue;
                const Kind other = m_kind.at(nr).at(nc);
                const bool straight = d == N || d == E || d == S || d == W;
                bool joins = lineReaches(nr, nc, opposite(d));
                if (!joins && straight && other == Kind::Junction)
                    joins = kind != Kind::Arrow;
                if (!joins && straight && other == Kind::Corner && kind == Kind::Junction)
                    joins = true;
                // A _ joins a corner or junction beside it, at the bottom of the cell.
                if (!joins && (d == E || d == W) && at(nr, nc) == U'_' && other == Kind::Line)
                    joins = true;
                if (joins)
                    ports |= 1U << d;
            }
            if (kind == Kind::Arrow) {
                // An arrowhead points away from the line it ends: > at the end of a line from the left.
                const unsigned from = ch == U'>'   ? 1U << W | 1U << NW | 1U << SW
                                      : ch == U'<' ? 1U << E | 1U << NE | 1U << SE
                                      : ch == U'^' ? 1U << S | 1U << SW | 1U << SE
                                                   : 1U << N | 1U << NW | 1U << NE;
                ports &= from;
                // v and V in words are letters.
                if ((ch == U'v' || ch == U'V') && (isWordCharacter(at(r, c - 1)) || isWordCharacter(at(r, c + 1))))
                    ports = 0;
            }
            m_ports[r][c] = ports;
        }
    }
    // Last: a junction, corner or arrowhead that joins nothing is text ("o", "*", the full stop of a sentence).
    for (qsizetype r = 0; r < m_rows.size(); ++r) {
        for (qsizetype c = 0; c < m_rows.at(r).size(); ++c) {
            const Kind kind = m_kind.at(r).at(c);
            if ((kind == Kind::Junction || kind == Kind::Corner || kind == Kind::Arrow) && m_ports.at(r).at(c) == 0)
                m_kind[r][c] = Kind::Text;
        }
    }
    // Junctions next to junctions that turned out to be text no longer join them.
    for (qsizetype r = 0; r < m_rows.size(); ++r) {
        for (qsizetype c = 0; c < m_rows.at(r).size(); ++c) {
            if (m_kind.at(r).at(c) == Kind::Text || m_kind.at(r).at(c) == Kind::Space)
                continue;
            unsigned &ports = m_ports[r][c];
            for (int i = 0; i < DirCount; ++i) {
                const qsizetype nr = r + RowStep[i];
                const qsizetype nc = c + ColStep[i];
                if ((ports & (1U << i)) && (nr < 0 || nr >= m_rows.size() || nc < 0 || nc >= m_rows.at(nr).size() ||
                                            m_kind.at(nr).at(nc) == Kind::Text))
                    ports &= ~(1U << i);
            }
        }
    }
}

void Drawing::paint(QPainter &p, const QFont &font, qreal cw, qreal ch, const QColor &line, const QColor &text) const {
    const qreal stroke = std::max<qreal>(1.2, cw / 6);
    QPen pen(line, stroke, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
    QPen roundPen(line, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    const QFontMetricsF fm(font);
    const qreal baseline = (ch - fm.height()) / 2 + fm.ascent();
    p.setFont(font);
    for (qsizetype r = 0; r < m_rows.size(); ++r) {
        for (qsizetype c = 0; c < m_rows.at(r).size(); ++c) {
            const char32_t chr = at(r, c);
            const qreal x = static_cast<qreal>(c) * cw;
            const qreal y = static_cast<qreal>(r) * ch;
            const QPointF centre(x + cw / 2, y + ch / 2);
            // The point on the cell's edge in each direction.
            const auto edge = [&](int d) {
                return QPointF(x + cw / 2 + ColStep[d] * cw / 2, y + ch / 2 + RowStep[d] * ch / 2);
            };
            switch (m_kind.at(r).at(c)) {
            case Kind::Space:
                break;
            case Kind::Text: {
                p.setPen(text);
                p.drawText(QPointF(x, y + baseline), QString::fromUcs4(&chr, 1));
                break;
            }
            case Kind::Line: {
                p.setPen(pen);
                switch (chr) {
                case U'-':
                    p.drawLine(QPointF(x, centre.y()), QPointF(x + cw, centre.y()));
                    break;
                case U'_':
                    p.drawLine(QPointF(x, y + ch), QPointF(x + cw, y + ch));
                    break;
                case U'=':
                    p.drawLine(QPointF(x, centre.y() - ch / 10), QPointF(x + cw, centre.y() - ch / 10));
                    p.drawLine(QPointF(x, centre.y() + ch / 10), QPointF(x + cw, centre.y() + ch / 10));
                    break;
                case U'|':
                    p.drawLine(QPointF(centre.x(), y), QPointF(centre.x(), y + ch));
                    break;
                case U':': {
                    QPen dashed = pen;
                    dashed.setDashPattern({ch / 8 / stroke, ch / 8 / stroke});
                    p.setPen(dashed);
                    p.drawLine(QPointF(centre.x(), y), QPointF(centre.x(), y + ch));
                    break;
                }
                case U'/':
                    p.drawLine(QPointF(x, y + ch), QPointF(x + cw, y));
                    break;
                case U'\\':
                    p.drawLine(QPointF(x, y), QPointF(x + cw, y + ch));
                    break;
                default:
                    break;
                }
                break;
            }
            case Kind::Junction:
            case Kind::Corner: {
                const unsigned ports = m_ports.at(r).at(c);
                QList<int> dirs;
                for (int d = 0; d < DirCount; ++d) {
                    if (ports & (1U << d))
                        dirs.append(d);
                }
                // The end on the edge, or at the bottom for a _ beside it.
                const auto end = [&](int d) {
                    if ((d == E || d == W) && at(r + RowStep[d], c + ColStep[d]) == U'_')
                        return QPointF(edge(d).x(), y + ch);
                    return edge(d);
                };
                const bool rounded = m_kind.at(r).at(c) == Kind::Corner;
                const qreal radius = chr == U'o' ? cw * 0.4 : 0;
                p.setPen(rounded ? roundPen : pen);
                p.setBrush(Qt::NoBrush);
                if (rounded && dirs.size() == 2) {
                    // A rounded corner, or a line through.
                    QPainterPath path(end(dirs.at(0)));
                    path.quadTo(centre, end(dirs.at(1)));
                    p.drawPath(path);
                } else if (rounded) {
                    // Rounded where a line turns into the one along the row; the others meet at the centre.
                    for (const int d : std::as_const(dirs)) {
                        const int across = d == E || d == W      ? -1
                                           : (ports & (1U << E)) ? E
                                           : (ports & (1U << W)) ? W
                                                                 : -1;
                        if (across >= 0 && d != E && d != W && dirs.size() <= 3) {
                            QPainterPath path(end(d));
                            path.quadTo(centre, end(across));
                            p.drawPath(path);
                        } else {
                            p.drawLine(end(d), centre);
                        }
                    }
                } else {
                    for (const int d : std::as_const(dirs)) {
                        const QPointF a = end(d);
                        const QPointF v = centre - a;
                        const qreal len = std::hypot(v.x(), v.y());
                        p.drawLine(a, len > radius && len > 0 ? centre - v / len * radius : a);
                    }
                }
                if (chr == U'*') {
                    p.setPen(Qt::NoPen);
                    p.setBrush(line);
                    p.drawEllipse(centre, cw * 0.3, cw * 0.3);
                } else if (chr == U'o') {
                    p.setPen(pen);
                    p.setBrush(Qt::NoBrush);
                    p.drawEllipse(centre, radius, radius);
                }
                break;
            }
            case Kind::Arrow: {
                const unsigned ports = m_ports.at(r).at(c);
                int from = -1;
                for (int d = 0; d < DirCount && from < 0; ++d) {
                    if (ports & (1U << d))
                        from = d;
                }
                if (from < 0)
                    break;
                // The line runs from its edge to the tip, on the far side of the cell; the head is a filled
                // triangle there.
                const QPointF start = edge(from);
                const QPointF tip = edge(opposite(static_cast<Dir>(from)));
                QPointF v = tip - start;
                const qreal len = std::hypot(v.x(), v.y());
                v /= len;
                const QPointF normal(-v.y(), v.x());
                const qreal head = std::min(cw * 1.1, len * 0.9);
                const qreal half = cw * 0.45;
                p.setPen(pen);
                p.drawLine(start, tip - v * head * 0.8);
                QPolygonF triangle;
                triangle << tip << tip - v * head + normal * half << tip - v * head - normal * half;
                p.setPen(Qt::NoPen);
                p.setBrush(line);
                p.drawPolygon(triangle);
                break;
            }
            }
        }
    }
}

// The fixed-width font of a drawing: the document's size in the system's monospace family.
QFont drawingFont(const QFont &font) {
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    if (font.pixelSize() > 0)
        mono.setPixelSize(font.pixelSize());
    else
        mono.setPointSizeF(font.pointSizeF() > 0 ? font.pointSizeF() : 12);
    return mono;
}

} // namespace

bool QtPrivate::svgbobCheck(const QString &source, QString *error) {
    const Drawing drawing(source);
    QString message;
    if (drawing.empty())
        message = QStringLiteral("the drawing is empty");
    else if (drawing.rows() > MaxCells || drawing.columns() > MaxCells)
        message = QStringLiteral("the drawing is too large");
    if (error)
        *error = message;
    return message.isEmpty();
}

QImage QtPrivate::svgbobImage(const QString &source, const QFont &font, const MermaidTheme &theme, qreal ratio,
                              QString *error) {
    QString message;
    if (!svgbobCheck(source, &message)) {
        if (error)
            *error = message;
        return QImage();
    }
    Drawing drawing(source);
    drawing.trace();
    const QFont mono = drawingFont(font);
    const QFontMetricsF fm(mono);
    // Svgbob's cells are twice as high as they are wide, so / and \ rise at the angle of | and - between them.
    const qreal cw = std::max<qreal>(4, fm.horizontalAdvance(QChar('M')));
    const qreal ch = std::max(fm.height(), 2 * cw);
    constexpr qreal Margin = 8;
    const qreal width = static_cast<qreal>(drawing.columns()) * cw + 2 * Margin;
    const qreal height = static_cast<qreal>(drawing.rows()) * ch + 2 * Margin;
    ratio = std::clamp<qreal>(ratio, 1, 4);
    if (width * ratio > MaxSize || height * ratio > MaxSize || width * height * ratio * ratio > MaxPixels) {
        if (error)
            *error = QStringLiteral("the drawing is too large to draw");
        return QImage();
    }
    QImage image(QSize(static_cast<int>(std::ceil(width * ratio)), static_cast<int>(std::ceil(height * ratio))),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.scale(ratio, ratio);
    p.translate(Margin, Margin);
    drawing.paint(p, mono, cw, ch, theme.line, theme.text);
    p.end();
    image.setDevicePixelRatio(ratio);
    if (error)
        error->clear();
    return image;
}
