// MIT License - see LICENSE
//
// Mermaid diagrams without a browser (see qmermaid_p.h): the text is read here, laid out with the font of the
// document and painted with QPainter. Flowcharts are laid out in ranks, as Mermaid's default layout does: the cycles
// are broken, the nodes get ranks by the longest path, long links pass through points on the ranks between, the
// order in each rank is sorted by the barycentres of the neighbours to undo crossings, and the positions across the
// ranks are placed as near as they can be to the neighbours' without overlapping. Sequence diagrams put the
// participants in columns and the messages, notes and blocks one under the other. Pie charts are a circle and a
// legend. The syntax is that of Mermaid 11 (https://mermaid.js.org/intro/syntax-reference.html), written from its
// documentation.

#include "qdiagram_p.h"
#include "qmermaid_p.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qurl.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpen.h>
#include <QtGui/qpolygon.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <utility>

namespace {

constexpr qreal Pi = 3.14159265358979323846;
constexpr qsizetype MaxNodes = 2000;

qreal toReal(qsizetype n) { return static_cast<qreal>(n); }

// ---- Text ----

// The text of a label as it is shown: without the quotes around it, with Mermaid's #name; and HTML's &name;
// entities read, <br> as a line break, and other tags and the backticks of a Markdown string dropped.
QString labelText(QString text) {
    text = text.trimmed();
    if (text.size() >= 2 && text.startsWith(QChar('"')) && text.endsWith(QChar('"')))
        text = text.mid(1, text.size() - 2);
    if (text.size() >= 2 && text.startsWith(QChar('`')) && text.endsWith(QChar('`')))
        text = text.mid(1, text.size() - 2);
    static const QRegularExpression br(QStringLiteral("<br\\s*/?>"), QRegularExpression::CaseInsensitiveOption);
    text.replace(br, QStringLiteral("\n"));
    static const QRegularExpression tag(QStringLiteral("</?[A-Za-z][^<>]*>"));
    text.remove(tag);
    static const QRegularExpression entity(QStringLiteral("[#&](quot|amp|lt|gt|nbsp|apos|#?\\d+);"));
    QString out;
    qsizetype last = 0;
    QRegularExpressionMatchIterator it = entity.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += text.mid(last, m.capturedStart(0) - last);
        const QString name = m.captured(1);
        if (name == QStringLiteral("quot")) {
            out += QChar('"');
        } else if (name == QStringLiteral("amp")) {
            out += QChar('&');
        } else if (name == QStringLiteral("lt")) {
            out += QChar('<');
        } else if (name == QStringLiteral("gt")) {
            out += QChar('>');
        } else if (name == QStringLiteral("nbsp")) {
            out += QChar(0x00a0);
        } else if (name == QStringLiteral("apos")) {
            out += QChar('\'');
        } else {
            bool ok = false;
            const uint code = QString(name).remove(QChar('#')).toUInt(&ok);
            if (ok && code > 0 && code < 0x110000)
                out += QString::fromUcs4(reinterpret_cast<const char32_t *>(&code), 1);
        }
        last = m.capturedEnd(0);
    }
    out += text.mid(last);
    return out;
}

// Text in lines: broken at line breaks, and at spaces to keep lines within `wrap` if it is positive.
struct TextBlock {
    QStringList lines;
    QSizeF size;
    bool isEmpty() const { return lines.isEmpty(); }
};

TextBlock measureText(const QString &text, const QFontMetricsF &fm, qreal wrap) {
    TextBlock block;
    if (text.trimmed().isEmpty())
        return block;
    const QStringList paragraphs = text.split(QChar('\n'));
    for (const QString &paragraph : paragraphs) {
        const QString simple = paragraph.trimmed();
        if (wrap <= 0 || fm.horizontalAdvance(simple) <= wrap) {
            block.lines.append(simple);
            continue;
        }
        QString line;
        const QStringList words = simple.split(QChar(' '), Qt::SkipEmptyParts);
        for (const QString &word : words) {
            const QString candidate = line.isEmpty() ? word : line + QChar(' ') + word;
            if (!line.isEmpty() && fm.horizontalAdvance(candidate) > wrap) {
                block.lines.append(line);
                line = word;
            } else {
                line = candidate;
            }
        }
        block.lines.append(line);
    }
    qreal width = 0;
    for (const QString &line : std::as_const(block.lines))
        width = std::max(width, fm.horizontalAdvance(line));
    block.size = QSizeF(width, fm.height() + fm.lineSpacing() * toReal(block.lines.size() - 1));
    return block;
}

// Draws `block` centred on `center`, each line centred (or, with `left`, the lines aligned on their left).
void drawText(QPainter &p, const TextBlock &block, const QPointF &center, const QFontMetricsF &fm, bool left = false) {
    qreal y = center.y() - block.size.height() / 2 + fm.ascent();
    for (const QString &line : block.lines) {
        const qreal x = left ? center.x() - block.size.width() / 2 : center.x() - fm.horizontalAdvance(line) / 2;
        p.drawText(QPointF(x, y), line);
        y += fm.lineSpacing();
    }
}

// ---- Styles: classDef, class, style and ::: ----

struct Style {
    QColor fill;
    QColor stroke;
    QColor color;
    qreal strokeWidth = -1;
    bool dashed = false;
};

QColor cssColor(QString value) {
    value.remove(QStringLiteral("!important"));
    value = value.trimmed();
    static const QRegularExpression rgb(
        QStringLiteral("^rgba?\\(\\s*([\\d.]+)\\s*,\\s*([\\d.]+)\\s*,\\s*([\\d.]+)\\s*(?:,\\s*([\\d.]+)\\s*)?\\)$"));
    const QRegularExpressionMatch m = rgb.match(value);
    if (m.hasMatch()) {
        QColor color(std::clamp(qRound(m.captured(1).toDouble()), 0, 255),
                     std::clamp(qRound(m.captured(2).toDouble()), 0, 255),
                     std::clamp(qRound(m.captured(3).toDouble()), 0, 255));
        if (!m.captured(4).isEmpty())
            color.setAlphaF(std::clamp(m.captured(4).toDouble(), 0.0, 1.0));
        return color;
    }
    return QColor(value);
}

// Splits `text` at the commas that are not inside parentheses.
QStringList splitOutsideParentheses(const QString &text) {
    QStringList parts;
    QString part;
    int depth = 0;
    for (const QChar c : text) {
        if (c == QChar('('))
            ++depth;
        else if (c == QChar(')'))
            depth = std::max(0, depth - 1);
        if (c == QChar(',') && depth == 0) {
            parts.append(part);
            part.clear();
        } else {
            part += c;
        }
    }
    parts.append(part);
    return parts;
}

Style parseStyle(const QString &properties) {
    Style style;
    const QStringList parts = splitOutsideParentheses(properties);
    for (const QString &part : parts) {
        const qsizetype colon = part.indexOf(QChar(':'));
        if (colon < 0)
            continue;
        const QString key = part.left(colon).trimmed().toLower();
        QString value = part.mid(colon + 1).trimmed();
        if (value.endsWith(QChar(';')))
            value.chop(1);
        if (key == QStringLiteral("fill")) {
            style.fill = cssColor(value);
        } else if (key == QStringLiteral("stroke")) {
            style.stroke = cssColor(value);
        } else if (key == QStringLiteral("color")) {
            style.color = cssColor(value);
        } else if (key == QStringLiteral("stroke-width")) {
            value.remove(QStringLiteral("px"));
            bool ok = false;
            const qreal width = value.toDouble(&ok);
            if (ok && width >= 0 && width < 50)
                style.strokeWidth = width;
        } else if (key == QStringLiteral("stroke-dasharray")) {
            style.dashed = !value.isEmpty() && value != QStringLiteral("0") && value != QStringLiteral("none");
        }
    }
    return style;
}

void mergeStyle(Style &into, const Style &from) {
    if (from.fill.isValid())
        into.fill = from.fill;
    if (from.stroke.isValid())
        into.stroke = from.stroke;
    if (from.color.isValid())
        into.color = from.color;
    if (from.strokeWidth >= 0)
        into.strokeWidth = from.strokeWidth;
    into.dashed = into.dashed || from.dashed;
}

// ---- Geometry ----

qreal cross(const QPointF &a, const QPointF &b) { return a.x() * b.y() - a.y() * b.x(); }

qreal length(const QPointF &v) { return std::hypot(v.x(), v.y()); }

QPointF unit(const QPointF &v) {
    const qreal l = length(v);
    return l > 1e-9 ? v / l : QPointF(0, 1);
}

// The last point where the segment from `inside` to `outside` crosses the outline `polygon`; `inside` if it does not.
QPointF leavePolygon(const QPolygonF &polygon, const QPointF &inside, const QPointF &outside) {
    const QPointF r = outside - inside;
    qreal best = -1;
    for (qsizetype i = 0; i < polygon.size(); ++i) {
        const QPointF a = polygon.at(i);
        const QPointF s = polygon.at((i + 1) % polygon.size()) - a;
        const qreal denominator = cross(r, s);
        if (std::abs(denominator) < 1e-9)
            continue;
        const qreal t = cross(a - inside, s) / denominator;
        const qreal u = cross(a - inside, r) / denominator;
        if (t >= 0 && t <= 1 && u >= 0 && u <= 1)
            best = std::max(best, t);
    }
    return best < 0 ? inside : inside + r * best;
}

QPolygonF ellipsePolygon(const QRectF &rect) {
    QPolygonF polygon;
    constexpr int Steps = 36;
    for (int i = 0; i < Steps; ++i) {
        const qreal a = 2 * Pi * i / Steps;
        polygon.append(QPointF(rect.center().x() + rect.width() / 2 * std::cos(a),
                               rect.center().y() + rect.height() / 2 * std::sin(a)));
    }
    return polygon;
}

// A smooth path through `points` (a Catmull-Rom spline as cubic Béziers); a straight line between two points.
QPainterPath curveThrough(const QList<QPointF> &points) {
    QPainterPath path(points.constFirst());
    const qsizetype n = points.size();
    if (n == 2) {
        path.lineTo(points.at(1));
        return path;
    }
    for (qsizetype i = 0; i + 1 < n; ++i) {
        const QPointF p0 = points.at(std::max<qsizetype>(i - 1, 0));
        const QPointF p1 = points.at(i);
        const QPointF p2 = points.at(i + 1);
        const QPointF p3 = points.at(std::min(i + 2, n - 1));
        path.cubicTo(p1 + (p2 - p0) / 6, p2 - (p3 - p1) / 6, p2);
    }
    return path;
}

// The ends of lines: Triangle (hollow, inheritance), Diamond (filled, composition), DiamondOpen (aggregation) and
// Lollipop (an interface) are those of class diagrams.
// The Er ends are the cardinalities of ER diagrams: exactly one, zero or one, one or more and zero or more.
enum class Head {
    None,
    Arrow,
    Open,
    Cross,
    Circle,
    Async,
    Triangle,
    Diamond,
    DiamondOpen,
    Lollipop,
    ErOne,
    ErZeroOne,
    ErMany,
    ErZeroMany
};

// How far a line stops before its end for the marker drawn there.
qreal markerInset(Head head, qreal scale) {
    switch (head) {
    case Head::Arrow:
        return 8 * scale;
    case Head::Circle:
        return 8;
    case Head::Triangle:
        return 14;
    case Head::Diamond:
    case Head::DiamondOpen:
        return 18;
    case Head::Lollipop:
        return 12;
    // The line stops at the far side of the circle of "zero"; the marker draws it from there to the end.
    case Head::ErZeroOne:
        return 22;
    case Head::ErZeroMany:
        return 25;
    default:
        return 0;
    }
}

