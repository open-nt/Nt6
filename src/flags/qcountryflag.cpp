// MIT License - see LICENSE
//
// QCountryFlag: every flag is a short function that builds it from shapes (rectangles, polygons,
// stars and discs) in the units of its official construction sheet. toImage(), toSvg() and
// paint() draw the same list of shapes, so the three outputs agree. Shapes are drawn in order and
// later ones cover earlier ones (a crescent is a disc covered by a disc of the field's colour); a
// stripe reaches to the far edge of the flag so that antialiased edges leave no seam. Proportions
// and colours follow each country's published specification.
#include "qcountryflag.h"

#include <QtCore/qfile.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpoint.h>
#include <QtGui/qcolor.h>
#include <QtGui/qpainter.h>
#include <QtSvg/qsvgrenderer.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <initializer_list>
#include <numeric>
#include <utility>
#include <vector>

// The flags drawn from SVG files are resources of the library. A static library's resources are
// there only once something asks for them, so the first use registers them. Q_INIT_RESOURCE
// declares an extern function, so this stays outside the anonymous namespace.
static void initFlagResources() { Q_INIT_RESOURCE(ntflags); }

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr QRgb kWhite = 0xffffffff;
constexpr QRgb kBlack = 0xff000000;

struct Shape {
    enum Kind { Rect, Polygon, Disc, Svg };
    Kind kind = Rect;
    QRgb color = 0;
    std::vector<QPointF> points; // Rect: top left, bottom right; Polygon: corners; Disc: centre, (radius, 0)
    const char *file = nullptr;  // Svg: the file in third_party/flag-emblems/svg that is the whole flag
};

class Canvas {
public:
    Canvas(double width, double height) : m_width(width), m_height(height) {}

    double width() const { return m_width; }
    double height() const { return m_height; }
    const std::vector<Shape> &shapes() const { return m_shapes; }

    // Rectangles, like polygons, are clipped to the clip region if one is set.
    void rect(double x, double y, double w, double h, QRgb color) {
        if (m_clipped)
            polygon(corners(QRectF(x, y, w, h)), color);
        else
            m_shapes.push_back({Shape::Rect, color, {QPointF(x, y), QPointF(x + w, y + h)}});
    }
    void polygon(std::initializer_list<QPointF> points, QRgb color) { polygon(std::vector<QPointF>(points), color); }
    // Polygons are clipped to clip(), so that a shape may run past the flag or the canton it is
    // meant for.
    void polygon(std::vector<QPointF> points, QRgb color) {
        points = clipped(std::move(points));
        if (points.size() >= 3)
            m_shapes.push_back({Shape::Polygon, color, std::move(points)});
    }
    // A band of \a width along the line from \a a to \a b.
    void line(QPointF a, QPointF b, double width, QRgb color) {
        const QPointF d = b - a;
        const double length = std::hypot(d.x(), d.y());
        const QPointF n(-d.y() / length * width / 2, d.x() / length * width / 2);
        polygon({a + n, b + n, b - n, a - n}, color);
    }
    // Limits what follows to the convex polygon \a clip, within the current clip region.
    // Discs are not clipped.
    void setClip(std::vector<QPointF> clip) {
        m_clip = clipped(std::move(clip));
        m_clipped = true;
    }
    void setClip(const QRectF &clip) { setClip(corners(clip)); }
    void resetClip() {
        m_clip = corners(QRectF(0, 0, m_width, m_height));
        m_clipped = false;
    }

    // The outline of an ellipse, as a polygon fine enough for any size.
    static std::vector<QPointF> ellipsePoints(double cx, double cy, double rx, double ry, double from = 0,
                                              double to = 360) {
        std::vector<QPointF> points;
        constexpr int kSteps = 96;
        const int steps = std::max(2, int(kSteps * std::abs(to - from) / 360));
        for (int i = 0; i <= steps; ++i) {
            const double a = (from + (to - from) * i / steps) * kPi / 180;
            points.emplace_back(cx + rx * std::cos(a), cy + ry * std::sin(a));
        }
        if (std::abs(to - from) >= 360)
            points.pop_back();
        return points;
    }
    void ellipse(double cx, double cy, double rx, double ry, QRgb color) {
        polygon(ellipsePoints(cx, cy, rx, ry), color);
    }
    // A ring between \a outer and \a inner around (cx, cy), as two half rings that overlap by a
    // degree at each end, so that no seam shows and whatever lies inside stays visible.
    void ring(double cx, double cy, double outer, double inner, QRgb color, double ryScale = 1) {
        for (double from : {-1.0, 179.0}) {
            std::vector<QPointF> points = ellipsePoints(cx, cy, outer, outer * ryScale, from, from + 182);
            const std::vector<QPointF> back = ellipsePoints(cx, cy, inner, inner * ryScale, from + 182, from);
            points.insert(points.end(), back.begin(), back.end());
            polygon(std::move(points), color);
        }
    }
    // A shield in \a r: straight sides, and a bottom rounded as half an ellipse \a bottom high.
    static std::vector<QPointF> shieldPoints(const QRectF &r, double bottom) {
        std::vector<QPointF> points{r.topLeft(), r.topRight()};
        const std::vector<QPointF> curve =
            ellipsePoints(r.center().x(), r.bottom() - bottom, r.width() / 2, bottom, 0, 180);
        points.insert(points.end(), curve.begin(), curve.end());
        return points;
    }
    static std::vector<QPointF> corners(const QRectF &r) {
        return {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()};
    }
    // A regular star of \a points points around (cx, cy), its tips on a circle of \a radius. One
    // tip faces \a angle degrees (clockwise from the fly, so -90 is up). \a inner is the radius of
    // the inner corners as a share of \a radius; the default makes the lines of a five-pointed
    // star run straight from tip to tip.
    void star(double cx, double cy, double radius, QRgb color, double angle = -90, int points = 5,
              double inner = 0.38196601125) {
        std::vector<QPointF> corners;
        corners.reserve(std::size_t(points) * 2);
        for (int i = 0; i < points * 2; ++i) {
            const double r = i % 2 == 0 ? radius : radius * inner;
            const double a = (angle + 180.0 * i / points) * kPi / 180.0;
            corners.emplace_back(cx + r * std::cos(a), cy + r * std::sin(a));
        }
        polygon(std::move(corners), color);
    }
    // A five-pointed star of \a radius in \a color with a border of \a border in \a borderColor
    // around it: offsetting each edge of a pentagram outwards gives a larger pentagram, whose tips
    // are further out by border / sin 18 degrees.
    void borderedStar(double cx, double cy, double radius, QRgb color, double border, QRgb borderColor) {
        star(cx, cy, radius + border / std::sin(kPi / 10), borderColor);
        star(cx, cy, radius, color);
    }
    // The Union Flag filling \a r, which should be 1:2: in units of 60 x 30, the white saltire is 6
    // wide and the red one 2, lying against the diagonal on its anticlockwise side (3 white on the
    // broad side, 1 on the narrow), the white cross 10 and the red cross 6.
    void unionJack(const QRectF &r) {
        const std::vector<QPointF> saved = m_clip;
        const bool wasClipped = m_clipped;
        setClip(r);
        const auto at = [&r](double x, double y) {
            return QPointF(r.x() + x * r.width() / 60, r.y() + y * r.height() / 30);
        };
        const double unit = r.height() / 30;
        constexpr QRgb blue = 0xff012169;
        constexpr QRgb red = 0xffc8102e;
        rect(r.x(), r.y(), r.width(), r.height(), blue);
        line(at(0, 0), at(60, 30), 6 * unit, kWhite);
        line(at(60, 0), at(0, 30), 6 * unit, kWhite);
        const QPointF centre = at(30, 15);
        for (const QPointF &corner : {at(60, 30), at(0, 30), at(0, 0), at(60, 0)}) {
            const QPointF d = corner - centre;
            const double length = std::hypot(d.x(), d.y());
            const QPointF o(d.y() / length * 2 * unit, -d.x() / length * 2 * unit);
            polygon({centre, corner, corner + o, centre + o}, red);
        }
        rect(at(25, 0).x(), r.y(), 10 * unit, r.height(), kWhite);
        rect(r.x(), at(0, 10).y(), r.width(), 10 * unit, kWhite);
        rect(at(27, 0).x(), r.y(), 6 * unit, r.height(), red);
        rect(r.x(), at(0, 12).y(), r.width(), 6 * unit, red);
        m_clip = saved;
        m_clipped = wasClipped;
    }
    // The whole flag is the public-domain SVG \a file of third_party/flag-emblems, for a flag whose
    // emblem cannot be constructed from a specification.
    void svg(const char *file) { m_shapes.push_back({Shape::Svg, 0, {}, file}); }
    void disc(double cx, double cy, double radius, QRgb color) {
        m_shapes.push_back({Shape::Disc, color, {QPointF(cx, cy), QPointF(radius, 0)}});
    }

    // Stripes from top to bottom (or hoist to fly), each \a weights[i] units of the total.
    void horizontalStripes(std::initializer_list<QRgb> colors, std::initializer_list<int> weights = {}) {
        stripes(colors, weights, false);
    }
    void verticalStripes(std::initializer_list<QRgb> colors, std::initializer_list<int> weights = {}) {
        stripes(colors, weights, true);
    }

    // A Nordic cross, centred vertically: the hoist field is \a hoist units wide and the arms \a arm
    // units thick; \a inner, if \a innerWidth is above zero, is a narrower cross inside it.
    void nordicCross(QRgb field, QRgb cross, double hoist, double arm, QRgb inner = 0, double innerWidth = 0) {
        rect(0, 0, m_width, m_height, field);
        const double top = (m_height - arm) / 2;
        rect(hoist, 0, arm, m_height, cross);
        rect(0, top, m_width, arm, cross);
        if (innerWidth > 0) {
            const double inset = (arm - innerWidth) / 2;
            rect(hoist + inset, 0, innerWidth, m_height, inner);
            rect(0, top + inset, m_width, innerWidth, inner);
        }
    }

private:
    void stripes(std::initializer_list<QRgb> colors, std::initializer_list<int> weights, bool vertical) {
        std::vector<int> w(weights);
        if (w.size() != colors.size())
            w.assign(colors.size(), 1);
        const double total = std::accumulate(w.begin(), w.end(), 0);
        const double length = vertical ? m_width : m_height;
        double offset = 0;
        std::size_t i = 0;
        for (QRgb color : colors) {
            const double begin = offset * length / total;
            if (vertical)
                rect(begin, 0, m_width - begin, m_height, color);
            else
                rect(0, begin, m_width, m_height - begin, color);
            offset += w[i++];
        }
    }