// Draws the marker `head` at `tip`, the end of a line that comes from the direction of `from`.
void drawMarker(QPainter &p, Head head, const QPointF &tip, const QPointF &from, qreal scale, const QColor &color) {
    const QPointF d = unit(tip - from);
    const QPointF n(-d.y(), d.x());
    p.save();
    QPen pen(color, 1.5);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    switch (head) {
    case Head::Arrow: {
        const qreal len = 10 * scale;
        const qreal half = 4.5 * scale;
        QPolygonF triangle;
        triangle << tip << tip - d * len + n * half << tip - d * len - n * half;
        p.setBrush(color);
        p.drawPolygon(triangle);
        break;
    }
    case Head::Async: {
        p.drawLine(tip, tip - d * 10 + n * 5);
        break;
    }
    case Head::Cross: {
        const QPointF c = tip - d * 4;
        p.drawLine(c - (d + n) * 4, c + (d + n) * 4);
        p.drawLine(c - (d - n) * 4, c + (d - n) * 4);
        break;
    }
    case Head::Circle: {
        p.setBrush(color);
        p.drawEllipse(tip - d * 4, 4, 4);
        break;
    }
    case Head::Triangle: {
        QPolygonF triangle;
        triangle << tip << tip - d * 14 + n * 8 << tip - d * 14 - n * 8;
        p.setPen(QPen(color, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawPolygon(triangle);
        break;
    }
    case Head::Diamond:
    case Head::DiamondOpen: {
        QPolygonF diamond;
        diamond << tip << tip - d * 9 + n * 5.5 << tip - d * 18 << tip - d * 9 - n * 5.5;
        p.setPen(QPen(color, 1.2));
        p.setBrush(head == Head::Diamond ? QBrush(color) : QBrush(Qt::NoBrush));
        p.drawPolygon(diamond);
        break;
    }
    case Head::Lollipop: {
        p.setPen(QPen(color, 1.2));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(tip - d * 6, 6, 6);
        break;
    }
    case Head::ErOne:
    case Head::ErZeroOne:
    case Head::ErMany:
    case Head::ErZeroMany: {
        // Measured back from the end: bars across the line, a crow's foot, and a circle for "zero".
        const auto at = [&](qreal t) { return tip - d * t; };
        const auto bar = [&](qreal t) { p.drawLine(at(t) + n * 7, at(t) - n * 7); };
        p.setPen(QPen(color, 1.3));
        p.setBrush(Qt::NoBrush);
        const bool many = head == Head::ErMany || head == Head::ErZeroMany;
        if (many) {
            p.drawLine(at(0) + n * 8, at(14));
            p.drawLine(at(0) - n * 8, at(14));
        }
        switch (head) {
        case Head::ErOne:
            bar(6);
            bar(11);
            break;
        case Head::ErZeroOne:
            p.drawLine(at(0), at(12));
            bar(6);
            p.drawEllipse(at(17), 5, 5);
            break;
        case Head::ErMany:
            bar(17);
            break;
        default: // zero or more
            p.drawLine(at(0), at(15));
            p.drawEllipse(at(20), 5, 5);
            break;
        }
        break;
    }
    default:
        break;
    }
    p.restore();
}

// A line of the source, with its number for the messages.
struct SourceLine {
    QString text;
    int number = 0;
};

QString lineError(int number, const QString &message) { return QStringLiteral("line %1: %2").arg(number).arg(message); }

// ---- Diagrams ----

class Diagram {
public:
    Diagram() = default;
    Diagram(const Diagram &) = delete;
    Diagram &operator=(const Diagram &) = delete;
    Diagram(Diagram &&) = delete;
    Diagram &operator=(Diagram &&) = delete;
    virtual ~Diagram() = default;
    // Reads the header line (the first, which names the kind) and the lines after it.
    virtual bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) = 0;
    // Lays the diagram out and returns the rectangle it covers.
    virtual QRectF layout(const QFontMetricsF &fm) = 0;
    virtual void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const = 0;

    QString title;
    QFont font; // the font that it is drawn with, for the bold and italic text of some diagrams
};

// ---- Flowcharts ----

enum class Direction { TopDown, BottomUp, LeftRight, RightLeft };
enum class Shape {
    Rect,
    Round,
    Stadium,
    Subroutine,
    Cylinder,
    Circle,
    DoubleCircle,
    Asymmetric,
    Diamond,
    Hexagon,
    Parallelogram,
    ParallelogramAlt,
    Trapezoid,
    TrapezoidAlt
};
enum class LineKind { Solid, Dotted, Thick };

struct FlowNode {
    QString id;
    QString text;
    Shape shape = Shape::Rect;
    QStringList classes;
    Style style;
    qsizetype cluster = -1;
    bool fixedSize = false; // the size is given, not measured from the text: a box of another diagram
    TextBlock label;
    QSizeF size;
    QPointF center;
    QRectF rect() const { return {center - QPointF(size.width() / 2, size.height() / 2), size}; }
};

struct FlowEdge {
    qsizetype from = 0;
    qsizetype to = 0;
    QString text;
    LineKind line = LineKind::Solid;
    Head head = Head::Arrow;
    Head tail = Head::None;
    int minlen = 1;
    bool hidden = false; // only for the layout: it keeps nodes in order, and is not drawn
    TextBlock label;
    QList<QPointF> points;
    QPointF labelCenter;
};

struct FlowCluster {
    QString id;
    QString title;
    qsizetype parent = -1;
    Style style;
    TextBlock label;
    QRectF rect;
    int depth = 0;
};

bool isIdChar(QChar c) { return c.isLetterOrNumber() || c == QChar('_'); }

// The outline of a node, for where links meet it.
QPolygonF nodeOutline(Shape shape, const QRectF &r) {
    const qreal l = r.left();
    const qreal t = r.top();
    const qreal rt = r.right();
    const qreal b = r.bottom();
    const qreal cx = r.center().x();
    const qreal cy = r.center().y();
    const qreal skew = std::min(r.height() / 2, r.width() / 4);
    QPolygonF p;
    switch (shape) {
    case Shape::Circle:
    case Shape::DoubleCircle:
        return ellipsePolygon(r);
    case Shape::Diamond:
        p << QPointF(cx, t) << QPointF(rt, cy) << QPointF(cx, b) << QPointF(l, cy);
        return p;
    case Shape::Hexagon: {
        const qreal q = r.height() / 4;
        p << QPointF(l + q, t) << QPointF(rt - q, t) << QPointF(rt, cy) << QPointF(rt - q, b) << QPointF(l + q, b)
          << QPointF(l, cy);
        return p;
    }
    case Shape::Parallelogram:
        p << QPointF(l + skew, t) << QPointF(rt, t) << QPointF(rt - skew, b) << QPointF(l, b);
        return p;
    case Shape::ParallelogramAlt:
        p << QPointF(l, t) << QPointF(rt - skew, t) << QPointF(rt, b) << QPointF(l + skew, b);
        return p;
    case Shape::Trapezoid:
        p << QPointF(l + skew, t) << QPointF(rt - skew, t) << QPointF(rt, b) << QPointF(l, b);
        return p;
    case Shape::TrapezoidAlt:
        p << QPointF(l, t) << QPointF(rt, t) << QPointF(rt - skew, b) << QPointF(l + skew, b);
        return p;
    case Shape::Asymmetric:
        p << QPointF(l, t) << QPointF(rt, t) << QPointF(rt, b) << QPointF(l, b) << QPointF(l + r.height() / 3, cy);
        return p;
    default:
        p << r.topLeft() << r.topRight() << r.bottomRight() << r.bottomLeft();
        return p;
    }
}

class ClassDiagram;
class StateDiagram;
class ErDiagram;

class Flowchart final : public Diagram {
public:
    bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) override;
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    // These lay their boxes out as the nodes of a flowchart.
    friend class ClassDiagram;
    friend class StateDiagram;
    friend class ErDiagram;
    friend class DotGraph;
    void paintClusters(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const;
    void paintEdges(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const;
    void paintNodes(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const;

    struct Cursor {
        const QString &s;
        qsizetype p = 0;
        void skipSpaces() {
            while (p < s.size() && s.at(p).isSpace())
                ++p;
        }
        bool atEnd() {
            skipSpaces();
            return p >= s.size();
        }
    };

    bool statement(const QString &text, int number, QString *error);
    QList<qsizetype> parseGroup(Cursor &c, int number, QString *error);
    qsizetype parseNode(Cursor &c, int number, QString *error);
    bool parseEdge(Cursor &c, FlowEdge *edge);
    qsizetype nodeIndex(const QString &id);
    QList<qsizetype> ancestors(qsizetype cluster) const;
    Style nodeStyle(const FlowNode &node) const;

    Direction m_direction = Direction::TopDown;
    QList<FlowNode> m_nodes;
    QHash<QString, qsizetype> m_index;
    QList<FlowEdge> m_edges;
    QList<FlowCluster> m_clusters;
    QList<qsizetype> m_clusterStack;
    QHash<QString, Style> m_classDefs;
};

// Splits a line into statements at the semicolons outside quotes and brackets.
QStringList statements(const QString &line) {
    QStringList out;
    QString current;
    bool quoted = false;
    int depth = 0;
    for (const QChar c : line) {
        if (c == QChar('"'))
            quoted = !quoted;
        else if (!quoted && (c == QChar('[') || c == QChar('(') || c == QChar('{')))
            ++depth;
        else if (!quoted && (c == QChar(']') || c == QChar(')') || c == QChar('}')))
            depth = std::max(0, depth - 1);
        if (c == QChar(';') && !quoted && depth == 0) {
            out.append(current);
            current.clear();
        } else {
            current += c;
        }
    }
    out.append(current);
    return out;
}

bool Flowchart::parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) {
    static const QRegularExpression headerRe(
        QStringLiteral("^(?:graph|flowchart|flowchart-elk)(?:\\s+(TB|TD|BT|RL|LR))?\\s*(?:;(.*))?$"));
    const QRegularExpressionMatch m = headerRe.match(header.text);
    if (!m.hasMatch()) {
        *error = lineError(header.number, QStringLiteral("unknown direction"));
        return false;
    }
    const QString dir = m.captured(1);
    if (dir == QStringLiteral("BT"))
        m_direction = Direction::BottomUp;
    else if (dir == QStringLiteral("LR"))
        m_direction = Direction::LeftRight;
    else if (dir == QStringLiteral("RL"))
        m_direction = Direction::RightLeft;
    QList<SourceLine> all;
    if (!m.captured(2).trimmed().isEmpty())
        all.append(SourceLine{m.captured(2), header.number});
    all += lines;
    for (const SourceLine &line : std::as_const(all)) {
        const QStringList parts = statements(line.text);
        for (const QString &part : parts) {
            if (!statement(part, line.number, error))
                return false;
        }
    }
    if (!m_clusterStack.isEmpty()) {
        *error = QStringLiteral("a subgraph has no end");
        return false;
    }
    return true;
}

qsizetype Flowchart::nodeIndex(const QString &id) {
    const auto it = m_index.constFind(id);
    if (it != m_index.constEnd())
        return it.value();
    FlowNode node;
    node.id = id;
    node.text = id;
    m_nodes.append(node);
    m_index.insert(id, m_nodes.size() - 1);
    return m_nodes.size() - 1;
}

QList<qsizetype> Flowchart::ancestors(qsizetype cluster) const {
    QList<qsizetype> chain;
    for (qsizetype c = cluster; c >= 0; c = m_clusters.at(c).parent)
        chain.prepend(c);
    return chain;
}

bool Flowchart::statement(const QString &raw, int number, QString *error) {
    const QString text = raw.trimmed();
    if (text.isEmpty())
        return true;
    const qsizetype space = text.indexOf(QChar(' '));
    const QString keyword = space < 0 ? text : text.left(space);
    const QString rest = space < 0 ? QString() : text.mid(space + 1).trimmed();
    if (keyword == QStringLiteral("subgraph")) {
        FlowCluster cluster;
        static const QRegularExpression withTitle(QStringLiteral("^([^\\s\\[]+)\\s*\\[(.*)\\]$"));
        const QRegularExpressionMatch m = withTitle.match(rest);
        if (m.hasMatch()) {
            cluster.id = m.captured(1);
            cluster.title = labelText(m.captured(2));
        } else {
            cluster.id = rest;
            cluster.title = labelText(rest);
        }
        cluster.parent = m_clusterStack.isEmpty() ? -1 : m_clusterStack.constLast();
        cluster.depth = cluster.parent < 0 ? 0 : m_clusters.at(cluster.parent).depth + 1;
        m_clusters.append(cluster);
        m_clusterStack.append(m_clusters.size() - 1);
        return true;
    }
    if (keyword == QStringLiteral("end")) {
        if (m_clusterStack.isEmpty()) {
            *error = lineError(number, QStringLiteral("\"end\" without a subgraph"));
            return false;
        }
        m_clusterStack.removeLast();
        return true;
    }
    if (keyword == QStringLiteral("direction") || keyword == QStringLiteral("linkStyle") ||
        keyword == QStringLiteral("click") || keyword.startsWith(QStringLiteral("accTitle")) ||
        keyword.startsWith(QStringLiteral("accDescr")))
        return true;
    if (keyword == QStringLiteral("classDef")) {
        const qsizetype split = rest.indexOf(QChar(' '));
        if (split < 0)
            return true;
        const Style style = parseStyle(rest.mid(split + 1));
        const QStringList names = rest.left(split).split(QChar(','), Qt::SkipEmptyParts);
        for (const QString &name : names)
            m_classDefs.insert(name.trimmed(), style);
        return true;
    }
    if (keyword == QStringLiteral("class")) {
        const qsizetype split = rest.lastIndexOf(QChar(' '));
        if (split < 0)
            return true;
        const QString name = rest.mid(split + 1).trimmed();
        const QStringList ids = rest.left(split).split(QChar(','), Qt::SkipEmptyParts);
        for (const QString &id : ids)
            m_nodes[nodeIndex(id.trimmed())].classes.append(name);
        return true;
    }
    if (keyword == QStringLiteral("style")) {
        const qsizetype split = rest.indexOf(QChar(' '));
        if (split < 0)
            return true;
        const QString id = rest.left(split);
        const Style style = parseStyle(rest.mid(split + 1));
        for (FlowCluster &cluster : m_clusters) {
            if (cluster.id == id) {
                mergeStyle(cluster.style, style);
                return true;
            }
        }
        mergeStyle(m_nodes[nodeIndex(id)].style, style);
        return true;
    }
    // A chain of nodes and links: A --> B & C -- text --> D.
    Cursor c{text};
    QList<qsizetype> left = parseGroup(c, number, error);
    if (left.isEmpty())
        return false;
    while (!c.atEnd()) {
        FlowEdge edge;
        if (!parseEdge(c, &edge)) {
            *error = lineError(number, QStringLiteral("cannot read \"%1\"").arg(text.mid(c.p).left(40)));
            return false;
        }
        const QList<qsizetype> right = parseGroup(c, number, error);
        if (right.isEmpty())
            return false;
        for (const qsizetype a : std::as_const(left)) {
            for (const qsizetype b : right) {
                edge.from = a;
                edge.to = b;
                m_edges.append(edge);
            }
        }
        left = right;
    }
    if (m_nodes.size() > MaxNodes) {
        *error = QStringLiteral("more than %1 nodes").arg(MaxNodes);
        return false;
    }
    return true;
}

QList<qsizetype> Flowchart::parseGroup(Cursor &c, int number, QString *error) {
    QList<qsizetype> group;
    for (;;) {
        const qsizetype node = parseNode(c, number, error);
        if (node < 0)
            return {};
        group.append(node);
        c.skipSpaces();
        if (c.p < c.s.size() && c.s.at(c.p) == QChar('&')) {
            ++c.p;
            continue;
        }
        return group;
    }
}

qsizetype Flowchart::parseNode(Cursor &c, int number, QString *error) {
    c.skipSpaces();
    const QString &s = c.s;
    const qsizetype n = s.size();
    const qsizetype start = c.p;
    while (c.p < n) {
        const QChar ch = s.at(c.p);
        // A - or . joins two parts of a name, as in a-b, but is not at its start or end.
        const bool joins =
            (ch == QChar('-') || ch == QChar('.')) && c.p > start && c.p + 1 < n && isIdChar(s.at(c.p + 1));
        if (!isIdChar(ch) && !joins)
            break;
        ++c.p;
    }
    if (c.p == start) {
        *error = lineError(number, QStringLiteral("expected a node at \"%1\"").arg(s.mid(start).left(40)));
        return -1;
    }
    const QString id = s.mid(start, c.p - start);
    struct ShapeSyntax {
        const char *open;
        const char *close;
        Shape shape;
    };
    static const ShapeSyntax syntaxes[] = {
        {"(((", ")))", Shape::DoubleCircle}, {"([", "])", Shape::Stadium},    {"[[", "]]", Shape::Subroutine},
        {"[(", ")]", Shape::Cylinder},       {"((", "))", Shape::Circle},     {"{{", "}}", Shape::Hexagon},
        {"[/", "/]", Shape::Parallelogram},  {"[/", "\\]", Shape::Trapezoid}, {"[\\", "\\]", Shape::ParallelogramAlt},
        {"[\\", "/]", Shape::TrapezoidAlt},  {"[", "]", Shape::Rect},         {"(", ")", Shape::Round},
        {"{", "}", Shape::Diamond},          {">", "]", Shape::Asymmetric},
    };
    bool hasShape = false;
    Shape shape = Shape::Rect;
    QString text;
    const QString after = s.mid(c.p);
    for (qsizetype k = 0; k < static_cast<qsizetype>(std::size(syntaxes)) && !hasShape; ++k) {
        const QString open = QString::fromLatin1(syntaxes[k].open);
        if (!after.startsWith(open))
            continue;
        const qsizetype contentStart = open.size();
        // Of the shapes that open alike ([/ and [\), the one whose close comes first.
        qsizetype bestEnd = -1;
        qsizetype bestK = k;
        QString close;
        for (qsizetype j = k; j < static_cast<qsizetype>(std::size(syntaxes)); ++j) {
            if (QString::fromLatin1(syntaxes[j].open) != open)
                break;
            const QString candidate = QString::fromLatin1(syntaxes[j].close);
            qsizetype end = -1;
            if (contentStart < after.size() && after.at(contentStart) == QChar('"')) {
                const qsizetype quote = after.indexOf(QChar('"'), contentStart + 1);
                if (quote > 0 && after.mid(quote + 1).startsWith(candidate))
                    end = quote + 1;
            }
            if (end < 0)
                end = after.indexOf(candidate, contentStart);
            if (end >= 0 && (bestEnd < 0 || end < bestEnd)) {
                bestEnd = end;
                bestK = j;
                close = candidate;
            }
        }
        if (bestEnd < 0) {
            *error = lineError(number, QStringLiteral("the text of node %1 is not closed").arg(id));
            return -1;
        }
        text = after.mid(contentStart, bestEnd - contentStart);
        shape = syntaxes[bestK].shape;
        c.p += bestEnd + close.size();
        hasShape = true;
    }
    QStringList classes;
    while (s.mid(c.p).startsWith(QStringLiteral(":::"))) {
        c.p += 3;
        const qsizetype nameStart = c.p;
        while (c.p < n && (isIdChar(s.at(c.p)) || s.at(c.p) == QChar('-')))
            ++c.p;
        classes.append(s.mid(nameStart, c.p - nameStart));
    }
    const qsizetype index = nodeIndex(id);
    FlowNode &node = m_nodes[index];
    if (hasShape) {
        node.shape = shape;
        node.text = labelText(text);
    }
    node.classes += classes;
    // A node named inside a subgraph is in it, unless it is in another subgraph that is not around this one.
    if (!m_clusterStack.isEmpty()) {
        const qsizetype current = m_clusterStack.constLast();
        if (node.cluster < 0 || ancestors(current).contains(node.cluster))
            node.cluster = current;
    }
    return index;
}

Head headOf(const QString &marker) {
    if (marker == QStringLiteral(">"))
        return Head::Arrow;
    if (marker == QStringLiteral("x"))
        return Head::Cross;
    if (marker == QStringLiteral("o"))
        return Head::Circle;
    return Head::None;
}

bool Flowchart::parseEdge(Cursor &c, FlowEdge *edge) {
    static const QRegularExpression open(QStringLiteral("^\\s*([<xo]?)(-{2,}|={2,}|-\\.+-|-\\.)([>xo]?)"));
    const QString rest = c.s.mid(c.p);
    const QRegularExpressionMatch m = open.match(rest);
    if (!m.hasMatch())
        return false;
    const QString tail = m.captured(1);
    QString body = m.captured(2);
    QString head = m.captured(3);
    qsizetype after = m.capturedEnd(0);
    // x and o end a link only when no name goes on after them.
    if ((head == QStringLiteral("x") || head == QStringLiteral("o")) && after < rest.size() &&
        isIdChar(rest.at(after))) {
        head.clear();
        --after;
    }
    edge->line = body.contains(QChar('='))   ? LineKind::Thick
                 : body.contains(QChar('.')) ? LineKind::Dotted
                                             : LineKind::Solid;
    QString closing = body;
    if ((body == QStringLiteral("--") || body == QStringLiteral("==") || body == QStringLiteral("-.")) &&
        head.isEmpty()) {
        // The text in the middle of a link: A -- text --> B, A == text ==> B, A -. text .-> B.
        const QString remaining = rest.mid(after);
        if (!remaining.trimmed().startsWith(QChar('|'))) {
            static const QRegularExpression solidEnd(QStringLiteral("(-{2,})([>xo]?)"));
            static const QRegularExpression thickEnd(QStringLiteral("(={2,})([>xo]?)"));
            static const QRegularExpression dottedEnd(QStringLiteral("(\\.+-)([>xo]?)"));
            const QRegularExpression &end = edge->line == LineKind::Thick    ? thickEnd
                                            : edge->line == LineKind::Dotted ? dottedEnd
                                                                             : solidEnd;
            const QRegularExpressionMatch e = end.match(remaining);
            if (!e.hasMatch())
                return false;
            edge->text = labelText(remaining.left(e.capturedStart(0)));
            closing = e.captured(1);
            head = e.captured(2);
            after += e.capturedEnd(0);
        }
    }
    if (edge->line == LineKind::Dotted) {
        edge->minlen = std::max<int>(1, static_cast<int>(closing.count(QChar('.'))));
    } else {
        const int count = static_cast<int>(closing.size());
        edge->minlen = std::max(1, head.isEmpty() ? count - 2 : count - 1);
    }
    edge->head = headOf(head);
    edge->tail = tail == QStringLiteral("<") ? Head::Arrow : headOf(tail);
    static const QRegularExpression pipe(QStringLiteral("^\\s*\\|([^|]*)\\|"));
    const QRegularExpressionMatch p = pipe.match(rest.mid(after));
    if (p.hasMatch()) {
        edge->text = labelText(p.captured(1));
        after += p.capturedEnd(0);
    }
    c.p += after;
    return true;
}

// The colour of text in a shape of style `s`: its color, or one that can be read on its fill.
QColor textOn(const Style &s, const QtPrivate::MermaidTheme &theme) {
    if (s.color.isValid())
        return s.color;
    if (!s.fill.isValid() || s.fill.alpha() < 128)
        return theme.text;
    return s.fill.lightness() > 140 ? QColor(0x33, 0x33, 0x33) : QColor(0xf0, 0xf0, 0xf0);
}

Style Flowchart::nodeStyle(const FlowNode &node) const {
    Style style;
    const auto defaults = m_classDefs.constFind(QStringLiteral("default"));
    if (defaults != m_classDefs.constEnd())
        mergeStyle(style, defaults.value());
    for (const QString &name : node.classes) {
        const auto it = m_classDefs.constFind(name);
        if (it != m_classDefs.constEnd())
            mergeStyle(style, it.value());
    }
    mergeStyle(style, node.style);
    return style;
}

// Places values as near to `desired` as they can be while each is at least `gaps[i]` after the one before (gaps[0]
// is unused): the isotonic regression of desired minus the gaps added up, by pooling adjacent violators.
QList<qreal> placeInOrder(const QList<qreal> &desired, const QList<qreal> &gaps, const QList<qreal> &weights) {
    const qsizetype n = desired.size();
    QList<qreal> offsets(n, 0);
    for (qsizetype i = 1; i < n; ++i)
        offsets[i] = offsets.at(i - 1) + gaps.at(i);
    struct Pool {
        qreal sum;
        qreal weight;
        qsizetype count;
    };
    QList<Pool> pools;
    for (qsizetype i = 0; i < n; ++i) {
        const qreal w = weights.at(i);
        pools.append(Pool{(desired.at(i) - offsets.at(i)) * w, w, 1});
        while (pools.size() > 1) {
            const Pool &last = pools.constLast();
            const Pool &before = pools.at(pools.size() - 2);
            if (before.sum / before.weight <= last.sum / last.weight)
                break;
            const Pool merged{before.sum + last.sum, before.weight + last.weight, before.count + last.count};
            pools.removeLast();
            pools.last() = merged;
        }
    }
    QList<qreal> out;
    out.reserve(n);
    for (const Pool &pool : std::as_const(pools)) {
        for (qsizetype k = 0; k < pool.count; ++k)
            out.append(pool.sum / pool.weight);
    }
    for (qsizetype i = 0; i < n; ++i)
        out[i] += offsets.at(i);
    return out;
}

QRectF Flowchart::layout(const QFontMetricsF &fm) {
    const bool vertical = m_direction == Direction::TopDown || m_direction == Direction::BottomUp;
    constexpr qreal Wrap = 200;
    constexpr qreal PadX = 16;
    constexpr qreal PadY = 10;
    // The sizes of the nodes, from their text and shape.
    for (FlowNode &node : m_nodes) {
        if (node.fixedSize)
            continue;
        node.label = measureText(node.text, fm, Wrap);
        const qreal tw = std::max<qreal>(node.label.size.width(), fm.horizontalAdvance(QStringLiteral("M")));
        const qreal th = std::max<qreal>(node.label.size.height(), fm.height());
        qreal w = tw + 2 * PadX;
        qreal h = th + 2 * PadY;
        switch (node.shape) {
        case Shape::Stadium:
            w += h / 2;
            break;
        case Shape::Subroutine:
            w += 16;
            break;
        case Shape::Cylinder:
            h += 16;
            break;
        case Shape::Circle:
            w = h = std::hypot(tw, th) + 12;
            break;
        case Shape::DoubleCircle:
            w = h = std::hypot(tw, th) + 22;
            break;
        case Shape::Diamond:
            w = h = tw + th + 24;
            break;
        case Shape::Hexagon:
            w += h / 2;
            break;
        case Shape::Parallelogram:
        case Shape::ParallelogramAlt:
        case Shape::Trapezoid:
        case Shape::TrapezoidAlt:
            w += h;
            break;
        case Shape::Asymmetric:
            w += h / 3;
            break;
        default:
            break;
        }
        node.size = QSizeF(w, h);
    }
    bool labels = false;
    for (FlowEdge &edge : m_edges) {
        edge.label = measureText(edge.text, fm, Wrap);
        labels = labels || !edge.label.isEmpty();
    }
    const qreal titleHeight = fm.height() + 8;
    for (FlowCluster &cluster : m_clusters)
        cluster.label = measureText(cluster.title, fm, 0);

    // The graph that is laid out: a vertex for each node, then the points that long links pass through.
    struct Vertex {
        qsizetype node = -1;
        qsizetype edge = -1;
        bool isLabel = false;
        int rank = 0;
        qreal along = 0;
        qreal across = 0;
        qsizetype cluster = -1;
        qreal pos = 0;
    };
    QList<Vertex> vertices;
    for (qsizetype i = 0; i < m_nodes.size(); ++i) {
        const FlowNode &node = m_nodes.at(i);
        Vertex v;
        v.node = i;
        v.along = vertical ? node.size.height() : node.size.width();
        v.across = vertical ? node.size.width() : node.size.height();
        v.cluster = node.cluster;
        vertices.append(v);
    }
    // A link from a node to itself is a loop beside it, across the ranks (see below): room for it and its text, on
    // both sides, as the node stays in the middle of its room.
    for (const FlowEdge &edge : std::as_const(m_edges)) {
        if (edge.from != edge.to || edge.hidden)
            continue;
        const qreal reach = 30 + (vertical ? edge.label.size.width() : edge.label.size.height());
        vertices[edge.from].across += 2 * reach;
    }
    struct LayoutEdge {
        qsizetype from;
        qsizetype to;
        int minlen;
        qsizetype edge;
        bool reversed;
    };
    QList<LayoutEdge> layoutEdges;
    for (qsizetype i = 0; i < m_edges.size(); ++i) {
        const FlowEdge &edge = m_edges.at(i);
        if (edge.from != edge.to)
            layoutEdges.append(LayoutEdge{edge.from, edge.to, edge.minlen * (labels ? 2 : 1), i, false});
    }
    const qsizetype nodeCount = m_nodes.size();
    // Cycles are broken by turning around the links that go back in a depth-first search.
    {
        QList<QList<qsizetype>> out(nodeCount);
        for (qsizetype k = 0; k < layoutEdges.size(); ++k)
            out[layoutEdges.at(k).from].append(k);
        QList<int> state(nodeCount, 0);
        for (qsizetype root = 0; root < nodeCount; ++root) {
            if (state.at(root) != 0)
                continue;
            QList<std::pair<qsizetype, qsizetype>> stack{{root, 0}};
            state[root] = 1;
            while (!stack.isEmpty()) {
                auto &[vertex, next] = stack.last();
                if (next >= out.at(vertex).size()) {
                    state[vertex] = 2;
                    stack.removeLast();
                    continue;
                }
                const qsizetype k = out.at(vertex).at(next++);
                const qsizetype target = layoutEdges.at(k).to;
                if (state.at(target) == 1) {
                    layoutEdges[k].reversed = true;
                } else if (state.at(target) == 0) {
                    state[target] = 1;
                    stack.append({target, 0});
                }
            }
        }
        for (LayoutEdge &e : layoutEdges) {
            if (e.reversed)
                std::swap(e.from, e.to);
        }
    }
    // Ranks: the longest path from a source, then each source moved down to just above its nearest successor.
    {
        QList<QList<qsizetype>> out(nodeCount);
        QList<int> inDegree(nodeCount, 0);
        for (qsizetype k = 0; k < layoutEdges.size(); ++k) {
            out[layoutEdges.at(k).from].append(k);
            ++inDegree[layoutEdges.at(k).to];
        }
        QList<qsizetype> order;
        QList<int> remaining = inDegree;
        for (qsizetype i = 0; i < nodeCount; ++i) {
            if (remaining.at(i) == 0)
                order.append(i);
        }
        for (qsizetype q = 0; q < order.size(); ++q) {
            const qsizetype u = order.at(q);
            for (const qsizetype k : out.at(u)) {
                const LayoutEdge &e = layoutEdges.at(k);
                vertices[e.to].rank = std::max(vertices.at(e.to).rank, vertices.at(u).rank + e.minlen);
                if (--remaining[e.to] == 0)
                    order.append(e.to);
            }
        }
        for (qsizetype q = order.size() - 1; q >= 0; --q) {
            const qsizetype u = order.at(q);
            if (inDegree.at(u) != 0 || out.at(u).isEmpty())
                continue;
            int nearest = std::numeric_limits<int>::max();
            for (const qsizetype k : out.at(u))
                nearest = std::min(nearest, vertices.at(layoutEdges.at(k).to).rank - layoutEdges.at(k).minlen);
            vertices[u].rank = std::max(vertices.at(u).rank, nearest);
        }
        int lowest = std::numeric_limits<int>::max();
        for (qsizetype i = 0; i < nodeCount; ++i)
            lowest = std::min(lowest, vertices.at(i).rank);
        for (qsizetype i = 0; i < nodeCount; ++i)
            vertices[i].rank -= nodeCount > 0 ? lowest : 0;
    }
    // The innermost subgraph that holds both a and b.
    const auto commonCluster = [this](qsizetype a, qsizetype b) {
        const QList<qsizetype> ca = ancestors(a);
        const QList<qsizetype> cb = ancestors(b);
        qsizetype common = -1;
        for (qsizetype i = 0; i < std::min(ca.size(), cb.size()) && ca.at(i) == cb.at(i); ++i)
            common = ca.at(i);
        return common;
    };
    // Long links pass through a vertex on each rank between; a link's text is the vertex in the middle.
    QList<QList<qsizetype>> up(vertices.size());
    QList<QList<qsizetype>> down(vertices.size());
    QList<QList<qsizetype>> chains(layoutEdges.size());
    for (qsizetype k = 0; k < layoutEdges.size(); ++k) {
        const LayoutEdge &e = layoutEdges.at(k);
        const FlowEdge &edge = m_edges.at(e.edge);
        const int from = vertices.at(e.from).rank;
        const int to = vertices.at(e.to).rank;
        const qsizetype cluster = commonCluster(m_nodes.at(e.from).cluster, m_nodes.at(e.to).cluster);
        qsizetype previous = e.from;
        for (int r = from + 1; r < to; ++r) {
            Vertex v;
            v.edge = e.edge;
            v.rank = r;
            v.cluster = cluster;
            if (!edge.label.isEmpty() && r == from + (to - from) / 2) {
                v.isLabel = true;
                const QSizeF size = edge.label.size + QSizeF(8, 4);
                v.along = vertical ? size.height() : size.width();
                v.across = vertical ? size.width() : size.height();
            }
            vertices.append(v);
            up.append(QList<qsizetype>());
            down.append(QList<qsizetype>());
            const qsizetype id = vertices.size() - 1;
            down[previous].append(id);
            up[id].append(previous);
            chains[k].append(id);
            previous = id;
        }
        down[previous].append(e.to);
        up[e.to].append(previous);
    }
    int maxRank = 0;
    for (const Vertex &v : std::as_const(vertices))
        maxRank = std::max(maxRank, v.rank);
    QList<QList<qsizetype>> layers(maxRank + 1);
    {
        // The first order: depth first, from the nodes in the order they were written.
        QList<bool> seen(vertices.size(), false);
        for (qsizetype root = 0; root < nodeCount; ++root) {
            if (seen.at(root))
                continue;
            QList<qsizetype> stack{root};
            while (!stack.isEmpty()) {
                const qsizetype v = stack.takeLast();
                if (seen.at(v))
                    continue;
                seen[v] = true;
                layers[vertices.at(v).rank].append(v);
                for (qsizetype k = down.at(v).size() - 1; k >= 0; --k) {
                    if (!seen.at(down.at(v).at(k)))
                        stack.append(down.at(v).at(k));
                }
            }
        }
    }
    QList<qreal> index(vertices.size(), 0);
    const auto number = [&]() {
        for (const QList<qsizetype> &layer : std::as_const(layers)) {
            for (qsizetype i = 0; i < layer.size(); ++i)
                index[layer.at(i)] = toReal(i);
        }
    };
    const auto crossings = [&]() {
        number();
        qsizetype total = 0;
        for (const QList<qsizetype> &layer : std::as_const(layers)) {
            QList<std::pair<qreal, qreal>> links;
            for (const qsizetype v : layer) {
                for (const qsizetype w : down.at(v))
                    links.append({index.at(v), index.at(w)});
            }
            for (qsizetype i = 0; i < links.size(); ++i) {
                for (qsizetype j = i + 1; j < links.size(); ++j) {
                    const qreal a = links.at(i).first - links.at(j).first;
                    const qreal b = links.at(i).second - links.at(j).second;
                    if (a * b < 0)
                        ++total;
                }
            }
        }
        return total;
    };
    QList<QList<qsizetype>> vertexAncestors(vertices.size());
    for (qsizetype v = 0; v < vertices.size(); ++v)
        vertexAncestors[v] = ancestors(vertices.at(v).cluster);
    // Sorts a rank by the barycentres of the neighbours in `adjacent`, keeping the members of a subgraph together.
    const auto sortLayer = [&](QList<qsizetype> &layer, const QList<QList<qsizetype>> &adjacent) {
        QHash<qsizetype, qreal> bary;
        for (const qsizetype v : layer) {
            const QList<qsizetype> &n = adjacent.at(v);
            if (n.isEmpty()) {
                bary.insert(v, index.at(v));
                continue;
            }
            qreal sum = 0;
            for (const qsizetype w : n)
                sum += index.at(w);
            bary.insert(v, sum / toReal(n.size()));
        }
        QHash<qsizetype, std::pair<qreal, qreal>> clusterMean;
        for (const qsizetype v : layer) {
            for (const qsizetype c : vertexAncestors.at(v)) {
                auto &[sum, count] = clusterMean[c];
                sum += bary.value(v);
                count += 1;
            }
        }
        const auto key = [&](qsizetype v) {
            QList<std::pair<qreal, qsizetype>> k;
            for (const qsizetype c : vertexAncestors.at(v)) {
                const auto &[sum, count] = clusterMean.value(c);
                k.append({sum / count, c});
            }
            k.append({bary.value(v), -1});
            return k;
        };
        std::stable_sort(layer.begin(), layer.end(), [&](qsizetype a, qsizetype b) {
            const QList<std::pair<qreal, qsizetype>> ka = key(a);
            const QList<std::pair<qreal, qsizetype>> kb = key(b);
            for (qsizetype i = 0; i < std::min(ka.size(), kb.size()); ++i) {
                if (ka.at(i) != kb.at(i))
                    return ka.at(i) < kb.at(i);
            }
            return ka.size() < kb.size();
        });
    };
    {
        // One pass first, so that the members of each subgraph are together in every rank even when the first order
        // has no crossings to take away.
        number();
        for (int r = 0; r <= maxRank; ++r) {
            sortLayer(layers[r], up);
            number();
        }
        QList<QList<qsizetype>> best = layers;
        qsizetype bestCrossings = crossings();
        for (int iteration = 0; iteration < 24 && bestCrossings > 0; ++iteration) {
            number();
            if (iteration % 2 == 0) {
                for (int r = 1; r <= maxRank; ++r) {
                    sortLayer(layers[r], up);
                    number();
                }
            } else {
                for (int r = maxRank - 1; r >= 0; --r) {
                    sortLayer(layers[r], down);
                    number();
                }
            }
            const qsizetype c = crossings();
            if (c < bestCrossings) {
                best = layers;
                bestCrossings = c;
            }
        }
        layers = best;
        number();
    }
    // Positions across the ranks.
    constexpr qreal ClusterPad = 14;
    const qreal clusterPadAcross = ClusterPad + (vertical ? 0 : titleHeight);
    const auto separation = [&](qsizetype a, qsizetype b) {
        const Vertex &va = vertices.at(a);
        const Vertex &vb = vertices.at(b);
        const bool realA = va.node >= 0 || va.isLabel;
        const bool realB = vb.node >= 0 || vb.isLabel;
        qreal gap = realA && realB ? (vertical ? 40 : 30) : (realA || realB ? 16 : 10);
        const QList<qsizetype> &ca = vertexAncestors.at(a);
        const QList<qsizetype> &cb = vertexAncestors.at(b);
        qsizetype common = 0;
        while (common < std::min(ca.size(), cb.size()) && ca.at(common) == cb.at(common))
            ++common;
        gap += clusterPadAcross * toReal((ca.size() - common) + (cb.size() - common));
        return (va.across + vb.across) / 2 + gap;
    };
    for (QList<qsizetype> &layer : layers) {
        qreal x = 0;
        for (qsizetype i = 0; i < layer.size(); ++i) {
            if (i > 0)
                x += separation(layer.at(i - 1), layer.at(i));
            vertices[layer.at(i)].pos = x;
        }
    }
    const auto weight = [&](qsizetype a, qsizetype b) {
        const bool dummyA = vertices.at(a).node < 0;
        const bool dummyB = vertices.at(b).node < 0;
        return dummyA && dummyB ? 8.0 : (dummyA || dummyB ? 2.0 : 1.0);
    };
    for (int iteration = 0; iteration < 40; ++iteration) {
        const bool downward = iteration % 2 == 0;
        const bool both = iteration >= 20;
        for (int step = 0; step <= maxRank; ++step) {
            const int r = downward ? step : maxRank - step;
            QList<qsizetype> &layer = layers[r];
            QList<qreal> desired;
            QList<qreal> gaps;
            QList<qreal> weights;
            for (qsizetype i = 0; i < layer.size(); ++i) {
                const qsizetype v = layer.at(i);
                qreal sum = 0;
                qreal total = 0;
                const auto add = [&](const QList<qsizetype> &neighbours) {
                    for (const qsizetype w : neighbours) {
                        const qreal k = weight(v, w);
                        sum += vertices.at(w).pos * k;
                        total += k;
                    }
                };
                if (downward || both)
                    add(up.at(v));
                if (!downward || both)
                    add(down.at(v));
                desired.append(total > 0 ? sum / total : vertices.at(v).pos);
                weights.append(std::max<qreal>(total, 0.5));
                gaps.append(i > 0 ? separation(layer.at(i - 1), v) : 0);
            }
            const QList<qreal> placed = placeInOrder(desired, gaps, weights);
            for (qsizetype i = 0; i < layer.size(); ++i)
                vertices[layer.at(i)].pos = placed.at(i);
        }
    }
    // Each rank is placed on its own, so a subgraph can still reach over a neighbour, or round a node outside it, in
    // other ranks. Subgraphs and nodes are pushed apart across the ranks, the innermost subgraphs first: those that
    // follow move on by as much as one has to.
    {
        QList<qsizetype> parents{-1};
        for (qsizetype c = 0; c < m_clusters.size(); ++c)
            parents.append(c);
        std::stable_sort(parents.begin(), parents.end(), [this](qsizetype a, qsizetype b) {
            return (a < 0 ? -1 : ancestors(a).size()) > (b < 0 ? -1 : ancestors(b).size());
        });
        struct Item {
            qsizetype cluster = -1; // a subgraph, or
            qsizetype vertex = -1;  // a node or the text of a link
            qreal low = 0;
            qreal high = 0;
            int first = 0;
            int last = 0;
        };
        const auto inSubtree = [&](qsizetype v, qsizetype c) { return vertexAncestors.at(v).contains(c); };
        // The extent of a subgraph across the ranks, and the ranks it covers.
        const std::function<Item(qsizetype)> extent = [&](qsizetype c) {
            Item item;
            item.cluster = c;
            item.low = std::numeric_limits<qreal>::max();
            item.high = std::numeric_limits<qreal>::lowest();
            item.first = std::numeric_limits<int>::max();
            item.last = -1;
            for (qsizetype v = 0; v < vertices.size(); ++v) {
                const Vertex &vertex = vertices.at(v);
                if ((vertex.node < 0 && !vertex.isLabel) || !inSubtree(v, c))
                    continue;
                // The padding of every subgraph between this one and the vertex.
                const qsizetype levels = vertexAncestors.at(v).size() - vertexAncestors.at(v).indexOf(c);
                const qreal pad = clusterPadAcross * toReal(levels);
                item.low = std::min(item.low, vertex.pos - vertex.across / 2 - pad);
                item.high = std::max(item.high, vertex.pos + vertex.across / 2 + pad);
                item.first = std::min(item.first, vertex.rank);
                item.last = std::max(item.last, vertex.rank);
            }
            return item;
        };
        const qreal apart = vertical ? 20 : 15;
        for (const qsizetype parent : std::as_const(parents)) {
            for (int round = 0; round < 200; ++round) {
                QList<Item> items;
                for (qsizetype c = 0; c < m_clusters.size(); ++c) {
                    if (m_clusters.at(c).parent != parent)
                        continue;
                    const Item item = extent(c);
                    if (item.last >= 0)
                        items.append(item);
                }
                for (qsizetype v = 0; v < vertices.size(); ++v) {
                    const Vertex &vertex = vertices.at(v);
                    if ((vertex.node >= 0 || vertex.isLabel) && vertex.cluster == parent) {
                        Item item;
                        item.vertex = v;
                        item.low = vertex.pos - vertex.across / 2;
                        item.high = vertex.pos + vertex.across / 2;
                        item.first = item.last = vertex.rank;
                        items.append(item);
                    }
                }
                std::stable_sort(items.begin(), items.end(),
                                 [](const Item &a, const Item &b) { return a.low + a.high < b.low + b.high; });
                // The first item that overlaps one before it, and by how much.
                qsizetype moved = -1;
                qreal by = 0;
                for (qsizetype j = 0; j < items.size() && moved < 0; ++j) {
                    for (qsizetype i = 0; i < j; ++i) {
                        const Item &a = items.at(i);
                        const Item &b = items.at(j);
                        if (a.cluster < 0 && b.cluster < 0)
                            continue; // two vertices: their ranks keep them apart already
                        if (a.last < b.first || b.last < a.first)
                            continue;
                        const qreal need = a.high + apart - b.low;
                        if (need > 0.5) {
                            moved = j;
                            by = std::max(by, need);
                        }
                    }
                }
                if (moved < 0)
                    break;
                const qreal from = items.at(moved).low;
                QList<bool> shift(vertices.size(), false);
                int firstRank = std::numeric_limits<int>::max();
                int lastRank = -1;
                for (qsizetype k = moved; k < items.size(); ++k) {
                    const Item &item = items.at(k);
                    firstRank = std::min(firstRank, item.first);
                    lastRank = std::max(lastRank, item.last);
                    for (qsizetype v = 0; v < vertices.size(); ++v) {
                        if (item.vertex == v || (item.cluster >= 0 && inSubtree(v, item.cluster)))
                            shift[v] = true;
                    }
                }
                // The bends of links in the parent that lie beyond, in the ranks of what moves, go along.
                for (qsizetype v = 0; v < vertices.size(); ++v) {
                    const Vertex &vertex = vertices.at(v);
                    if (vertex.node < 0 && !vertex.isLabel && vertex.cluster == parent && vertex.pos >= from &&
                        vertex.rank >= firstRank && vertex.rank <= lastRank)
                        shift[v] = true;
                }
                for (qsizetype v = 0; v < vertices.size(); ++v) {
                    if (shift.at(v))
                        vertices[v].pos += by;
                }
            }
        }
    }
    // Positions along the ranks, with room for the titles and the padding of the subgraphs.
    QHash<qsizetype, std::pair<int, int>> clusterRanks;
    for (qsizetype v = 0; v < vertices.size(); ++v) {
        for (const qsizetype c : vertexAncestors.at(v)) {
            auto it = clusterRanks.find(c);
            if (it == clusterRanks.end()) {
                clusterRanks.insert(c, {vertices.at(v).rank, vertices.at(v).rank});
            } else {
                it->first = std::min(it->first, vertices.at(v).rank);
                it->second = std::max(it->second, vertices.at(v).rank);
            }
        }
    }
    QList<qreal> before(maxRank + 1, 0);
    QList<qreal> after(maxRank + 1, 0);
    for (auto it = clusterRanks.cbegin(); it != clusterRanks.cend(); ++it) {
        if (m_direction == Direction::TopDown) {
            before[it->first] += ClusterPad + titleHeight;
            after[it->second] += ClusterPad;
        } else if (m_direction == Direction::BottomUp) {
            before[it->first] += ClusterPad;
            after[it->second] += ClusterPad + titleHeight;
        } else {
            before[it->first] += ClusterPad;
            after[it->second] += ClusterPad;
        }
    }
    const qreal rankSep = labels ? 22 : 45;
    QList<qreal> rankCenter(maxRank + 1, 0);
    {
        qreal cursor = 0;
        for (int r = 0; r <= maxRank; ++r) {
            qreal thickness = 0;
            for (const qsizetype v : layers.at(r))
                thickness = std::max(thickness, vertices.at(v).along);
            cursor += before.at(r);
            rankCenter[r] = cursor + thickness / 2;
            cursor += thickness + after.at(r) + rankSep;
        }
    }
    const auto point = [&](const Vertex &v) {
        const qreal along = rankCenter.at(v.rank);
        switch (m_direction) {
        case Direction::BottomUp:
            return QPointF(v.pos, -along);
        case Direction::LeftRight:
            return QPointF(along, v.pos);
        case Direction::RightLeft:
            return QPointF(-along, v.pos);
        default:
            return QPointF(v.pos, along);
        }
    };
    for (qsizetype i = 0; i < nodeCount; ++i)
        m_nodes[i].center = point(vertices.at(i));
    // The links: through their vertices, cut where they meet the nodes.
    for (qsizetype k = 0; k < layoutEdges.size(); ++k) {
        const LayoutEdge &e = layoutEdges.at(k);
        FlowEdge &edge = m_edges[e.edge];
        QList<QPointF> points{m_nodes.at(e.from).center};
        bool hasLabel = false;
        for (const qsizetype v : chains.at(k)) {
            points.append(point(vertices.at(v)));
            if (vertices.at(v).isLabel) {
                edge.labelCenter = points.constLast();
                hasLabel = true;
            }
        }
        points.append(m_nodes.at(e.to).center);
        if (e.reversed)
            std::reverse(points.begin(), points.end());
        const FlowNode &first = m_nodes.at(edge.from);
        const FlowNode &last = m_nodes.at(edge.to);
        points.first() = leavePolygon(nodeOutline(first.shape, first.rect()), first.center, points.at(1));
        points.last() = leavePolygon(nodeOutline(last.shape, last.rect()), last.center, points.at(points.size() - 2));
        if (!hasLabel) {
            const qsizetype mid = points.size() / 2;
            edge.labelCenter = points.size() % 2 == 1 ? points.at(mid) : (points.at(mid - 1) + points.at(mid)) / 2;
        }
        edge.points = points;
    }
    // A link from a node to itself is a loop beside it.
    for (FlowEdge &edge : m_edges) {
        if (edge.from != edge.to)
            continue;
        const QRectF r = m_nodes.at(edge.from).rect();
        if (vertical) {
            const qreal x = r.right();
            const qreal y = r.center().y();
            edge.points = {QPointF(x, y - r.height() / 4), QPointF(x + 22, y - r.height() / 3),
                           QPointF(x + 22, y + r.height() / 3), QPointF(x, y + r.height() / 4)};
            edge.labelCenter = QPointF(x + 26 + edge.label.size.width() / 2, y);
        } else {
            const qreal x = r.center().x();
            const qreal y = r.bottom();
            edge.points = {QPointF(x - r.width() / 4, y), QPointF(x - r.width() / 3, y + 22),
                           QPointF(x + r.width() / 3, y + 22), QPointF(x + r.width() / 4, y)};
            edge.labelCenter = QPointF(x, y + 26 + edge.label.size.height() / 2);
        }
    }
    // The subgraphs: around their nodes, link texts and inner subgraphs, innermost first.
    QList<qsizetype> byDepth;
    for (qsizetype c = 0; c < m_clusters.size(); ++c)
        byDepth.append(c);
    std::sort(byDepth.begin(), byDepth.end(),
              [this](qsizetype a, qsizetype b) { return m_clusters.at(a).depth > m_clusters.at(b).depth; });
    for (const qsizetype c : std::as_const(byDepth)) {
        QRectF box;
        for (qsizetype v = 0; v < vertices.size(); ++v) {
            if (vertices.at(v).cluster != c)
                continue;
            const Vertex &vertex = vertices.at(v);
            if (vertex.node >= 0) {
                box = box.united(m_nodes.at(vertex.node).rect());
            } else if (vertex.isLabel) {
                const QSizeF s = m_edges.at(vertex.edge).label.size + QSizeF(8, 4);
                box = box.united(QRectF(point(vertex) - QPointF(s.width() / 2, s.height() / 2), s));
            }
        }
        for (const FlowCluster &inner : std::as_const(m_clusters)) {
            if (inner.parent == c && inner.rect.isValid())
                box = box.united(inner.rect);
        }
        FlowCluster &cluster = m_clusters[c];
        if (!box.isValid())
            box = QRectF(0, 0, cluster.label.size.width(), 0);
        box.adjust(-ClusterPad, -ClusterPad - titleHeight, ClusterPad, ClusterPad);
        if (box.width() < cluster.label.size.width() + 2 * ClusterPad) {
            const qreal grow = (cluster.label.size.width() + 2 * ClusterPad - box.width()) / 2;
            box.adjust(-grow, 0, grow, 0);
        }
        cluster.rect = box;
    }
    QRectF bounds;
    for (const FlowNode &node : std::as_const(m_nodes))
        bounds = bounds.united(node.rect());
    for (const FlowCluster &cluster : std::as_const(m_clusters))
        bounds = bounds.united(cluster.rect);
    for (const FlowEdge &edge : std::as_const(m_edges)) {
        for (const QPointF &p : edge.points)
            bounds = bounds.united(QRectF(p - QPointF(6, 6), QSizeF(12, 12)));
        if (!edge.label.isEmpty()) {
            const QSizeF s = edge.label.size + QSizeF(8, 4);
            bounds = bounds.united(QRectF(edge.labelCenter - QPointF(s.width() / 2, s.height() / 2), s));
        }
    }
    return bounds;
}

void Flowchart::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    paintClusters(p, fm, theme);
    paintEdges(p, fm, theme);
    paintNodes(p, fm, theme);
}

void Flowchart::paintClusters(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    // Subgraphs, outermost first.
    QList<qsizetype> byDepth;
    for (qsizetype c = 0; c < m_clusters.size(); ++c)
        byDepth.append(c);
    std::stable_sort(byDepth.begin(), byDepth.end(),
                     [this](qsizetype a, qsizetype b) { return m_clusters.at(a).depth < m_clusters.at(b).depth; });
    for (const qsizetype c : std::as_const(byDepth)) {
        const FlowCluster &cluster = m_clusters.at(c);
        const Style &s = cluster.style;
        QPen pen(s.stroke.isValid() ? s.stroke : theme.clusterStroke, s.strokeWidth >= 0 ? s.strokeWidth : 1);
        if (s.dashed)
            pen.setDashPattern({4, 3});
        p.setPen(pen);
        p.setBrush(s.fill.isValid() ? s.fill : theme.clusterFill);
        p.drawRect(cluster.rect);
        p.setPen(textOn(s, theme));
        drawText(p, cluster.label,
                 QPointF(cluster.rect.center().x(), cluster.rect.top() + 4 + cluster.label.size.height() / 2), fm);
    }
}

void Flowchart::paintEdges(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    // Links.
    for (const FlowEdge &edge : m_edges) {
        if (edge.points.size() < 2 || edge.hidden)
            continue;
        const qreal width = edge.line == LineKind::Thick ? 3.5 : 1.5;
        const qreal scale = edge.line == LineKind::Thick ? 1.4 : 1.0;
        QList<QPointF> points = edge.points;
        const QPointF tip = points.constLast();
        const QPointF start = points.constFirst();
        const QPointF beforeTip = points.at(points.size() - 2);
        const QPointF afterStart = points.at(1);
        const qreal inset = std::min(markerInset(edge.head, scale), length(tip - beforeTip) / 2);
        points.last() = tip - unit(tip - beforeTip) * inset;
        const qreal insetStart = std::min(markerInset(edge.tail, scale), length(afterStart - start) / 2);
        points.first() = start + unit(afterStart - start) * insetStart;
        QPen pen(theme.line, width);
        pen.setCapStyle(Qt::FlatCap);
        if (edge.line == LineKind::Dotted)
            pen.setDashPattern({2, 2});
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(curveThrough(points));
        drawMarker(p, edge.head, tip, beforeTip, scale, theme.line);
        drawMarker(p, edge.tail, start, afterStart, scale, theme.line);
    }
    for (const FlowEdge &edge : m_edges) {
        if (edge.label.isEmpty())
            continue;
        const QSizeF s = edge.label.size + QSizeF(8, 4);
        p.setPen(Qt::NoPen);
        p.setBrush(theme.edgeLabelBackground);
        p.drawRect(QRectF(edge.labelCenter - QPointF(s.width() / 2, s.height() / 2), s));
        p.setPen(theme.text);
        drawText(p, edge.label, edge.labelCenter, fm);
    }
}

void Flowchart::paintNodes(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    // Nodes.
    for (const FlowNode &node : m_nodes) {
        const Style s = nodeStyle(node);
        QPen pen(s.stroke.isValid() ? s.stroke : theme.nodeStroke, s.strokeWidth >= 0 ? s.strokeWidth : 1);
        if (s.dashed)
            pen.setDashPattern({4, 3});
        p.setPen(pen);
        p.setBrush(s.fill.isValid() ? s.fill : theme.nodeFill);
        const QRectF r = node.rect();
        switch (node.shape) {
        case Shape::Round:
            p.drawRoundedRect(r, 5, 5);
            break;
        case Shape::Stadium:
            p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
            break;
        case Shape::Subroutine:
            p.drawRect(r);
            p.drawLine(QPointF(r.left() + 8, r.top()), QPointF(r.left() + 8, r.bottom()));
            p.drawLine(QPointF(r.right() - 8, r.top()), QPointF(r.right() - 8, r.bottom()));
            break;
        case Shape::Cylinder: {
            constexpr qreal ry = 8;
            QPainterPath body;
            body.moveTo(r.left(), r.top() + ry);
            body.arcTo(QRectF(r.left(), r.top(), r.width(), 2 * ry), 180, -180);
            body.lineTo(r.right(), r.bottom() - ry);
            body.arcTo(QRectF(r.left(), r.bottom() - 2 * ry, r.width(), 2 * ry), 0, -180);
            body.closeSubpath();
            p.drawPath(body);
            QPainterPath rim;
            rim.moveTo(r.left(), r.top() + ry);
            rim.arcTo(QRectF(r.left(), r.top(), r.width(), 2 * ry), 180, 180);
            p.setBrush(Qt::NoBrush);
            p.drawPath(rim);
            break;
        }
        case Shape::Circle:
            p.drawEllipse(r);
            break;
        case Shape::DoubleCircle:
            p.drawEllipse(r);
            p.drawEllipse(r.adjusted(5, 5, -5, -5));
            break;
        case Shape::Rect:
            p.drawRect(r);
            break;
        default:
            p.drawPolygon(nodeOutline(node.shape, r));
            break;
        }
        p.setPen(textOn(s, theme));
        drawText(p, node.label, node.center, fm);
    }
}

// ---- Class diagrams ----

// Mermaid writes generics with tildes, List~int~, and they are shown with angle brackets: a tilde before a name opens
// one, any other closes one.
QString genericText(const QString &text) {
    QString out;
    out.reserve(text.size());
    int depth = 0;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c != QChar('~')) {
            out.append(c);
            continue;
        }
        const bool opens = i + 1 < text.size() && (text.at(i + 1).isLetterOrNumber() || text.at(i + 1) == QChar('_'));
        if (opens) {
            out.append(QChar('<'));
            ++depth;
        } else if (depth > 0) {
            out.append(QChar('>'));
            --depth;
        } else {
            out.append(c);
        }
    }
    return out;
}