    // Sutherland-Hodgman: clips the polygon to each edge of the convex m_clip in turn.
    std::vector<QPointF> clipped(std::vector<QPointF> points) const {
        const auto cross = [](QPointF u, QPointF v) { return u.x() * v.y() - u.y() * v.x(); };
        double area = 0;
        for (std::size_t i = 0; i < m_clip.size(); ++i)
            area += cross(m_clip[i], m_clip[(i + 1) % m_clip.size()]);
        const double orientation = area < 0 ? -1 : 1;
        for (std::size_t e = 0; e < m_clip.size() && !points.empty(); ++e) {
            const QPointF a = m_clip[e];
            const QPointF b = m_clip[(e + 1) % m_clip.size()];
            const auto side = [&](QPointF p) { return orientation * cross(b - a, p - a); };
            std::vector<QPointF> out;
            for (std::size_t i = 0; i < points.size(); ++i) {
                const QPointF p = points[i];
                const QPointF q = points[(i + 1) % points.size()];
                const double sp = side(p);
                const double sq = side(q);
                if (sp >= 0)
                    out.push_back(p);
                if ((sp >= 0) != (sq >= 0))
                    out.push_back(p + (q - p) * (sp / (sp - sq)));
            }
            points = std::move(out);
        }
        return points;
    }

    double m_width;
    double m_height;
    std::vector<QPointF> m_clip = corners(QRectF(0, 0, m_width, m_height));
    bool m_clipped = false;
    std::vector<Shape> m_shapes;
};

struct Flag {
    const char *alpha2;
    const char *alpha3;
    const char *name;
    int width; // in the units of the construction sheet
    int height;
    void (*build)(Canvas &);
};