struct ClassMember {
    QString text;
    bool isStatic = false;   // underlined
    bool isAbstract = false; // in italics
};

struct ClassBox {
    QString id;
    QString label;
    QString annotation; // without its << >>
    QList<ClassMember> attributes;
    QList<ClassMember> methods;
    QStringList classes;
    Style style;
    qsizetype node = -1; // in the graph that is laid out
};

struct ClassNote {
    QString text;
    qsizetype target = -1; // the class it is for, or -1
    TextBlock label;
    qsizetype node = -1;
};

struct ClassRelation {
    qsizetype edge = -1; // in the graph
    QString fromCardinality;
    QString toCardinality;
};

class ClassDiagram final : public Diagram {
public:
    bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) override;
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    bool statement(const QString &text, int number, QString *error);
    qsizetype classIndex(const QString &id);
    void addMember(qsizetype box, const QString &text);
    Style boxStyle(const ClassBox &box) const;
    // The heights of the three parts of a box: the name, the attributes and the methods.
    void parts(const ClassBox &box, const QFontMetricsF &fm, qreal *name, qreal *attributes) const;

    QList<ClassBox> m_classes;
    QHash<QString, qsizetype> m_index;
    QList<ClassNote> m_notes;
    QList<ClassRelation> m_relations;
    QHash<QString, Style> m_classDefs;
    qsizetype m_open = -1;         // the class whose { } body is being read
    QList<qsizetype> m_namespaces; // the namespaces that are open, innermost last
    Flowchart m_graph;
};

constexpr qreal ClassPadX = 10;
constexpr qreal ClassPadY = 5;

bool ClassDiagram::parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) {
    static const QRegularExpression headerRe(QStringLiteral("^classDiagram(?:-v2)?\\s*$"));
    if (!headerRe.match(header.text).hasMatch()) {
        *error = lineError(header.number, QStringLiteral("a class diagram starts with classDiagram alone"));
        return false;
    }
    for (const SourceLine &line : lines) {
        if (!statement(line.text, line.number, error))
            return false;
    }
    if (m_open >= 0 || !m_namespaces.isEmpty()) {
        *error = QStringLiteral("a { has no }");
        return false;
    }
    return true;
}

qsizetype ClassDiagram::classIndex(const QString &rawId) {
    // A generic class is known by its name: Square~Shape~ is Square, shown as Square<Shape>.
    const qsizetype tilde = rawId.indexOf(QChar('~'));
    const QString id = tilde < 0 ? rawId : rawId.left(tilde);
    const auto it = m_index.constFind(id);
    if (it != m_index.constEnd()) {
        if (tilde >= 0 && m_classes.at(it.value()).label == id)
            m_classes[it.value()].label = genericText(rawId);
        return it.value();
    }
    ClassBox box;
    box.id = id;
    box.label = genericText(rawId);
    FlowNode node;
    node.id = id;
    node.fixedSize = true;
    node.cluster = m_namespaces.isEmpty() ? -1 : m_namespaces.constLast();
    m_graph.m_nodes.append(node);
    box.node = m_graph.m_nodes.size() - 1;
    m_classes.append(box);
    m_index.insert(id, m_classes.size() - 1);
    return m_classes.size() - 1;
}

void ClassDiagram::addMember(qsizetype box, const QString &raw) {
    QString text = raw.trimmed();
    if (text.isEmpty())
        return;
    if (text.startsWith(QStringLiteral("<<")) && text.endsWith(QStringLiteral(">>"))) {
        m_classes[box].annotation = text.mid(2, text.size() - 4).trimmed();
        return;
    }
    ClassMember member;
    // The classifier, $ for static and * for abstract, ends the member or follows the ( ) of a method.
    const qsizetype close = text.lastIndexOf(QChar(')'));
    for (const qsizetype at : {text.size() - 1, close + 1}) {
        if (at <= 0 || at >= text.size())
            continue;
        if (text.at(at) == QChar('$') || text.at(at) == QChar('*')) {
            (text.at(at) == QChar('$') ? member.isStatic : member.isAbstract) = true;
            text.remove(at, 1);
            break;
        }
    }
    const bool method = close >= 0 && text.contains(QChar('('));
    if (method) {
        // A method's return type follows its ( ), and is shown after a colon.
        const qsizetype end = text.lastIndexOf(QChar(')'));
        const QString returns = text.mid(end + 1).trimmed();
        text = text.left(end + 1);
        if (!returns.isEmpty())
            text += QStringLiteral(" : ") + returns;
    }
    member.text = genericText(labelText(text));
    (method ? m_classes[box].methods : m_classes[box].attributes).append(member);
}

bool ClassDiagram::statement(const QString &raw, int number, QString *error) {
    const QString text = raw.trimmed();
    if (text.isEmpty())
        return true;
    // Inside a class's { }: its members, one a line.
    if (m_open >= 0) {
        if (text == QStringLiteral("}")) {
            m_open = -1;
            return true;
        }
        addMember(m_open, text);
        return true;
    }
    if (text == QStringLiteral("}")) {
        if (m_namespaces.isEmpty()) {
            *error = lineError(number, QStringLiteral("a } that closes nothing"));
            return false;
        }
        m_namespaces.removeLast();
        return true;
    }
    static const QRegularExpression directionRe(QStringLiteral("^direction\\s+(TB|TD|BT|LR|RL)$"));
    QRegularExpressionMatch m = directionRe.match(text);
    if (m.hasMatch()) {
        const QString dir = m.captured(1);
        m_graph.m_direction = dir == QStringLiteral("BT")   ? Direction::BottomUp
                              : dir == QStringLiteral("LR") ? Direction::LeftRight
                              : dir == QStringLiteral("RL") ? Direction::RightLeft
                                                            : Direction::TopDown;
        return true;
    }
    static const QRegularExpression namespaceRe(QStringLiteral("^namespace\\s+([\\w.-]+)\\s*\\{$"));
    m = namespaceRe.match(text);
    if (m.hasMatch()) {
        FlowCluster cluster;
        cluster.id = m.captured(1);
        cluster.title = m.captured(1);
        cluster.parent = m_namespaces.isEmpty() ? -1 : m_namespaces.constLast();
        cluster.depth = static_cast<int>(m_namespaces.size());
        m_graph.m_clusters.append(cluster);
        m_namespaces.append(m_graph.m_clusters.size() - 1);
        return true;
    }
    // class Name, with a label, generics, a style class and a body, any of them.
    static const QRegularExpression classRe(QStringLiteral("^class\\s+([\\w-]+(?:~[^\\s\\[{:]+~)?)\\s*(?:\\[\\s*\"([^"
                                                           "\"]*)\"\\s*\\])?\\s*(?::::([\\w-]+))?\\s*(\\{\\s*\\}?)?$"));
    m = classRe.match(text);
    if (m.hasMatch()) {
        const qsizetype box = classIndex(m.captured(1));
        if (!m_namespaces.isEmpty())
            m_graph.m_nodes[m_classes.at(box).node].cluster = m_namespaces.constLast();
        if (!m.captured(2).isEmpty())
            m_classes[box].label = labelText(m.captured(2));
        if (!m.captured(3).isEmpty())
            m_classes[box].classes.append(m.captured(3));
        const QString body = m.captured(4).remove(QChar(' '));
        if (body == QStringLiteral("{"))
            m_open = box;
        return true;
    }
    static const QRegularExpression annotationRe(QStringLiteral("^<<\\s*([^>]+?)\\s*>>\\s*([\\w-]+)$"));
    m = annotationRe.match(text);
    if (m.hasMatch()) {
        m_classes[classIndex(m.captured(2))].annotation = m.captured(1);
        return true;
    }
    static const QRegularExpression noteRe(QStringLiteral("^note\\s+(?:for\\s+([\\w-]+)\\s+)?\"(.*)\"$"));
    m = noteRe.match(text);
    if (m.hasMatch()) {
        ClassNote note;
        note.text = labelText(m.captured(2));
        if (!m.captured(1).isEmpty())
            note.target = classIndex(m.captured(1));
        FlowNode node;
        node.id = QStringLiteral("note-%1").arg(m_notes.size());
        node.fixedSize = true;
        node.cluster = note.target >= 0 ? m_graph.m_nodes.at(m_classes.at(note.target).node).cluster : -1;
        m_graph.m_nodes.append(node);
        note.node = m_graph.m_nodes.size() - 1;
        if (note.target >= 0) {
            FlowEdge edge;
            edge.from = note.node;
            edge.to = m_classes.at(note.target).node;
            edge.line = LineKind::Dotted;
            edge.head = Head::None;
            m_graph.m_edges.append(edge);
        }
        m_notes.append(note);
        return true;
    }
    // A relation: A "1" <|-- "many" B : label. The ends are those of A, then B.
    static const QRegularExpression relationRe(QStringLiteral(
        "^([\\w-]+?(?:~[^\\s\"]+?~)?)\\s*(?:\"([^\"]*)\"\\s*)?(<\\||\\*|(?<=\\s)o|<|\\(\\))?(--|\\.\\.)"
        "(\\|>|\\*|o(?=[\\s\"])|>|\\(\\))?\\s*(?:\"([^\"]*)\"\\s*)?([\\w-]+(?:~[^\\s\"]+?~)?)\\s*(?::(.*))?$"));
    m = relationRe.match(text);
    if (m.hasMatch()) {
        const auto headOf = [](const QString &token) {
            if (token == QStringLiteral("<|") || token == QStringLiteral("|>"))
                return Head::Triangle;
            if (token == QStringLiteral("*"))
                return Head::Diamond;
            if (token == QStringLiteral("o"))
                return Head::DiamondOpen;
            if (token == QStringLiteral("<") || token == QStringLiteral(">"))
                return Head::Arrow;
            if (token == QStringLiteral("()"))
                return Head::Lollipop;
            return Head::None;
        };
        FlowEdge edge;
        edge.from = m_classes.at(classIndex(m.captured(1))).node;
        edge.to = m_classes.at(classIndex(m.captured(7))).node;
        edge.tail = headOf(m.captured(3));
        edge.head = headOf(m.captured(5));
        edge.line = m.captured(4) == QStringLiteral("..") ? LineKind::Dotted : LineKind::Solid;
        edge.text = labelText(m.captured(8).trimmed());
        // Room for the multiplicities at the ends as well as the label in the middle.
        if (!m.captured(2).isEmpty() || !m.captured(6).isEmpty())
            edge.minlen = 2;
        m_graph.m_edges.append(edge);
        ClassRelation relation;
        relation.edge = m_graph.m_edges.size() - 1;
        relation.fromCardinality = m.captured(2);
        relation.toCardinality = m.captured(6);
        m_relations.append(relation);
        return true;
    }
    // A member: Name : +int age, or Name : +run() void.
    static const QRegularExpression memberRe(QStringLiteral("^([\\w-]+)\\s*:\\s*(.+)$"));
    m = memberRe.match(text);
    if (m.hasMatch()) {
        addMember(classIndex(m.captured(1)), m.captured(2));
        return true;
    }
    // Styles: style A fill:..., classDef name fill:..., cssClass "A,B" name, A:::name.
    static const QRegularExpression styleRe(QStringLiteral("^style\\s+([\\w-]+)\\s+(.+)$"));
    m = styleRe.match(text);
    if (m.hasMatch()) {
        mergeStyle(m_classes[classIndex(m.captured(1))].style, parseStyle(m.captured(2)));
        return true;
    }
    static const QRegularExpression classDefRe(QStringLiteral("^classDef\\s+([\\w,-]+)\\s+(.+)$"));
    m = classDefRe.match(text);
    if (m.hasMatch()) {
        const Style style = parseStyle(m.captured(2));
        for (const QString &name : m.captured(1).split(QChar(','), Qt::SkipEmptyParts))
            mergeStyle(m_classDefs[name], style);
        return true;
    }
    static const QRegularExpression cssClassRe(QStringLiteral("^cssClass\\s+\"([^\"]*)\"\\s+([\\w-]+)$"));
    m = cssClassRe.match(text);
    if (m.hasMatch()) {
        for (const QString &id : m.captured(1).split(QChar(','), Qt::SkipEmptyParts))
            m_classes[classIndex(id.trimmed())].classes.append(m.captured(2));
        return true;
    }
    static const QRegularExpression shortClassRe(QStringLiteral("^([\\w-]+):::([\\w-]+)$"));
    m = shortClassRe.match(text);
    if (m.hasMatch()) {
        m_classes[classIndex(m.captured(1))].classes.append(m.captured(2));
        return true;
    }
    // Links and callbacks do nothing in a picture.
    static const QRegularExpression ignoredRe(QStringLiteral("^(click|link|callback|acc\\w*)\\b"));
    if (ignoredRe.match(text).hasMatch())
        return true;
    *error = lineError(number, QStringLiteral("not understood: \"%1\"").arg(text.left(40)));
    return false;
}

Style ClassDiagram::boxStyle(const ClassBox &box) const {
    Style style;
    const auto defaults = m_classDefs.constFind(QStringLiteral("default"));
    if (defaults != m_classDefs.constEnd())
        mergeStyle(style, defaults.value());
    for (const QString &name : box.classes) {
        const auto it = m_classDefs.constFind(name);
        if (it != m_classDefs.constEnd())
            mergeStyle(style, it.value());
    }
    mergeStyle(style, box.style);
    return style;
}

void ClassDiagram::parts(const ClassBox &box, const QFontMetricsF &fm, qreal *name, qreal *attributes) const {
    const qreal line = fm.height();
    *name = line * (box.annotation.isEmpty() ? 1 : 2) + 2 * ClassPadY + 2;
    *attributes = std::max<qreal>(line * static_cast<qreal>(box.attributes.size()), 4) + 2 * ClassPadY;
}

QRectF ClassDiagram::layout(const QFontMetricsF &fm) {
    QFont bold = font;
    bold.setBold(true);
    const QFontMetricsF boldMetrics(bold);
    const qreal line = fm.height();
    for (const ClassBox &box : std::as_const(m_classes)) {
        qreal width = boldMetrics.horizontalAdvance(box.label);
        if (!box.annotation.isEmpty())
            width = std::max(width, fm.horizontalAdvance(QStringLiteral("«%1»").arg(box.annotation)));
        for (const QList<ClassMember> *members : {&box.attributes, &box.methods}) {
            for (const ClassMember &member : *members)
                width = std::max(width, fm.horizontalAdvance(member.text) + (member.isAbstract ? 2 : 0));
        }
        qreal name = 0, attributes = 0;
        parts(box, fm, &name, &attributes);
        const qreal methods = std::max<qreal>(line * static_cast<qreal>(box.methods.size()), 4) + 2 * ClassPadY;
        FlowNode &node = m_graph.m_nodes[box.node];
        node.size = QSizeF(std::max<qreal>(width + 2 * ClassPadX, 80), name + attributes + methods);
    }
    for (ClassNote &note : m_notes) {
        note.label = measureText(note.text, fm, 200);
        m_graph.m_nodes[note.node].size = note.label.size + QSizeF(2 * ClassPadX, 2 * ClassPadY + 4);
    }
    QRectF bounds = m_graph.layout(fm);
    // The multiplicities, beside the ends of the lines.
    for (const ClassRelation &relation : std::as_const(m_relations)) {
        const FlowEdge &edge = m_graph.m_edges.at(relation.edge);
        if (edge.points.size() < 2)
            continue;
        for (const QPointF &end : {edge.points.constFirst(), edge.points.constLast()})
            bounds = bounds.united(QRectF(end - QPointF(40, 30), QSizeF(80, 60)));
    }
    return bounds;
}

void ClassDiagram::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    m_graph.paintClusters(p, fm, theme);
    m_graph.paintEdges(p, fm, theme);
    // The multiplicities: past the marker at each end, to the side of the line.
    p.setPen(theme.text);
    for (const ClassRelation &relation : m_relations) {
        const FlowEdge &edge = m_graph.m_edges.at(relation.edge);
        if (edge.points.size() < 2)
            continue;
        const auto place = [&](const QString &text, const QPointF &end, const QPointF &next, Head head) {
            if (text.isEmpty())
                return;
            const QPointF d = unit(next - end);
            const QPointF n(-d.y(), d.x());
            const TextBlock block = measureText(text, fm, 0);
            // How far the text reaches from its centre along a direction: the text clears the end and the line.
            const auto reach = [&block](const QPointF &v) {
                return std::abs(v.x()) * block.size.width() / 2 + std::abs(v.y()) * block.size.height() / 2;
            };
            const QPointF at = end + d * (markerInset(head, 1) + 4 + reach(d)) + n * (reach(n) + 4);
            drawText(p, block, at, fm);
        };
        place(relation.fromCardinality, edge.points.constFirst(), edge.points.at(1), edge.tail);
        place(relation.toCardinality, edge.points.constLast(), edge.points.at(edge.points.size() - 2), edge.head);
    }
    QFont bold = font;
    bold.setBold(true);
    const QFontMetricsF boldMetrics(bold);
    const qreal line = fm.height();
    for (const ClassBox &box : m_classes) {
        const FlowNode &node = m_graph.m_nodes.at(box.node);
        const QRectF r = node.rect();
        const Style s = boxStyle(box);
        QPen pen(s.stroke.isValid() ? s.stroke : theme.nodeStroke, s.strokeWidth >= 0 ? s.strokeWidth : 1);
        if (s.dashed)
            pen.setDashPattern({4, 3});
        p.setPen(pen);
        p.setBrush(s.fill.isValid() ? s.fill : theme.nodeFill);
        p.drawRect(r);
        qreal name = 0, attributes = 0;
        parts(box, fm, &name, &attributes);
        p.drawLine(QPointF(r.left(), r.top() + name), QPointF(r.right(), r.top() + name));
        p.drawLine(QPointF(r.left(), r.top() + name + attributes), QPointF(r.right(), r.top() + name + attributes));
        const QColor text = textOn(s, theme);
        p.setPen(text);
        qreal y = r.top() + ClassPadY + 1;
        if (!box.annotation.isEmpty()) {
            p.setFont(font);
            drawText(p, measureText(QStringLiteral("«%1»").arg(box.annotation), fm, 0),
                     QPointF(r.center().x(), y + line / 2), fm);
            y += line;
        }
        p.setFont(bold);
        drawText(p, measureText(box.label, boldMetrics, 0), QPointF(r.center().x(), y + line / 2), boldMetrics);
        y = r.top() + name + ClassPadY;
        for (const QList<ClassMember> *members : {&box.attributes, &box.methods}) {
            for (const ClassMember &member : *members) {
                QFont f = font;
                f.setItalic(member.isAbstract);
                f.setUnderline(member.isStatic);
                p.setFont(f);
                p.drawText(QPointF(r.left() + ClassPadX, y + fm.ascent()), member.text);
                y += line;
            }
            y = r.top() + name + attributes + ClassPadY;
        }
        p.setFont(font);
    }
    for (const ClassNote &note : m_notes) {
        const QRectF r = m_graph.m_nodes.at(note.node).rect();
        p.setPen(QPen(theme.noteStroke, 1));
        p.setBrush(theme.noteFill);
        p.drawRect(r);
        p.setPen(theme.text);
        drawText(p, note.label, r.center(), fm);
    }
}

// ---- State diagrams ----

enum class StateKind { Normal, Start, End, Fork, Join, Choice, Placeholder };

struct StateInfo {
    QString id;
    QString label;
    QStringList descriptions;
    StateKind kind = StateKind::Normal;
    QStringList classes;
    Style style;
    qsizetype scope = -1;     // the cluster of the composite state or region that it is in
    qsizetype composite = -1; // its own cluster, for a composite state
    qsizetype node = -1;      // in the graph, for a state that is not composite
    TextBlock name;
};

struct StateNote {
    qsizetype state = -1;
    bool left = false;
    QString text;
    TextBlock label;
    qsizetype node = -1; // in the graph, joined to its state by a dashed line
};

struct StateTransition {
    QString from;
    QString to;
    QString text;
};

// Cuts a line at the edge of `rect`: the part outside it, from the end that is outside (`atEnd` false: the start).
QList<QPointF> clipToRect(const QList<QPointF> &points, const QRectF &rect, bool atEnd) {
    QList<QPointF> path = points;
    if (!atEnd)
        std::reverse(path.begin(), path.end());
    // The path runs from outside into the rectangle: keep it to where it first enters.
    if (path.isEmpty() || rect.contains(path.constFirst()))
        return points;
    for (qsizetype i = 0; i + 1 < path.size(); ++i) {
        if (!rect.contains(path.at(i + 1)))
            continue;
        QPointF out = path.at(i), in = path.at(i + 1);
        for (int k = 0; k < 24; ++k) {
            const QPointF mid = (out + in) / 2;
            (rect.contains(mid) ? in : out) = mid;
        }
        QList<QPointF> kept = path.mid(0, i + 1);
        kept.append(in);
        if (kept.size() == 2 && length(kept.at(1) - kept.at(0)) < 1)
            return points;
        if (!atEnd)
            std::reverse(kept.begin(), kept.end());
        return kept;
    }
    return points;
}

class StateDiagram final : public Diagram {
public:
    bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) override;
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    bool statement(const QString &text, int number, QString *error);
    // The state `id`, made in the current scope when it is new; [*] is the start or the end of the scope.
    qsizetype state(QString id, bool end = false);
    qsizetype scope() const { return m_scopes.isEmpty() ? -1 : m_scopes.constLast(); }
    qsizetype openComposite(qsizetype state);
    qsizetype newRegion(qsizetype parent);
    void build();
    Style stateStyle(const StateInfo &info) const;
    bool inside(qsizetype cluster, qsizetype ancestor) const;

    QList<StateInfo> m_states;
    QHash<QString, qsizetype> m_index;
    QList<StateTransition> m_transitions;
    QList<StateNote> m_notes;
    QHash<QString, Style> m_classDefs;
    QList<qsizetype> m_scopes;
    QList<bool> m_regions; // whether each cluster is a region of a composite state, drawn without a title
    QList<qsizetype> m_edgeFromCluster, m_edgeToCluster; // for each edge, the composite state it leaves or enters
    // A note that is read over several lines.
    qsizetype m_noteState = -1;
    bool m_noteLeft = false;
    QStringList m_noteLines;
    bool m_inNote = false;
    Flowchart m_graph;
};