// Sorted by alpha2, which lookup() relies on.
const Flag kFlags[] = {
    {"AD", "AND", "Andorra", 10, 7, [](Canvas &c) { c.svg("Flag_of_Andorra.svg"); }},
    {"AE", "ARE", "United Arab Emirates", 12, 6,
     [](Canvas &c) {
         c.horizontalStripes({0xff00732f, kWhite, kBlack});
         c.rect(0, 0, 3, 6, 0xffff0000);
     }},
    {"AG", "ATG", "Antigua and Barbuda", 3, 2, [](Canvas &c) { c.svg("Flag_of_Antigua_and_Barbuda.svg"); }},
    {"AI", "AIA", "Anguilla", 2, 1, [](Canvas &c) { c.svg("Flag_of_Anguilla.svg"); }},
    {"AL", "ALB", "Albania", 7, 5, [](Canvas &c) { c.svg("Flag_of_Albania.svg"); }},
    {"AM", "ARM", "Armenia", 2, 1, [](Canvas &c) { c.horizontalStripes({0xffd90012, 0xff0033a0, 0xfff2a800}); }},
    {"AO", "AGO", "Angola", 3, 2, [](Canvas &c) { c.svg("Flag_of_Angola.svg"); }},
    {"AR", "ARG", "Argentina", 800, 500, [](Canvas &c) { c.svg("Flag_of_Argentina.svg"); }},
    {"AS", "ASM", "American Samoa", 2, 1, [](Canvas &c) { c.svg("Flag_of_American_Samoa.svg"); }},
    {"AT", "AUT", "Austria", 3, 2, [](Canvas &c) { c.horizontalStripes({0xffc8102e, kWhite, 0xffc8102e}); }},
    {"AU", "AUS", "Australia", 240, 120,
     [](Canvas &c) {
         // Flags Act 1953 in units of H = 120 (the hoist): the Commonwealth Star (7 points, 3H/10
         // across) in the middle of the lower hoist, and the Southern Cross placed from the
         // centre of the fly, its stars H/7 across (Epsilon: 5 points, H/12), inner diameters 4/9.
         c.rect(0, 0, 240, 120, 0xff012169);
         c.unionJack(QRectF(0, 0, 120, 60));
         c.star(60, 90, 18, kWhite, -90, 7, 4.0 / 9);
         const QPointF cross[] = {QPointF(180, 100), QPointF(150, 52.5), QPointF(180, 20), QPointF(180 + 240.0 / 9, 44.5)};
         for (const QPointF &p : cross)
             c.star(p.x(), p.y(), 120.0 / 14, kWhite, -90, 7, 4.0 / 9);
         c.star(192, 65, 5, kWhite, -90, 5, 4.0 / 9);
     }},
    {"AW", "ABW", "Aruba", 3, 2, [](Canvas &c) { c.svg("Flag_of_Aruba.svg"); }},
    {"AX", "ALA", "Åland Islands", 26, 17,
     [](Canvas &c) { c.nordicCross(0xff0064ad, 0xffffd300, 8, 5, 0xffda0e15, 3); }},
    {"AZ", "AZE", "Azerbaijan", 2, 1, [](Canvas &c) { c.svg("Flag_of_Azerbaijan.svg"); }},
    {"BA", "BIH", "Bosnia and Herzegovina", 2, 1, [](Canvas &c) { c.svg("Flag_of_Bosnia_and_Herzegovina.svg"); }},
    {"BB", "BRB", "Barbados", 3, 2, [](Canvas &c) { c.svg("Flag_of_Barbados.svg"); }},
    {"BD", "BGD", "Bangladesh", 5, 3, [](Canvas &c) { c.svg("Flag_of_Bangladesh.svg"); }},
    {"BE", "BEL", "Belgium", 15, 13, [](Canvas &c) { c.verticalStripes({kBlack, 0xfffdda24, 0xffef3340}); }},
    {"BF", "BFA", "Burkina Faso", 900, 600, [](Canvas &c) { c.svg("Flag_of_Burkina_Faso.svg"); }},
    {"BG", "BGR", "Bulgaria", 5, 3, [](Canvas &c) { c.horizontalStripes({kWhite, 0xff00966e, 0xffd62612}); }},
    {"BH", "BHR", "Bahrain", 5, 3, [](Canvas &c) { c.svg("Flag_of_Bahrain.svg"); }},
    {"BI", "BDI", "Burundi", 5, 3, [](Canvas &c) { c.svg("Flag_of_Burundi.svg"); }},
    {"BJ", "BEN", "Benin", 15, 10,
     [](Canvas &c) {
         c.horizontalStripes({0xfffcd116, 0xffe8112d});
         c.rect(0, 0, 6, 10, 0xff008751);
     }},
    {"BM", "BMU", "Bermuda", 2, 1, [](Canvas &c) { c.svg("Flag_of_Bermuda.svg"); }},
    {"BN", "BRN", "Brunei", 2, 1, [](Canvas &c) { c.svg("Flag_of_Brunei.svg"); }},
    {"BO", "BOL", "Bolivia", 22, 15,
     [](Canvas &c) { c.horizontalStripes({0xffd52b1e, 0xfff9e300, 0xff007934}); }},
    {"BR", "BRA", "Brazil", 10, 7, [](Canvas &c) { c.svg("Flag_of_Brazil.svg"); }},
    {"BS", "BHS", "Bahamas", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Bahamas.svg"); }},
    {"BT", "BTN", "Bhutan", 3, 2, [](Canvas &c) { c.svg("Flag_of_Bhutan.svg"); }},
    {"BW", "BWA", "Botswana", 36, 24,
     [](Canvas &c) { c.horizontalStripes({0xff75aadb, kWhite, kBlack, kWhite, 0xff75aadb}, {9, 1, 4, 1, 9}); }},
    {"BY", "BLR", "Belarus", 2, 1, [](Canvas &c) { c.svg("Flag_of_Belarus.svg"); }},
    {"BZ", "BLZ", "Belize", 5, 3, [](Canvas &c) { c.svg("Flag_of_Belize.svg"); }},
    {"CA", "CAN", "Canada", 1200, 600, [](Canvas &c) { c.svg("Flag_of_Canada.svg"); }},
    {"CD", "COD", "Democratic Republic of the Congo", 4, 3, [](Canvas &c) { c.svg("Flag_of_the_Democratic_Republic_of_the_Congo.svg"); }},
    {"CF", "CAF", "Central African Republic", 3, 2, [](Canvas &c) { c.svg("Flag_of_the_Central_African_Republic.svg"); }},
    {"CG", "COG", "Republic of the Congo", 3, 2, [](Canvas &c) { c.svg("Flag_of_the_Republic_of_the_Congo.svg"); }},
    {"CH", "CHE", "Switzerland", 32, 32,
     [](Canvas &c) {
         c.rect(0, 0, 32, 32, 0xffda291c);
         c.rect(13, 6, 6, 20, kWhite);
         c.rect(6, 13, 20, 6, kWhite);
     }},
    {"CI", "CIV", "Côte d'Ivoire", 3, 2, [](Canvas &c) { c.verticalStripes({0xfff77f00, kWhite, 0xff009e60}); }},
    {"CK", "COK", "Cook Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Cook_Islands.svg"); }},
    {"CL", "CHL", "Chile", 30, 20,
     [](Canvas &c) {
         c.horizontalStripes({kWhite, 0xffd52b1e});
         c.rect(0, 0, 10, 10, 0xff0039a6);
         c.star(5, 5, 2.5, kWhite); // its circle is half the side of the canton
     }},
    {"CM", "CMR", "Cameroon", 900, 600, [](Canvas &c) { c.svg("Flag_of_Cameroon.svg"); }},
    {"CN", "CHN", "China", 30, 20,
     [](Canvas &c) {
         c.rect(0, 0, 30, 20, 0xffee1c25);
         c.star(5, 5, 3, 0xffffff00);
         // Each small star points at the centre of the large one.
         const QPointF small[] = {QPointF(10, 2), QPointF(12, 4), QPointF(12, 7), QPointF(10, 9)};
         for (const QPointF &p : small)
             c.star(p.x(), p.y(), 1, 0xffffff00, std::atan2(5 - p.y(), 5 - p.x()) * 180 / kPi);
     }},
    {"CO", "COL", "Colombia", 3, 2,
     [](Canvas &c) { c.horizontalStripes({0xfffcd116, 0xff003893, 0xffce1126}, {2, 1, 1}); }},
    {"CR", "CRI", "Costa Rica", 5, 3, [](Canvas &c) { c.svg("Flag_of_Costa_Rica.svg"); }},
    {"CU", "CUB", "Cuba", 20, 10,
     [](Canvas &c) {
         c.horizontalStripes({0xff002590, kWhite, 0xff002590, kWhite, 0xff002590});
         const double apex = 10 * std::sqrt(3.0) / 2; // equilateral, on the whole hoist
         c.polygon({QPointF(0, 0), QPointF(apex, 5), QPointF(0, 10)}, 0xffcc0d0d);
         c.star(apex / 3, 5, 10.0 / 6, kWhite); // at the centroid, a third of the hoist across
     }},
    {"CV", "CPV", "Cabo Verde", 3, 2, [](Canvas &c) { c.svg("Flag_of_Cape_Verde_(3-2).svg"); }},
    {"CW", "CUW", "Curaçao", 3, 2, [](Canvas &c) { c.svg("Flag_of_Curaçao.svg"); }},
    {"CY", "CYP", "Cyprus", 3, 2, [](Canvas &c) { c.svg("Flag_of_Cyprus.svg"); }},
    {"CZ", "CZE", "Czechia", 3, 2,
     [](Canvas &c) {
         c.horizontalStripes({kWhite, 0xffd7141a});
         c.polygon({QPointF(0, 0), QPointF(1.5, 1), QPointF(0, 2)}, 0xff11457e);
     }},
    {"DE", "DEU", "Germany", 5, 3, [](Canvas &c) { c.horizontalStripes({kBlack, 0xffdd0000, 0xffffce00}); }},
    {"DJ", "DJI", "Djibouti", 3, 2, [](Canvas &c) { c.svg("Flag_of_Djibouti.svg"); }},
    {"DK", "DNK", "Denmark", 37, 28, [](Canvas &c) { c.nordicCross(0xffc8102e, kWhite, 12, 4); }},
    {"DM", "DMA", "Dominica", 2, 1, [](Canvas &c) { c.svg("Flag_of_Dominica.svg"); }},
    {"DO", "DOM", "Dominican Republic", 3, 2, [](Canvas &c) { c.svg("Flag_of_the_Dominican_Republic.svg"); }},
    {"DZ", "DZA", "Algeria", 3, 2, [](Canvas &c) { c.svg("Flag_of_Algeria.svg"); }},
    {"EC", "ECU", "Ecuador", 3, 2, [](Canvas &c) { c.svg("Flag_of_Ecuador.svg"); }},
    {"EE", "EST", "Estonia", 11, 7, [](Canvas &c) { c.horizontalStripes({0xff0072ce, kBlack, kWhite}); }},
    {"EG", "EGY", "Egypt", 900, 600, [](Canvas &c) { c.svg("Flag_of_Egypt.svg"); }},
    {"ER", "ERI", "Eritrea", 2, 1, [](Canvas &c) { c.svg("Flag_of_Eritrea.svg"); }},
    {"ES", "ESP", "Spain", 750, 500, [](Canvas &c) { c.svg("Flag_of_Spain.svg"); }},
    {"ET", "ETH", "Ethiopia", 2, 1, [](Canvas &c) { c.svg("Flag_of_Ethiopia.svg"); }},
    {"EU", "", "European Union", 3, 2,
     [](Canvas &c) {
         // Twelve gold stars, each H/18 in radius and upright, on a circle H/3 in radius.
         c.rect(0, 0, 3, 2, 0xff003399);
         for (int i = 0; i < 12; ++i) {
             const double a = i * kPi / 6;
             c.star(1.5 + 2.0 / 3 * std::sin(a), 1 - 2.0 / 3 * std::cos(a), 1.0 / 9, 0xffffcc00);
         }
     }},
    {"FI", "FIN", "Finland", 18, 11, [](Canvas &c) { c.nordicCross(kWhite, 0xff002f6c, 5, 3); }},
    {"FJ", "FJI", "Fiji", 2, 1, [](Canvas &c) { c.svg("Flag_of_Fiji.svg"); }},
    {"FK", "FLK", "Falkland Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Falkland_Islands.svg"); }},
    {"FM", "FSM", "Micronesia", 19, 10, [](Canvas &c) { c.svg("Flag_of_the_Federated_States_of_Micronesia.svg"); }},
    {"FO", "FRO", "Faroe Islands", 22, 16,
     [](Canvas &c) { c.nordicCross(kWhite, 0xff0065bd, 6, 4, 0xffef303e, 2); }},
    {"FR", "FRA", "France", 3, 2, [](Canvas &c) { c.verticalStripes({0xff000091, kWhite, 0xffe1000f}); }},
    {"GA", "GAB", "Gabon", 4, 3, [](Canvas &c) { c.horizontalStripes({0xff009e60, 0xfffcd116, 0xff3a75c4}); }},
    {"GB", "GBR", "United Kingdom", 60, 30, [](Canvas &c) { c.unionJack(QRectF(0, 0, 60, 30)); }},
    {"GD", "GRD", "Grenada", 5, 3, [](Canvas &c) { c.svg("Flag_of_Grenada.svg"); }},
    {"GE", "GEO", "Georgia", 3, 2, [](Canvas &c) { c.svg("Flag_of_Georgia.svg"); }},
    {"GG", "GGY", "Guernsey", 3, 2, [](Canvas &c) { c.svg("Flag_of_Guernsey.svg"); }},
    {"GH", "GHA", "Ghana", 30, 20,
     [](Canvas &c) {
         c.horizontalStripes({0xffcf0921, 0xfffcd20f, 0xff006b3d});
         // The star is exactly as tall as the gold stripe.
         const double radius = (20.0 / 3) / (1 + std::cos(kPi / 5));
         c.star(15, 20.0 / 3 + radius, radius, kBlack);
     }},
    {"GI", "GIB", "Gibraltar", 2, 1, [](Canvas &c) { c.svg("Flag_of_Gibraltar.svg"); }},
    {"GL", "GRL", "Greenland", 3, 2, [](Canvas &c) { c.svg("Flag_of_Greenland.svg"); }},
    {"GM", "GMB", "Gambia", 27, 18,
     [](Canvas &c) { c.horizontalStripes({0xffce1126, kWhite, 0xff0c1c8c, kWhite, 0xff3a7728}, {6, 1, 4, 1, 6}); }},
    {"GN", "GIN", "Guinea", 3, 2, [](Canvas &c) { c.verticalStripes({0xffce1126, 0xfffcd116, 0xff009460}); }},
    {"GQ", "GNQ", "Equatorial Guinea", 3, 2, [](Canvas &c) { c.svg("Flag_of_Equatorial_Guinea.svg"); }},
    {"GR", "GRC", "Greece", 3, 2, [](Canvas &c) { c.svg("Flag_of_Greece.svg"); }},
    {"GS", "SGS", "South Georgia and the South Sandwich Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_South_Georgia_and_the_South_Sandwich_Islands.svg"); }},
    {"GT", "GTM", "Guatemala", 8, 5, [](Canvas &c) { c.svg("Flag_of_Guatemala.svg"); }},
    {"GU", "GUM", "Guam", 41, 22, [](Canvas &c) { c.svg("Flag_of_Guam.svg"); }},
    {"GW", "GNB", "Guinea-Bissau", 1200, 600, [](Canvas &c) { c.svg("Flag_of_Guinea-Bissau.svg"); }},
    {"GY", "GUY", "Guyana", 5, 3, [](Canvas &c) { c.svg("Flag_of_Guyana.svg"); }},
    {"HK", "HKG", "Hong Kong", 3, 2, [](Canvas &c) { c.svg("Flag_of_Hong_Kong.svg"); }},
    {"HN", "HND", "Honduras", 2, 1, [](Canvas &c) { c.svg("Flag_of_Honduras_(1949–2022,_2026–present).svg"); }},
    {"HR", "HRV", "Croatia", 1200, 600, [](Canvas &c) { c.svg("Flag_of_Croatia.svg"); }},
    {"HT", "HTI", "Haiti", 5, 3, [](Canvas &c) { c.svg("Flag_of_Haiti.svg"); }},
    {"HU", "HUN", "Hungary", 2, 1, [](Canvas &c) { c.horizontalStripes({0xffce2939, kWhite, 0xff477050}); }},
    {"ID", "IDN", "Indonesia", 3, 2, [](Canvas &c) { c.horizontalStripes({0xffff0000, kWhite}); }},
    {"IE", "IRL", "Ireland", 2, 1, [](Canvas &c) { c.verticalStripes({0xff169b62, kWhite, 0xffff883e}); }},
    {"IL", "ISR", "Israel", 11, 8, [](Canvas &c) { c.svg("Flag_of_Israel.svg"); }},
    {"IM", "IMN", "Isle of Man", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Isle_of_Man.svg"); }},
    {"IN", "IND", "India", 900, 600, [](Canvas &c) { c.svg("Flag_of_India.svg"); }},
    {"IO", "IOT", "British Indian Ocean Territory", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_British_Indian_Ocean_Territory_2025.svg"); }},
    {"IQ", "IRQ", "Iraq", 900, 600, [](Canvas &c) { c.svg("Flag_of_Iraq.svg"); }},
    {"IR", "IRN", "Iran", 630, 360, [](Canvas &c) { c.svg("Flag_of_Iran.svg"); }},
    {"IS", "ISL", "Iceland", 25, 18, [](Canvas &c) { c.nordicCross(0xff02529c, kWhite, 7, 4, 0xffdc1e35, 2); }},
    {"IT", "ITA", "Italy", 3, 2, [](Canvas &c) { c.verticalStripes({0xff009246, kWhite, 0xffce2b37}); }},
    {"JE", "JEY", "Jersey", 5, 3, [](Canvas &c) { c.svg("Flag_of_Jersey.svg"); }},
    {"JM", "JAM", "Jamaica", 2, 1, [](Canvas &c) { c.svg("Flag_of_Jamaica.svg"); }},
    {"JO", "JOR", "Jordan", 2, 1, [](Canvas &c) { c.svg("Flag_of_Jordan.svg"); }},
    {"JP", "JPN", "Japan", 30, 20,
     [](Canvas &c) {
         c.rect(0, 0, 30, 20, kWhite);
         c.disc(15, 10, 6, 0xffbc002d);
     }},
    {"KE", "KEN", "Kenya", 3, 2, [](Canvas &c) { c.svg("Flag_of_Kenya.svg"); }},
    {"KG", "KGZ", "Kyrgyzstan", 5, 3, [](Canvas &c) { c.svg("Flag_of_Kyrgyzstan.svg"); }},
    {"KH", "KHM", "Cambodia", 25, 16, [](Canvas &c) { c.svg("Flag_of_Cambodia.svg"); }},
    {"KI", "KIR", "Kiribati", 2, 1, [](Canvas &c) { c.svg("Flag_of_Kiribati.svg"); }},
    {"KM", "COM", "Comoros", 5, 3, [](Canvas &c) { c.svg("Flag_of_the_Comoros.svg"); }},
    {"KN", "KNA", "Saint Kitts and Nevis", 3, 2, [](Canvas &c) { c.svg("Flag_of_Saint_Kitts_and_Nevis.svg"); }},
    {"KP", "PRK", "North Korea", 2, 1, [](Canvas &c) { c.svg("Flag_of_North_Korea.svg"); }},
    {"KR", "KOR", "South Korea", 3, 2, [](Canvas &c) { c.svg("Flag_of_South_Korea.svg"); }},
    {"KW", "KWT", "Kuwait", 2, 1, [](Canvas &c) { c.svg("Flag_of_Kuwait.svg"); }},
    {"KY", "CYM", "Cayman Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Cayman_Islands.svg"); }},
    {"KZ", "KAZ", "Kazakhstan", 2, 1, [](Canvas &c) { c.svg("Flag_of_Kazakhstan.svg"); }},
    {"LA", "LAO", "Laos", 3, 2, [](Canvas &c) { c.svg("Flag_of_Laos.svg"); }},
    {"LB", "LBN", "Lebanon", 3, 2, [](Canvas &c) { c.svg("Flag_of_Lebanon.svg"); }},
    {"LC", "LCA", "Saint Lucia", 2, 1, [](Canvas &c) { c.svg("Flag_of_Saint_Lucia.svg"); }},
    {"LI", "LIE", "Liechtenstein", 5, 3, [](Canvas &c) { c.svg("Flag_of_Liechtenstein.svg"); }},
    {"LK", "LKA", "Sri Lanka", 2, 1, [](Canvas &c) { c.svg("Flag_of_Sri_Lanka.svg"); }},
    {"LR", "LBR", "Liberia", 19, 10, [](Canvas &c) { c.svg("Flag_of_Liberia.svg"); }},
    {"LS", "LSO", "Lesotho", 3, 2, [](Canvas &c) { c.svg("Flag_of_Lesotho.svg"); }},
    {"LT", "LTU", "Lithuania", 5, 3,
     [](Canvas &c) { c.horizontalStripes({0xfffdb913, 0xff006a44, 0xffc1272d}); }},
    {"LU", "LUX", "Luxembourg", 5, 3, [](Canvas &c) { c.horizontalStripes({0xffed2939, kWhite, 0xff00a1de}); }},
    {"LV", "LVA", "Latvia", 2, 1,
     [](Canvas &c) { c.horizontalStripes({0xff9e3039, kWhite, 0xff9e3039}, {2, 1, 2}); }},
    {"LY", "LBY", "Libya", 2, 1, [](Canvas &c) { c.svg("Flag_of_Libya.svg"); }},
    {"MA", "MAR", "Morocco", 3, 2, [](Canvas &c) { c.svg("Flag_of_Morocco.svg"); }},
    {"MC", "MCO", "Monaco", 5, 4, [](Canvas &c) { c.horizontalStripes({0xffce1126, kWhite}); }},
    {"MD", "MDA", "Moldova", 2, 1, [](Canvas &c) { c.svg("Flag_of_Moldova.svg"); }},
    {"ME", "MNE", "Montenegro", 2, 1, [](Canvas &c) { c.svg("Flag_of_Montenegro.svg"); }},
    {"MG", "MDG", "Madagascar", 3, 2,
     [](Canvas &c) {
         c.horizontalStripes({0xfffc3d32, 0xff007e3a});
         c.rect(0, 0, 1, 2, kWhite);
     }},
    {"MH", "MHL", "Marshall Islands", 19, 10, [](Canvas &c) { c.svg("Flag_of_the_Marshall_Islands.svg"); }},
    {"MK", "MKD", "North Macedonia", 2, 1, [](Canvas &c) { c.svg("Flag_of_North_Macedonia.svg"); }},
    {"ML", "MLI", "Mali", 3, 2, [](Canvas &c) { c.verticalStripes({0xff14b53a, 0xfffcd116, 0xffce1126}); }},
    {"MM", "MMR", "Myanmar", 3, 2, [](Canvas &c) { c.svg("Flag_of_Myanmar.svg"); }},
    {"MN", "MNG", "Mongolia", 2, 1, [](Canvas &c) { c.svg("Flag_of_Mongolia.svg"); }},
    {"MO", "MAC", "Macao", 3, 2, [](Canvas &c) { c.svg("Flag_of_Macau.svg"); }},
    {"MP", "MNP", "Northern Mariana Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Northern_Mariana_Islands.svg"); }},
    {"MR", "MRT", "Mauritania", 3, 2, [](Canvas &c) { c.svg("Flag_of_Mauritania.svg"); }},
    {"MS", "MSR", "Montserrat", 2, 1, [](Canvas &c) { c.svg("Flag_of_Montserrat.svg"); }},
    {"MT", "MLT", "Malta", 3, 2, [](Canvas &c) { c.svg("Flag_of_Malta.svg"); }},
    {"MU", "MUS", "Mauritius", 3, 2,
     [](Canvas &c) { c.horizontalStripes({0xffea2839, 0xff1a206d, 0xffffd500, 0xff00a551}); }},
    {"MV", "MDV", "Maldives", 3, 2, [](Canvas &c) { c.svg("Flag_of_Maldives.svg"); }},
    {"MW", "MWI", "Malawi", 3, 2, [](Canvas &c) { c.svg("Flag_of_Malawi.svg"); }},
    {"MX", "MEX", "Mexico", 980, 560, [](Canvas &c) { c.svg("Flag_of_Mexico.svg"); }},
    {"MY", "MYS", "Malaysia", 2, 1, [](Canvas &c) { c.svg("Flag_of_Malaysia.svg"); }},
    {"MZ", "MOZ", "Mozambique", 3, 2, [](Canvas &c) { c.svg("Flag_of_Mozambique.svg"); }},
    {"NA", "NAM", "Namibia", 3, 2, [](Canvas &c) { c.svg("Flag_of_Namibia.svg"); }},
    {"NE", "NER", "Niger", 7, 6, [](Canvas &c) { c.svg("Flag_of_Niger.svg"); }},
    {"NF", "NFK", "Norfolk Island", 2, 1, [](Canvas &c) { c.svg("Flag_of_Norfolk_Island.svg"); }},
    {"NG", "NGA", "Nigeria", 2, 1, [](Canvas &c) { c.verticalStripes({0xff008751, kWhite, 0xff008751}); }},
    {"NI", "NIC", "Nicaragua", 5, 3, [](Canvas &c) { c.svg("Flag_of_Nicaragua.svg"); }},
    {"NL", "NLD", "Netherlands", 3, 2, [](Canvas &c) { c.horizontalStripes({0xffae1c28, kWhite, 0xff21468b}); }},
    {"NO", "NOR", "Norway", 22, 16, [](Canvas &c) { c.nordicCross(0xffba0c2f, kWhite, 6, 4, 0xff00205b, 2); }},
    {"NP", "NPL", "Nepal", 242, 295, [](Canvas &c) { c.svg("Flag_of_Nepal.svg"); }},
    {"NR", "NRU", "Nauru", 2, 1, [](Canvas &c) { c.svg("Flag_of_Nauru.svg"); }},
    {"NU", "NIU", "Niue", 2, 1, [](Canvas &c) { c.svg("Flag_of_Niue.svg"); }},
    {"NZ", "NZL", "New Zealand", 240, 120,
     [](Canvas &c) {
         // The 1902 specification in units of H = 120: the long limb of the Southern Cross on the
         // middle of the fly, its stars 72 apart; the short limb crosses it 24 below the top star
         // at 82 degrees, its stars 24 and 28 from the crossing. The red stars are 12, 14, 12 and
         // 10 across with a white border of 1.
         c.rect(0, 0, 240, 120, 0xff012169);
         c.unionJack(QRectF(0, 0, 120, 60));
         constexpr QRgb red = 0xffc8102e;
         const double s = std::sin(82 * kPi / 180), k = std::cos(82 * kPi / 180);
         c.borderedStar(180, 24, 6, red, 1, kWhite);
         c.borderedStar(180, 96, 7, red, 1, kWhite);
         c.borderedStar(180 + 24 * s, 48 - 24 * k, 5, red, 1, kWhite);
         c.borderedStar(180 - 28 * s, 48 + 28 * k, 6, red, 1, kWhite);
     }},
    // Not public domain: under the Open Government Licence - Oman 1.0, which does not cover the
    // national emblem on it; see third_party/flag-emblems/README.md.
    {"OM", "OMN", "Oman", 1050, 600, [](Canvas &c) { c.svg("Flag_of_Oman.svg"); }},
    {"PA", "PAN", "Panama", 900, 600, [](Canvas &c) { c.svg("Flag_of_Panama.svg"); }},
    {"PE", "PER", "Peru", 3, 2, [](Canvas &c) { c.verticalStripes({0xffd91023, kWhite, 0xffd91023}); }},
    {"PF", "PYF", "French Polynesia", 3, 2, [](Canvas &c) { c.svg("Flag_of_French_Polynesia.svg"); }},
    {"PG", "PNG", "Papua New Guinea", 4, 3, [](Canvas &c) { c.svg("Flag_of_Papua_New_Guinea.svg"); }},
    {"PH", "PHL", "Philippines", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Philippines.svg"); }},
    {"PK", "PAK", "Pakistan", 3, 2, [](Canvas &c) { c.svg("Flag_of_Pakistan.svg"); }},
    {"PL", "POL", "Poland", 8, 5, [](Canvas &c) { c.horizontalStripes({kWhite, 0xffdc143c}); }},
    {"PN", "PCN", "Pitcairn Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Pitcairn_Islands.svg"); }},
    {"PR", "PRI", "Puerto Rico", 3, 2, [](Canvas &c) { c.svg("Flag_of_Puerto_Rico.svg"); }},
    {"PS", "PSE", "Palestine", 6, 3,
     [](Canvas &c) {
         c.horizontalStripes({kBlack, kWhite, 0xff007a3d});
         c.polygon({QPointF(0, 0), QPointF(2, 1.5), QPointF(0, 3)}, 0xffce1126);
     }},
    {"PT", "PRT", "Portugal", 600, 400, [](Canvas &c) { c.svg("Flag_of_Portugal.svg"); }},
    {"PW", "PLW", "Palau", 8, 5, [](Canvas &c) { c.svg("Flag_of_Palau.svg"); }},
    {"PY", "PRY", "Paraguay", 20, 11, [](Canvas &c) { c.svg("Flag_of_Paraguay.svg"); }},
    {"QA", "QAT", "Qatar", 28, 11, [](Canvas &c) { c.svg("Flag_of_Qatar.svg"); }},
    {"RO", "ROU", "Romania", 3, 2, [](Canvas &c) { c.verticalStripes({0xff002b7f, 0xfffcd116, 0xffce1126}); }},
    {"RS", "SRB", "Serbia", 3, 2, [](Canvas &c) { c.svg("Flag_of_Serbia.svg"); }},
    {"RU", "RUS", "Russia", 3, 2, [](Canvas &c) { c.horizontalStripes({kWhite, 0xff0039a6, 0xffd52b1e}); }},
    {"RW", "RWA", "Rwanda", 3, 2, [](Canvas &c) { c.svg("Flag_of_Rwanda.svg"); }},
    {"SA", "SAU", "Saudi Arabia", 900, 600, [](Canvas &c) { c.svg("Flag_of_Saudi_Arabia.svg"); }},
    {"SB", "SLB", "Solomon Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Solomon_Islands.svg"); }},
    {"SC", "SYC", "Seychelles", 2, 1, [](Canvas &c) { c.svg("Flag_of_Seychelles.svg"); }},
    {"SD", "SDN", "Sudan", 2, 1, [](Canvas &c) { c.svg("Flag_of_Sudan.svg"); }},
    {"SE", "SWE", "Sweden", 16, 10, [](Canvas &c) { c.nordicCross(0xff006aa7, 0xfffecc02, 5, 2); }},
    {"SG", "SGP", "Singapore", 3, 2, [](Canvas &c) { c.svg("Flag_of_Singapore.svg"); }},
    {"SH", "SHN", "Saint Helena, Ascension and Tristan da Cunha", 2, 1, [](Canvas &c) { c.svg("Flag_of_Saint_Helena.svg"); }},
    {"SI", "SVN", "Slovenia", 1200, 600, [](Canvas &c) { c.svg("Flag_of_Slovenia.svg"); }},
    {"SK", "SVK", "Slovakia", 900, 600, [](Canvas &c) { c.svg("Flag_of_Slovakia.svg"); }},
    {"SL", "SLE", "Sierra Leone", 3, 2,
     [](Canvas &c) { c.horizontalStripes({0xff1eb53a, kWhite, 0xff0072c6}); }},
    {"SM", "SMR", "San Marino", 4, 3, [](Canvas &c) { c.svg("Flag_of_San_Marino.svg"); }},
    {"SN", "SEN", "Senegal", 900, 600, [](Canvas &c) { c.svg("Flag_of_Senegal.svg"); }},
    {"SO", "SOM", "Somalia", 900, 600, [](Canvas &c) { c.svg("Flag_of_Somalia.svg"); }},
    {"SR", "SUR", "Suriname", 3, 2, [](Canvas &c) { c.svg("Flag_of_Suriname.svg"); }},
    {"SS", "SSD", "South Sudan", 2, 1, [](Canvas &c) { c.svg("Flag_of_South_Sudan.svg"); }},
    {"ST", "STP", "São Tomé and Príncipe", 2, 1, [](Canvas &c) { c.svg("Flag_of_São_Tomé_and_Príncipe.svg"); }},
    {"SV", "SLV", "El Salvador", 335, 189, [](Canvas &c) { c.svg("Flag_of_El_Salvador.svg"); }},
    {"SX", "SXM", "Sint Maarten", 3, 2, [](Canvas &c) { c.svg("Flag_of_Sint_Maarten.svg"); }},
    {"SY", "SYR", "Syria", 3, 2, [](Canvas &c) { c.svg("Flag_of_Syria_(2025-).svg"); }},
    {"SZ", "SWZ", "Eswatini", 3, 2, [](Canvas &c) { c.svg("Flag_of_Eswatini.svg"); }},
    {"TC", "TCA", "Turks and Caicos Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_Turks_and_Caicos_Islands.svg"); }},
    {"TD", "TCD", "Chad", 3, 2, [](Canvas &c) { c.verticalStripes({0xff002664, 0xfffecb00, 0xffc60c30}); }},
    {"TF", "ATF", "French Southern Territories", 3, 2, [](Canvas &c) { c.svg("Flag_of_the_French_Southern_and_Antarctic_Lands.svg"); }},
    {"TG", "TGO", "Togo", 101127, 62500, [](Canvas &c) { c.svg("Flag_of_Togo.svg"); }},
    {"TH", "THA", "Thailand", 3, 2,
     [](Canvas &c) { c.horizontalStripes({0xffa51931, kWhite, 0xff2d2a4a, kWhite, 0xffa51931}, {1, 1, 2, 1, 1}); }},
    {"TJ", "TJK", "Tajikistan", 82677, 41338, [](Canvas &c) { c.svg("Flag_of_Tajikistan.svg"); }},
    {"TK", "TKL", "Tokelau", 2, 1, [](Canvas &c) { c.svg("Flag_of_Tokelau.svg"); }},
    {"TL", "TLS", "Timor-Leste", 2, 1, [](Canvas &c) { c.svg("Flag_of_East_Timor.svg"); }},
    {"TM", "TKM", "Turkmenistan", 3, 2, [](Canvas &c) { c.svg("Flag_of_Turkmenistan.svg"); }},
    {"TN", "TUN", "Tunisia", 30, 20,
     [](Canvas &c) {
         // In units of a twentieth of the height: the disc is half the height across, the
         // crescent's circles 3/8 and 3/10, and the star sits 1/30 of the length towards the fly.
         c.rect(0, 0, 30, 20, 0xffe70013);
         c.disc(15, 10, 5, kWhite);
         c.disc(15, 10, 3.75, 0xffe70013);
         c.disc(16, 10, 3, kWhite);
         c.star(16, 10, 2.25, 0xffe70013, 180);
     }},
    {"TO", "TON", "Tonga", 2, 1, [](Canvas &c) { c.svg("Flag_of_Tonga.svg"); }},
    {"TR", "TUR", "Türkiye", 120, 80,
     [](Canvas &c) {
         // The Turkish Flag Law in units of G = 80 (the height): the outer circle of the crescent
         // is G/2 across with its centre G/2 from the hoist, the inner one 2G/5 across and G/16
         // further on, and the star's circle G/4 across, starting G/3 beyond the inner circle's
         // hoist edge. One point of the star faces the hoist.
         const double g = 80;
         c.rect(0, 0, 120, 80, 0xffe30a17);
         c.disc(g / 2, g / 2, g / 4, kWhite);
         c.disc(g / 2 + g / 16, g / 2, g / 5, 0xffe30a17);
         const double starLeft = g / 2 + g / 16 - g / 5 + g / 3;
         c.star(starLeft + g / 8, g / 2, g / 8, kWhite, 180);
     }},
    {"TT", "TTO", "Trinidad and Tobago", 5, 3, [](Canvas &c) { c.svg("Flag_of_Trinidad_and_Tobago.svg"); }},
    {"TV", "TUV", "Tuvalu", 2, 1, [](Canvas &c) { c.svg("Flag_of_Tuvalu.svg"); }},
    {"TW", "TWN", "Taiwan", 3, 2, [](Canvas &c) { c.svg("Flag_of_the_Republic_of_China.svg"); }},
    {"TZ", "TZA", "Tanzania", 3, 2, [](Canvas &c) { c.svg("Flag_of_Tanzania.svg"); }},
    {"UA", "UKR", "Ukraine", 3, 2, [](Canvas &c) { c.horizontalStripes({0xff0057b7, 0xffffd700}); }},
    {"UG", "UGA", "Uganda", 3, 2, [](Canvas &c) { c.svg("Flag_of_Uganda.svg"); }},
    {"US", "USA", "United States", 190, 100,
     [](Canvas &c) {
         // Executive Order 10834 in units of a hundredth of the hoist: 13 stripes, a union 7/13
         // high and 76 wide, and 50 stars 6.16 across in rows 5.4 apart, columns 6.3 apart.
         c.horizontalStripes({0xffb22234, kWhite, 0xffb22234, kWhite, 0xffb22234, kWhite, 0xffb22234, kWhite,
                              0xffb22234, kWhite, 0xffb22234, kWhite, 0xffb22234});
         c.rect(0, 0, 76, 700.0 / 13, 0xff3c3b6e);
         for (int row = 0; row < 9; ++row) {
             for (int column = row % 2; column < 11; column += 2)
                 c.star(6.3 + 6.3 * column, 5.4 + 5.4 * row, 3.08, kWhite);
         }
     }},
    {"UY", "URY", "Uruguay", 3, 2, [](Canvas &c) { c.svg("Flag_of_Uruguay.svg"); }},
    {"UZ", "UZB", "Uzbekistan", 2, 1, [](Canvas &c) { c.svg("Flag_of_Uzbekistan.svg"); }},
    {"VA", "VAT", "Vatican City", 1, 1, [](Canvas &c) { c.svg("Flag_of_Vatican_City_(2023–present).svg"); }},
    {"VC", "VCT", "Saint Vincent and the Grenadines", 3, 2, [](Canvas &c) { c.svg("Flag_of_Saint_Vincent_and_the_Grenadines.svg"); }},
    {"VE", "VEN", "Venezuela", 3, 2, [](Canvas &c) { c.svg("Flag_of_Venezuela.svg"); }},
    {"VG", "VGB", "British Virgin Islands", 2, 1, [](Canvas &c) { c.svg("Flag_of_the_British_Virgin_Islands.svg"); }},
    {"VI", "VIR", "United States Virgin Islands", 3, 2, [](Canvas &c) { c.svg("Flag_of_the_United_States_Virgin_Islands.svg"); }},
    {"VN", "VNM", "Vietnam", 900, 600, [](Canvas &c) { c.svg("Flag_of_Vietnam.svg"); }},
    {"VU", "VUT", "Vanuatu", 5, 3, [](Canvas &c) { c.svg("Flag_of_Vanuatu.svg"); }},
    {"WS", "WSM", "Samoa", 2, 1, [](Canvas &c) { c.svg("Flag_of_Samoa.svg"); }},
    {"YE", "YEM", "Yemen", 3, 2, [](Canvas &c) { c.horizontalStripes({0xffce1126, kWhite, kBlack}); }},
    {"ZA", "ZAF", "South Africa", 3, 2, [](Canvas &c) { c.svg("Flag_of_South_Africa.svg"); }},
    {"ZM", "ZMB", "Zambia", 3, 2, [](Canvas &c) { c.svg("Flag_of_Zambia.svg"); }},
    {"ZW", "ZWE", "Zimbabwe", 2, 1, [](Canvas &c) { c.svg("Flag_of_Zimbabwe.svg"); }},
};