qsizetype StateDiagram::state(QString id, bool end) {
    StateKind kind = StateKind::Normal;
    if (id == QStringLiteral("[*]")) {
        kind = end ? StateKind::End : StateKind::Start;
        id = QStringLiteral("[*]%1@%2").arg(end ? QStringLiteral("end") : QStringLiteral("start")).arg(scope());
    }
    const auto it = m_index.constFind(id);
    if (it != m_index.constEnd())
        return it.value();
    StateInfo info;
    info.id = id;
    info.label = id;
    info.kind = kind;
    info.scope = scope();
    m_states.append(info);
    m_index.insert(id, m_states.size() - 1);
    return m_states.size() - 1;
}

qsizetype StateDiagram::openComposite(qsizetype s) {
    StateInfo &info = m_states[s];
    if (info.composite < 0) {
        FlowCluster cluster;
        cluster.id = info.id;
        cluster.parent = scope();
        m_graph.m_clusters.append(cluster);
        m_regions.append(false);
        info.composite = m_graph.m_clusters.size() - 1;
        info.scope = scope();
    }
    m_scopes.append(info.composite);
    return info.composite;
}

qsizetype StateDiagram::newRegion(qsizetype parent) {
    FlowCluster region;
    region.id = QStringLiteral("region-%1").arg(m_graph.m_clusters.size());
    region.parent = parent;
    m_graph.m_clusters.append(region);
    m_regions.append(true);
    return m_graph.m_clusters.size() - 1;
}

bool StateDiagram::inside(qsizetype cluster, qsizetype ancestor) const {
    for (qsizetype c = cluster; c >= 0; c = m_graph.m_clusters.at(c).parent) {
        if (c == ancestor)
            return true;
    }
    return false;
}

bool StateDiagram::parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) {
    static const QRegularExpression headerRe(QStringLiteral("^stateDiagram(?:-v2)?\\s*$"));
    if (!headerRe.match(header.text).hasMatch()) {
        *error = lineError(header.number, QStringLiteral("a state diagram starts with stateDiagram alone"));
        return false;
    }
    for (const SourceLine &line : lines) {
        if (!statement(line.text, line.number, error))
            return false;
    }
    if (m_inNote) {
        *error = QStringLiteral("a note has no end note");
        return false;
    }
    if (!m_scopes.isEmpty()) {
        *error = QStringLiteral("a state { has no }");
        return false;
    }
    build();
    return true;
}

bool StateDiagram::statement(const QString &raw, int number, QString *error) {
    const QString text = raw.trimmed();
    if (m_inNote) {
        if (text == QStringLiteral("end note")) {
            StateNote note;
            note.state = m_noteState;
            note.left = m_noteLeft;
            note.text = labelText(m_noteLines.join(QStringLiteral("<br>")));
            m_notes.append(note);
            m_inNote = false;
        } else {
            m_noteLines.append(text);
        }
        return true;
    }
    if (text.isEmpty())
        return true;
    if (text == QStringLiteral("}")) {
        if (m_scopes.isEmpty()) {
            *error = lineError(number, QStringLiteral("a } that closes nothing"));
            return false;
        }
        if (m_regions.at(m_scopes.takeLast()) && !m_scopes.isEmpty())
            m_scopes.removeLast(); // the composite state of the region too
        return true;
    }
    if (text == QStringLiteral("--")) {
        // Concurrency: the states so far become the first region of the composite state, and a new one begins.
        const qsizetype current = scope();
        if (current < 0) {
            *error = lineError(number, QStringLiteral("-- outside a composite state"));
            return false;
        }
        if (m_regions.at(current)) {
            m_scopes.removeLast();
            m_scopes.append(newRegion(m_graph.m_clusters.at(current).parent));
            return true;
        }
        const qsizetype first = newRegion(current);
        for (StateInfo &info : m_states) {
            if (info.scope == current && info.composite != current)
                info.scope = first;
        }
        for (qsizetype c = 0; c < first; ++c) {
            if (m_graph.m_clusters.at(c).parent == current)
                m_graph.m_clusters[c].parent = first;
        }
        m_scopes.append(newRegion(current));
        return true;
    }
    static const QRegularExpression directionRe(QStringLiteral("^direction\\s+(TB|TD|BT|LR|RL)$"));
    QRegularExpressionMatch m = directionRe.match(text);
    if (m.hasMatch()) {
        const QString dir = m.captured(1);
        m_graph.m_direction = dir == QStringLiteral("BT")   ? Direction::BottomUp
                              : dir == QStringLiteral("LR") ? Direction::LeftRight
                              : dir == QStringLiteral("RL") ? Direction::RightLeft
                                                            : Direction::TopDown;
        return true;
    }
    // A transition: A --> B : text. A name may carry a style class, A:::name.
    static const QRegularExpression transitionRe(QStringLiteral(
        "^([\\w.\\-]+|\\[\\*\\])(?::::([\\w-]+))?\\s*-->\\s*([\\w.\\-]+|\\[\\*\\])(?::::([\\w-]+))?\\s*(?::(.*))?$"));
    m = transitionRe.match(text);
    if (m.hasMatch()) {
        const qsizetype from = state(m.captured(1), false);
        const qsizetype to = state(m.captured(3), true);
        if (!m.captured(2).isEmpty())
            m_states[from].classes.append(m.captured(2));
        if (!m.captured(4).isEmpty())
            m_states[to].classes.append(m.captured(4));
        m_transitions.append(
            StateTransition{m_states.at(from).id, m_states.at(to).id, labelText(m.captured(5).trimmed())});
        return true;
    }
    // state "Label" as Id, state Id <<fork>>, state Id {, in their combinations.
    static const QRegularExpression stateRe(
        QStringLiteral("^state\\s+(?:\"([^\"]*)\"\\s+as\\s+)?([\\w.\\-]+)(?:\\s+as\\s+\"([^\"]*)\")?\\s*(?:<<\\s*(fork|"
                       "join|choice)\\s*>>)?\\s*(\\{)?$"));
    m = stateRe.match(text);
    if (m.hasMatch()) {
        const qsizetype s = state(m.captured(2));
        const QString label = !m.captured(1).isEmpty() ? m.captured(1) : m.captured(3);
        if (!label.isEmpty())
            m_states[s].label = labelText(label);
        const QString kind = m.captured(4);
        if (kind == QStringLiteral("fork"))
            m_states[s].kind = StateKind::Fork;
        else if (kind == QStringLiteral("join"))
            m_states[s].kind = StateKind::Join;
        else if (kind == QStringLiteral("choice"))
            m_states[s].kind = StateKind::Choice;
        if (!m.captured(5).isEmpty())
            openComposite(s);
        return true;
    }
    static const QRegularExpression noteRe(
        QStringLiteral("^note\\s+(left|right)\\s+of\\s+([\\w.\\-]+)\\s*(?::(.*))?$"));
    m = noteRe.match(text);
    if (m.hasMatch()) {
        const qsizetype s = state(m.captured(2));
        if (m.capturedLength(3) > 0) {
            StateNote note;
            note.state = s;
            note.left = m.captured(1) == QStringLiteral("left");
            note.text = labelText(m.captured(3).trimmed());
            m_notes.append(note);
        } else {
            m_inNote = true;
            m_noteState = s;
            m_noteLeft = m.captured(1) == QStringLiteral("left");
            m_noteLines.clear();
        }
        return true;
    }
    static const QRegularExpression classDefRe(QStringLiteral("^classDef\\s+([\\w,-]+)\\s+(.+)$"));
    m = classDefRe.match(text);
    if (m.hasMatch()) {
        const Style style = parseStyle(m.captured(2));
        for (const QString &name : m.captured(1).split(QChar(','), Qt::SkipEmptyParts))
            mergeStyle(m_classDefs[name], style);
        return true;
    }
    static const QRegularExpression classRe(QStringLiteral("^class\\s+([\\w.,\\s-]+?)\\s+([\\w-]+)$"));
    m = classRe.match(text);
    if (m.hasMatch()) {
        for (const QString &id : m.captured(1).split(QChar(','), Qt::SkipEmptyParts))
            m_states[state(id.trimmed())].classes.append(m.captured(2));
        return true;
    }
    static const QRegularExpression styleRe(QStringLiteral("^style\\s+([\\w.\\-]+)\\s+(.+)$"));
    m = styleRe.match(text);
    if (m.hasMatch()) {
        mergeStyle(m_states[state(m.captured(1))].style, parseStyle(m.captured(2)));
        return true;
    }
    static const QRegularExpression ignoredRe(
        QStringLiteral("^(hide\\s+empty\\s+description|scale\\s|click\\s|acc\\w*)"));
    if (ignoredRe.match(text).hasMatch())
        return true;
    // A description: Id : text, or a state on its own.
    static const QRegularExpression descriptionRe(QStringLiteral("^([\\w.\\-]+)(?::::([\\w-]+))?\\s*(?::(.*))?$"));
    m = descriptionRe.match(text);
    if (m.hasMatch()) {
        const qsizetype s = state(m.captured(1));
        if (!m.captured(2).isEmpty())
            m_states[s].classes.append(m.captured(2));
        const QString description = m.captured(3).trimmed();
        if (!description.isEmpty())
            m_states[s].descriptions.append(labelText(description));
        return true;
    }
    *error = lineError(number, QStringLiteral("not understood: \"%1\"").arg(text.left(40)));
    return false;
}

// Makes the graph: a node for each state that is not composite, a box for each composite state and region, and a
// link for each transition. A transition to a composite state goes to a state in it, and is cut at its edge.
void StateDiagram::build() {
    QList<FlowCluster> &clusters = m_graph.m_clusters;
    for (FlowCluster &cluster : clusters) {
        int depth = 0;
        for (qsizetype c = cluster.parent; c >= 0; c = clusters.at(c).parent)
            ++depth;
        cluster.depth = depth;
    }
    for (const StateInfo &info : std::as_const(m_states)) {
        if (info.composite >= 0)
            clusters[info.composite].title = info.label;
    }
    const auto addNode = [this](StateInfo &info) {
        FlowNode node;
        node.id = info.id;
        node.fixedSize = true;
        node.cluster = info.scope;
        switch (info.kind) {
        case StateKind::Start:
        case StateKind::End:
            node.shape = Shape::Circle;
            break;
        case StateKind::Choice:
            node.shape = Shape::Diamond;
            break;
        case StateKind::Fork:
        case StateKind::Join:
        case StateKind::Placeholder:
            node.shape = Shape::Rect;
            break;
        default:
            node.shape = Shape::Round;
            break;
        }
        m_graph.m_nodes.append(node);
        info.node = m_graph.m_nodes.size() - 1;
    };
    for (StateInfo &info : m_states) {
        if (info.composite < 0)
            addNode(info);
    }
    // A composite state with nothing in it still takes room.
    for (qsizetype c = 0; c < clusters.size(); ++c) {
        const bool empty = std::none_of(m_states.cbegin(), m_states.cend(),
                                        [&](const StateInfo &info) { return info.node >= 0 && inside(info.scope, c); });
        if (!empty)
            continue;
        StateInfo placeholder;
        placeholder.id = QStringLiteral("(empty %1)").arg(c);
        placeholder.kind = StateKind::Placeholder;
        placeholder.scope = c;
        addNode(placeholder);
        m_states.append(placeholder);
    }
    // The node that stands for a state in a link: the state itself, or the first state in a composite state that is
    // entered and the last in one that is left.
    const auto standIn = [this](qsizetype cluster, bool last) {
        qsizetype found = -1;
        for (const StateInfo &other : std::as_const(m_states)) {
            if (other.node >= 0 && inside(other.scope, cluster)) {
                found = other.node;
                if (!last)
                    break;
            }
        }
        return found;
    };
    const auto representative = [&](qsizetype s, bool last) {
        const StateInfo &info = m_states.at(s);
        return info.composite < 0 ? info.node : std::max<qsizetype>(standIn(info.composite, last), 0);
    };
    QList<FlowEdge> hidden; // links that are added after the transitions: for the order, and to notes
    for (const StateTransition &transition : std::as_const(m_transitions)) {
        const qsizetype from = m_index.value(transition.from);
        const qsizetype to = m_index.value(transition.to);
        FlowEdge edge;
        edge.from = representative(from, true);
        edge.to = representative(to, false);
        edge.text = transition.text;
        m_graph.m_edges.append(edge);
        m_edgeFromCluster.append(m_states.at(from).composite);
        m_edgeToCluster.append(m_states.at(to).composite);
        // Every region of a composite state is entered and left with it: links that only order the layout.
        for (qsizetype r = 0; r < clusters.size(); ++r) {
            if (!m_regions.at(r))
                continue;
            const qsizetype parent = clusters.at(r).parent;
            if (parent == m_states.at(to).composite && standIn(r, false) >= 0 && standIn(r, false) != edge.to) {
                FlowEdge order;
                order.from = edge.from;
                order.to = standIn(r, false);
                order.hidden = true;
                hidden.append(order);
            }
            if (parent == m_states.at(from).composite && standIn(r, true) >= 0 && standIn(r, true) != edge.from) {
                FlowEdge order;
                order.from = standIn(r, true);
                order.to = edge.to;
                order.hidden = true;
                hidden.append(order);
            }
        }
    }
    // Notes are boxes of the layout beside their states, before them (left) or after them (right).
    for (StateNote &note : m_notes) {
        const StateInfo &info = m_states.at(note.state);
        FlowNode node;
        node.id = QStringLiteral("(note %1)").arg(m_graph.m_nodes.size());
        node.fixedSize = true;
        node.cluster = info.scope;
        m_graph.m_nodes.append(node);
        note.node = m_graph.m_nodes.size() - 1;
        FlowEdge link;
        const qsizetype state = representative(note.state, false);
        link.from = note.left ? note.node : state;
        link.to = note.left ? state : note.node;
        link.line = LineKind::Dotted;
        link.head = Head::None;
        hidden.append(link);
    }
    for (const FlowEdge &edge : std::as_const(hidden)) {
        m_graph.m_edges.append(edge);
        m_edgeFromCluster.append(-1);
        m_edgeToCluster.append(-1);
    }
}

Style StateDiagram::stateStyle(const StateInfo &info) const {
    Style style;
    const auto defaults = m_classDefs.constFind(QStringLiteral("default"));
    if (defaults != m_classDefs.constEnd())
        mergeStyle(style, defaults.value());
    for (const QString &name : info.classes) {
        const auto it = m_classDefs.constFind(name);
        if (it != m_classDefs.constEnd())
            mergeStyle(style, it.value());
    }
    mergeStyle(style, info.style);
    return style;
}

QRectF StateDiagram::layout(const QFontMetricsF &fm) {
    const bool vertical = m_graph.m_direction == Direction::TopDown || m_graph.m_direction == Direction::BottomUp;
    for (StateNote &note : m_notes) {
        note.label = measureText(note.text, fm, 200);
        m_graph.m_nodes[note.node].size = note.label.size + QSizeF(20, 12);
    }
    for (StateInfo &info : m_states) {
        if (info.node < 0)
            continue;
        QSizeF size;
        switch (info.kind) {
        case StateKind::Start:
        case StateKind::End:
            size = QSizeF(16, 16);
            break;
        case StateKind::Fork:
        case StateKind::Join:
            size = vertical ? QSizeF(70, 8) : QSizeF(8, 70);
            break;
        case StateKind::Choice:
            size = QSizeF(28, 28);
            break;
        case StateKind::Placeholder:
            size = QSizeF(60, 16);
            break;
        default: {
            info.name = measureText(info.label, fm, 200);
            qreal width = info.name.size.width();
            qreal height = info.name.size.height() + 16;
            if (!info.descriptions.isEmpty()) {
                for (const QString &line : std::as_const(info.descriptions))
                    width = std::max(width, fm.horizontalAdvance(line));
                height += fm.height() * static_cast<qreal>(info.descriptions.size()) + 8;
            }
            size = QSizeF(std::max<qreal>(width + 24, 50), height);
            break;
        }
        }
        m_graph.m_nodes[info.node].size = size;
    }
    QRectF bounds = m_graph.layout(fm);
    // Transitions to and from composite states end at their edges.
    for (qsizetype e = 0; e < m_graph.m_edges.size(); ++e) {
        FlowEdge &edge = m_graph.m_edges[e];
        if (m_edgeToCluster.at(e) >= 0)
            edge.points = clipToRect(edge.points, m_graph.m_clusters.at(m_edgeToCluster.at(e)).rect, true);
        if (m_edgeFromCluster.at(e) >= 0)
            edge.points = clipToRect(edge.points, m_graph.m_clusters.at(m_edgeFromCluster.at(e)).rect, false);
        if ((m_edgeToCluster.at(e) >= 0 || m_edgeFromCluster.at(e) >= 0) && edge.points.size() >= 2) {
            // The label goes halfway along what is left of the line.
            qreal total = 0;
            for (qsizetype i = 1; i < edge.points.size(); ++i)
                total += length(edge.points.at(i) - edge.points.at(i - 1));
            qreal walked = 0;
            for (qsizetype i = 1; i < edge.points.size(); ++i) {
                const qreal step = length(edge.points.at(i) - edge.points.at(i - 1));
                if (walked + step >= total / 2 && step > 0) {
                    const qreal t = (total / 2 - walked) / step;
                    edge.labelCenter = edge.points.at(i - 1) + (edge.points.at(i) - edge.points.at(i - 1)) * t;
                    break;
                }
                walked += step;
            }
        }
    }
    return bounds;
}

void StateDiagram::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    // Composite states, outermost first: a box with the name at the top; regions are parts of it, dashed.
    QList<qsizetype> byDepth;
    for (qsizetype c = 0; c < m_graph.m_clusters.size(); ++c)
        byDepth.append(c);
    std::stable_sort(byDepth.begin(), byDepth.end(), [this](qsizetype a, qsizetype b) {
        return m_graph.m_clusters.at(a).depth < m_graph.m_clusters.at(b).depth;
    });
    const qreal titleHeight = fm.height() + 8;
    for (const qsizetype c : std::as_const(byDepth)) {
        const FlowCluster &cluster = m_graph.m_clusters.at(c);
        if (m_regions.at(c)) {
            QPen pen(theme.nodeStroke, 1);
            pen.setDashPattern({4, 3});
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(cluster.rect.adjusted(4, 4, -4, -4), 4, 4);
            continue;
        }
        QColor body = theme.nodeFill;
        body.setAlphaF(0.35);
        p.setPen(QPen(theme.nodeStroke, 1));
        p.setBrush(body);
        p.drawRoundedRect(cluster.rect, 6, 6);
        p.drawLine(QPointF(cluster.rect.left(), cluster.rect.top() + titleHeight),
                   QPointF(cluster.rect.right(), cluster.rect.top() + titleHeight));
        p.setPen(theme.text);
        drawText(p, measureText(cluster.title, fm, 0),
                 QPointF(cluster.rect.center().x(), cluster.rect.top() + titleHeight / 2), fm);
    }
    m_graph.paintEdges(p, fm, theme);
    for (const StateInfo &info : m_states) {
        if (info.node < 0)
            continue;
        const QRectF r = m_graph.m_nodes.at(info.node).rect();
        const Style s = stateStyle(info);
        QPen pen(s.stroke.isValid() ? s.stroke : theme.nodeStroke, s.strokeWidth >= 0 ? s.strokeWidth : 1);
        if (s.dashed)
            pen.setDashPattern({4, 3});
        const QBrush fill(s.fill.isValid() ? s.fill : theme.nodeFill);
        switch (info.kind) {
        case StateKind::Start:
            p.setPen(Qt::NoPen);
            p.setBrush(theme.line);
            p.drawEllipse(r.adjusted(1, 1, -1, -1));
            break;
        case StateKind::End:
            p.setPen(QPen(theme.line, 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(r.adjusted(0.75, 0.75, -0.75, -0.75));
            p.setPen(Qt::NoPen);
            p.setBrush(theme.line);
            p.drawEllipse(r.adjusted(4, 4, -4, -4));
            break;
        case StateKind::Fork:
        case StateKind::Join:
            p.setPen(Qt::NoPen);
            p.setBrush(theme.line);
            p.drawRoundedRect(r, 2, 2);
            break;
        case StateKind::Choice:
            p.setPen(pen);
            p.setBrush(fill);
            p.drawPolygon(nodeOutline(Shape::Diamond, r));
            break;
        case StateKind::Placeholder:
            break;
        default: {
            p.setPen(pen);
            p.setBrush(fill);
            p.drawRoundedRect(r, 5, 5);
            p.setPen(textOn(s, theme));
            if (info.descriptions.isEmpty()) {
                drawText(p, info.name, r.center(), fm);
                break;
            }
            const qreal nameBottom = r.top() + info.name.size.height() + 12;
            drawText(p, info.name, QPointF(r.center().x(), r.top() + 6 + info.name.size.height() / 2), fm);
            p.setPen(pen);
            p.drawLine(QPointF(r.left(), nameBottom), QPointF(r.right(), nameBottom));
            p.setPen(textOn(s, theme));
            qreal y = nameBottom + 4;
            for (const QString &line : info.descriptions) {
                p.drawText(QPointF(r.left() + 12, y + fm.ascent()), line);
                y += fm.height();
            }
            break;
        }
        }
    }
    for (const StateNote &note : m_notes) {
        const QRectF r = m_graph.m_nodes.at(note.node).rect();
        p.setPen(QPen(theme.noteStroke, 1));
        p.setBrush(theme.noteFill);
        p.drawRect(r);
        p.setPen(theme.text);
        drawText(p, note.label, r.center(), fm);
    }
}

// ---- Entity relationship diagrams ----

struct ErAttribute {
    QString type;
    QString name;
    QString keys;
    QString comment;
};

struct ErEntity {
    QString id;
    QString label;
    QList<ErAttribute> attributes;
    QStringList classes;
    Style style;
    qsizetype node = -1;
    // As laid out: the widths of the columns of the attributes.
    qreal typeWidth = 0;
    qreal nameWidth = 0;
    qreal keysWidth = 0;
    qreal commentWidth = 0;
};

class ErDiagram final : public Diagram {
public:
    bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) override;
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    bool statement(const QString &text, int number, QString *error);
    qsizetype entity(const QString &raw);
    Style entityStyle(const ErEntity &entity) const;

    QList<ErEntity> m_entities;
    QHash<QString, qsizetype> m_index;
    QHash<QString, Style> m_classDefs;
    qsizetype m_open = -1; // the entity whose { } attributes are being read
    Flowchart m_graph;
};

constexpr qreal ErPadX = 8;
constexpr qreal ErRowPad = 6;

qsizetype ErDiagram::entity(const QString &raw) {
    QString id = raw.trimmed();
    if (id.size() >= 2 && id.startsWith(QChar('"')) && id.endsWith(QChar('"')))
        id = id.mid(1, id.size() - 2);
    const auto it = m_index.constFind(id);
    if (it != m_index.constEnd())
        return it.value();
    ErEntity entity;
    entity.id = id;
    entity.label = id;
    FlowNode node;
    node.id = id;
    node.fixedSize = true;
    m_graph.m_nodes.append(node);
    entity.node = m_graph.m_nodes.size() - 1;
    m_entities.append(entity);
    m_index.insert(id, m_entities.size() - 1);
    return m_entities.size() - 1;
}

bool ErDiagram::parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) {
    static const QRegularExpression headerRe(QStringLiteral("^erDiagram\\s*$"));
    if (!headerRe.match(header.text).hasMatch()) {
        *error = lineError(header.number, QStringLiteral("an ER diagram starts with erDiagram alone"));
        return false;
    }
    for (const SourceLine &line : lines) {
        if (!statement(line.text, line.number, error))
            return false;
    }
    if (m_open >= 0) {
        *error = QStringLiteral("an entity's { has no }");
        return false;
    }
    return true;
}

// The marker of a cardinality, written from the side of the line (|o, ||, }o, }| on the left; o|, ||, o{, |{ on
// the right), or in words.
Head cardinality(const QString &token) {
    static const QHash<QString, Head> heads{
        {QStringLiteral("|o"), Head::ErZeroOne},
        {QStringLiteral("o|"), Head::ErZeroOne},
        {QStringLiteral("||"), Head::ErOne},
        {QStringLiteral("}o"), Head::ErZeroMany},
        {QStringLiteral("o{"), Head::ErZeroMany},
        {QStringLiteral("}|"), Head::ErMany},
        {QStringLiteral("|{"), Head::ErMany},
        {QStringLiteral("zero or one"), Head::ErZeroOne},
        {QStringLiteral("one or zero"), Head::ErZeroOne},
        {QStringLiteral("only one"), Head::ErOne},
        {QStringLiteral("1"), Head::ErOne},
        {QStringLiteral("zero or more"), Head::ErZeroMany},
        {QStringLiteral("zero or many"), Head::ErZeroMany},
        {QStringLiteral("many(0)"), Head::ErZeroMany},
        {QStringLiteral("0+"), Head::ErZeroMany},
        {QStringLiteral("one or more"), Head::ErMany},
        {QStringLiteral("one or many"), Head::ErMany},
        {QStringLiteral("many(1)"), Head::ErMany},
        {QStringLiteral("1+"), Head::ErMany},
    };
    return heads.value(token.simplified(), Head::None);
}

bool ErDiagram::statement(const QString &raw, int number, QString *error) {
    const QString text = raw.trimmed();
    if (text.isEmpty())
        return true;
    // An attribute: type name, then keys and a comment, each if there is one.
    if (m_open >= 0) {
        if (text == QStringLiteral("}")) {
            m_open = -1;
            return true;
        }
        static const QRegularExpression attributeRe(
            QStringLiteral("^([\\w\\-\\[\\]().,<>~*]+)\\s+([\\w\\-\\[\\]().*]+)"
                           "(?:\\s+((?:PK|FK|UK)(?:\\s*,\\s*(?:PK|FK|UK))*))?(?:\\s+\"([^\"]*)\")?$"));
        const QRegularExpressionMatch m = attributeRe.match(text);
        if (!m.hasMatch()) {
            *error = lineError(number, QStringLiteral("not an attribute: \"%1\"").arg(text.left(40)));
            return false;
        }
        ErAttribute attribute;
        attribute.type = genericText(m.captured(1));
        attribute.name = m.captured(2);
        attribute.keys = m.captured(3).remove(QChar(' ')).replace(QChar(','), QStringLiteral(", "));
        attribute.comment = labelText(m.captured(4));
        m_entities[m_open].attributes.append(attribute);
        return true;
    }
    static const QRegularExpression directionRe(QStringLiteral("^direction\\s+(TB|TD|BT|LR|RL)$"));
    QRegularExpressionMatch m = directionRe.match(text);
    if (m.hasMatch()) {
        const QString dir = m.captured(1);
        m_graph.m_direction = dir == QStringLiteral("BT")   ? Direction::BottomUp
                              : dir == QStringLiteral("LR") ? Direction::LeftRight
                              : dir == QStringLiteral("RL") ? Direction::RightLeft
                                                            : Direction::TopDown;
        return true;
    }
    static const QString name = QStringLiteral("(\"[^\"]*\"|[\\w\\-]+)");
    // A relationship: A ||--o{ B : label, or A only one to zero or more B : label.
    static const QRegularExpression relationRe(
        name + QStringLiteral("\\s*(\\|o|\\|\\||\\}o|\\}\\|)(--|\\.\\.)(o\\||\\|\\||o\\{|\\|\\{)\\s*") + name +
        QStringLiteral("\\s*(?::\\s*(.*))?$"));
    static const QRegularExpression wordsRe(
        name + QStringLiteral("\\s+([a-z0-9()+ ]+?)\\s+(to|optionally to)\\s+([a-z0-9()+ ]+?)\\s+") + name +
        QStringLiteral("\\s*(?::\\s*(.*))?$"));
    Head left = Head::None, right = Head::None;
    QString from, to, label;
    bool identifying = true;
    m = relationRe.match(text);
    const QRegularExpressionMatch words = m.hasMatch() ? QRegularExpressionMatch() : wordsRe.match(text);
    if (m.hasMatch()) {
        from = m.captured(1);
        left = cardinality(m.captured(2));
        identifying = m.captured(3) == QStringLiteral("--");
        right = cardinality(m.captured(4));
        to = m.captured(5);
        label = m.captured(6);
    } else if (words.hasMatch() && cardinality(words.captured(2)) != Head::None &&
               cardinality(words.captured(4)) != Head::None) {
        m = words;
        from = m.captured(1);
        left = cardinality(m.captured(2));
        identifying = m.captured(3) == QStringLiteral("to");
        right = cardinality(m.captured(4));
        to = m.captured(5);
        label = m.captured(6);
    }
    if (!from.isEmpty()) {
        label = label.trimmed();
        if (label.size() >= 2 && label.startsWith(QChar('"')) && label.endsWith(QChar('"')))
            label = label.mid(1, label.size() - 2);
        FlowEdge edge;
        edge.from = m_entities.at(entity(from)).node;
        edge.to = m_entities.at(entity(to)).node;
        edge.tail = left;
        edge.head = right;
        edge.line = identifying ? LineKind::Solid : LineKind::Dotted;
        edge.text = labelText(label);
        m_graph.m_edges.append(edge);
        return true;
    }
    // An entity, with another name to show and its attributes: NAME["Shown"] {.
    static const QRegularExpression entityRe(
        QStringLiteral("^") + name +
        QStringLiteral("(?:\\[\\s*(?:\"([^\"]*)\"|([^\\]]*))\\s*\\])?(?::::([\\w-]+))?\\s*(\\{\\s*\\}?)?$"));
    m = entityRe.match(text);
    if (m.hasMatch()) {
        const qsizetype e = entity(m.captured(1));
        const QString alias = !m.captured(2).isEmpty() ? m.captured(2) : m.captured(3).trimmed();
        if (!alias.isEmpty())
            m_entities[e].label = labelText(alias);
        if (!m.captured(4).isEmpty())
            m_entities[e].classes.append(m.captured(4));
        if (m.captured(5).remove(QChar(' ')) == QStringLiteral("{"))
            m_open = e;
        return true;
    }
    static const QRegularExpression styleRe(QStringLiteral("^style\\s+([\\w\\-]+)\\s+(.+)$"));
    m = styleRe.match(text);
    if (m.hasMatch()) {
        mergeStyle(m_entities[entity(m.captured(1))].style, parseStyle(m.captured(2)));
        return true;
    }
    static const QRegularExpression classDefRe(QStringLiteral("^classDef\\s+([\\w,-]+)\\s+(.+)$"));
    m = classDefRe.match(text);
    if (m.hasMatch()) {
        const Style style = parseStyle(m.captured(2));
        for (const QString &cls : m.captured(1).split(QChar(','), Qt::SkipEmptyParts))
            mergeStyle(m_classDefs[cls], style);
        return true;
    }
    static const QRegularExpression classRe(QStringLiteral("^class\\s+([\\w,\\s-]+?)\\s+([\\w-]+)$"));
    m = classRe.match(text);
    if (m.hasMatch()) {
        for (const QString &id : m.captured(1).split(QChar(','), Qt::SkipEmptyParts))
            m_entities[entity(id)].classes.append(m.captured(2));
        return true;
    }
    static const QRegularExpression ignoredRe(QStringLiteral("^(acc\\w*|click\\s)"));
    if (ignoredRe.match(text).hasMatch())
        return true;
    *error = lineError(number, QStringLiteral("not understood: \"%1\"").arg(text.left(40)));
    return false;
}

Style ErDiagram::entityStyle(const ErEntity &entity) const {
    Style style;
    const auto defaults = m_classDefs.constFind(QStringLiteral("default"));
    if (defaults != m_classDefs.constEnd())
        mergeStyle(style, defaults.value());
    for (const QString &cls : entity.classes) {
        const auto it = m_classDefs.constFind(cls);
        if (it != m_classDefs.constEnd())
            mergeStyle(style, it.value());
    }
    mergeStyle(style, entity.style);
    return style;
}

QRectF ErDiagram::layout(const QFontMetricsF &fm) {
    const qreal row = fm.height() + ErRowPad;
    for (ErEntity &entity : m_entities) {
        entity.typeWidth = entity.nameWidth = entity.keysWidth = entity.commentWidth = 0;
        for (const ErAttribute &a : std::as_const(entity.attributes)) {
            entity.typeWidth = std::max(entity.typeWidth, fm.horizontalAdvance(a.type));
            entity.nameWidth = std::max(entity.nameWidth, fm.horizontalAdvance(a.name));
            entity.keysWidth = std::max(entity.keysWidth, fm.horizontalAdvance(a.keys));
            entity.commentWidth = std::max(entity.commentWidth, fm.horizontalAdvance(a.comment));
        }
        qreal columns = 0;
        for (const qreal w : {entity.typeWidth, entity.nameWidth, entity.keysWidth, entity.commentWidth}) {
            if (w > 0)
                columns += w + 2 * ErPadX;
        }
        const qreal width = std::max({columns, fm.horizontalAdvance(entity.label) + 4 * ErPadX, qreal(100)});
        // A wider entity shares the room among its columns.
        if (columns > 0 && width > columns) {
            const qreal extra = width - columns;
            entity.nameWidth += extra;
        }
        const qreal height = (fm.height() + 2 * ErRowPad) + row * static_cast<qreal>(entity.attributes.size());
        m_graph.m_nodes[entity.node].size = QSizeF(width, entity.attributes.isEmpty() ? height + 18 : height);
    }
    return m_graph.layout(fm);
}

void ErDiagram::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    m_graph.paintEdges(p, fm, theme);
    const qreal row = fm.height() + ErRowPad;
    const qreal head = fm.height() + 2 * ErRowPad;
    for (const ErEntity &entity : m_entities) {
        const QRectF r = m_graph.m_nodes.at(entity.node).rect();
        const Style s = entityStyle(entity);
        QPen pen(s.stroke.isValid() ? s.stroke : theme.nodeStroke, s.strokeWidth >= 0 ? s.strokeWidth : 1);
        if (s.dashed)
            pen.setDashPattern({4, 3});
        const QColor fill = s.fill.isValid() ? s.fill : theme.nodeFill;
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRect(r);
        // The attributes, a row each, every other one shaded.
        qreal y = r.top() + head;
        for (qsizetype i = 0; i < entity.attributes.size(); ++i) {
            const ErAttribute &a = entity.attributes.at(i);
            p.setPen(Qt::NoPen);
            p.setBrush(i % 2 == 0 ? theme.rowFill : theme.rowFillAlt);
            p.drawRect(QRectF(r.left(), y, r.width(), row));
            p.setPen(theme.text);
            qreal x = r.left();
            const qreal baseline = y + ErRowPad / 2 + fm.ascent();
            for (const auto &[text, width] :
                 {std::pair{a.type, entity.typeWidth}, std::pair{a.name, entity.nameWidth},
                  std::pair{a.keys, entity.keysWidth}, std::pair{a.comment, entity.commentWidth}}) {
                if (width <= 0)
                    continue;
                p.drawText(QPointF(x + ErPadX, baseline), text);
                x += width + 2 * ErPadX;
                if (x < r.right() - 1) {
                    p.setPen(QPen(pen.color(), 0.5));
                    p.drawLine(QPointF(x, y), QPointF(x, y + row));
                    p.setPen(theme.text);
                }
            }
            y += row;
        }
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);
        if (!entity.attributes.isEmpty())
            p.drawLine(QPointF(r.left(), r.top() + head), QPointF(r.right(), r.top() + head));
        p.setPen(textOn(s, theme));
        const QRectF band = entity.attributes.isEmpty() ? r : QRectF(r.left(), r.top(), r.width(), head);
        drawText(p, measureText(entity.label, fm, 0), band.center(), fm);
    }
}

// ---- Gantt charts ----

constexpr qint64 MsPerSecond = 1000;
constexpr qint64 MsPerMinute = 60 * MsPerSecond;
constexpr qint64 MsPerHour = 60 * MsPerMinute;
constexpr qint64 MsPerDay = 24 * MsPerHour;

QDateTime utcAt(qint64 ms) { return QDateTime::fromMSecsSinceEpoch(ms, Qt::UTC); }

qint64 msOf(const QDate &date, const QTime &time = QTime(0, 0)) {
    return QDateTime(date, time, Qt::UTC).toMSecsSinceEpoch();
}

// Reads `text` as a date in the format of Mermaid's dateFormat, that of Day.js: YYYY, MM, DD, HH, mm, ss and the
// others, text in [ ] as it is; a date in ISO 8601 if it is not in the format.
bool readDate(const QString &text, const QString &format, qint64 *ms) {
    static const char *const tokens[] = {"YYYY", "SSS", "YY", "MM", "DD", "HH", "hh", "mm", "ss", "M",
                                         "D",    "H",   "h",  "m",  "s",  "X",  "x",  "A",  "a"};
    QString pattern = QStringLiteral("^");
    QStringList order;
    for (qsizetype i = 0; i < format.size();) {
        if (format.at(i) == QChar('[')) {
            const qsizetype close = format.indexOf(QChar(']'), i);
            const QString literal = format.mid(i + 1, (close < 0 ? format.size() : close) - i - 1);
            pattern += QRegularExpression::escape(literal);
            i = close < 0 ? format.size() : close + 1;
            continue;
        }
        bool matched = false;
        for (const char *token : tokens) {
            const QString t = QString::fromLatin1(token);
            if (format.mid(i, t.size()) != t)
                continue;
            order.append(t);
            if (t == QStringLiteral("YYYY"))
                pattern += QStringLiteral("(\\d{4})");
            else if (t == QStringLiteral("SSS"))
                pattern += QStringLiteral("(\\d{3})");
            else if (t.size() == 2)
                pattern += QStringLiteral("(\\d{2})");
            else if (t == QStringLiteral("X"))
                pattern += QStringLiteral("(\\d+(?:\\.\\d+)?)");
            else if (t == QStringLiteral("x"))
                pattern += QStringLiteral("(\\d+)");
            else if (t == QStringLiteral("A") || t == QStringLiteral("a"))
                pattern += QStringLiteral("([AaPp][Mm])");
            else
                pattern += QStringLiteral("(\\d{1,2})");
            i += t.size();
            matched = true;
            break;
        }
        if (!matched) {
            pattern += QRegularExpression::escape(format.mid(i, 1));
            ++i;
        }
    }
    pattern += QStringLiteral("$");
    const QRegularExpressionMatch m = QRegularExpression(pattern).match(text.trimmed());
    if (m.hasMatch()) {
        int year = 1970, month = 1, day = 1, hour = 0, minute = 0, second = 0, milli = 0;
        bool pm = false, meridiem = false;
        for (qsizetype k = 0; k < order.size(); ++k) {
            const QString value = m.captured(static_cast<int>(k) + 1);
            const QString &t = order.at(k);
            if (t == QStringLiteral("X")) {
                *ms = static_cast<qint64>(std::llround(value.toDouble() * 1000));
                return true;
            }
            if (t == QStringLiteral("x")) {
                *ms = value.toLongLong();
                return true;
            }
            const int n = value.toInt();
            if (t == QStringLiteral("YYYY"))
                year = n;
            else if (t == QStringLiteral("YY"))
                year = n < 69 ? 2000 + n : 1900 + n;
            else if (t.startsWith(QChar('M')))
                month = n;
            else if (t.startsWith(QChar('D')))
                day = n;
            else if (t.startsWith(QChar('H')) || t.startsWith(QChar('h')))
                hour = n;
            else if (t.startsWith(QChar('m')))
                minute = n;
            else if (t == QStringLiteral("SSS"))
                milli = n;
            else if (t.startsWith(QChar('s')))
                second = n;
            else if (t == QStringLiteral("A") || t == QStringLiteral("a")) {
                meridiem = true;
                pm = value.toLower() == QStringLiteral("pm");
            }
        }
        if (meridiem)
            hour = hour % 12 + (pm ? 12 : 0);
        const QDate date(year, month, day);
        if (!date.isValid() || hour > 23 || minute > 59 || second > 59)
            return false;
        *ms = msOf(date, QTime(hour, minute, second, milli));
        return true;
    }
    static const QRegularExpression iso(
        QStringLiteral("^(\\d{4})-(\\d{1,2})-(\\d{1,2})(?:[T ](\\d{1,2}):(\\d{2})(?::(\\d{2}))?)?$"));
    const QRegularExpressionMatch i = iso.match(text.trimmed());
    if (!i.hasMatch())
        return false;
    const QDate date(i.captured(1).toInt(), i.captured(2).toInt(), i.captured(3).toInt());
    if (!date.isValid())
        return false;
    *ms = msOf(date, QTime(i.captured(4).toInt(), i.captured(5).toInt(), i.captured(6).toInt()));
    return true;
}

// Adds a duration such as 3d, 2w, 12h, 30m, 1.5d or 1M to `from`; false if `text` is not one.
bool addDuration(qint64 from, const QString &text, qint64 *to) {
    static const QRegularExpression duration(QStringLiteral("^(\\d+(?:\\.\\d+)?)\\s*(ms|s|m|h|d|w|M|y)$"));
    const QRegularExpressionMatch m = duration.match(text.trimmed());
    if (!m.hasMatch())
        return false;
    const double n = m.captured(1).toDouble();
    const QString unit = m.captured(2);
    if (unit == QStringLiteral("M") || unit == QStringLiteral("y")) {
        const int months = static_cast<int>(std::lround(n * (unit == QStringLiteral("y") ? 12 : 1)));
        *to = utcAt(from).addMonths(months).toMSecsSinceEpoch();
        return true;
    }
    const qint64 scale = unit == QStringLiteral("ms")  ? 1
                         : unit == QStringLiteral("s") ? MsPerSecond
                         : unit == QStringLiteral("m") ? MsPerMinute
                         : unit == QStringLiteral("h") ? MsPerHour
                         : unit == QStringLiteral("d") ? MsPerDay
                                                       : 7 * MsPerDay;
    *to = from + static_cast<qint64>(std::llround(n * static_cast<double>(scale)));
    return true;
}

// A time in the format of Mermaid's axisFormat, that of D3 (strftime): %Y, %m, %d, %b, %H, %M and the others.
QString formatTime(qint64 ms, const QString &format) {
    static const char *const months[] = {"January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December"};
    static const char *const days[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
    const QDateTime t = utcAt(ms);
    const QDate d = t.date();
    const QTime c = t.time();
    const auto two = [](int n) { return QStringLiteral("%1").arg(n, 2, 10, QChar('0')); };
    QString out;
    for (qsizetype i = 0; i < format.size(); ++i) {
        if (format.at(i) != QChar('%') || i + 1 >= format.size()) {
            out.append(format.at(i));
            continue;
        }
        QChar f = format.at(++i);
        // %-d and %_d leave out the padding.
        bool pad = true;
        if ((f == QChar('-') || f == QChar('_')) && i + 1 < format.size()) {
            pad = false;
            f = format.at(++i);
        }
        const auto number = [&](int n) { return pad ? two(n) : QString::number(n); };
        switch (f.unicode()) {
        case 'Y':
            out += QString::number(d.year());
            break;
        case 'y':
            out += two(d.year() % 100);
            break;
        case 'm':
            out += number(d.month());
            break;
        case 'd':
            out += number(d.day());
            break;
        case 'e':
            out += QString::number(d.day());
            break;
        case 'b':
            out += QString::fromLatin1(months[d.month() - 1]).left(3);
            break;
        case 'B':
            out += QString::fromLatin1(months[d.month() - 1]);
            break;
        case 'a':
            out += QString::fromLatin1(days[d.dayOfWeek() - 1]).left(3);
            break;
        case 'A':
            out += QString::fromLatin1(days[d.dayOfWeek() - 1]);
            break;
        case 'H':
            out += number(c.hour());
            break;
        case 'I':
            out += number(c.hour() % 12 == 0 ? 12 : c.hour() % 12);
            break;
        case 'p':
            out += c.hour() < 12 ? QStringLiteral("AM") : QStringLiteral("PM");
            break;
        case 'M':
            out += number(c.minute());
            break;
        case 'S':
            out += number(c.second());
            break;
        case 'L':
            out += QStringLiteral("%1").arg(c.msec(), 3, 10, QChar('0'));
            break;
        case 'j':
            out += QStringLiteral("%1").arg(d.dayOfYear(), 3, 10, QChar('0'));
            break;
        case 'u':
            out += QString::number(d.dayOfWeek());
            break;
        case 'w':
            out += QString::number(d.dayOfWeek() % 7);
            break;
        case '%':
            out += QChar('%');
            break;
        default:
            out += QChar('%');
            out += f;
            break;
        }
    }
    return out;
}

struct GanttTask {
    QString text;
    QString id;
    int section = 0;
    bool done = false;
    bool active = false;
    bool crit = false;
    bool milestone = false;
    bool vert = false;
    QString startSpec; // a date, "after a b", or empty: when the task before ends
    QString endSpec;   // a date, a duration or "until a b"
    int line = 0;
    qint64 start = 0;
    qint64 end = 0;
    bool resolved = false;
    int row = 0;
};

class GanttChart final : public Diagram {
public:
    bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) override;
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    bool resolve(QString *error);
    bool excluded(const QDate &date) const;
    qreal x(qint64 ms) const {
        return m_labelWidth + static_cast<qreal>(ms - m_min) / static_cast<qreal>(m_max - m_min) * m_chartWidth;
    }
    QList<qint64> ticks(const QFontMetricsF &fm) const;

    QString m_dateFormat = QStringLiteral("YYYY-MM-DD");
    QString m_axisFormat;
    QString m_tickInterval;
    QStringList m_sections;
    QList<GanttTask> m_tasks;
    bool m_excludeWeekends = false;
    QList<int> m_excludedWeekdays; // 1 Monday to 7 Sunday
    QList<QDate> m_excludedDates;
    QList<QDate> m_includedDates;
    int m_weekendStart = 6; // Saturday; "weekend friday" makes it Friday
    bool m_today = true;
    bool m_inclusiveEnd = false;
    bool m_topAxis = false;
    // As laid out.
    qint64 m_min = 0;
    qint64 m_max = 0;
    qreal m_labelWidth = 0;
    qreal m_chartWidth = 0;
    qreal m_barHeight = 0;
    qreal m_rowHeight = 0;
    qreal m_top = 0; // the top of the first row
    qreal m_rows = 0;
};

bool GanttChart::excluded(const QDate &date) const {
    if (m_includedDates.contains(date))
        return false;
    const int day = date.dayOfWeek();
    if (m_excludeWeekends && (day == m_weekendStart || day == m_weekendStart % 7 + 1))
        return true;
    return m_excludedWeekdays.contains(day) || m_excludedDates.contains(date);
}

bool GanttChart::parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) {
    if (header.text.trimmed() != QStringLiteral("gantt")) {
        *error = lineError(header.number, QStringLiteral("a Gantt chart starts with gantt alone"));
        return false;
    }
    static const QStringList weekdays{
        QStringLiteral("monday"), QStringLiteral("tuesday"),  QStringLiteral("wednesday"), QStringLiteral("thursday"),
        QStringLiteral("friday"), QStringLiteral("saturday"), QStringLiteral("sunday")};
    static const QRegularExpression keywordRe(QStringLiteral("^(\\w+)\\b\\s*(.*)$"));
    for (const SourceLine &line : lines) {
        const QString text = line.text.trimmed();
        const QRegularExpressionMatch k = keywordRe.match(text);
        const QString keyword = k.captured(1);
        const QString rest = k.captured(2).trimmed();
        // A line that starts with a keyword sets something; any other is a task, "text : data". A section's name
        // has no colon in it, as in Mermaid.
        static const QStringList keywords{QStringLiteral("title"),       QStringLiteral("dateFormat"),
                                          QStringLiteral("axisFormat"),  QStringLiteral("tickInterval"),
                                          QStringLiteral("section"),     QStringLiteral("excludes"),
                                          QStringLiteral("includes"),    QStringLiteral("weekend"),
                                          QStringLiteral("todayMarker"), QStringLiteral("inclusiveEndDates"),
                                          QStringLiteral("topAxis"),     QStringLiteral("weekday"),
                                          QStringLiteral("displayMode"), QStringLiteral("click"),
                                          QStringLiteral("accTitle"),    QStringLiteral("accDescr")};
        const qsizetype colon = text.indexOf(QChar(':'));
        const bool isKeyword =
            k.hasMatch() && keywords.contains(keyword) && !(keyword == QStringLiteral("section") && colon >= 0);
        if (isKeyword || colon < 0) {
            if (keyword == QStringLiteral("title")) {
                title = labelText(rest);
            } else if (keyword == QStringLiteral("dateFormat")) {
                m_dateFormat = rest;
            } else if (keyword == QStringLiteral("axisFormat")) {
                m_axisFormat = rest;
            } else if (keyword == QStringLiteral("tickInterval")) {
                m_tickInterval = rest;
            } else if (keyword == QStringLiteral("section")) {
                m_sections.append(labelText(rest));
            } else if (keyword == QStringLiteral("excludes") || keyword == QStringLiteral("includes")) {
                for (const QString &raw :
                     rest.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts)) {
                    const QString item = raw.toLower();
                    qint64 ms = 0;
                    if (keyword == QStringLiteral("excludes") &&
                        (item == QStringLiteral("weekends") || item == QStringLiteral("weekend"))) {
                        m_excludeWeekends = true;
                    } else if (keyword == QStringLiteral("excludes") && weekdays.contains(item)) {
                        m_excludedWeekdays.append(static_cast<int>(weekdays.indexOf(item)) + 1);
                    } else if (readDate(raw, m_dateFormat, &ms)) {
                        (keyword == QStringLiteral("excludes") ? m_excludedDates : m_includedDates)
                            .append(utcAt(ms).date());
                    } else {
                        *error = lineError(line.number, QStringLiteral("not a date or a day: \"%1\"").arg(raw));
                        return false;
                    }
                }
            } else if (keyword == QStringLiteral("weekend")) {
                m_weekendStart = rest.toLower() == QStringLiteral("friday") ? 5 : 6;
            } else if (keyword == QStringLiteral("todayMarker")) {
                m_today = rest != QStringLiteral("off");
            } else if (keyword == QStringLiteral("inclusiveEndDates")) {
                m_inclusiveEnd = true;
            } else if (keyword == QStringLiteral("topAxis")) {
                m_topAxis = true;
            } else if (isKeyword) {
                // Nothing to draw: the first day of a week, links, and descriptions for screen readers.
            } else {
                *error = lineError(line.number, QStringLiteral("not understood: \"%1\"").arg(text.left(40)));
                return false;
            }
            continue;
        }
        // A task: text : tags, id, start, end.
        GanttTask task;
        task.text = labelText(text.left(colon).trimmed());
        task.section = static_cast<int>(std::max<qsizetype>(m_sections.size() - 1, 0));
        task.line = line.number;
        QStringList data;
        for (const QString &part : text.mid(colon + 1).split(QChar(',')))
            data.append(part.trimmed());
        while (!data.isEmpty()) {
            const QString tag = data.constFirst();
            if (tag == QStringLiteral("done"))
                task.done = true;
            else if (tag == QStringLiteral("active"))
                task.active = true;
            else if (tag == QStringLiteral("crit"))
                task.crit = true;
            else if (tag == QStringLiteral("milestone"))
                task.milestone = true;
            else if (tag == QStringLiteral("vert"))
                task.vert = true;
            else
                break;
            data.removeFirst();
        }
        data.removeAll(QString());
        if (data.size() == 1) {
            task.endSpec = data.at(0);
        } else if (data.size() == 2) {
            task.startSpec = data.at(0);
            task.endSpec = data.at(1);
        } else if (data.size() == 3) {
            task.id = data.at(0);
            task.startSpec = data.at(1);
            task.endSpec = data.at(2);
        } else {
            *error = lineError(line.number, QStringLiteral("a task needs its start or its length"));
            return false;
        }
        if (task.vert && task.text.isEmpty())
            task.text = task.startSpec;
        m_tasks.append(task);
    }
    if (m_tasks.isEmpty()) {
        *error = QStringLiteral("the Gantt chart has no tasks");
        return false;
    }
    return resolve(error);
}

// Works out when each task starts and ends: those that come after or until another wait for it.
bool GanttChart::resolve(QString *error) {
    QHash<QString, qsizetype> byId;
    for (qsizetype i = 0; i < m_tasks.size(); ++i) {
        if (!m_tasks.at(i).id.isEmpty())
            byId.insert(m_tasks.at(i).id, i);
    }
    static const QRegularExpression afterRe(QStringLiteral("^after\\s+(.+)$"));
    static const QRegularExpression untilRe(QStringLiteral("^until\\s+(.+)$"));
    const auto ids = [](const QString &list) { return list.split(QChar(' '), Qt::SkipEmptyParts); };
    for (int pass = 0; pass <= m_tasks.size(); ++pass) {
        bool progress = false;
        for (qsizetype i = 0; i < m_tasks.size(); ++i) {
            GanttTask &task = m_tasks[i];
            if (task.resolved)
                continue;
            qint64 start = 0;
            if (task.startSpec.isEmpty()) {
                if (i == 0) {
                    start = msOf(QDate::currentDate());
                } else if (m_tasks.at(i - 1).resolved) {
                    start = m_tasks.at(i - 1).end;
                } else {
                    continue;
                }
            } else if (const QRegularExpressionMatch m = afterRe.match(task.startSpec); m.hasMatch()) {
                bool ready = true;
                start = std::numeric_limits<qint64>::lowest();
                for (const QString &id : ids(m.captured(1))) {
                    if (!byId.contains(id)) {
                        *error = lineError(task.line, QStringLiteral("no task has the id \"%1\"").arg(id));
                        return false;
                    }
                    const GanttTask &other = m_tasks.at(byId.value(id));
                    ready = ready && other.resolved;
                    start = std::max(start, other.end);
                }
                if (!ready)
                    continue;
            } else if (!readDate(task.startSpec, m_dateFormat, &start)) {
                *error = lineError(
                    task.line, QStringLiteral("not a date in the format %1: \"%2\"").arg(m_dateFormat, task.startSpec));
                return false;
            }
            qint64 end = 0;
            if (const QRegularExpressionMatch m = untilRe.match(task.endSpec); m.hasMatch()) {
                bool ready = true;
                end = std::numeric_limits<qint64>::max();
                for (const QString &id : ids(m.captured(1))) {
                    if (!byId.contains(id)) {
                        *error = lineError(task.line, QStringLiteral("no task has the id \"%1\"").arg(id));
                        return false;
                    }
                    const GanttTask &other = m_tasks.at(byId.value(id));
                    ready = ready && other.resolved;
                    end = std::min(end, other.start);
                }
                if (!ready)
                    continue;
            } else if (!addDuration(start, task.endSpec, &end)) {
                if (!readDate(task.endSpec, m_dateFormat, &end)) {
                    *error = lineError(task.line, QStringLiteral("not a date or a length: \"%1\"").arg(task.endSpec));
                    return false;
                }
                if (m_inclusiveEnd)
                    end += MsPerDay;
            }
            // Excluded days do not count: the task ends later by as many of them as it covers.
            if (!m_excludeWeekends && m_excludedWeekdays.isEmpty() && m_excludedDates.isEmpty()) {
                // nothing to skip
            } else if (!task.milestone && !task.vert && end > start) {
                for (qint64 day = start; day < end && day - start < 3650 * MsPerDay; day += MsPerDay) {
                    if (excluded(utcAt(day).date()))
                        end += MsPerDay;
                }
            }
            task.start = start;
            task.end = std::max(end, start);
            task.resolved = true;
            progress = true;
        }
        if (!progress)
            break;
    }
    for (const GanttTask &task : std::as_const(m_tasks)) {
        if (!task.resolved) {
            *error = lineError(task.line, QStringLiteral("the tasks wait for each other in a circle"));
            return false;
        }
    }
    return true;
}

// The times of the marks of the axis: at a step that leaves room for their texts, on round times.
QList<qint64> GanttChart::ticks(const QFontMetricsF &fm) const {
    struct Step {
        qint64 ms;
        int months;
        const char *name;
    };
    static const Step steps[] = {{MsPerSecond, 0, "second"},
                                 {15 * MsPerSecond, 0, nullptr},
                                 {MsPerMinute, 0, "minute"},
                                 {15 * MsPerMinute, 0, nullptr},
                                 {MsPerHour, 0, "hour"},
                                 {6 * MsPerHour, 0, nullptr},
                                 {MsPerDay, 0, "day"},
                                 {2 * MsPerDay, 0, nullptr},
                                 {7 * MsPerDay, 0, "week"},
                                 {14 * MsPerDay, 0, nullptr},
                                 {0, 1, "month"},
                                 {0, 3, nullptr},
                                 {0, 12, "year"}};
    QString format = m_axisFormat.isEmpty() ? QStringLiteral("%Y-%m-%d") : m_axisFormat;
    const qreal label = fm.horizontalAdvance(formatTime(m_max, format)) + 16;
    const qint64 span = m_max - m_min;
    qint64 stepMs = 0;
    int stepMonths = 0;
    static const QRegularExpression interval(
        QStringLiteral("^(\\d+)\\s*(millisecond|second|minute|hour|day|week|month)s?$"));
    const QRegularExpressionMatch m = interval.match(m_tickInterval.trimmed());
    if (m.hasMatch()) {
        const qint64 n = std::max<qint64>(1, m.captured(1).toLongLong());
        const QString unit = m.captured(2);
        if (unit == QStringLiteral("month"))
            stepMonths = static_cast<int>(n);
        else
            stepMs = n * (unit == QStringLiteral("millisecond") ? 1
                          : unit == QStringLiteral("second")    ? MsPerSecond
                          : unit == QStringLiteral("minute")    ? MsPerMinute
                          : unit == QStringLiteral("hour")      ? MsPerHour
                          : unit == QStringLiteral("day")       ? MsPerDay
                                                                : 7 * MsPerDay);
    } else {
        for (const Step &step : steps) {
            const qint64 size = step.ms > 0 ? step.ms : step.months * 30 * MsPerDay;
            if (static_cast<qreal>(size) / static_cast<qreal>(span) * m_chartWidth >= label) {
                stepMs = step.ms;
                stepMonths = step.months;
                break;
            }
        }
        if (stepMs == 0 && stepMonths == 0)
            stepMonths = 12 * static_cast<int>(std::ceil(label / m_chartWidth * static_cast<qreal>(span) /
                                                         static_cast<qreal>(365 * MsPerDay)));
    }
    QList<qint64> out;
    if (stepMonths > 0) {
        QDate d = utcAt(m_min).date();
        d = QDate(d.year(), d.month(), 1);
        if (stepMonths % 12 == 0)
            d = QDate(d.year(), 1, 1);
        for (qint64 t = msOf(d); t <= m_max && out.size() < 500; t = msOf(d)) {
            if (t >= m_min)
                out.append(t);
            d = d.addMonths(stepMonths);
        }
        return out;
    }
    // Weeks start on Sunday, as in D3; days, hours and the rest at whole multiples of the step.
    qint64 first = m_min - (m_min % stepMs + stepMs) % stepMs;
    if (stepMs % (7 * MsPerDay) == 0) {
        const QDate d = utcAt(m_min).date();
        first = msOf(d.addDays(-(d.dayOfWeek() % 7)));
    }
    for (qint64 t = first; t <= m_max && out.size() < 500; t += stepMs) {
        if (t >= m_min)
            out.append(t);
    }
    return out;
}

QRectF GanttChart::layout(const QFontMetricsF &fm) {
    m_min = std::numeric_limits<qint64>::max();
    m_max = std::numeric_limits<qint64>::lowest();
    for (const GanttTask &task : std::as_const(m_tasks)) {
        m_min = std::min(m_min, task.start);
        m_max = std::max(m_max, task.end);
    }
    if (m_max <= m_min)
        m_max = m_min + MsPerDay;
    m_barHeight = std::max<qreal>(20, fm.height() + 6);
    m_rowHeight = m_barHeight + 6;
    m_labelWidth = 75;
    for (const QString &section : std::as_const(m_sections))
        m_labelWidth = std::max(m_labelWidth, fm.horizontalAdvance(section) + 24);
    m_chartWidth = 640;
    const qreal axis = fm.height() + 12;
    m_top = m_topAxis ? axis : 0;
    int row = 0;
    for (GanttTask &task : m_tasks) {
        if (!task.vert)
            task.row = row++;
    }
    m_rows = row;
    qreal right = m_labelWidth + m_chartWidth;
    // Texts that do not fit in their bars go beside them.
    for (const GanttTask &task : std::as_const(m_tasks)) {
        const qreal w = fm.horizontalAdvance(task.text);
        if (task.vert || task.milestone)
            right = std::max(right, x(task.end) + m_barHeight / 2 + 5 + w);
        else if (w + 10 > x(task.end) - x(task.start))
            right = std::max(right, std::min(x(task.end) + 5 + w, x(task.end) + 5 + w));
    }
    const qreal bottom = m_top + m_rows * m_rowHeight + (m_topAxis ? 0 : axis);
    return QRectF(0, 0, right + 4, bottom + 4);
}