constexpr int kFlagCount = int(sizeof(kFlags) / sizeof(kFlags[0]));

// Other official flags of a country, apart from its national flag, named by a lower-case variant.
struct VariantFlag {
    const char *variant;
    Flag flag;
};

const VariantFlag kVariantFlags[] = {
    // Proclaimed under the Flags Act 1953 in 1995, 2:3, black over red with a yellow disc in the
    // centre. The proclamation gives no diameter; the disc is half the height, as the flag is made
    // and as the vector on Wikimedia Commons (not public domain, so not used here) draws it. The
    // Commonwealth has held its copyright since 2022 and lets anyone reproduce it free of charge,
    // provided it is shown with respect.
    {"aboriginal",
     {"AU", "AUS", "Australian Aboriginal Flag", 3, 2,
      [](Canvas &c) {
          c.horizontalStripes({kBlack, 0xffcc0000});
          c.disc(1.5, 1, 0.5, 0xffffff00);
      }}},
};

constexpr int kVariantCount = int(sizeof(kVariantFlags) / sizeof(kVariantFlags[0]));

// Territories whose official flag is that of the country they belong to. Some have local flags
// too, which are not official.
struct Alias {
    const char *alpha2;
    const char *alpha3;
    const char *name;
    const char *flag; // alpha-2 code of the country whose flag is flown
};