void GanttChart::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    const bool dark = theme.text.lightness() > 128;
    const qreal height = m_rows * m_rowHeight;
    // The sections: bands across the chart, in four styles that take turns.
    const QColor bands[] = {dark ? QColor(102, 102, 255, 45) : QColor(102, 102, 255, 25), QColor(0, 0, 0, 0),
                            dark ? QColor(255, 244, 0, 30) : QColor(255, 244, 0, 51), QColor(0, 0, 0, 0)};
    for (qsizetype s = 0; s < std::max<qsizetype>(m_sections.size(), 1); ++s) {
        int first = -1, last = -1;
        for (const GanttTask &task : m_tasks) {
            if (task.section != s || task.vert)
                continue;
            if (first < 0)
                first = task.row;
            last = task.row;
        }
        if (first < 0)
            continue;
        const QRectF band(0, m_top + first * m_rowHeight, m_labelWidth + m_chartWidth,
                          (last - first + 1) * m_rowHeight);
        p.setPen(Qt::NoPen);
        p.setBrush(bands[s % 4]);
        p.drawRect(band);
        if (s < m_sections.size()) {
            p.setPen(theme.text);
            p.drawText(QPointF(8, band.center().y() - fm.height() / 2 + fm.ascent()), m_sections.at(s));
        }
    }
    // Excluded days, shaded.
    if (m_excludeWeekends || !m_excludedWeekdays.isEmpty() || !m_excludedDates.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 18));
        for (qint64 day = m_min - m_min % MsPerDay; day < m_max && day - m_min < 3650 * MsPerDay; day += MsPerDay) {
            if (!excluded(utcAt(day).date()))
                continue;
            const qreal a = std::max(x(day), m_labelWidth);
            const qreal b = std::min(x(day + MsPerDay), m_labelWidth + m_chartWidth);
            if (b > a)
                p.drawRect(QRectF(a, m_top, b - a, height));
        }
    }
    // The grid and the axis.
    const QString format = m_axisFormat.isEmpty() ? QStringLiteral("%Y-%m-%d") : m_axisFormat;
    const QColor grid = dark ? QColor(0x55, 0x55, 0x55) : QColor(0xd3, 0xd3, 0xd3);
    const qreal axisY = m_topAxis ? m_top - 6 : m_top + height + 6 + fm.ascent();
    for (const qint64 t : ticks(fm)) {
        const qreal tx = x(t);
        p.setPen(QPen(grid, 1));
        p.drawLine(QPointF(tx, m_top), QPointF(tx, m_top + height));
        p.setPen(theme.text);
        const QString label = formatTime(t, format);
        p.drawText(QPointF(tx - fm.horizontalAdvance(label) / 2, axisY), label);
    }
    p.setPen(QPen(grid, 1));
    p.drawLine(QPointF(m_labelWidth, m_top + height), QPointF(m_labelWidth + m_chartWidth, m_top + height));
    // The tasks.
    const QColor taskFill = dark ? QColor(0x5e, 0x63, 0xa8) : QColor(0x8a, 0x90, 0xdd);
    const QColor taskStroke = dark ? QColor(0x9a, 0x9e, 0xe0) : QColor(0x53, 0x4f, 0xbc);
    const QColor activeFill = dark ? QColor(0x34, 0x3a, 0x6b) : QColor(0xbf, 0xc7, 0xff);
    const QColor doneFill = dark ? QColor(0x55, 0x55, 0x55) : QColor(0xd3, 0xd3, 0xd3);
    const QColor doneStroke = dark ? QColor(0x88, 0x88, 0x88) : QColor(0x80, 0x80, 0x80);
    const QColor critFill = dark ? QColor(0xb0, 0x30, 0x30) : QColor(0xff, 0x00, 0x00);
    const QColor critStroke = QColor(0xff, 0x88, 0x88);
    for (const GanttTask &task : m_tasks) {
        if (task.vert) {
            const qreal vx = x(task.start);
            QPen pen(dark ? QColor(0xff, 0x99, 0x66) : QColor(0xcc, 0x55, 0x00), 1.5);
            pen.setDashPattern({4, 3});
            p.setPen(pen);
            p.drawLine(QPointF(vx, m_top), QPointF(vx, m_top + height));
            p.setPen(theme.text);
            p.drawText(QPointF(vx + 4, m_top + fm.ascent() + 2), task.text);
            continue;
        }
        QColor fill = task.crit ? critFill : taskFill;
        QColor stroke = task.crit ? critStroke : taskStroke;
        QColor inside = Qt::white;
        if (task.active) {
            fill = activeFill;
            inside = dark ? Qt::white : QColor(0x33, 0x33, 0x33);
        }
        if (task.done) {
            fill = doneFill;
            stroke = task.crit ? critStroke : doneStroke;
            inside = dark ? QColor(0xdd, 0xdd, 0xdd) : QColor(0x33, 0x33, 0x33);
        }
        const qreal y = m_top + task.row * m_rowHeight + (m_rowHeight - m_barHeight) / 2;
        const qreal textY = y + (m_barHeight - fm.height()) / 2 + fm.ascent();
        const qreal w = fm.horizontalAdvance(task.text);
        p.setPen(QPen(stroke, task.crit ? 2 : 1));
        p.setBrush(fill);
        if (task.milestone) {
            const qreal mx = task.end > task.start ? (x(task.start) + x(task.end)) / 2 : x(task.start);
            const qreal half = m_barHeight / 2;
            QPolygonF diamond;
            diamond << QPointF(mx, y) << QPointF(mx + half, y + half) << QPointF(mx, y + m_barHeight)
                    << QPointF(mx - half, y + half);
            p.drawPolygon(diamond);
            p.setPen(theme.text);
            p.drawText(QPointF(mx + half + 5, textY), task.text);
            continue;
        }
        const QRectF bar(x(task.start), y, std::max<qreal>(x(task.end) - x(task.start), 1), m_barHeight);
        p.drawRoundedRect(bar, 3, 3);
        if (w + 10 <= bar.width()) {
            p.setPen(inside);
            p.drawText(QPointF(bar.center().x() - w / 2, textY), task.text);
        } else {
            p.setPen(theme.text);
            p.drawText(QPointF(bar.right() + 5, textY), task.text);
        }
    }
    // Today.
    const qint64 now = QDateTime::currentDateTimeUtc().toMSecsSinceEpoch();
    if (m_today && now >= m_min && now <= m_max) {
        p.setPen(QPen(QColor(0xff, 0x00, 0x00), 2));
        p.drawLine(QPointF(x(now), m_top), QPointF(x(now), m_top + height));
    }
}

// ---- Sequence diagrams ----

class SequenceDiagram final : public Diagram {
public:
    bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) override;
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    struct Participant {
        QString id;
        QString label;
        bool actor = false;
        TextBlock text;
        qreal width = 0;
        qreal x = 0;
    };
    enum class Kind { Message, Note, BlockStart, BlockSection, BlockEnd, Activate, Deactivate };
    enum class Place { LeftOf, RightOf, Over };
    struct Event {
        Kind kind = Kind::Message;
        qsizetype from = -1;
        qsizetype to = -1;
        QString text;
        bool dotted = false;
        Head head = Head::Arrow;
        bool activate = false;
        bool deactivate = false;
        Place place = Place::Over;
        QString block;
        TextBlock label;
        int number = 0;
        qreal y = 0;
        QRectF rect;
    };
    struct Block {
        QString kind;
        TextBlock label;
        QRectF rect;
        QList<std::pair<qreal, TextBlock>> sections;
    };
    struct Activation {
        qsizetype participant;
        int depth;
        qreal top;
        qreal bottom;
    };

    qsizetype participant(const QString &id);
    qreal activationOffset(qsizetype participant, qreal y) const;

    QList<Participant> m_participants;
    QHash<QString, qsizetype> m_index;
    QList<Event> m_events;
    bool m_autonumber = false;
    QList<Block> m_blocks;
    QList<Activation> m_activations;
    qreal m_boxHeight = 0;
    qreal m_bottomTop = 0;
};

qsizetype SequenceDiagram::participant(const QString &id) {
    const auto it = m_index.constFind(id);
    if (it != m_index.constEnd())
        return it.value();
    Participant p;
    p.id = id;
    p.label = id;
    m_participants.append(p);
    m_index.insert(id, m_participants.size() - 1);
    return m_participants.size() - 1;
}