// Sorted by alpha2.
const Alias kAliases[] = {
    {"BL", "BLM", "Saint Barthélemy", "FR"},
    {"BQ", "BES", "Caribbean Netherlands", "NL"},
    {"BV", "BVT", "Bouvet Island", "NO"},
    {"CC", "CCK", "Cocos (Keeling) Islands", "AU"},
    {"CX", "CXR", "Christmas Island", "AU"},
    {"GF", "GUF", "French Guiana", "FR"},
    {"GP", "GLP", "Guadeloupe", "FR"},
    {"HM", "HMD", "Heard Island and McDonald Islands", "AU"},
    {"MF", "MAF", "Saint Martin", "FR"},
    {"MQ", "MTQ", "Martinique", "FR"},
    {"NC", "NCL", "New Caledonia", "FR"},
    {"PM", "SPM", "Saint Pierre and Miquelon", "FR"},
    {"RE", "REU", "Réunion", "FR"},
    {"SJ", "SJM", "Svalbard and Jan Mayen", "NO"},
    {"UM", "UMI", "United States Minor Outlying Islands", "US"},
    {"WF", "WLF", "Wallis and Futuna", "FR"},
    {"YT", "MYT", "Mayotte", "FR"},
};

constexpr int kAliasCount = int(sizeof(kAliases) / sizeof(kAliases[0]));
// Flags of the subdivisions of a country, by ISO 3166-2 code. Northern Ireland (GB-NIR) has had no
// official flag of its own since 1972 and is left out.
const Flag kSubdivisions[] = {
    {"GB-ENG", "", "England", 5, 3, [](Canvas &c) { c.svg("Flag_of_England.svg"); }},
    {"GB-SCT", "", "Scotland", 5, 3, [](Canvas &c) { c.svg("Flag_of_Scotland.svg"); }},
    {"GB-WLS", "", "Wales", 5, 3, [](Canvas &c) { c.svg("Flag_of_Wales.svg"); }},
};

constexpr int kSubdivisionCount = int(sizeof(kSubdivisions) / sizeof(kSubdivisions[0]));
constexpr int kSubdivisionBase = kFlagCount + kVariantCount;
constexpr int kAliasBase = kSubdivisionBase + kSubdivisionCount;

int lookupNational(QStringView code);

// Indices up to kFlagCount are national flags, then come the variants, the subdivisions and the
// aliases.
const Flag &flagAt(int index) {
    if (index < kFlagCount)
        return kFlags[index];
    if (index < kSubdivisionBase)
        return kVariantFlags[index - kFlagCount].flag;
    if (index < kAliasBase)
        return kSubdivisions[index - kSubdivisionBase];
    return kFlags[lookupNational(QString::fromLatin1(kAliases[index - kAliasBase].flag))];
}

int lookupNational(QStringView code) {
    const QString upper = code.toString().toUpper();
    if (upper.size() == 2) {
        const QByteArray key = upper.toLatin1();
        const Flag *end = kFlags + kFlagCount;
        const Flag *it = std::lower_bound(
            kFlags, end, key, [](const Flag &f, const QByteArray &k) { return qstrcmp(f.alpha2, k.constData()) < 0; });
        return it != end && key == it->alpha2 ? int(it - kFlags) : -1;
    }
    if (upper.size() == 3) {
        for (int i = 0; i < kFlagCount; ++i) {
            if (upper == QLatin1String(kFlags[i].alpha3))
                return i;
        }
    }
    return -1;
}

int lookup(QStringView code) {
    const int national = lookupNational(code);
    if (national >= 0)
        return national;
    for (int i = 0; i < kAliasCount; ++i) {
        if (code.compare(QLatin1String(kAliases[i].alpha2), Qt::CaseInsensitive) == 0 ||
            code.compare(QLatin1String(kAliases[i].alpha3), Qt::CaseInsensitive) == 0)
            return kAliasBase + i;
    }
    for (int i = 0; i < kSubdivisionCount; ++i) {
        if (code.compare(QLatin1String(kSubdivisions[i].alpha2), Qt::CaseInsensitive) == 0)
            return kSubdivisionBase + i;
    }
    return -1;
}

int lookupBuiltIn(QStringView code, QStringView variant) {
    if (variant.isEmpty())
        return lookup(code);
    const int national = lookupNational(code);
    if (national < 0)
        return -1;
    for (int i = 0; i < kVariantCount; ++i) {
        if (qstrcmp(kVariantFlags[i].flag.alpha2, kFlags[national].alpha2) == 0 &&
            variant.compare(QLatin1String(kVariantFlags[i].variant), Qt::CaseInsensitive) == 0)
            return kFlagCount + i;
    }
    return -1;
}

Canvas canvasOf(int index) {
    const Flag &flag = flagAt(index);
    Canvas canvas(flag.width, flag.height);
    flag.build(canvas);
    return canvas;
}

QByteArray svgFile(const char *file) {
    static const bool registered = (initFlagResources(), true);
    Q_UNUSED(registered);
    QFile f(QStringLiteral(":/nt/flags/") + QString::fromUtf8(file));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// The SVG file of a flag with its root element's size set to \a size. A viewBox from the original
// width and height is added if the file has none, so that the drawing scales with the new size.
QByteArray resizedSvg(QByteArray svg, const QSize &size) {
    const qsizetype begin = svg.indexOf("<svg");
    const qsizetype end = begin < 0 ? -1 : svg.indexOf('>', begin);
    if (end < 0)
        return QByteArray();
    QByteArray root = svg.mid(begin, end - begin);
    const auto attribute = [&root](const char *name) {
        const QByteArray key = QByteArray(" ") + name + "=\"";
        const qsizetype at = root.indexOf(key);
        if (at < 0)
            return QByteArray();
        const qsizetype from = at + key.size();
        const QByteArray value = root.mid(from, root.indexOf('"', from) - from);
        root.remove(at, key.size() + value.size() + 1);
        return value;
    };
    const QByteArray width = attribute("width");
    const QByteArray height = attribute("height");
    QByteArray viewBox = attribute("viewBox");
    attribute("preserveAspectRatio"); // replaced below; an attribute may appear only once
    if (viewBox.isEmpty())
        viewBox = "0 0 " + width + ' ' + height;
    root += " width=\"" + QByteArray::number(size.width()) + "\" height=\"" + QByteArray::number(size.height()) +
            "\" viewBox=\"" + viewBox + "\" preserveAspectRatio=\"none\"";
    return svg.replace(begin, end - begin, root);
}

// Coordinates are written to a ten-thousandth of a unit, which is far below a pixel and hides the
// last bits of sin() and cos() that differ between platforms.
// The proportions of an SVG flag from its root element's width and height, or its viewBox if they
// are missing or not plain numbers, as the smallest whole width and height with that ratio.
bool svgProportions(const QByteArray &svg, int &width, int &height) {
    const qsizetype begin = svg.indexOf("<svg");
    const qsizetype end = begin < 0 ? -1 : svg.indexOf('>', begin);
    if (end < 0)
        return false;
    const QByteArray root = svg.mid(begin, end - begin);
    const auto attribute = [&root](const char *name) {
        const QByteArray key = QByteArray(" ") + name + "=\"";
        const qsizetype at = root.indexOf(key);
        if (at < 0)
            return QByteArray();
        const qsizetype from = at + key.size();
        return root.mid(from, root.indexOf('"', from) - from).trimmed();
    };
    const auto plain = [](QByteArray v, double &out) {
        if (v.endsWith("px"))
            v.chop(2);
        bool ok = false;
        out = v.toDouble(&ok);
        return ok && out > 0;
    };
    double w = 0;
    double h = 0;
    if (!plain(attribute("width"), w) || !plain(attribute("height"), h)) {
        const QList<QByteArray> box = attribute("viewBox").simplified().replace(',', ' ').split(' ');
        if (box.size() != 4 || !plain(box.at(2), w) || !plain(box.at(3), h))
            return false;
    }
    const qint64 W = qRound64(w * 1000);
    const qint64 H = qRound64(h * 1000);
    const qint64 divisor = std::gcd(W, H);
    if (divisor <= 0 || W / divisor > INT_MAX || H / divisor > INT_MAX)
        return false;
    width = int(W / divisor);
    height = int(H / divisor);
    return true;
}

// Flags that a program supplies with QCountryFlag::registerFlag(). Entries are never removed, so a
// QCountryFlag's index stays valid; registering the same flag again replaces its artwork.
struct Registered {
    QString code;    // upper case
    QString variant; // lower case; empty for the flag of a country or subdivision itself
    QString name;
    QByteArray svg;
    int width = 0;
    int height = 0;
};

QMutex &registryMutex() {
    static QMutex mutex;
    return mutex;
}

std::vector<Registered> &registry() {
    static std::vector<Registered> flags;
    return flags;
}

constexpr int kRegisteredBase = kAliasBase + kAliasCount;

bool isAlias(int index) { return index >= kAliasBase && index < kRegisteredBase; }

Registered registeredAt(int index) {
    const QMutexLocker locker(&registryMutex());
    return registry().at(std::size_t(index - kRegisteredBase));
}

int lookupRegistered(QStringView code, QStringView variant) {
    const QMutexLocker locker(&registryMutex());
    const std::vector<Registered> &flags = registry();
    for (std::size_t i = 0; i < flags.size(); ++i) {
        if (code.compare(flags[i].code, Qt::CaseInsensitive) == 0 &&
            variant.compare(flags[i].variant, Qt::CaseInsensitive) == 0)
            return kRegisteredBase + int(i);
    }
    return -1;
}

int lookup(QStringView code, QStringView variant) {
    const int builtIn = lookupBuiltIn(code, variant);
    if (builtIn >= 0)
        return builtIn;
    // A registered flag is found by its alpha-2 code; an alpha-3 code of a known country maps to it.
    const int national = code.size() == 3 ? lookupNational(code) : -1;
    return lookupRegistered(national >= 0 ? QString::fromLatin1(kFlags[national].alpha2) : code.toString(), variant);
}

QByteArray number(double value) {
    const double rounded = double(qRound64(value * 10000)) / 10000;
    return QByteArray::number(rounded == 0 ? 0.0 : rounded, 'g', 12);
}

QByteArray colorName(QRgb rgb) { return QColor(rgb).name(QColor::HexRgb).toLatin1(); }

} // namespace