bool SequenceDiagram::parse(const SourceLine &, const QList<SourceLine> &lines, QString *error) {
    static const QRegularExpression participantRe(
        QStringLiteral("^(?:create\\s+)?(participant|actor)\\s+(.+?)(?:\\s+as\\s+(.+))?$"));
    static const QRegularExpression messageRe(QStringLiteral(
        "^(.+?)\\s*(<<-->>|<<->>|-->>|->>|--x|-x|--\\)|-\\)|-->|->)\\s*([+-]?)\\s*(.+?)\\s*(?::(.*))?$"));
    static const QRegularExpression noteRe(QStringLiteral("^note\\s+(left of|right of|over)\\s+([^:]+?)\\s*:(.*)$"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression blockRe(
        QStringLiteral("^(loop|alt|opt|par|par_over|critical|break|rect|box)\\b\\s*(.*)$"));
    static const QRegularExpression sectionRe(QStringLiteral("^(else|and|option)\\b\\s*(.*)$"));
    QList<QString> open;
    for (const SourceLine &line : lines) {
        const QString text = line.text.trimmed();
        if (text.isEmpty())
            continue;
        if (text == QStringLiteral("autonumber") || text.startsWith(QStringLiteral("autonumber "))) {
            m_autonumber = true;
            continue;
        }
        if (text.startsWith(QStringLiteral("title"))) {
            QString t = text.mid(5).trimmed();
            if (t.startsWith(QChar(':')))
                t = t.mid(1).trimmed();
            title = labelText(t);
            continue;
        }
        if (text.startsWith(QStringLiteral("accTitle")) || text.startsWith(QStringLiteral("accDescr")) ||
            text.startsWith(QStringLiteral("destroy ")) || text.startsWith(QStringLiteral("link ")) ||
            text.startsWith(QStringLiteral("links ")) || text.startsWith(QStringLiteral("properties ")) ||
            text.startsWith(QStringLiteral("details ")))
            continue;
        QRegularExpressionMatch m = participantRe.match(text);
        if (m.hasMatch()) {
            const qsizetype index = participant(m.captured(2).trimmed());
            m_participants[index].actor = m.captured(1) == QStringLiteral("actor");
            if (!m.captured(3).isEmpty())
                m_participants[index].label = labelText(m.captured(3));
            continue;
        }
        if (text.startsWith(QStringLiteral("activate ")) || text.startsWith(QStringLiteral("deactivate "))) {
            const bool on = text.startsWith(QStringLiteral("activate "));
            Event e;
            e.kind = on ? Kind::Activate : Kind::Deactivate;
            e.from = participant(text.mid(text.indexOf(QChar(' ')) + 1).trimmed());
            m_events.append(e);
            continue;
        }
        m = noteRe.match(text);
        if (m.hasMatch()) {
            Event e;
            e.kind = Kind::Note;
            const QString place = m.captured(1).toLower();
            e.place = place == QStringLiteral("left of")    ? Place::LeftOf
                      : place == QStringLiteral("right of") ? Place::RightOf
                                                            : Place::Over;
            const QStringList who = m.captured(2).split(QChar(','));
            e.from = participant(who.constFirst().trimmed());
            e.to = who.size() > 1 ? participant(who.at(1).trimmed()) : e.from;
            e.text = labelText(m.captured(3));
            m_events.append(e);
            continue;
        }
        m = blockRe.match(text);
        if (m.hasMatch()) {
            Event e;
            e.kind = Kind::BlockStart;
            e.block = m.captured(1);
            e.text = labelText(m.captured(2));
            open.append(e.block);
            // A rect only colours the background and a box only groups participants: their contents are drawn.
            if (e.block != QStringLiteral("rect") && e.block != QStringLiteral("box"))
                m_events.append(e);
            continue;
        }
        m = sectionRe.match(text);
        if (m.hasMatch()) {
            if (open.isEmpty()) {
                *error = lineError(line.number, QStringLiteral("\"%1\" outside a block").arg(m.captured(1)));
                return false;
            }
            Event e;
            e.kind = Kind::BlockSection;
            e.text = labelText(m.captured(2));
            m_events.append(e);
            continue;
        }
        if (text == QStringLiteral("end")) {
            if (open.isEmpty()) {
                *error = lineError(line.number, QStringLiteral("\"end\" without a block"));
                return false;
            }
            const QString kind = open.takeLast();
            if (kind != QStringLiteral("rect") && kind != QStringLiteral("box")) {
                Event e;
                e.kind = Kind::BlockEnd;
                m_events.append(e);
            }
            continue;
        }
        m = messageRe.match(text);
        if (m.hasMatch()) {
            Event e;
            e.from = participant(m.captured(1).trimmed());
            e.to = participant(m.captured(4).trimmed());
            const QString arrow = m.captured(2);
            e.dotted = arrow.startsWith(QStringLiteral("--")) || arrow.startsWith(QStringLiteral("<<--"));
            e.head = arrow.endsWith(QStringLiteral(">>")) ? Head::Arrow
                     : arrow.endsWith(QChar('x'))         ? Head::Cross
                     : arrow.endsWith(QChar(')'))         ? Head::Async
                                                          : Head::None;
            e.activate = m.captured(3) == QStringLiteral("+");
            e.deactivate = m.captured(3) == QStringLiteral("-");
            e.text = labelText(m.captured(5));
            m_events.append(e);
            continue;
        }
        *error = lineError(line.number, QStringLiteral("cannot read \"%1\"").arg(text.left(40)));
        return false;
    }
    if (!open.isEmpty()) {
        *error = QStringLiteral("a %1 block has no end").arg(open.constLast());
        return false;
    }
    if (m_participants.isEmpty()) {
        *error = QStringLiteral("the sequence diagram has no participants");
        return false;
    }
    if (m_participants.size() > MaxNodes || m_events.size() > MaxNodes * 4) {
        *error = QStringLiteral("the sequence diagram is too long");
        return false;
    }
    return true;
}

qreal SequenceDiagram::activationOffset(qsizetype participant, qreal y) const {
    int depth = 0;
    for (const Activation &a : m_activations) {
        if (a.participant == participant && a.top <= y && a.bottom >= y)
            depth = std::max(depth, a.depth + 1);
    }
    return depth > 0 ? 5 + 5 * (depth - 1) : 0;
}

QRectF SequenceDiagram::layout(const QFontMetricsF &fm) {
    constexpr qreal Pad = 12;
    const qsizetype n = m_participants.size();
    m_boxHeight = 0;
    for (Participant &p : m_participants) {
        p.text = measureText(p.label, fm, 0);
        p.width = std::max<qreal>(p.text.size.width() + 2 * Pad + 8, 90);
        const qreal height = p.actor ? 38 + 6 + p.text.size.height() : p.text.size.height() + 2 * Pad;
        m_boxHeight = std::max(m_boxHeight, height);
    }
    QList<qreal> gaps;
    for (qsizetype i = 0; i + 1 < n; ++i)
        gaps.append(m_participants.at(i).width / 2 + m_participants.at(i + 1).width / 2 + 30);
    qreal extraRight = 0;
    int number = 0;
    for (Event &e : m_events) {
        e.label = measureText(e.text, fm, 0);
        if (e.kind == Kind::Message) {
            e.number = ++number;
            if (e.from == e.to) {
                const qreal need = e.label.size.width() + 40;
                if (e.from + 1 < n)
                    gaps[e.from] = std::max(gaps.at(e.from), need + m_participants.at(e.from + 1).width / 2);
                else
                    extraRight = std::max(extraRight, need);
                continue;
            }
            const qsizetype i = std::min(e.from, e.to);
            const qsizetype j = std::max(e.from, e.to);
            const qreal need = e.label.size.width() + 30;
            qreal span = 0;
            for (qsizetype k = i; k < j; ++k)
                span += gaps.at(k);
            if (span < need) {
                for (qsizetype k = i; k < j; ++k)
                    gaps[k] += (need - span) / toReal(j - i);
            }
        } else if (e.kind == Kind::Note) {
            const qreal width = e.label.size.width() + 20;
            if (e.place == Place::RightOf) {
                if (e.from + 1 < n)
                    gaps[e.from] = std::max(gaps.at(e.from), width + 20 + m_participants.at(e.from + 1).width / 4);
                else
                    extraRight = std::max(extraRight, width + 20);
            } else if (e.place == Place::LeftOf && e.from > 0) {
                gaps[e.from - 1] = std::max(gaps.at(e.from - 1), width + 20 + m_participants.at(e.from - 1).width / 4);
            }
        }
    }
    qreal x = m_participants.constFirst().width / 2;
    for (qsizetype i = 0; i < n; ++i) {
        m_participants[i].x = x;
        if (i + 1 < n)
            x += gaps.at(i);
    }
    // Down the page.
    qreal y = m_boxHeight + 20;
    QHash<qsizetype, QList<qsizetype>> open; // participant -> its open activations, by index in m_activations
    const auto activate = [&](qsizetype participant, qreal at) {
        QList<qsizetype> &stack = open[participant];
        m_activations.append(Activation{participant, static_cast<int>(stack.size()), at, at});
        stack.append(m_activations.size() - 1);
    };
    const auto deactivate = [&](qsizetype participant, qreal at) {
        QList<qsizetype> &stack = open[participant];
        if (stack.isEmpty())
            return;
        m_activations[stack.takeLast()].bottom = at;
    };
    struct OpenBlock {
        qsizetype block;
        qreal left;
        qreal right;
    };
    QList<OpenBlock> blocks;
    const auto extend = [&](qreal left, qreal right) {
        for (OpenBlock &b : blocks) {
            b.left = std::min(b.left, left);
            b.right = std::max(b.right, right);
        }
    };
    const qreal lineHeight = fm.height();
    for (Event &e : m_events) {
        switch (e.kind) {
        case Kind::Message: {
            const qreal x1 = m_participants.at(e.from).x;
            const qreal x2 = m_participants.at(e.to).x;
            y += (e.label.isEmpty() ? 0 : e.label.size.height()) + 6;
            e.y = y;
            if (e.from == e.to) {
                y += 22;
                extend(x1 - 10, x1 + 40 + e.label.size.width());
            } else {
                extend(std::min(x1, x2) - 10, std::max(x1, x2) + 10);
            }
            y += 14;
            if (e.activate)
                activate(e.to, e.y);
            if (e.deactivate)
                deactivate(e.from, e.y);
            break;
        }
        case Kind::Note: {
            const qreal width = e.label.size.width() + 20;
            const qreal height = e.label.size.height() + 14;
            const qreal x1 = m_participants.at(std::min(e.from, e.to)).x;
            const qreal x2 = m_participants.at(std::max(e.from, e.to)).x;
            QRectF r;
            if (e.place == Place::RightOf)
                r = QRectF(x1 + 10, y, width, height);
            else if (e.place == Place::LeftOf)
                r = QRectF(x1 - 10 - width, y, width, height);
            else if (e.from == e.to)
                r = QRectF(x1 - std::max(width, 80.0) / 2, y, std::max(width, 80.0), height);
            else
                r = QRectF(x1 - 25, y, std::max(x2 - x1 + 50, width), height)
                        .translated(std::min<qreal>(0, (x2 - x1 + 50 - width) / 2), 0);
            e.rect = r;
            extend(r.left() - 6, r.right() + 6);
            y += height + 12;
            break;
        }
        case Kind::BlockStart: {
            y += 6;
            Block b;
            b.kind = e.block;
            b.label = measureText(e.text.isEmpty() ? QString() : QStringLiteral("[%1]").arg(e.text), fm, 0);
            b.rect = QRectF(0, y, 0, 0);
            m_blocks.append(b);
            blocks.append(OpenBlock{m_blocks.size() - 1, std::numeric_limits<qreal>::max(),
                                    std::numeric_limits<qreal>::lowest()});
            y += lineHeight + 14;
            break;
        }
        case Kind::BlockSection: {
            if (blocks.isEmpty())
                break;
            y += 4;
            m_blocks[blocks.constLast().block].sections.append(
                {y, measureText(e.text.isEmpty() ? QString() : QStringLiteral("[%1]").arg(e.text), fm, 0)});
            y += lineHeight + 12;
            break;
        }
        case Kind::BlockEnd: {
            if (blocks.isEmpty())
                break;
            y += 4;
            const OpenBlock b = blocks.takeLast();
            Block &block = m_blocks[b.block];
            qreal left = b.left;
            qreal right = b.right;
            if (left > right) {
                left = m_participants.constFirst().x - 20;
                right = m_participants.constLast().x + 20;
            }
            const qreal tag = fm.horizontalAdvance(block.kind) + 18;
            right = std::max(right, left + tag + block.label.size.width() + 24);
            block.rect = QRectF(left - 6, block.rect.top(), right - left + 12, y - block.rect.top());
            extend(block.rect.left() - 6, block.rect.right() + 6);
            y += 10;
            break;
        }
        case Kind::Activate:
            activate(e.from, y);
            break;
        case Kind::Deactivate:
            deactivate(e.from, y);
            break;
        }
    }
    y += 6;
    for (auto it = open.begin(); it != open.end(); ++it) {
        for (const qsizetype a : std::as_const(it.value()))
            m_activations[a].bottom = y;
    }
    m_bottomTop = y + 8;
    QRectF bounds(0, 0, m_participants.constLast().x + m_participants.constLast().width / 2 + extraRight,
                  m_bottomTop + m_boxHeight);
    bounds = bounds.united(QRectF(m_participants.constFirst().x - m_participants.constFirst().width / 2, 0, 1, 1));
    for (const Block &b : std::as_const(m_blocks))
        bounds = bounds.united(b.rect);
    for (const Event &e : std::as_const(m_events)) {
        if (e.kind == Kind::Note)
            bounds = bounds.united(e.rect);
    }
    return bounds;
}

void SequenceDiagram::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    // Lifelines.
    QColor lifeline = theme.line;
    lifeline.setAlphaF(0.45);
    p.setPen(QPen(lifeline, 1));
    for (const Participant &part : m_participants)
        p.drawLine(QPointF(part.x, m_boxHeight), QPointF(part.x, m_bottomTop));
    // The frames of the blocks; their tags and conditions go over the activations and messages, at the end.
    for (const Block &b : m_blocks) {
        p.setPen(QPen(theme.blockStroke, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(b.rect);
        for (const auto &section : b.sections) {
            QPen dashed(theme.blockStroke, 1);
            dashed.setDashPattern({4, 3});
            p.setPen(dashed);
            p.drawLine(QPointF(b.rect.left(), section.first), QPointF(b.rect.right(), section.first));
        }
    }
    // Activations.
    for (const Activation &a : m_activations) {
        const qreal x = m_participants.at(a.participant).x + 5 * a.depth;
        p.setPen(QPen(theme.activationStroke, 1));
        p.setBrush(theme.activationFill);
        p.drawRect(QRectF(x - 5, a.top, 10, std::max<qreal>(a.bottom - a.top, 4)));
    }
    // The number of a message, with autonumber, in a disc where it starts.
    const auto drawNumber = [&](const Event &e, const QPointF &at) {
        if (!m_autonumber)
            return;
        p.setPen(Qt::NoPen);
        p.setBrush(theme.line);
        p.drawEllipse(at, 8, 8);
        QFont small = p.font();
        small.setPointSizeF(std::max<qreal>(6, small.pointSizeF() * 0.75));
        p.save();
        p.setFont(small);
        p.setPen(theme.nodeFill);
        const QString digits = QString::number(e.number);
        const QFontMetricsF sfm(small);
        p.drawText(QPointF(at.x() - sfm.horizontalAdvance(digits) / 2, at.y() + (sfm.ascent() - sfm.descent()) / 2),
                   digits);
        p.restore();
    };
    // Notes and messages.
    for (const Event &e : m_events) {
        if (e.kind == Kind::Note) {
            p.setPen(QPen(theme.noteStroke, 1));
            p.setBrush(theme.noteFill);
            p.drawRect(e.rect);
            p.setPen(theme.text);
            drawText(p, e.label, e.rect.center(), fm);
            continue;
        }
        if (e.kind != Kind::Message)
            continue;
        QPen pen(theme.line, 1.5);
        if (e.dotted)
            pen.setDashPattern({3, 3});
        const qreal x1 = m_participants.at(e.from).x;
        const qreal x2 = m_participants.at(e.to).x;
        if (e.from == e.to) {
            const qreal x = x1 + activationOffset(e.from, e.y);
            QList<QPointF> loop{QPointF(x, e.y), QPointF(x + 34, e.y), QPointF(x + 34, e.y + 22),
                                QPointF(x + markerInset(e.head, 1), e.y + 22)};
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            p.drawPolyline(QPolygonF(loop));
            drawMarker(p, e.head, QPointF(x, e.y + 22), QPointF(x + 34, e.y + 22), 1, theme.line);
            p.setPen(theme.text);
            drawText(p, e.label, QPointF(x + 4 + e.label.size.width() / 2, e.y - 4 - e.label.size.height() / 2), fm);
            drawNumber(e, QPointF(x, e.y));
        } else {
            const qreal direction = x2 > x1 ? 1 : -1;
            const QPointF start(x1 + direction * activationOffset(e.from, e.y), e.y);
            const QPointF tip(x2 - direction * activationOffset(e.to, e.y + 1), e.y);
            p.setPen(pen);
            p.drawLine(start, tip - QPointF(direction * markerInset(e.head, 1), 0));
            if (e.head == Head::Arrow || e.head == Head::Cross || e.head == Head::Async)
                drawMarker(p, e.head, tip, start, 1, theme.line);
            if (e.text.size() > 0) {
                p.setPen(theme.text);
                drawText(p, e.label, QPointF((x1 + x2) / 2, e.y - 4 - e.label.size.height() / 2), fm);
            }
            drawNumber(e, start);
        }
    }
    // The tags and conditions of the blocks.
    for (const Block &b : m_blocks) {
        p.setPen(QPen(theme.blockStroke, 1));
        const qreal tagWidth = fm.horizontalAdvance(b.kind) + 18;
        const qreal tagHeight = fm.height() + 6;
        QPolygonF tag;
        const QPointF o = b.rect.topLeft();
        tag << o << o + QPointF(tagWidth, 0) << o + QPointF(tagWidth, tagHeight - 6)
            << o + QPointF(tagWidth - 6, tagHeight) << o + QPointF(0, tagHeight);
        p.setBrush(theme.blockLabelFill);
        p.drawPolygon(tag);
        p.setPen(theme.text);
        p.drawText(QPointF(o.x() + 7, o.y() + 3 + fm.ascent()), b.kind);
        if (!b.label.isEmpty()) {
            const qreal free = b.rect.width() - tagWidth;
            drawText(p, b.label, QPointF(o.x() + tagWidth + free / 2, o.y() + 3 + b.label.size.height() / 2), fm);
        }
        p.setPen(theme.text);
        for (const auto &[at, label] : b.sections) {
            if (!label.isEmpty())
                drawText(p, label, QPointF(b.rect.center().x(), at + 3 + label.size.height() / 2), fm);
        }
    }
    // The participants, at the top and again at the bottom.
    for (const Participant &part : m_participants) {
        for (const qreal top : {0.0, m_bottomTop}) {
            if (part.actor) {
                p.setPen(QPen(theme.nodeStroke, 1.5));
                p.setBrush(theme.nodeFill);
                const qreal cx = part.x;
                p.drawEllipse(QPointF(cx, top + 7), 7, 7);
                p.drawLine(QPointF(cx, top + 14), QPointF(cx, top + 28));
                p.drawLine(QPointF(cx - 11, top + 19), QPointF(cx + 11, top + 19));
                p.drawLine(QPointF(cx, top + 28), QPointF(cx - 9, top + 38));
                p.drawLine(QPointF(cx, top + 28), QPointF(cx + 9, top + 38));
                p.setPen(theme.text);
                drawText(p, part.text, QPointF(cx, top + 44 + part.text.size.height() / 2), fm);
            } else {
                const QRectF r(part.x - part.width / 2, top, part.width, m_boxHeight);
                p.setPen(QPen(theme.nodeStroke, 1));
                p.setBrush(theme.nodeFill);
                p.drawRoundedRect(r, 3, 3);
                p.setPen(theme.text);
                drawText(p, part.text, r.center(), fm);
            }
        }
    }
}

// ---- Pie charts ----

class PieChart final : public Diagram {
public:
    bool parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) override;
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    struct Slice {
        QString label;
        qreal value = 0;
        TextBlock legend;
    };
    QList<Slice> m_slices;
    bool m_showData = false;
    qreal m_total = 0;
    static constexpr qreal Radius = 110;
};

bool PieChart::parse(const SourceLine &header, const QList<SourceLine> &lines, QString *error) {
    static const QRegularExpression headerRe(QStringLiteral("^pie(\\s+showData)?(?:\\s+title\\s+(.*))?$"));
    const QRegularExpressionMatch h = headerRe.match(header.text.trimmed());
    if (h.hasMatch()) {
        m_showData = !h.captured(1).isEmpty();
        if (!h.captured(2).isEmpty())
            title = labelText(h.captured(2));
    }
    static const QRegularExpression sliceRe(QStringLiteral("^\"([^\"]*)\"\\s*:\\s*([0-9]*\\.?[0-9]+)\\s*$"));
    for (const SourceLine &line : lines) {
        const QString text = line.text.trimmed();
        if (text == QStringLiteral("showData")) {
            m_showData = true;
            continue;
        }
        if (text.startsWith(QStringLiteral("title "))) {
            title = labelText(text.mid(6));
            continue;
        }
        if (text.startsWith(QStringLiteral("accTitle")) || text.startsWith(QStringLiteral("accDescr")))
            continue;
        const QRegularExpressionMatch m = sliceRe.match(text);
        if (!m.hasMatch()) {
            *error =
                lineError(line.number, QStringLiteral("expected \"label\" : value, not \"%1\"").arg(text.left(40)));
            return false;
        }
        Slice s;
        s.label = labelText(m.captured(1));
        s.value = m.captured(2).toDouble();
        m_total += s.value;
        m_slices.append(s);
    }
    if (m_slices.isEmpty() || m_total <= 0) {
        *error = QStringLiteral("the pie chart has no values");
        return false;
    }
    return true;
}

QRectF PieChart::layout(const QFontMetricsF &fm) {
    qreal widest = 0;
    for (Slice &s : m_slices) {
        const QString text = m_showData ? QStringLiteral("%1 [%2]").arg(s.label, QString::number(s.value)) : s.label;
        s.legend = measureText(text, fm, 0);
        widest = std::max(widest, s.legend.size.width());
    }
    const qreal legendHeight = toReal(m_slices.size()) * (fm.height() + 8);
    return QRectF(0, 0, 2 * Radius + 30 + 22 + widest, std::max(2 * Radius, legendHeight));
}

void PieChart::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    static const QColor colours[] = {QColor(0x4e, 0x79, 0xa7), QColor(0xf2, 0x8e, 0x2b), QColor(0xe1, 0x57, 0x59),
                                     QColor(0x76, 0xb7, 0xb2), QColor(0x59, 0xa1, 0x4f), QColor(0xed, 0xc9, 0x48),
                                     QColor(0xb0, 0x7a, 0xa1), QColor(0xff, 0x9d, 0xa7), QColor(0x9c, 0x75, 0x5f),
                                     QColor(0xba, 0xb0, 0xac)};
    constexpr qsizetype ColourCount = static_cast<qsizetype>(std::size(colours));
    const QRectF circle(0, 0, 2 * Radius, 2 * Radius);
    qreal angle = 90;
    for (qsizetype i = 0; i < m_slices.size(); ++i) {
        const Slice &s = m_slices.at(i);
        const qreal sweep = 360 * s.value / m_total;
        QPainterPath path(circle.center());
        path.arcTo(circle, angle, -sweep);
        path.closeSubpath();
        p.setPen(QPen(theme.nodeFill, 1.5));
        p.setBrush(colours[i % ColourCount]);
        p.drawPath(path);
        const qreal percent = 100 * s.value / m_total;
        if (percent >= 4) {
            const qreal middle = (angle - sweep / 2) * Pi / 180;
            const QPointF at = circle.center() + QPointF(std::cos(middle), -std::sin(middle)) * Radius * 0.68;
            const QString text = QStringLiteral("%1%").arg(qRound(percent));
            p.setPen(Qt::white);
            p.drawText(QPointF(at.x() - fm.horizontalAdvance(text) / 2, at.y() + (fm.ascent() - fm.descent()) / 2),
                       text);
        }
        angle -= sweep;
    }
    qreal y = std::max<qreal>(0, Radius - toReal(m_slices.size()) * (fm.height() + 8) / 2);
    for (qsizetype i = 0; i < m_slices.size(); ++i) {
        const Slice &s = m_slices.at(i);
        const qreal x = 2 * Radius + 30;
        p.setPen(Qt::NoPen);
        p.setBrush(colours[i % ColourCount]);
        p.drawRect(QRectF(x, y + (fm.height() - 14) / 2 + 2, 14, 14));
        p.setPen(theme.text);
        drawText(p, s.legend, QPointF(x + 22 + s.legend.size.width() / 2, y + 2 + s.legend.size.height() / 2), fm,
                 true);
        y += fm.height() + 8;
    }
}

// ---- Reading ----

std::unique_ptr<Diagram> readDiagram(const QString &source, QString *error) {
    QString text = source;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    const QStringList raw = text.split(QChar('\n'));
    QList<SourceLine> lines;
    QString frontTitle;
    qsizetype i = 0;
    while (i < raw.size() && raw.at(i).trimmed().isEmpty())
        ++i;
    // Front matter: ---, title: and other settings, ---.
    if (i < raw.size() && raw.at(i).trimmed() == QStringLiteral("---")) {
        for (++i; i < raw.size() && raw.at(i).trimmed() != QStringLiteral("---"); ++i) {
            const QString l = raw.at(i).trimmed();
            if (l.startsWith(QStringLiteral("title:")))
                frontTitle = labelText(l.mid(6));
        }
        ++i;
    }
    for (; i < raw.size(); ++i) {
        const QString l = raw.at(i).trimmed();
        if (l.isEmpty() || l.startsWith(QStringLiteral("%%")))
            continue;
        lines.append(SourceLine{l, static_cast<int>(i + 1)});
    }
    if (lines.isEmpty()) {
        *error = QStringLiteral("the diagram is empty");
        return nullptr;
    }
    const SourceLine header = lines.takeFirst();
    static const QRegularExpression word(QStringLiteral("^([A-Za-z0-9_-]+)"));
    const QString kind = word.match(header.text).captured(1);
    std::unique_ptr<Diagram> diagram;
    if (kind == QStringLiteral("graph") || kind == QStringLiteral("flowchart") ||
        kind == QStringLiteral("flowchart-elk")) {
        diagram = std::make_unique<Flowchart>();
    } else if (kind == QStringLiteral("sequenceDiagram")) {
        diagram = std::make_unique<SequenceDiagram>();
    } else if (kind == QStringLiteral("pie")) {
        diagram = std::make_unique<PieChart>();
    } else if (kind == QStringLiteral("classDiagram") || kind == QStringLiteral("classDiagram-v2")) {
        diagram = std::make_unique<ClassDiagram>();
    } else if (kind == QStringLiteral("stateDiagram") || kind == QStringLiteral("stateDiagram-v2")) {
        diagram = std::make_unique<StateDiagram>();
    } else if (kind == QStringLiteral("erDiagram")) {
        diagram = std::make_unique<ErDiagram>();
    } else if (kind == QStringLiteral("gantt")) {
        diagram = std::make_unique<GanttChart>();
    } else {
        static const QStringList known{
            QStringLiteral("journey"),      QStringLiteral("gitGraph"),          QStringLiteral("mindmap"),
            QStringLiteral("timeline"),     QStringLiteral("quadrantChart"),     QStringLiteral("requirementDiagram"),
            QStringLiteral("C4Context"),    QStringLiteral("C4Container"),       QStringLiteral("C4Component"),
            QStringLiteral("C4Dynamic"),    QStringLiteral("C4Deployment"),      QStringLiteral("sankey-beta"),
            QStringLiteral("xychart-beta"), QStringLiteral("block-beta"),        QStringLiteral("packet-beta"),
            QStringLiteral("kanban"),       QStringLiteral("architecture-beta"), QStringLiteral("radar-beta"),
        };
        *error =
            known.contains(kind)
                ? QStringLiteral("%1 diagrams are not drawn yet (flowcharts, sequence, class, state and ER "
                                 "diagrams, Gantt and pie charts are)")
                      .arg(kind)
                : lineError(header.number, QStringLiteral("not a Mermaid diagram: \"%1\"").arg(header.text.left(40)));
        return nullptr;
    }
    if (!diagram->parse(header, lines, error))
        return nullptr;
    if (diagram->title.isEmpty())
        diagram->title = frontTitle;
    return diagram;
}

// ---- Graphviz: the DOT language ----

// The tokens of DOT: identifiers, numbers, quoted strings and HTML strings are all IDs.
struct DotToken {
    enum Kind { Id, Punct, End } kind = End;
    QString text;
    bool quoted = false; // a quoted or HTML string: not a keyword
    int line = 0;
};

class DotLexer {
public:
    explicit DotLexer(const QString &source) : s(source) {}
    bool next(DotToken *token, QString *error);

private:
    const QString &s;
    qsizetype p = 0;
    int line = 1;
};

bool DotLexer::next(DotToken *token, QString *error) {
    // Spaces and comments: // and /* */, and lines that start with # (the output of the C preprocessor).
    for (;;) {
        while (p < s.size() && s.at(p).isSpace()) {
            if (s.at(p) == QChar('\n'))
                ++line;
            ++p;
        }
        const bool lineComment = p + 1 < s.size() && s.at(p) == QChar('/') && s.at(p + 1) == QChar('/');
        const bool preprocessor = p < s.size() && s.at(p) == QChar('#') && (p == 0 || s.at(p - 1) == QChar('\n'));
        if (p + 1 < s.size() && s.at(p) == QChar('/') && s.at(p + 1) == QChar('*')) {
            const qsizetype end = s.indexOf(QStringLiteral("*/"), p + 2);
            for (qsizetype i = p; i < (end < 0 ? s.size() : end); ++i)
                line += s.at(i) == QChar('\n') ? 1 : 0;
            p = end < 0 ? s.size() : end + 2;
        } else if (lineComment || preprocessor) {
            while (p < s.size() && s.at(p) != QChar('\n'))
                ++p;
        } else {
            break;
        }
    }
    token->line = line;
    token->quoted = false;
    if (p >= s.size()) {
        token->kind = DotToken::End;
        token->text.clear();
        return true;
    }
    const QChar c = s.at(p);
    if (c == QChar('-') && p + 1 < s.size() && (s.at(p + 1) == QChar('>') || s.at(p + 1) == QChar('-'))) {
        token->kind = DotToken::Punct;
        token->text = s.mid(p, 2);
        p += 2;
        return true;
    }
    if (QStringLiteral("{}[]=;,:").contains(c)) {
        token->kind = DotToken::Punct;
        token->text = c;
        ++p;
        return true;
    }
    token->kind = DotToken::Id;
    if (c == QChar('"')) {
        // A quoted string; "a" + "b" joins two.
        QString text;
        for (;;) {
            ++p;
            while (p < s.size() && s.at(p) != QChar('"')) {
                if (s.at(p) == QChar('\\') && p + 1 < s.size() && s.at(p + 1) == QChar('"')) {
                    text += QChar('"');
                    p += 2;
                    continue;
                }
                if (s.at(p) == QChar('\\') && p + 1 < s.size() && s.at(p + 1) == QChar('\n')) {
                    p += 2; // a line continued
                    ++line;
                    continue;
                }
                if (s.at(p) == QChar('\n'))
                    ++line;
                text += s.at(p);
                ++p;
            }
            if (p >= s.size()) {
                *error = lineError(token->line, QStringLiteral("a string without its closing quote"));
                return false;
            }
            ++p;
            qsizetype q = p;
            while (q < s.size() && s.at(q).isSpace())
                ++q;
            if (q < s.size() && s.at(q) == QChar('+')) {
                ++q;
                while (q < s.size() && s.at(q).isSpace())
                    ++q;
                if (q < s.size() && s.at(q) == QChar('"')) {
                    p = q;
                    continue;
                }
            }
            break;
        }
        token->text = text;
        token->quoted = true;
        return true;
    }
    if (c == QChar('<')) {
        // An HTML string: <...> with the angle brackets inside it balanced.
        int depth = 0;
        const qsizetype start = p;
        for (; p < s.size(); ++p) {
            if (s.at(p) == QChar('<'))
                ++depth;
            else if (s.at(p) == QChar('>') && --depth == 0)
                break;
            else if (s.at(p) == QChar('\n'))
                ++line;
        }
        if (p >= s.size()) {
            *error = lineError(token->line, QStringLiteral("an HTML label without its closing >"));
            return false;
        }
        ++p;
        // Marked as HTML, which a label reads differently.
        token->text = QChar(0x1) + s.mid(start + 1, p - start - 2);
        token->quoted = true;
        return true;
    }
    const qsizetype start = p;
    if (c.isDigit() || c == QChar('.') || c == QChar('-')) {
        ++p;
        while (p < s.size() && (s.at(p).isDigit() || s.at(p) == QChar('.')))
            ++p;
    } else if (c.isLetter() || c == QChar('_') || c.unicode() >= 0x80) {
        while (p < s.size() && (s.at(p).isLetterOrNumber() || s.at(p) == QChar('_') || s.at(p).unicode() >= 0x80))
            ++p;
    } else {
        *error = lineError(line, QStringLiteral("unexpected \"%1\"").arg(c));
        return false;
    }
    token->text = s.mid(start, p - start);
    return true;
}

// A colour of Graphviz: a name of X11's (with gray0 to gray100 and the shades 1 to 4 of a name), #RRGGBB, #RRGGBBAA,
// or hue, saturation and value from 0 to 1; of a list ("red:blue"), the first.
QColor dotColor(QString value) {
    value = value.trimmed();
    if (value.contains(QChar(':')))
        value = value.section(QChar(':'), 0, 0);
    if (value.contains(QChar(';')))
        value = value.section(QChar(';'), 0, 0);
    value = value.trimmed();
    if (value.isEmpty() || value.startsWith(QChar('/')))
        return QColor();
    const QString lower = value.toLower();
    if (lower == QStringLiteral("transparent") || lower == QStringLiteral("none") || lower == QStringLiteral("invis"))
        return QColor(0, 0, 0, 0);
    if (value.startsWith(QChar('#'))) {
        if (value.size() == 9) {
            QColor color(value.left(7));
            bool ok = false;
            const int alpha = value.mid(7, 2).toInt(&ok, 16);
            if (ok)
                color.setAlpha(alpha);
            return color;
        }
        return QColor(value);
    }
    static const QRegularExpression hsv(QStringLiteral("^([0-9.]+)[ ,]+([0-9.]+)[ ,]+([0-9.]+)(?:[ ,]+([0-9.]+))?$"));
    const QRegularExpressionMatch m = hsv.match(value);
    if (m.hasMatch()) {
        const auto part = [&m](int i, int scale) {
            return static_cast<int>(std::lround(std::clamp(m.captured(i).toDouble(), 0.0, 1.0) * scale));
        };
        // A hue of 1 is the same as 0: QColor's hues go from 0 to 359.
        QColor color = QColor::fromHsv(part(1, 360) % 360, part(2, 255), part(3, 255));
        if (!m.captured(4).isEmpty())
            color.setAlpha(part(4, 255));
        return color;
    }
    static const QRegularExpression gray(QStringLiteral("^gr[ae]y(\\d{1,3})$"));
    const QRegularExpressionMatch g = gray.match(lower);
    if (g.hasMatch()) {
        const int level = std::clamp(qRound(g.captured(1).toDouble() * 2.55), 0, 255);
        return QColor(level, level, level);
    }
    QColor color(lower);
    if (color.isValid())
        return color;
    // X11's shades of a colour: red1 is red, red4 the darkest.
    static const QRegularExpression shade(QStringLiteral("^([a-z]+)([1-4])$"));
    const QRegularExpressionMatch sm = shade.match(lower);
    if (sm.hasMatch()) {
        color = QColor(sm.captured(1));
        if (color.isValid()) {
            static const int factors[] = {100, 93, 80, 55};
            const int f = factors[sm.captured(2).toInt() - 1];
            return QColor(color.red() * f / 100, color.green() * f / 100, color.blue() * f / 100);
        }
    }
    return QColor();
}

// A field of a record's label: text, or fields side by side (or one over another).
struct DotField {
    QString text;
    QList<DotField> fields;
    QSizeF size;
};

using DotAttributes = QHash<QString, QString>;

struct DotNode {
    QString id;
    DotAttributes attributes;
    QString shape;
    QString label;
    DotField record;
    qreal fontScale = 1;
};

struct DotEdge {
    qsizetype from = 0;
    qsizetype to = 0;
    DotAttributes attributes;
};

struct DotScope {
    DotAttributes node;
    DotAttributes edge;
    qsizetype cluster = -1;
};

class DotGraph final : public Diagram {
public:
    bool read(const QString &source, QString *error);
    bool parse(const SourceLine &, const QList<SourceLine> &, QString *) override { return false; }
    QRectF layout(const QFontMetricsF &fm) override;
    void paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const override;

private:
    bool expect(const QString &punct, QString *error);
    bool advance(QString *error) { return m_lexer->next(&m_token, error); }
    bool isPunct(const QString &text) const { return m_token.kind == DotToken::Punct && m_token.text == text; }
    bool isKeyword(const char *word) const {
        return m_token.kind == DotToken::Id && !m_token.quoted && m_token.text.toLower() == QString::fromLatin1(word);
    }
    bool statements(DotScope scope, QString *error);
    bool attributeList(DotAttributes *into, QString *error);
    // Reads a node, or a subgraph, as the end of an edge: the nodes in *ends.
    bool endpoint(DotScope &scope, QList<qsizetype> *ends, QString *error);
    bool subgraph(DotScope &scope, QList<qsizetype> *ends, QString *error);
    // Reads the rest of an edge statement, a -> b -> c [...], after its first end, `first`.
    bool edges(DotScope &scope, const QList<qsizetype> &first, QString *error);
    qsizetype node(const QString &id, const DotScope &scope);
    QString labelOf(const DotNode &n) const;
    QColor color(const DotAttributes &a, const char *key, const QtPrivate::MermaidTheme &theme, bool line) const;
    void measureField(DotField &field, const QFontMetricsF &fm, bool across) const;
    void paintField(QPainter &p, const DotField &field, const QRectF &rect, bool across, const QFontMetricsF &fm,
                    const QPen &line, bool top) const;

    std::unique_ptr<DotLexer> m_lexer;
    DotToken m_token;
    bool m_directed = true;
    bool m_strict = false;
    QString m_name;
    DotAttributes m_graphAttributes;
    QList<DotNode> m_nodes;
    QHash<QString, qsizetype> m_index;
    QList<DotEdge> m_edges;
    QList<DotAttributes> m_clusterAttributes;
    QList<qsizetype> m_nodeCluster;
    QList<qsizetype> m_subgraphNodes; // the nodes read in the subgraph being read, and the ones around it
    bool m_dark = false;
    int m_depth = 0; // subgraphs in subgraphs
    QRectF m_box;
    Flowchart m_graph;
};

bool DotGraph::expect(const QString &punct, QString *error) {
    if (!isPunct(punct)) {
        *error = lineError(m_token.line,
                           QStringLiteral("expected %1, found \"%2\"")
                               .arg(punct, m_token.kind == DotToken::End ? QStringLiteral("the end") : m_token.text));
        return false;
    }
    return advance(error);
}

bool DotGraph::read(const QString &source, QString *error) {
    m_lexer = std::make_unique<DotLexer>(source);
    if (!advance(error))
        return false;
    if (isKeyword("strict")) {
        m_strict = true;
        if (!advance(error))
            return false;
    }
    if (isKeyword("digraph")) {
        m_directed = true;
    } else if (isKeyword("graph")) {
        m_directed = false;
    } else {
        *error = lineError(m_token.line, QStringLiteral("a graph starts with graph or digraph"));
        return false;
    }
    if (!advance(error))
        return false;
    if (m_token.kind == DotToken::Id) {
        m_name = m_token.text;
        if (!advance(error))
            return false;
    }
    if (!expect(QStringLiteral("{"), error))
        return false;
    if (!statements(DotScope(), error))
        return false;
    if (!expect(QStringLiteral("}"), error))
        return false;
    if (m_token.kind != DotToken::End) {
        *error = lineError(m_token.line, QStringLiteral("more after the end of the graph"));
        return false;
    }
    if (m_nodes.isEmpty()) {
        *error = QStringLiteral("the graph has no nodes");
        return false;
    }
    title = labelText(m_graphAttributes.value(QStringLiteral("label")));
    return true;
}

qsizetype DotGraph::node(const QString &id, const DotScope &scope) {
    qsizetype index = m_index.value(id, -1);
    if (index < 0) {
        DotNode n;
        n.id = id;
        n.attributes = scope.node;
        m_nodes.append(n);
        m_nodeCluster.append(scope.cluster);
        index = m_nodes.size() - 1;
        m_index.insert(id, index);
    } else if (scope.cluster >= 0 && m_nodeCluster.at(index) != scope.cluster) {
        // A node named in a cluster inside the one it is in moves into it.
        bool inside = m_nodeCluster.at(index) < 0;
        for (qsizetype c = m_graph.m_clusters.at(scope.cluster).parent; c >= 0 && !inside;
             c = m_graph.m_clusters.at(c).parent)
            inside = c == m_nodeCluster.at(index);
        if (inside)
            m_nodeCluster[index] = scope.cluster;
    }
    m_subgraphNodes.append(index);
    return index;
}

bool DotGraph::attributeList(DotAttributes *into, QString *error) {
    while (isPunct(QStringLiteral("["))) {
        if (!advance(error))
            return false;
        while (!isPunct(QStringLiteral("]"))) {
            if (m_token.kind != DotToken::Id) {
                *error =
                    lineError(m_token.line, QStringLiteral("expected an attribute, found \"%1\"").arg(m_token.text));
                return false;
            }
            const QString key = m_token.text;
            if (!advance(error))
                return false;
            QString value = QStringLiteral("true");
            if (isPunct(QStringLiteral("="))) {
                if (!advance(error))
                    return false;
                if (m_token.kind != DotToken::Id) {
                    *error = lineError(m_token.line, QStringLiteral("the attribute %1 has no value").arg(key));
                    return false;
                }
                value = m_token.text;
                if (!advance(error))
                    return false;
            }
            into->insert(key, value);
            if (isPunct(QStringLiteral(",")) || isPunct(QStringLiteral(";"))) {
                if (!advance(error))
                    return false;
            }
        }
        if (!advance(error))
            return false;
    }
    return true;
}

bool DotGraph::subgraph(DotScope &scope, QList<qsizetype> *ends, QString *error) {
    QString name;
    if (isKeyword("subgraph")) {
        if (!advance(error))
            return false;
        if (m_token.kind == DotToken::Id) {
            name = m_token.text;
            if (!advance(error))
                return false;
        }
    }
    if (m_depth >= 60) {
        *error = lineError(m_token.line, QStringLiteral("the subgraphs are nested too deeply"));
        return false;
    }
    DotScope inner = scope;
    // A subgraph whose name starts with "cluster" is drawn as a box around its nodes.
    if (name.startsWith(QStringLiteral("cluster"))) {
        FlowCluster cluster;
        cluster.id = name;
        cluster.parent = scope.cluster;
        cluster.depth = cluster.parent < 0 ? 0 : m_graph.m_clusters.at(cluster.parent).depth + 1;
        m_graph.m_clusters.append(cluster);
        m_clusterAttributes.append(DotAttributes());
        inner.cluster = m_graph.m_clusters.size() - 1;
    }
    const qsizetype mark = m_subgraphNodes.size();
    ++m_depth;
    const bool ok =
        expect(QStringLiteral("{"), error) && statements(inner, error) && expect(QStringLiteral("}"), error);
    --m_depth;
    if (!ok)
        return false;
    for (qsizetype i = mark; i < m_subgraphNodes.size(); ++i) {
        if (!ends->contains(m_subgraphNodes.at(i)))
            ends->append(m_subgraphNodes.at(i));
    }
    return true;
}

bool DotGraph::endpoint(DotScope &scope, QList<qsizetype> *ends, QString *error) {
    if (isKeyword("subgraph") || isPunct(QStringLiteral("{")))
        return subgraph(scope, ends, error);
    if (m_token.kind != DotToken::Id) {
        *error = lineError(m_token.line, QStringLiteral("expected a node, found \"%1\"").arg(m_token.text));
        return false;
    }
    if (m_nodes.size() >= MaxNodes) {
        *error = QStringLiteral("the graph is too large");
        return false;
    }
    ends->append(node(m_token.text, scope));
    if (!advance(error))
        return false;
    // A port, node:port or node:port:compass, is not kept: edges meet the node itself.
    while (isPunct(QStringLiteral(":"))) {
        if (!advance(error))
            return false;
        if (m_token.kind == DotToken::Id && !advance(error))
            return false;
    }
    return true;
}

bool DotGraph::statements(DotScope scope, QString *error) {
    while (!isPunct(QStringLiteral("}")) && m_token.kind != DotToken::End) {
        if (isPunct(QStringLiteral(";"))) {
            if (!advance(error))
                return false;
            continue;
        }
        // Defaults: graph [...], node [...], edge [...].
        if ((isKeyword("graph") || isKeyword("node") || isKeyword("edge"))) {
            const QString kind = m_token.text.toLower();
            if (!advance(error))
                return false;
            DotAttributes attributes;
            if (!attributeList(&attributes, error))
                return false;
            DotAttributes &target = kind == QStringLiteral("node")   ? scope.node
                                    : kind == QStringLiteral("edge") ? scope.edge
                                    : scope.cluster >= 0             ? m_clusterAttributes[scope.cluster]
                                                                     : m_graphAttributes;
            for (auto it = attributes.cbegin(); it != attributes.cend(); ++it)
                target.insert(it.key(), it.value());
            continue;
        }
        if (isKeyword("subgraph") || isPunct(QStringLiteral("{"))) {
            QList<qsizetype> ends;
            if (!subgraph(scope, &ends, error))
                return false;
            if ((isPunct(QStringLiteral("->")) || isPunct(QStringLiteral("--"))) && !edges(scope, ends, error))
                return false;
            continue;
        }
        // An attribute of the graph or the subgraph: name = value.
        if (m_token.kind == DotToken::Id) {
            const QString key = m_token.text;
            const DotToken saved = m_token;
            QList<qsizetype> ends;
            // Peek: an ID followed by = is an attribute.
            if (!advance(error))
                return false;
            if (isPunct(QStringLiteral("="))) {
                if (!advance(error))
                    return false;
                if (m_token.kind != DotToken::Id) {
                    *error = lineError(m_token.line, QStringLiteral("the attribute %1 has no value").arg(key));
                    return false;
                }
                (scope.cluster >= 0 ? m_clusterAttributes[scope.cluster] : m_graphAttributes).insert(key, m_token.text);
                if (!advance(error))
                    return false;
                continue;
            }
            // Not an attribute: a node, or the start of an edge. The token after it is already read.
            if (m_nodes.size() >= MaxNodes) {
                *error = QStringLiteral("the graph is too large");
                return false;
            }
            ends.append(node(saved.text, scope));
            while (isPunct(QStringLiteral(":"))) {
                if (!advance(error))
                    return false;
                if (m_token.kind == DotToken::Id && !advance(error))
                    return false;
            }
            if (!isPunct(QStringLiteral("->")) && !isPunct(QStringLiteral("--"))) {
                DotAttributes attributes;
                if (!attributeList(&attributes, error))
                    return false;
                DotNode &n = m_nodes[ends.constFirst()];
                for (auto it = attributes.cbegin(); it != attributes.cend(); ++it)
                    n.attributes.insert(it.key(), it.value());
                continue;
            }
            if (!edges(scope, ends, error))
                return false;
            continue;
        }
        *error = lineError(m_token.line, QStringLiteral("unexpected \"%1\"").arg(m_token.text));
        return false;
    }
    return true;
}

bool DotGraph::edges(DotScope &scope, const QList<qsizetype> &first, QString *error) {
    QList<QList<qsizetype>> chain{first};
    while (isPunct(QStringLiteral("->")) || isPunct(QStringLiteral("--"))) {
        if (isPunct(QStringLiteral("->")) != m_directed) {
            *error = lineError(m_token.line, m_directed ? QStringLiteral("-- in a digraph: its edges are ->")
                                                        : QStringLiteral("-> in a graph: its edges are --"));
            return false;
        }
        if (!advance(error))
            return false;
        QList<qsizetype> next;
        if (!endpoint(scope, &next, error))
            return false;
        chain.append(next);
    }
    DotAttributes attributes = scope.edge;
    DotAttributes given;
    if (!attributeList(&given, error))
        return false;
    for (auto it = given.cbegin(); it != given.cend(); ++it)
        attributes.insert(it.key(), it.value());
    for (qsizetype i = 0; i + 1 < chain.size(); ++i) {
        for (const qsizetype a : chain.at(i)) {
            for (const qsizetype b : chain.at(i + 1)) {
                // A strict graph has one edge between two nodes.
                const bool duplicate =
                    m_strict && std::any_of(m_edges.cbegin(), m_edges.cend(), [&](const DotEdge &e) {
                        return (e.from == a && e.to == b) || (!m_directed && e.from == b && e.to == a);
                    });
                if (duplicate)
                    continue;
                if (m_edges.size() >= MaxNodes * 4) {
                    *error = QStringLiteral("the graph is too large");
                    return false;
                }
                m_edges.append(DotEdge{a, b, attributes});
            }
        }
    }
    return true;
}

// The text of a label: \n, \l and \r break lines, \N is the node's name and \G the graph's; an HTML label's text,
// a line for each row of a table.
QString dotLabel(QString label, const QString &node, const QString &graph) {
    if (label.startsWith(QChar(0x1))) {
        label = label.mid(1);
        static const QRegularExpression row(QStringLiteral("</tr\\s*>"), QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression cell(QStringLiteral("</td\\s*>"), QRegularExpression::CaseInsensitiveOption);
        label.replace(row, QStringLiteral("<br/>"));
        label.replace(cell, QStringLiteral(" "));
        label = labelText(label);
        QStringList lines = label.split(QChar('\n'));
        for (QString &line : lines)
            line = line.simplified();
        lines.removeAll(QString());
        return lines.join(QChar('\n'));
    }
    QString out;
    for (qsizetype i = 0; i < label.size(); ++i) {
        const QChar c = label.at(i);
        if (c != QChar('\\') || i + 1 >= label.size()) {
            out += c;
            continue;
        }
        const QChar e = label.at(++i);
        if (e == QChar('n') || e == QChar('l') || e == QChar('r')) {
            out += QChar('\n');
        } else if (e == QChar('N')) {
            out += node;
        } else if (e == QChar('G')) {
            out += graph;
        } else if (e == QChar('E') || e == QChar('T') || e == QChar('H')) {
            // the edge's names: not shown
        } else {
            out += e;
        }
    }
    while (out.endsWith(QChar('\n')))
        out.chop(1);
    return out;
}

// The fields of a record's label: "a | {b | c} | <port> d".
DotField recordFields(const QString &label, qsizetype &pos, int depth) {
    DotField group;
    DotField field;
    QString text;
    const auto finish = [&] {
        static const QRegularExpression port(QStringLiteral("<[^>]*>"));
        if (field.fields.isEmpty())
            field.text = QString(text).remove(port).trimmed();
        group.fields.append(field);
        field = DotField();
        text.clear();
    };
    while (pos < label.size()) {
        const QChar c = label.at(pos);
        if (c == QChar('\\') && pos + 1 < label.size()) {
            const QChar e = label.at(pos + 1);
            text += e == QChar('n') || e == QChar('l') || e == QChar('r') ? QChar('\n') : e;
            pos += 2;
            continue;
        }
        ++pos;
        if (c == QChar('{') && depth < 20) {
            field = recordFields(label, pos, depth + 1);
        } else if (c == QChar('}')) {
            break;
        } else if (c == QChar('|')) {
            finish();
        } else {
            text += c;
        }
    }
    finish();
    return group;
}

QColor DotGraph::color(const DotAttributes &a, const char *key, const QtPrivate::MermaidTheme &theme, bool line) const {
    const QString value = a.value(QString::fromLatin1(key));
    if (value.isEmpty())
        return QColor();
    QColor c = dotColor(value);
    // Graphviz draws in black: on a dark page black lines and text are the theme's.
    if (m_dark && c.isValid() && c.alpha() > 0 && c.lightness() < 40)
        c = line ? theme.line : theme.text;
    return c;
}

void DotGraph::measureField(DotField &field, const QFontMetricsF &fm, bool across) const {
    if (field.fields.isEmpty()) {
        const TextBlock block = measureText(field.text, fm, 0);
        field.size =
            QSizeF(std::max(block.size.width(), fm.height()) + 16, std::max(block.size.height(), fm.height()) + 8);
        return;
    }
    qreal w = 0;
    qreal h = 0;
    for (DotField &child : field.fields) {
        measureField(child, fm, !across);
        if (across) {
            w += child.size.width();
            h = std::max(h, child.size.height());
        } else {
            w = std::max(w, child.size.width());
            h += child.size.height();
        }
    }
    field.size = QSizeF(w, h);
}

void DotGraph::paintField(QPainter &p, const DotField &field, const QRectF &rect, bool across, const QFontMetricsF &fm,
                          const QPen &line, bool top) const {
    if (field.fields.isEmpty()) {
        drawText(p, measureText(field.text, fm, 0), rect.center(), fm);
        return;
    }
    // The room is shared in proportion to the sizes the fields need.
    const qreal need = across ? field.size.width() : field.size.height();
    const qreal have = across ? rect.width() : rect.height();
    qreal at = across ? rect.left() : rect.top();
    for (qsizetype i = 0; i < field.fields.size(); ++i) {
        const DotField &child = field.fields.at(i);
        const qreal share = need > 0 ? (across ? child.size.width() : child.size.height()) / need * have : 0;
        const QRectF part =
            across ? QRectF(at, rect.top(), share, rect.height()) : QRectF(rect.left(), at, rect.width(), share);
        if (i > 0) {
            const QPen text = p.pen();
            p.setPen(line);
            if (across)
                p.drawLine(QPointF(at, rect.top()), QPointF(at, rect.bottom()));
            else
                p.drawLine(QPointF(rect.left(), at), QPointF(rect.right(), at));
            p.setPen(text);
        }
        paintField(p, child, part, !across, fm, line, false);
        at += share;
    }
    (void)top;
}

// Graphviz's arrowheads, as near as the markers of the flowcharts come.
Head dotHead(const QString &name) {
    const QString n = name.toLower();
    if (n == QStringLiteral("none"))
        return Head::None;
    if (n.endsWith(QStringLiteral("odiamond")) || n.endsWith(QStringLiteral("ediamond")))
        return Head::DiamondOpen;
    if (n.endsWith(QStringLiteral("diamond")))
        return Head::Diamond;
    if (n.endsWith(QStringLiteral("odot")) || n == QStringLiteral("dot") || n.endsWith(QStringLiteral("dot")))
        return Head::Circle;
    if (n.endsWith(QStringLiteral("empty")) || n.endsWith(QStringLiteral("onormal")))
        return Head::Triangle;
    if (n.endsWith(QStringLiteral("crow")))
        return Head::ErMany;
    if (n.endsWith(QStringLiteral("tee")) || n.endsWith(QStringLiteral("box")))
        return Head::ErOne;
    if (n.endsWith(QStringLiteral("vee")) || n == QStringLiteral("open") || n == QStringLiteral("halfopen"))
        return Head::Open;
    return Head::Arrow;
}

qreal dotNumber(const DotAttributes &a, const QString &key, qreal fallback) {
    bool ok = false;
    const qreal value = a.value(key).toDouble(&ok);
    return ok && std::isfinite(value) ? value : fallback;
}

QRectF DotGraph::layout(const QFontMetricsF &fm) {
    const QString rankdir = m_graphAttributes.value(QStringLiteral("rankdir")).toUpper();
    m_graph.m_direction = rankdir == QStringLiteral("LR")   ? Direction::LeftRight
                          : rankdir == QStringLiteral("RL") ? Direction::RightLeft
                          : rankdir == QStringLiteral("BT") ? Direction::BottomUp
                                                            : Direction::TopDown;
    const bool across = m_graph.m_direction == Direction::TopDown || m_graph.m_direction == Direction::BottomUp;
    // Graphviz measures in points of a 14 point font; here an em of the font is 14 of them.
    const qreal pt = (font.pixelSize() > 0 ? font.pixelSize() : font.pointSizeF() * 96.0 / 72.0) / 14.0;
    m_graph.m_nodes.clear();
    m_graph.m_index.clear();
    m_graph.m_edges.clear();
    for (qsizetype i = 0; i < m_nodes.size(); ++i) {
        DotNode &n = m_nodes[i];
        const DotAttributes &a = n.attributes;
        n.shape = a.value(QStringLiteral("shape"), QStringLiteral("ellipse")).toLower();
        n.fontScale = std::clamp(dotNumber(a, QStringLiteral("fontsize"), 14) / 14, 0.3, 4.0);
        QFont nodeFont = font;
        nodeFont.setPointSizeF(font.pointSizeF() > 0 ? font.pointSizeF() * n.fontScale : 12 * n.fontScale);
        const QFontMetricsF nfm(nodeFont);
        const QString raw =
            a.contains(QStringLiteral("label")) ? a.value(QStringLiteral("label")) : QStringLiteral("\\N");
        const bool record = n.shape == QStringLiteral("record") || n.shape == QStringLiteral("mrecord");
        QSizeF size;
        if (record && !raw.startsWith(QChar(0x1))) {
            qsizetype pos = 0;
            QString text = raw;
            text.replace(QStringLiteral("\\N"), n.id);
            n.record = recordFields(text, pos, 0);
            measureField(n.record, nfm, across);
            size = n.record.size;
        } else {
            n.label = dotLabel(raw, n.id, m_name);
            const TextBlock block = measureText(n.label, nfm, 0);
            const qreal tw = block.size.width();
            const qreal th = std::max(block.size.height(), n.label.isEmpty() ? 0 : nfm.height());
            const qreal mx = 8 * pt;
            const qreal my = 4 * pt;
            if (n.shape == QStringLiteral("ellipse") || n.shape == QStringLiteral("oval") ||
                n.shape == QStringLiteral("egg") || n.shape == QStringLiteral("circle") ||
                n.shape == QStringLiteral("doublecircle") || n.shape == QStringLiteral("mcircle") ||
                n.shape == QStringLiteral("star")) {
                size = QSizeF((tw + 2 * mx) * 1.42, (th + 2 * my) * 1.42);
            } else if (n.shape == QStringLiteral("diamond") || n.shape == QStringLiteral("mdiamond") ||
                       n.shape == QStringLiteral("triangle") || n.shape == QStringLiteral("invtriangle")) {
                size = QSizeF((tw + 2 * mx) * 2, (th + 2 * my) * 2);
            } else {
                size = QSizeF(tw + 2 * mx, th + 2 * my);
            }
        }
        // At least Graphviz's 0.75 by 0.5 inches, or the width and height given; exactly them if fixedsize.
        const bool plain = n.shape == QStringLiteral("plain");
        const bool point = n.shape == QStringLiteral("point");
        // In inches; at most 100 of them.
        const qreal minW = std::clamp(dotNumber(a, QStringLiteral("width"),
                                                point   ? 0.08
                                                : plain ? 0
                                                        : 0.75),
                                      0.0, 100.0) *
                           72 * pt;
        const qreal minH = std::clamp(dotNumber(a, QStringLiteral("height"),
                                                point   ? 0.08
                                                : plain ? 0
                                                        : 0.5),
                                      0.0, 100.0) *
                           72 * pt;
        const QString fixed = a.value(QStringLiteral("fixedsize")).toLower();
        if (point || fixed == QStringLiteral("true") || fixed == QStringLiteral("shape"))
            size = QSizeF(minW, minH);
        else
            size = QSizeF(std::max(size.width(), minW), std::max(size.height(), minH));
        if (n.shape == QStringLiteral("circle") || n.shape == QStringLiteral("doublecircle") ||
            n.shape == QStringLiteral("mcircle") || n.shape == QStringLiteral("point") ||
            n.shape == QStringLiteral("square") || n.shape == QStringLiteral("msquare") ||
            n.shape == QStringLiteral("star") || a.value(QStringLiteral("regular")) == QStringLiteral("true")) {
            const qreal d = std::max(size.width(), size.height());
            size = QSizeF(d, d);
        }
        if (n.shape == QStringLiteral("doublecircle"))
            size += QSizeF(8 * pt, 8 * pt);
        FlowNode fn;
        fn.id = n.id;
        fn.fixedSize = true;
        fn.size = size;
        fn.cluster = m_nodeCluster.at(i);
        if (n.shape == QStringLiteral("ellipse") || n.shape == QStringLiteral("oval") ||
            n.shape == QStringLiteral("egg") || n.shape == QStringLiteral("circle") ||
            n.shape == QStringLiteral("doublecircle") || n.shape == QStringLiteral("point") ||
            n.shape == QStringLiteral("mcircle") || n.shape == QStringLiteral("star"))
            fn.shape = Shape::Circle;
        else if (n.shape == QStringLiteral("diamond") || n.shape == QStringLiteral("mdiamond"))
            fn.shape = Shape::Diamond;
        else if (n.shape == QStringLiteral("hexagon") || n.shape.endsWith(QStringLiteral("octagon")))
            fn.shape = Shape::Hexagon;
        else if (n.shape == QStringLiteral("parallelogram"))
            fn.shape = Shape::Parallelogram;
        else if (n.shape == QStringLiteral("trapezium"))
            fn.shape = Shape::Trapezoid;
        else if (n.shape == QStringLiteral("invtrapezium"))
            fn.shape = Shape::TrapezoidAlt;
        m_graph.m_nodes.append(fn);
        m_graph.m_index.insert(n.id, i);
    }
    for (qsizetype c = 0; c < m_graph.m_clusters.size(); ++c)
        m_graph.m_clusters[c].title =
            dotLabel(m_clusterAttributes.at(c).value(QStringLiteral("label")), QString(), m_name);
    for (const DotEdge &e : std::as_const(m_edges)) {
        const DotAttributes &a = e.attributes;
        FlowEdge fe;
        fe.from = e.from;
        fe.to = e.to;
        fe.text = dotLabel(a.value(QStringLiteral("label")), QString(), m_name);
        const QString style = a.value(QStringLiteral("style")).toLower();
        fe.hidden = style.contains(QStringLiteral("invis"));
        fe.minlen = std::clamp(static_cast<int>(dotNumber(a, QStringLiteral("minlen"), 1)), 0, 10);
        // Which ends have arrowheads: dir=forward (a digraph's), back, both or none (a graph's).
        const QString dir =
            a.value(QStringLiteral("dir"), m_directed ? QStringLiteral("forward") : QStringLiteral("none"));
        const bool forward = dir == QStringLiteral("forward") || dir == QStringLiteral("both");
        const bool back = dir == QStringLiteral("back") || dir == QStringLiteral("both");
        fe.head = forward ? dotHead(a.value(QStringLiteral("arrowhead"), QStringLiteral("normal"))) : Head::None;
        fe.tail = back ? dotHead(a.value(QStringLiteral("arrowtail"), QStringLiteral("normal"))) : Head::None;
        fe.line = style.contains(QStringLiteral("dash")) || style.contains(QStringLiteral("dot")) ? LineKind::Dotted
                  : style.contains(QStringLiteral("bold"))                                        ? LineKind::Thick
                                                                                                  : LineKind::Solid;
        m_graph.m_edges.append(fe);
    }
    m_box = m_graph.layout(fm);
    return m_box;
}

void DotGraph::paint(QPainter &p, const QFontMetricsF &fm, const QtPrivate::MermaidTheme &theme) const {
    // Graphviz's look: black lines and text on white, no fills unless asked for; in the theme's colours on a
    // dark page.
    const_cast<DotGraph *>(this)->m_dark = theme.text.lightness() > 128;
    const QColor background = dotColor(m_graphAttributes.value(QStringLiteral("bgcolor")));
    if (background.isValid() && background.alpha() > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(background);
        p.drawRect(m_box.adjusted(-8, -8, 8, 8));
    }
    const QColor ink = theme.line;
    // Clusters, outermost first.
    QList<qsizetype> order;
    for (qsizetype c = 0; c < m_graph.m_clusters.size(); ++c)
        order.append(c);
    std::stable_sort(order.begin(), order.end(), [this](qsizetype a, qsizetype b) {
        return m_graph.m_clusters.at(a).depth < m_graph.m_clusters.at(b).depth;
    });
    for (const qsizetype c : std::as_const(order)) {
        const FlowCluster &cluster = m_graph.m_clusters.at(c);
        const DotAttributes &a = m_clusterAttributes.at(c);
        const QString style = a.value(QStringLiteral("style")).toLower();
        if (style.contains(QStringLiteral("invis")))
            continue;
        QColor fill;
        if (style.contains(QStringLiteral("filled"))) {
            fill = color(a, "fillcolor", theme, false);
            if (!fill.isValid())
                fill = color(a, "color", theme, false);
            if (!fill.isValid())
                fill = color(a, "bgcolor", theme, false);
            if (!fill.isValid())
                fill = m_dark ? QColor(0x44, 0x44, 0x44) : QColor(0xd3, 0xd3, 0xd3);
        } else {
            fill = color(a, "bgcolor", theme, false);
        }
        QColor stroke = color(a, "pencolor", theme, true);
        if (!stroke.isValid())
            stroke = color(a, "color", theme, true);
        if (!stroke.isValid())
            stroke = ink;
        QPen pen(stroke,
                 std::clamp(dotNumber(a, QStringLiteral("penwidth"), style.contains(QStringLiteral("bold")) ? 2 : 1),
                            0.0, 10.0));
        if (style.contains(QStringLiteral("dashed")))
            pen.setDashPattern({4, 3});
        else if (style.contains(QStringLiteral("dotted")))
            pen.setDashPattern({1, 3});
        p.setPen(pen);
        p.setBrush(fill.isValid() ? QBrush(fill) : QBrush(Qt::NoBrush));
        if (style.contains(QStringLiteral("rounded")))
            p.drawRoundedRect(cluster.rect, 8, 8);
        else
            p.drawRect(cluster.rect);
        QColor text = color(a, "fontcolor", theme, false);
        p.setPen(text.isValid() ? text : theme.text);
        const TextBlock label = measureText(cluster.title, fm, 0);
        const QString just = a.value(QStringLiteral("labeljust")).toLower();
        qreal x = cluster.rect.center().x();
        if (just == QStringLiteral("l"))
            x = cluster.rect.left() + 8 + label.size.width() / 2;
        else if (just == QStringLiteral("r"))
            x = cluster.rect.right() - 8 - label.size.width() / 2;
        drawText(p, label, QPointF(x, cluster.rect.top() + 4 + label.size.height() / 2), fm);
    }
    // Edges.
    for (qsizetype i = 0; i < m_graph.m_edges.size(); ++i) {
        const FlowEdge &edge = m_graph.m_edges.at(i);
        const DotAttributes &a = m_edges.at(i).attributes;
        if (edge.points.size() < 2 || edge.hidden)
            continue;
        QColor stroke = color(a, "color", theme, true);
        if (!stroke.isValid())
            stroke = ink;
        const QString style = a.value(QStringLiteral("style")).toLower();
        const qreal width = std::clamp(
            dotNumber(a, QStringLiteral("penwidth"), style.contains(QStringLiteral("bold")) ? 2.5 : 1.2), 0.1, 10.0);
        const qreal scale = std::clamp(dotNumber(a, QStringLiteral("arrowsize"), 1), 0.2, 4.0);
        const qsizetype count = edge.points.size();
        const QPointF tip = edge.points.at(count - 1);
        const QPointF start = edge.points.at(0);
        const QPointF beforeTip = edge.points.at(count - 2);
        const QPointF afterStart = edge.points.at(1);
        QList<QPointF> points = edge.points;
        points.last() =
            tip - unit(tip - beforeTip) * std::min(markerInset(edge.head, scale), length(tip - beforeTip) / 2);
        points.first() =
            start + unit(afterStart - start) * std::min(markerInset(edge.tail, scale), length(afterStart - start) / 2);
        QPen pen(stroke, width);
        pen.setCapStyle(Qt::FlatCap);
        if (style.contains(QStringLiteral("dashed")))
            pen.setDashPattern({4, 3});
        else if (style.contains(QStringLiteral("dotted")))
            pen.setDashPattern({1, 2});
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(curveThrough(points));
        drawMarker(p, edge.head, tip, beforeTip, scale, stroke);
        drawMarker(p, edge.tail, start, afterStart, scale, stroke);
        if (!edge.label.isEmpty()) {
            const QSizeF s = edge.label.size + QSizeF(6, 2);
            p.setPen(Qt::NoPen);
            p.setBrush(theme.edgeLabelBackground);
            p.drawRect(QRectF(edge.labelCenter - QPointF(s.width() / 2, s.height() / 2), s));
            const QColor text = color(a, "fontcolor", theme, false);
            p.setPen(text.isValid() ? text : theme.text);
            drawText(p, edge.label, edge.labelCenter, fm);
        }
    }
    // Nodes.
    for (qsizetype i = 0; i < m_nodes.size(); ++i) {
        const DotNode &n = m_nodes.at(i);
        const DotAttributes &a = n.attributes;
        const QString style = a.value(QStringLiteral("style")).toLower();
        if (style.contains(QStringLiteral("invis")))
            continue;
        const QRectF r = m_graph.m_nodes.at(i).rect();
        QColor stroke = color(a, "color", theme, true);
        if (!stroke.isValid())
            stroke = ink;
        QColor fill;
        if (style.contains(QStringLiteral("filled")) || n.shape == QStringLiteral("point")) {
            fill = color(a, "fillcolor", theme, false);
            if (!fill.isValid())
                fill = n.shape == QStringLiteral("point") ? stroke : color(a, "color", theme, false);
            if (!fill.isValid())
                fill = m_dark ? QColor(0x55, 0x55, 0x55) : QColor(0xd3, 0xd3, 0xd3);
        }
        QPen pen(stroke,
                 std::clamp(dotNumber(a, QStringLiteral("penwidth"), style.contains(QStringLiteral("bold")) ? 2 : 1),
                            0.0, 10.0));
        if (style.contains(QStringLiteral("dashed")))
            pen.setDashPattern({4, 3});
        else if (style.contains(QStringLiteral("dotted")))
            pen.setDashPattern({1, 2});
        p.setPen(pen);
        p.setBrush(fill.isValid() ? QBrush(fill) : QBrush(Qt::NoBrush));
        const QString &shape = n.shape;
        const bool rounded = style.contains(QStringLiteral("rounded")) || shape == QStringLiteral("mrecord");
        const qreal cx = r.center().x();
        const qreal cy = r.center().y();
        const auto polygon = [&](std::initializer_list<QPointF> points) { p.drawPolygon(QPolygonF(points)); };
        if (shape == QStringLiteral("plaintext") || shape == QStringLiteral("plain") ||
            shape == QStringLiteral("none")) {
            // no outline
        } else if (shape == QStringLiteral("ellipse") || shape == QStringLiteral("oval") ||
                   shape == QStringLiteral("egg") || shape == QStringLiteral("circle") ||
                   shape == QStringLiteral("point")) {
            p.drawEllipse(r);
        } else if (shape == QStringLiteral("doublecircle")) {
            p.drawEllipse(r);
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(r.adjusted(4, 4, -4, -4));
        } else if (shape == QStringLiteral("mcircle")) {
            p.drawEllipse(r);
            const qreal dy = r.height() * 0.38;
            const qreal dx = std::sqrt(std::max<qreal>(0, 1 - 0.38 * 0.38 * 4)) * r.width() / 2;
            p.drawLine(QPointF(cx - dx, cy - dy), QPointF(cx + dx, cy - dy));
            p.drawLine(QPointF(cx - dx, cy + dy), QPointF(cx + dx, cy + dy));
        } else if (shape == QStringLiteral("diamond") || shape == QStringLiteral("mdiamond") ||
                   shape == QStringLiteral("hexagon") || shape == QStringLiteral("parallelogram") ||
                   shape == QStringLiteral("trapezium") || shape == QStringLiteral("invtrapezium")) {
            p.drawPolygon(nodeOutline(m_graph.m_nodes.at(i).shape, r));
        } else if (shape.endsWith(QStringLiteral("octagon"))) {
            const qreal q = std::min(r.width(), r.height()) * 0.29;
            polygon({QPointF(r.left() + q, r.top()), QPointF(r.right() - q, r.top()), QPointF(r.right(), r.top() + q),
                     QPointF(r.right(), r.bottom() - q), QPointF(r.right() - q, r.bottom()),
                     QPointF(r.left() + q, r.bottom()), QPointF(r.left(), r.bottom() - q),
                     QPointF(r.left(), r.top() + q)});
        } else if (shape == QStringLiteral("triangle")) {
            polygon({QPointF(cx, r.top()), QPointF(r.right(), r.bottom()), QPointF(r.left(), r.bottom())});
        } else if (shape == QStringLiteral("invtriangle")) {
            polygon({QPointF(r.left(), r.top()), QPointF(r.right(), r.top()), QPointF(cx, r.bottom())});
        } else if (shape == QStringLiteral("house")) {
            polygon({QPointF(cx, r.top()), QPointF(r.right(), r.top() + r.height() / 3), QPointF(r.right(), r.bottom()),
                     QPointF(r.left(), r.bottom()), QPointF(r.left(), r.top() + r.height() / 3)});
        } else if (shape == QStringLiteral("invhouse")) {
            polygon({QPointF(r.left(), r.top()), QPointF(r.right(), r.top()),
                     QPointF(r.right(), r.bottom() - r.height() / 3), QPointF(cx, r.bottom()),
                     QPointF(r.left(), r.bottom() - r.height() / 3)});
        } else if (shape == QStringLiteral("pentagon") || shape == QStringLiteral("septagon") ||
                   shape == QStringLiteral("star")) {
            const int sides = shape == QStringLiteral("septagon") ? 7 : 5;
            const bool star = shape == QStringLiteral("star");
            QPolygonF poly;
            const int points = star ? 10 : sides;
            for (int k = 0; k < points; ++k) {
                const qreal angle = -Pi / 2 + 2 * Pi * k / points;
                const qreal radius = star && k % 2 == 1 ? 0.4 : 1.0;
                poly << QPointF(cx + std::cos(angle) * r.width() / 2 * radius,
                                cy + std::sin(angle) * r.height() / 2 * radius);
            }
            p.drawPolygon(poly);
        } else if (shape == QStringLiteral("cylinder")) {
            const qreal ry = std::min<qreal>(8, r.height() / 5);
            QPainterPath body;
            body.moveTo(r.left(), r.top() + ry);
            body.arcTo(QRectF(r.left(), r.top(), r.width(), 2 * ry), 180, -180);
            body.lineTo(r.right(), r.bottom() - ry);
            body.arcTo(QRectF(r.left(), r.bottom() - 2 * ry, r.width(), 2 * ry), 0, -180);
            body.closeSubpath();
            p.drawPath(body);
            QPainterPath rim;
            rim.moveTo(r.left(), r.top() + ry);
            rim.arcTo(QRectF(r.left(), r.top(), r.width(), 2 * ry), 180, 180);
            p.setBrush(Qt::NoBrush);
            p.drawPath(rim);
        } else if (shape == QStringLiteral("note")) {
            const qreal f = std::min<qreal>(10, r.height() / 3);
            polygon({r.topLeft(), QPointF(r.right() - f, r.top()), QPointF(r.right(), r.top() + f), r.bottomRight(),
                     r.bottomLeft()});
            p.drawLine(QPointF(r.right() - f, r.top()), QPointF(r.right() - f, r.top() + f));
            p.drawLine(QPointF(r.right() - f, r.top() + f), QPointF(r.right(), r.top() + f));
        } else if (shape == QStringLiteral("tab") || shape == QStringLiteral("folder")) {
            const qreal th = std::min<qreal>(7, r.height() / 4);
            p.drawRect(QRectF(r.left(), r.top() + th, r.width(), r.height() - th));
            p.drawRect(QRectF(r.left() + 4, r.top(), std::min<qreal>(24, r.width() / 3), th));
        } else if (shape == QStringLiteral("component")) {
            p.drawRect(r);
            p.drawRect(QRectF(r.left() - 4, r.top() + r.height() * 0.2, 8, r.height() * 0.15));
            p.drawRect(QRectF(r.left() - 4, r.top() + r.height() * 0.6, 8, r.height() * 0.15));
        } else if (shape == QStringLiteral("box3d")) {
            p.drawRect(r.adjusted(0, 4, -4, 0));
            polygon({QPointF(r.left(), r.top() + 4), QPointF(r.left() + 4, r.top()), r.topRight(),
                     QPointF(r.right(), r.bottom() - 4), QPointF(r.right() - 4, r.bottom())});
        } else if (shape == QStringLiteral("underline")) {
            p.drawLine(r.bottomLeft(), r.bottomRight());
        } else if (rounded) {
            const qreal radius = std::min<qreal>(10, r.height() / 3);
            p.drawRoundedRect(r, radius, radius);
        } else {
            p.drawRect(r);
            if (shape == QStringLiteral("msquare")) {
                const qreal k = std::min(r.width(), r.height()) * 0.15;
                p.drawLine(QPointF(r.left(), r.top() + k), QPointF(r.left() + k, r.top()));
                p.drawLine(QPointF(r.right() - k, r.top()), QPointF(r.right(), r.top() + k));
                p.drawLine(QPointF(r.left(), r.bottom() - k), QPointF(r.left() + k, r.bottom()));
                p.drawLine(QPointF(r.right() - k, r.bottom()), QPointF(r.right(), r.bottom() - k));
            }
        }
        if (shape == QStringLiteral("point"))
            continue;
        // The label: in its colour, or in black or white, whichever shows on the fill.
        QColor text = color(a, "fontcolor", theme, false);
        if (!text.isValid())
            text = fill.isValid() && fill.alpha() > 100
                       ? (fill.lightness() > 140 ? QColor(Qt::black) : QColor(Qt::white))
                       : theme.text;
        QFont nodeFont = p.font();
        if (n.fontScale != 1) {
            nodeFont.setPointSizeF(font.pointSizeF() > 0 ? font.pointSizeF() * n.fontScale : 12 * n.fontScale);
            p.setFont(nodeFont);
        }
        const QFontMetricsF nfm(nodeFont);
        p.setPen(text);
        if (shape == QStringLiteral("record") || shape == QStringLiteral("mrecord")) {
            QPen line(stroke, 1);
            const bool across = m_graph.m_direction == Direction::TopDown || m_graph.m_direction == Direction::BottomUp;
            if (n.record.fields.isEmpty())
                drawText(p, measureText(n.label, nfm, 0), r.center(), nfm);
            else
                paintField(p, n.record, r, across, nfm, line, true);
        } else {
            drawText(p, measureText(n.label, nfm, 0), r.center(), nfm);
        }
        if (n.fontScale != 1)
            p.setFont(font);
    }
}

// Draws a diagram laid out by `diagram`, with its title over it, into an image.
QImage diagramPicture(Diagram &diagram, const QFont &font, const QtPrivate::MermaidTheme &theme, qreal ratio,
                      QString *error) {
    const QFontMetricsF fm(font);
    diagram.font = font;
    const QRectF box = diagram.layout(fm);
    QFont bold = font;
    bold.setBold(true);
    const QFontMetricsF boldMetrics(bold);
    const TextBlock title = measureText(diagram.title, boldMetrics, 0);
    constexpr qreal Margin = 8;
    const qreal titleSpace = title.isEmpty() ? 0 : title.size.height() + 12;
    const qreal width = std::max(box.width(), title.size.width()) + 2 * Margin;
    const qreal height = box.height() + titleSpace + 2 * Margin;
    ratio = std::clamp<qreal>(ratio, 1, 4);
    // At most 16384 pixels a side and 40 million in all (160 MB).
    if (width * ratio > 16384 || height * ratio > 16384 || width * height * ratio * ratio > 40e6) {
        if (error)
            *error = QStringLiteral("the diagram is too large to draw");
        return QImage();
    }
    QImage image(QSize(static_cast<int>(std::ceil(width * ratio)), static_cast<int>(std::ceil(height * ratio))),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.scale(ratio, ratio);
    if (!title.isEmpty()) {
        p.setFont(bold);
        p.setPen(theme.text);
        drawText(p, title, QPointF(width / 2, Margin + title.size.height() / 2), boldMetrics);
    }
    p.setFont(font);
    p.translate(Margin - box.left() + (width - 2 * Margin - box.width()) / 2, Margin + titleSpace - box.top());
    diagram.paint(p, fm, theme);
    p.end();
    image.setDevicePixelRatio(ratio);
    if (error)
        error->clear();
    return image;
}

} // namespace

QtPrivate::MermaidTheme QtPrivate::mermaidTheme(bool dark) {
    MermaidTheme t;
    if (dark) {
        t.text = QColor(0xe0, 0xe0, 0xe0);
        t.line = QColor(0xd0, 0xd0, 0xd0);
        t.nodeFill = QColor(0x1f, 0x20, 0x20);
        t.nodeStroke = QColor(0xcc, 0xcc, 0xcc);
        t.clusterFill = QColor(0x33, 0x34, 0x34);
        t.clusterStroke = QColor(0x88, 0x88, 0x88);
        t.edgeLabelBackground = QColor(0x3a, 0x3a, 0x3a, 230);
        t.noteFill = QColor(0x4a, 0x46, 0x30);
        t.noteStroke = QColor(0x8a, 0x84, 0x55);
        t.activationFill = QColor(0x3a, 0x3a, 0x3a);
        t.activationStroke = QColor(0xaa, 0xaa, 0xaa);
        t.blockStroke = QColor(0xaa, 0xaa, 0xaa);
        t.blockLabelFill = QColor(0x33, 0x34, 0x34);
        t.rowFill = QColor(0x26, 0x27, 0x27);
        t.rowFillAlt = QColor(0x2e, 0x2f, 0x2f);
    } else {
        t.text = QColor(0x33, 0x33, 0x33);
        t.line = QColor(0x33, 0x33, 0x33);
        t.nodeFill = QColor(0xec, 0xec, 0xff);
        t.nodeStroke = QColor(0x93, 0x70, 0xdb);
        t.clusterFill = QColor(0xff, 0xff, 0xde);
        t.clusterStroke = QColor(0xaa, 0xaa, 0x33);
        t.edgeLabelBackground = QColor(0xe8, 0xe8, 0xe8, 220);
        t.noteFill = QColor(0xff, 0xf5, 0xad);
        t.noteStroke = QColor(0xaa, 0xaa, 0x33);
        t.activationFill = QColor(0xf4, 0xf4, 0xf4);
        t.activationStroke = QColor(0x66, 0x66, 0x66);
        t.blockStroke = QColor(0x93, 0x70, 0xdb);
        t.blockLabelFill = QColor(0xec, 0xec, 0xff);
        t.rowFill = QColor(0xff, 0xff, 0xff);
        t.rowFillAlt = QColor(0xf2, 0xf2, 0xf2);
    }
    return t;
}

bool QtPrivate::mermaidCheck(const QString &source, QString *error) {
    QString message;
    const bool ok = readDiagram(source, &message) != nullptr;
    if (error)
        *error = message;
    return ok;
}

QImage QtPrivate::mermaidImage(const QString &source, const QFont &font, const MermaidTheme &theme, qreal ratio,
                               QString *error) {
    QString message;
    const std::unique_ptr<Diagram> diagram = readDiagram(source, &message);
    if (!diagram) {
        if (error)
            *error = message;
        return QImage();
    }
    return diagramPicture(*diagram, font, theme, ratio, error);
}

bool QtPrivate::dotCheck(const QString &source, QString *error) {
    DotGraph graph;
    QString message;
    const bool ok = graph.read(source, &message);
    if (error)
        *error = message;
    return ok;
}

QImage QtPrivate::dotImage(const QString &source, const QFont &font, const MermaidTheme &theme, qreal ratio,
                           QString *error) {
    DotGraph graph;
    QString message;
    if (!graph.read(source, &message)) {
        if (error)
            *error = message;
        return QImage();
    }
    return diagramPicture(graph, font, theme, ratio, error);
}

QString QtPrivate::mermaidUrl(const QString &source) {
    return QStringLiteral("mermaid:") + QString::fromLatin1(source.toUtf8().toBase64(QByteArray::Base64UrlEncoding |
                                                                                     QByteArray::OmitTrailingEquals));
}

bool QtPrivate::mermaidSource(const QUrl &url, QString *source) {
    if (url.scheme() != QStringLiteral("mermaid"))
        return false;
    *source = QString::fromUtf8(QByteArray::fromBase64(url.path().toLatin1(), QByteArray::Base64UrlEncoding));
    return true;
}