/*!
    \module NtFlags
    \title Nt Flags C++ Classes
    \brief Draws the flags of the world's countries as images, SVG or painter output.
    \cmaketarget Nt::Flags

    Nt Flags draws national flags from a description of each one in code, not from stored
    pictures: stripes, crosses, triangles and discs measured in the units of the country's own
    construction sheet. QCountryFlag looks a flag up by its ISO 3166 code or QLocale::Territory
    and draws it as a QImage, an SVG document or with a QPainter, at any size. Qt has no such
    module. It needs Nt Core and Nt GUI. See \l{Using Nt Flags} for an overview.
*/

/*!
    \class QCountryFlag
    \inmodule NtFlags
    \brief The QCountryFlag class draws the national flag of a country.
    \since 6.1

    Construct a QCountryFlag from an ISO 3166-1 code or a QLocale::Territory, then draw it at any
    size:

    \code
    QCountryFlag flag("SE");
    flag.toImage(64).save(QStringLiteral("sweden.png"));

    QPainter painter(&image);
    QCountryFlag(QLocale::Japan).paint(&painter, QRectF(8, 8, 48, 32));
    \endcode

    A flag is either built from simple shapes in the units of its official construction sheet, or
    drawn with QSvgRenderer from an SVG file from Wikimedia Commons, kept unchanged in
    \c third_party/flag-emblems with its source; every flag with an emblem, such as a coat of arms,
    is of the second kind. Either way toImage(), toSvg() and paint() agree and stay sharp at any
    size. No flag is approximated. All these files are in the public domain except the flag of
    Oman, which is under the Open Government Licence - Oman 1.0: a program that draws it should
    acknowledge it as \l{Using Nt Flags} describes. proportions() gives the width and height ratio,
    and paint() stretches the flag to fill the target rectangle; use imageSize() or proportions()
    to keep the ratio. A country with separate civil and state flags gets its civil flag.

    A territory whose official flag is that of the country it belongs to, such as Guadeloupe or
    Svalbard, has that flag: isoCode() and name() are the territory's, and flagIsoCode() says whose
    flag it is.

    Subdivisions with flags of their own are constructed by their ISO 3166-2 code, such as
    \c{QCountryFlag("GB-ENG")} for England, and listed by subdivisions().

    A program can add flags that Nt Flags does not include, with artwork it has the right to use,
    by registering them with registerFlag().

    Some countries have other official flags besides the national one, such as the Australian
    Aboriginal Flag; construct those with a variant name, listed by variants():

    \code
    QCountryFlag aboriginal("AU", u"aboriginal");
    \endcode

    A QCountryFlag is a small value; copying it is cheap, and two flags compare equal if they
    belong to the same country. A default-constructed QCountryFlag, or one for a code that has no
    flag, is null: isNull() returns \c true and it draws nothing.
    availableIsoCodes() lists the countries that have a flag.

    \differences
    Qt has no flag class; QCountryFlag is an Nt addition. Only part of the world's flags is
    available so far; see availableIsoCodes(). Nt's QLocale::Territory names fewer territories
    than Qt's, so use the ISO code constructor for the others.
    \enddifferences

    \sa {Using Nt Flags}
*/

/*!
    \fn QCountryFlag::QCountryFlag()

    Constructs a null flag.

    \sa isNull()
*/

/*!
    Constructs the flag of \a territory. The flag is null if \a territory has none, such as
    QLocale::AnyTerritory or QLocale::World.
*/
QCountryFlag::QCountryFlag(QLocale::Territory territory) {
    if (territory != QLocale::AnyTerritory)
        m_index = lookup(QLocale::territoryToCode(territory), QStringView());
}

/*!
    Constructs the flag of the country whose ISO 3166-1 alpha-2 or alpha-3 code is \a isoCode,
    such as \c{"FR"} or \c{"FRA"}, or of the subdivision whose ISO 3166-2 code it is, such as
    \c{"GB-SCT"}, in upper or lower case. With an empty \a variant this is the
    national flag; otherwise it is the country's other official flag of that name, such as
    \c{"aboriginal"} for Australia. Flags a program registered with registerFlag() are found too.
    The flag is null if there is no such flag.

    \sa variants(), registerFlag()
*/
QCountryFlag::QCountryFlag(QStringView isoCode, QStringView variant) : m_index(lookup(isoCode, variant)) {}

/*!
    \fn QCountryFlag::QCountryFlag(const char *isoCode, QStringView variant)
    \overload

    Constructs the flag \a variant of the country whose ISO 3166-1 code is \a isoCode, in
    Latin-1.
*/

/*!
    \fn bool QCountryFlag::isNull() const

    Returns \c true if this flag belongs to no country; otherwise returns \c false.
*/

/*!
    Returns the ISO 3166-1 alpha-2 code of the country, such as \c{"FR"}, or the ISO 3166-2 code
    of a subdivision, such as \c{"GB-WLS"}. Returns an empty string for a null flag.

    \sa isoCode3()
*/
QString QCountryFlag::isoCode() const {
    if (m_index >= kRegisteredBase)
        return registeredAt(m_index).code;
    if (isAlias(m_index))
        return QString::fromLatin1(kAliases[m_index - kAliasBase].alpha2);
    return isNull() ? QString() : QString::fromLatin1(flagAt(m_index).alpha2);
}

/*!
    Returns the ISO 3166-1 alpha-2 code of the country whose flag this is: isoCode() for a country
    with a flag of its own, or the code of the country a territory belongs to if the territory
    flies that country's flag, such as \c{"FR"} for Guadeloupe (\c{"GP"}). Returns an empty
    string for a null flag.

    \sa isoCode()
*/
QString QCountryFlag::flagIsoCode() const {
    if (m_index >= kRegisteredBase)
        return registeredAt(m_index).code;
    return isNull() ? QString() : QString::fromLatin1(flagAt(m_index).alpha2);
}

/*!
    Returns the ISO 3166-1 alpha-3 code of the country, such as \c{"FRA"}, or an empty string for
    a null flag.

    \sa isoCode()
*/
QString QCountryFlag::isoCode3() const {
    if (m_index >= kRegisteredBase) {
        const QString code = registeredAt(m_index).code;
        const int builtIn = code.size() == 2 ? lookup(code) : -1;
        return builtIn >= 0 ? QCountryFlag(code).isoCode3() : QString();
    }
    if (isAlias(m_index))
        return QString::fromLatin1(kAliases[m_index - kAliasBase].alpha3);
    return isNull() ? QString() : QString::fromLatin1(flagAt(m_index).alpha3);
}

/*!
    Returns the short English name of the country, such as \c{"France"}, or for a variant the
    name of the flag, such as \c{"Australian Aboriginal Flag"}. Returns an empty string for a
    null flag.
*/
QString QCountryFlag::name() const {
    if (m_index >= kRegisteredBase) {
        const Registered flag = registeredAt(m_index);
        if (!flag.name.isEmpty())
            return flag.name;
        const int builtIn = lookup(flag.code);
        return builtIn >= 0 ? QCountryFlag(flag.code).name() : flag.code;
    }
    if (isAlias(m_index))
        return QString::fromUtf8(kAliases[m_index - kAliasBase].name);
    return isNull() ? QString() : QString::fromUtf8(flagAt(m_index).name);
}

/*!
    Returns the territory of the country (see isoCode()), or QLocale::AnyTerritory if
    QLocale::Territory does not name it or the flag is null.
*/
QLocale::Territory QCountryFlag::territory() const {
    return isNull() ? QLocale::AnyTerritory : QLocale::codeToTerritory(QStringView(isoCode()).left(2));
}

/*!
    Returns the official proportions of the flag as the smallest whole width and height with that
    ratio, such as 3 x 2 for France or 37 x 28 for Denmark. Returns an empty size for a null flag.
*/
QSize QCountryFlag::proportions() const {
    if (isNull())
        return QSize();
    if (m_index >= kRegisteredBase) {
        const Registered flag = registeredAt(m_index);
        return QSize(flag.width, flag.height);
    }
    const Flag &flag = flagAt(m_index);
    const int divisor = std::gcd(flag.width, flag.height);
    return QSize(flag.width / divisor, flag.height / divisor);
}

/*!
    Returns the size of the image toImage() makes for \a height pixels: the width keeps the
    official proportions, rounded to whole pixels. Returns an empty size for a null flag or a
    \a height that is not positive.
*/
QSize QCountryFlag::imageSize(int height) const {
    if (isNull() || height <= 0)
        return QSize();
    const QSize ratio = proportions();
    return QSize(std::max(1, qRound(double(height) * ratio.width() / ratio.height())), height);
}

/*!
    Returns the flag as an image \a height pixels high, of imageSize() pixels. Returns a null
    image for a null flag.

    \sa toSvg(), paint()
*/
QImage QCountryFlag::toImage(int height) const {
    const QSize size = imageSize(height);
    if (size.isEmpty())
        return QImage();
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    paint(&painter, QRectF(0, 0, size.width(), size.height()));
    painter.end();
    return image;
}

/*!
    Returns the flag as an SVG document whose nominal size is \a height pixels high and keeps the
    official proportions. The document scales freely. Returns an empty byte array for a null flag.

    \sa toImage()
*/
QByteArray QCountryFlag::toSvg(int height) const {
    const QSize size = imageSize(height);
    if (size.isEmpty())
        return QByteArray();
    if (m_index >= kRegisteredBase)
        return resizedSvg(registeredAt(m_index).svg, size);
    const Canvas canvas = canvasOf(m_index);
    if (!canvas.shapes().empty() && canvas.shapes().front().kind == Shape::Svg)
        return resizedSvg(svgFile(canvas.shapes().front().file), size);
    QByteArray svg = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                     "<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" width=\"" +
                     QByteArray::number(size.width()) + "\" height=\"" + QByteArray::number(size.height()) +
                     "\" viewBox=\"0 0 " + number(canvas.width()) + ' ' + number(canvas.height()) + "\">\n";
    svg += "<title>" + QByteArray(flagAt(m_index).name) + "</title>\n";
    for (const Shape &shape : canvas.shapes()) {
        const QByteArray fill = "fill=\"" + colorName(shape.color) + '"';
        switch (shape.kind) {
        case Shape::Rect: {
            const QPointF a = shape.points.at(0);
            const QPointF b = shape.points.at(1);
            svg += "<rect x=\"" + number(a.x()) + "\" y=\"" + number(a.y()) + "\" width=\"" + number(b.x() - a.x()) +
                   "\" height=\"" + number(b.y() - a.y()) + "\" " + fill + "/>\n";
            break;
        }
        case Shape::Polygon: {
            svg += "<polygon points=\"";
            bool first = true;
            for (const QPointF &p : shape.points) {
                if (!first)
                    svg += ' ';
                svg += number(p.x()) + ',' + number(p.y());
                first = false;
            }
            svg += "\" fill-rule=\"evenodd\" " + fill + "/>\n";
            break;
        }
        case Shape::Disc:
            svg += "<circle cx=\"" + number(shape.points.at(0).x()) + "\" cy=\"" + number(shape.points.at(0).y()) +
                   "\" r=\"" + number(shape.points.at(1).x()) + "\" " + fill + "/>\n";
            break;
        case Shape::Svg: // the whole flag, returned above
            break;
        }
    }
    svg += "</svg>\n";
    return svg;
}

/*!
    Draws the flag with \a painter, stretched to fill \a target. Does nothing for a null flag.
    The painter's state is restored afterwards.

    \sa proportions(), toImage()
*/
void QCountryFlag::paint(QPainter *painter, const QRectF &target) const {
    if (isNull() || !painter || target.isEmpty())
        return;
    if (m_index >= kRegisteredBase) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        QSvgRenderer renderer(registeredAt(m_index).svg);
        renderer.render(painter, target);
        painter->restore();
        return;
    }
    const Canvas canvas = canvasOf(m_index);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (!canvas.shapes().empty() && canvas.shapes().front().kind == Shape::Svg) {
        // Rendered straight into the target, not through the canvas units, which can be as small
        // as 3 x 2: Nt SVG draws at the size of the bounds it is given.
        QSvgRenderer renderer(svgFile(canvas.shapes().front().file));
        renderer.render(painter, target);
        painter->restore();
        return;
    }
    painter->setPen(Qt::NoPen);
    painter->translate(target.topLeft());
    painter->scale(target.width() / canvas.width(), target.height() / canvas.height());
    for (const Shape &shape : canvas.shapes()) {
        painter->setBrush(QColor(shape.color));
        switch (shape.kind) {
        case Shape::Rect:
            painter->drawRect(QRectF(shape.points.at(0), shape.points.at(1)));
            break;
        case Shape::Polygon:
            painter->drawPolygon(shape.points.data(), int(shape.points.size()), Qt::OddEvenFill);
            break;
        case Shape::Disc: {
            const double r = shape.points.at(1).x();
            painter->drawEllipse(shape.points.at(0), r, r);
            break;
        }
        case Shape::Svg: // the whole flag, drawn above
            break;
        }
    }
    painter->restore();
}

/*!
    Returns the name of this variant of the country's flags, such as \c{"aboriginal"}, or an empty
    string for a national flag or a null flag.

    \sa variants()
*/
QString QCountryFlag::variant() const {
    if (m_index >= kRegisteredBase)
        return registeredAt(m_index).variant;
    if (m_index < kFlagCount || m_index >= kSubdivisionBase)
        return QString();
    return QString::fromLatin1(kVariantFlags[m_index - kFlagCount].variant);
}

/*!
    Returns the names of the official flags of the country whose ISO 3166-1 code is \a isoCode
    other than its national flag, such as \c{"aboriginal"} for Australia. Returns an empty list if
    there are none.

    \sa variant()
*/
QStringList QCountryFlag::variants(QStringView isoCode) {
    QStringList names;
    const int national = lookupNational(isoCode);
    if (national < 0)
        return names;
    for (const VariantFlag &v : kVariantFlags) {
        if (qstrcmp(v.flag.alpha2, kFlags[national].alpha2) == 0)
            names.append(QString::fromLatin1(v.variant));
    }
    const QMutexLocker locker(&registryMutex());
    for (const Registered &flag : registry()) {
        if (!flag.variant.isEmpty() && flag.code == QLatin1String(kFlags[national].alpha2))
            names.append(flag.variant);
    }
    return names;
}

/*!
    Returns the ISO 3166-2 codes of the subdivisions of the country whose ISO 3166-1 code is
    \a isoCode that have a flag of their own, such as \c{"GB-ENG"}, \c{"GB-SCT"} and
    \c{"GB-WLS"} for the United Kingdom. Returns an empty list if there are none.

    \sa isoCode()
*/
QStringList QCountryFlag::subdivisions(QStringView isoCode) {
    QStringList codes;
    const int national = lookupNational(isoCode);
    if (national < 0)
        return codes;
    const QByteArray prefix = QByteArray(kFlags[national].alpha2) + '-';
    for (const Flag &flag : kSubdivisions) {
        if (QByteArray(flag.alpha2).startsWith(prefix))
            codes.append(QString::fromLatin1(flag.alpha2));
    }
    const QMutexLocker locker(&registryMutex());
    for (const Registered &flag : registry()) {
        if (flag.variant.isEmpty() && flag.code.startsWith(QLatin1String(prefix)) && !codes.contains(flag.code))
            codes.append(flag.code);
    }
    return codes;
}

/*!
    Returns the ISO 3166-1 alpha-2 codes of the countries and territories that have a flag, in
    alphabetical order. A territory that flies the flag of the country it belongs to is included.

    \sa flagIsoCode()
*/
QStringList QCountryFlag::availableIsoCodes() {
    QStringList codes;
    codes.reserve(kFlagCount + kAliasCount);
    for (const Flag &flag : kFlags)
        codes.append(QString::fromLatin1(flag.alpha2));
    for (const Alias &alias : kAliases)
        codes.append(QString::fromLatin1(alias.alpha2));
    const QMutexLocker locker(&registryMutex());
    for (const Registered &flag : registry()) {
        if (flag.variant.isEmpty() && flag.code.size() == 2 && !codes.contains(flag.code))
            codes.append(flag.code);
    }
    codes.sort();
    return codes;
}

/*!
    \since 6.1

    Registers \a svg, an SVG document, as the flag \a variant of the country or territory whose
    ISO 3166-1 alpha-2 code is \a isoCode, or of the subdivision whose ISO 3166-2 code it is, and
    returns \c true. With an empty \a variant it is the flag of the country or subdivision itself.
    \a name is what name() returns; if it is empty, name() returns the country's name.

    This lets a program draw a flag that Nt Flags does not include, such as one whose design needs
    permission to reproduce, with artwork the program has the right to use:

    \code
    QFile file(QStringLiteral(":/flags/torres-strait.svg")); // used with the copyright holder's permission
    if (file.open(QIODevice::ReadOnly))
        QCountryFlag::registerFlag(u"AU", u"torres-strait", file.readAll(), QStringLiteral("Torres Strait Islander Flag"));
    QCountryFlag flag("AU", u"torres-strait");
    \endcode

    A registered flag is drawn with QSvgRenderer; its proportions come from the width and height of
    the document's root element, or its viewBox. Registering the same flag again replaces its
    artwork, also for the QCountryFlag objects that already refer to it; a registered flag cannot
    be removed. The flags of Nt Flags take precedence and cannot be replaced.

    Returns \c false, and registers nothing, if \a isoCode is not two letters, optionally followed
    by a hyphen and one to three letters or digits; if \a variant has characters other than
    lower-case letters, digits and hyphens; if Nt Flags already has that flag; or if \a svg is not
    an SVG document that QSvgRenderer can draw. This function is thread-safe.

    \sa variants(), subdivisions(), availableIsoCodes()
*/
bool QCountryFlag::registerFlag(QStringView isoCode, QStringView variant, const QByteArray &svg, const QString &name) {
    const QString code = isoCode.toString().toUpper();
    const auto letter = [](QChar c) { return c >= QLatin1Char('A') && c <= QLatin1Char('Z'); };
    const auto alnum = [&letter](QChar c) { return letter(c) || (c >= QLatin1Char('0') && c <= QLatin1Char('9')); };
    bool valid = code.size() == 2 || (code.size() >= 4 && code.size() <= 6 && code.at(2) == QLatin1Char('-'));
    for (qsizetype i = 0; valid && i < code.size(); ++i)
        valid = i < 2 ? letter(code.at(i)) : i == 2 || alnum(code.at(i));
    for (const QChar c : variant)
        valid = valid && ((c >= QLatin1Char('a') && c <= QLatin1Char('z')) ||
                          (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char('-'));
    if (!valid || lookupBuiltIn(code, variant) >= 0)
        return false;
    int width = 0;
    int height = 0;
    if (!svgProportions(svg, width, height) || !QSvgRenderer(svg).isValid())
        return false;
    const QMutexLocker locker(&registryMutex());
    std::vector<Registered> &flags = registry();
    const auto same = [&](const Registered &f) { return f.code == code && f.variant == variant; };
    const auto it = std::find_if(flags.begin(), flags.end(), same);
    Registered entry{code, variant.toString(), name, svg, width, height};
    if (it != flags.end())
        *it = std::move(entry);
    else
        flags.push_back(std::move(entry));
    return true;
}
