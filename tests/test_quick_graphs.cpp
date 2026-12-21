// MIT License - see LICENSE
//
// Tests for QtGraphs, the 2D part, on the offscreen platform: the theme and its colours, the ticks of the axes, the
// JavaScript API of the series, the layout of GraphsView, the pixels it paints (not those of text, which a build
// without FreeType draws differently) and the clicks on what it shows.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtemporarydir.h>
#include <QtGui/qcolor.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>

#include "qquickgraphs_p.h"

#include <cmath>
#include <cstdio>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool near(double a, double b, double tolerance = 1e-6) { return std::abs(a - b) <= tolerance; }

static bool colorNear(const QColor &c, unsigned rgb, int tolerance = 6) {
    const QColor e = QColor::fromRgb(rgb);
    return std::abs(c.red() - e.red()) <= tolerance && std::abs(c.green() - e.green()) <= tolerance &&
           std::abs(c.blue() - e.blue()) <= tolerance;
}

static QString g_dir;

// A view of 400 x 300 with the scene `body` in an Item.
struct Scene {
    QQuickView view;
    QQuickItem *root = nullptr;

    explicit Scene(const char *body) {
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(400, 300);
        QQmlComponent component(view.engine());
        const QByteArray source =
            QByteArray("import QtQuick\nimport QtGraphs\nItem {\nwidth: 400; height: 300\n") + body + "\n}\n";
        component.setData(source, QUrl::fromLocalFile(g_dir + QStringLiteral("/scene.qml")));
        root = qobject_cast<QQuickItem *>(component.create());
        if (!root) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return;
        }
        root->setParentItem(view.contentItem());
        root->setSize(QSizeF(400, 300));
        view.show();
        QCoreApplication::processEvents();
    }
    ~Scene() { delete root; }

    template <typename T = QObject> T *find(const char *name) const {
        return root ? root->findChild<T *>(QString::fromLatin1(name)) : nullptr;
    }
    QVariant eval(const char *expression) {
        // An object made in the context of the scene, whose property is the expression.
        QQmlComponent component(view.engine());
        component.setData(QByteArray("import QtQuick\nimport QtGraphs\nQtObject { property var result\n"
                                     "Component.onCompleted: result = (") +
                              expression + ")\n}\n",
                          QUrl::fromLocalFile(g_dir + QStringLiteral("/expression.qml")));
        std::unique_ptr<QObject> object(component.create(qmlContext(root)));
        if (!object) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return {};
        }
        return object->property("result");
    }
    QImage grab() {
        QCoreApplication::processEvents();
        return view.grabWindow();
    }
    void mouse(QEvent::Type type, QPointF pos) {
        QMouseEvent e(type, pos, pos, Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view, &e);
    }
    void click(QPointF pos) {
        mouse(QEvent::MouseButtonPress, pos);
        mouse(QEvent::MouseButtonRelease, pos);
    }
};

static void testTheme() {
    Scene s("GraphsTheme { id: t; objectName: \"t\"; colorScheme: GraphsTheme.ColorScheme.Light }\n"
            "GraphsTheme { objectName: \"d\"; colorScheme: GraphsTheme.ColorScheme.Dark;"
            " theme: GraphsTheme.Theme.BlueSeries; grid.mainColor: \"red\"; seriesColors: [\"#010203\", \"blue\"] }\n"
            "property var colors: t.seriesColors");
    auto *t = s.find<QGraphsTheme>("t");
    auto *d = s.find<QGraphsTheme>("d");
    CHECK(t && d);
    if (!t || !d)
        return;
    CHECK(t->theme() == QGraphsTheme::Theme::QtGreen);
    CHECK(colorNear(t->backgroundColor(), 0xf2f2f2, 0));
    CHECK(colorNear(t->plotAreaBackgroundColor(), 0xfcfcfc, 0));
    CHECK(colorNear(t->grid()->mainColor(), 0x545151, 0));
    CHECK(colorNear(t->grid()->subColor(), 0xafafaf, 0));
    CHECK(colorNear(t->axisX()->labelTextColor(), 0x6a6a6a, 0));
    CHECK(near(t->grid()->mainWidth(), 2) && near(t->grid()->subWidth(), 1));
    CHECK(t->seriesColors().size() == 5 && colorNear(t->seriesColors().first(), 0xd5f8e7, 0));
    CHECK(s.eval("colors.length").toInt() == 5);
    CHECK(colorNear(d->backgroundColor(), 0x262626, 0));
    CHECK(colorNear(d->plotAreaBackgroundColor(), 0x1f1f1f, 0));
    CHECK(colorNear(d->grid()->mainColor(), 0xff0000, 0));
    CHECK(colorNear(d->axisX()->mainColor(), 0xaeabab, 0));
    CHECK(d->seriesColors().size() == 2 && colorNear(d->seriesColors().first(), 0x010203, 0));
    // The colours of the borders still come from the theme.
    CHECK(colorNear(d->borderColors().first(), 0x86afff, 0));
    t->setTheme(QGraphsTheme::Theme::OrangeSeries);
    CHECK(colorNear(t->seriesColors()[2], 0xff7200, 0));
    t->setColorScheme(QGraphsTheme::ColorScheme::Dark);
    CHECK(colorNear(t->labelTextColor(), 0xaeaeae, 0));
}

static void testValueAxis() {
    QQuickGraphsValueAxis a;
    a.setMax(4);
    QList<QQuickGraphsAbstractAxis::Tick> ticks = a.ticks();
    CHECK(ticks.size() == 11);
    CHECK(ticks.size() == 11 && ticks[1].label == QStringLiteral("0.4") && ticks[10].label == QStringLiteral("4.0"));
    a.setMin(-3);
    a.setMax(13);
    ticks = a.ticks();
    CHECK(ticks.size() == 8 && near(ticks.first().value, -2) && ticks.first().label == QStringLiteral("-2"));
    a.setMin(0);
    a.setMax(8);
    a.setTickInterval(2);
    ticks = a.ticks();
    // The decimals stay those of the automatic interval.
    CHECK(ticks.size() == 5 && ticks[1].label == QStringLiteral("2.0"));
    a.setLabelFormat(QStringLiteral("%.2f V"));
    CHECK(a.ticks()[1].label == QStringLiteral("2.00 V"));
    a.setLabelFormat(QString());
    a.setLabelDecimals(3);
    CHECK(a.ticks()[1].label == QStringLiteral("2.000"));
    a.setSubTickCount(1);
    CHECK(a.subTicks().size() == 4 && near(a.subTicks().first(), 1));
    a.setZoom(2);
    CHECK(near(a.visualMin(), 2) && near(a.visualMax(), 6));
    a.setPan(1);
    CHECK(near(a.visualMin(), 3) && near(a.visualMax(), 7));
    // min above max moves max.
    QQuickGraphsValueAxis b;
    b.setMin(20);
    CHECK(near(b.max(), 20));
}

static void testCategoryAndDateAxes() {
    QQuickGraphsBarCategoryAxis c;
    c.setCategories({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("a")});
    CHECK(c.count() == 2 && c.min() == QStringLiteral("a") && c.max() == QStringLiteral("b"));
    c.append(QVariant(QStringList{QStringLiteral("c"), QStringLiteral("d")}));
    CHECK(c.count() == 4 && c.max() == QStringLiteral("d"));
    c.setMin(QStringLiteral("b"));
    CHECK(c.shownCategories() == QStringList({QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d")}));
    c.remove(QVariant(QStringLiteral("d")));
    CHECK(c.max() == QStringLiteral("c"));
    c.replace(QStringLiteral("c"), QStringLiteral("z"));
    CHECK(c.at(2) == QStringLiteral("z") && c.max() == QStringLiteral("z"));
    c.clear();
    CHECK(c.count() == 0 && c.min().isEmpty());

    QQuickGraphsDateTimeAxis d;
    CHECK(d.min() == QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC));
    d.setMin(QDateTime(QDate(2024, 1, 1), QTime(0, 0), Qt::UTC));
    d.setMax(QDateTime(QDate(2024, 1, 11), QTime(0, 0), Qt::UTC));
    d.setLabelFormat(QStringLiteral("dd.MM"));
    QList<QQuickGraphsAbstractAxis::Tick> ticks = d.ticks();
    CHECK(ticks.size() == 11 && ticks.first().label == QStringLiteral("01.01") &&
          ticks.last().label == QStringLiteral("11.01"));
    d.setTickInterval(2);
    ticks = d.ticks();
    CHECK(ticks.size() == 3 && ticks[1].label == QStringLiteral("06.01"));
}

static void testXYSeries() {
    Scene s("LineSeries { id: l; objectName: \"l\"; XYPoint { x: 0; y: 1 } XYPoint { x: 1; y: 3 }\n"
            "  property int added: 0; onPointAdded: function(i) { added++ } }\n"
            "function run() {\n"
            "  l.append(2, 5); l.append(Qt.point(3, 4)); l.append([Qt.point(4, 1), Qt.point(5, 2)]);\n"
            "  l.insert(0, Qt.point(-1, 0)); l.replace(1, 10, 10); l.replace(Qt.point(10, 10), Qt.point(0, 2));\n"
            "  l.remove(6); l.remove(-1, 0); return l.count }");
    auto *l = s.find<QQuickGraphsLineSeries>("l");
    CHECK(l);
    if (!l)
        return;
    CHECK(l->count() == 2 && l->at(1) == QPointF(1, 3));
    CHECK(near(l->width(), 2) && l->type() == QQuickGraphsAbstractSeries::SeriesType::Line);
    CHECK(s.eval("run()").toInt() == 5);
    CHECK(l->points() == QList<QPointF>({{0, 2}, {1, 3}, {2, 5}, {3, 4}, {4, 1}}));
    CHECK(s.eval("l.added").toInt() == 5);
    CHECK(s.eval("l.find(Qt.point(3, 4))").toInt() == 3);
    CHECK(s.eval("l.at(2).y").toDouble() == 5);
    l->selectPoints({1, 3});
    CHECK(l->selectedPoints() == QList<int>({1, 3}));
    l->removeMultiple(0, 2);
    CHECK(l->count() == 3 && l->selectedPoints() == QList<int>({1}));
    CHECK(l->take(QVariant(QPointF(4, 1))) && l->count() == 2);
    l->toggleSelection({0, 1});
    CHECK(l->selectedPoints() == QList<int>({0}));
    s.eval("l.replace([Qt.point(7, 7)])");
    CHECK(l->count() == 1 && l->selectedPoints().isEmpty());
    l->clear();
    CHECK(l->count() == 0);
    QQuickGraphsSplineSeries spline;
    CHECK(near(spline.width(), 1) && spline.type() == QQuickGraphsAbstractSeries::SeriesType::Spline);
}

static void testBarsAndPies() {
    Scene s("BarSeries { id: b; objectName: \"b\"; BarSet { objectName: \"s1\"; label: \"one\"; values: [1, 2, 3] }"
            " BarSet { objectName: \"s2\"; values: [Qt.point(1, 4), Qt.point(3, 5)] } }\n"
            "PieSeries { id: p; objectName: \"p\"; PieSlice { label: \"a\"; value: 1 } PieSlice { label: \"b\";"
            " value: -3 } }");
    auto *b = s.find<QQuickGraphsBarSeries>("b");
    auto *s1 = s.find<QQuickGraphsBarSet>("s1");
    auto *s2 = s.find<QQuickGraphsBarSet>("s2");
    auto *p = s.find<QQuickGraphsPieSeries>("p");
    CHECK(b && s1 && s2 && p);
    if (!b || !s1 || !s2 || !p)
        return;
    CHECK(b->count() == 2 && b->at(0) == s1 && b->find(s2) == 1);
    CHECK(s2->values() == QList<qreal>({0, 4, 0, 5}));
    CHECK(near(s1->sum(), 6));
    s1->append(QVariant(QVariantList{4, 5}));
    s1->insert(0, 9);
    s1->replace(1, 7);
    CHECK(s1->values() == QList<qreal>({9, 7, 2, 3, 4, 5}));
    s1->remove(4, 2);
    CHECK(s1->count() == 4);
    s1->selectBars({1, 2});
    s1->remove(0);
    CHECK(s1->selectedBarList() == QVariantList({0, 1}));
    CHECK(b->labelText(1.5) == QStringLiteral("1.500000"));
    b->setLabelsFormat(QStringLiteral("@value kg"));
    b->setLabelsPrecision(1);
    CHECK(b->labelText(1.5) == QStringLiteral("1.5 kg"));
    CHECK(b->legendData().size() == 2);
    CHECK(s.eval("b.remove(1)").toBool() && b->count() == 1);

    CHECK(p->count() == 2 && near(p->sum(), 4));
    QQuickGraphsPieSlice *a = p->at(0);
    CHECK(near(a->percentage(), 0.25) && near(a->angleSpan(), 90) && near(p->at(1)->startAngle(), 90));
    CHECK(s.eval("p.append(\"c\", 4).percentage").toDouble() == 0.5);
    CHECK(p->find(QStringLiteral("c")) == p->at(2));
    CHECK(s.eval("p.remove(0)").toBool() && p->count() == 2 && near(p->at(0)->percentage(), 3.0 / 7));
    p->setEndAngle(180);
    CHECK(near(p->at(1)->angleSpan(), 180.0 * 4 / 7));
    p->clear();
    CHECK(p->count() == 0 && near(p->sum(), 0));
}

static void testLayoutAndPixels() {
    Scene s("GraphsView { id: g; objectName: \"g\"; anchors.fill: parent\n"
            "  theme: GraphsTheme { colorScheme: GraphsTheme.ColorScheme.Light }\n"
            "  axisX: ValueAxis { max: 4 } axisY: ValueAxis { max: 8 }\n"
            "  LineSeries { objectName: \"line\"; width: 6; XYPoint { x: 0; y: 6 } XYPoint { x: 4; y: 6 } }\n"
            "  ScatterSeries { objectName: \"dots\"; color: \"#ff0000\"; XYPoint { x: 1; y: 2 } }\n"
            "}\n"
            "GraphsView { objectName: \"pie\"; anchors.fill: parent; visible: false\n"
            "  PieSeries { PieSlice { value: 1; color: \"blue\" } } }");
    auto *g = s.find<QQuickGraphsView>("g");
    auto *pie = s.find<QQuickGraphsView>("pie");
    CHECK(g && pie);
    if (!g || !pie)
        return;
    CHECK(g->plotArea() == QRectF(80, 20, 300, 220));
    CHECK(pie->plotArea() == QRectF(20, 20, 360, 260));
    CHECK(g->series().size() == 2);
    const QImage image = s.grab();
    CHECK(image.width() == 400);
    if (image.width() != 400)
        return;
    // The background, the plot area, a grid line at x = 0.4 (inset by its half width), and the line.
    CHECK(colorNear(image.pixelColor(10, 150), 0xf2f2f2));
    CHECK(colorNear(image.pixelColor(95, 140), 0xfcfcfc));
    CHECK(colorNear(image.pixelColor(110, 140), 0x545151, 20));
    CHECK(colorNear(image.pixelColor(200, 75), 0xd5f8e7, 10)); // y = 6 is at 20 + 220 / 4
    // The scatter marker, 16 wide, centred at (155, 185).
    CHECK(colorNear(image.pixelColor(150, 185), 0xff0000, 10));
    CHECK(!colorNear(image.pixelColor(166, 185), 0xff0000, 60));
    QPointF value = g->mapFromGraph(g->series().first(), QPointF(155, 185));
    CHECK(near(value.x(), 1, 1e-9) && near(value.y(), 2, 1e-9));

    g->setVisible(false);
    pie->setVisible(true);
    const QImage pieImage = s.grab();
    CHECK(colorNear(pieImage.pixelColor(200, 150), 0x0000ff));
    CHECK(colorNear(pieImage.pixelColor(200, 150 - 85), 0x0000ff)); // radius 0.7 * 260 / 2 = 91
    CHECK(!colorNear(pieImage.pixelColor(200, 150 - 97), 0x0000ff, 60));
}

static void testBarsPainted() {
    Scene s(
        "GraphsView { objectName: \"g\"; anchors.fill: parent\n"
        "  theme: GraphsTheme { colorScheme: GraphsTheme.ColorScheme.Light }\n"
        "  axisX: BarCategoryAxis { categories: [\"a\", \"b\", \"c\"] } axisY: ValueAxis { max: 8 }\n"
        "  BarSeries { objectName: \"bars\"; BarSet { values: [1, 5, 3] } BarSet { values: [4, 2, 7]; color: \"red\" }"
        " }\n}");
    auto *bars = s.find<QQuickGraphsBarSeries>("bars");
    CHECK(bars);
    const QImage image = s.grab();
    if (!bars || image.width() != 400)
        return;
    // The bars of category a: a group of 50 in the 100 of the category, two bars of 24 with 2 between.
    CHECK(colorNear(image.pixelColor(116, 230), 0xd5f8e7));
    CHECK(colorNear(image.pixelColor(142, 160), 0xff0000));
    CHECK(!colorNear(image.pixelColor(142, 125), 0xff0000, 60)); // the top of 4 is at 130
    // Clicks report the bar, and select it in a selectable series.
    int clicks = 0;
    int clickedIndex = -1;
    QQuickGraphsBarSet *clickedSet = nullptr;
    QObject::connect(bars, &QQuickGraphsBarSeries::clicked, [&](int index, QQuickGraphsBarSet *set) {
        ++clicks;
        clickedIndex = index;
        clickedSet = set;
    });
    bars->setSelectable(true);
    s.click(QPointF(142, 200));
    CHECK(clicks == 1 && clickedIndex == 0 && clickedSet == bars->at(1));
    CHECK(bars->at(1)->isBarSelected(0));
    s.click(QPointF(300, 50)); // nothing there
    CHECK(clicks == 1);
}

static void testInteraction() {
    Scene s("GraphsView { objectName: \"g\"; anchors.fill: parent\n"
            "  axisX: ValueAxis { max: 4 } axisY: ValueAxis { max: 8 }\n"
            "  ScatterSeries { id: sc; objectName: \"sc\"; selectable: true; draggable: true\n"
            "    property point last; onClicked: function(p) { last = p }\n"
            "    XYPoint { x: 1; y: 2 } XYPoint { x: 3; y: 6 } }\n"
            "  PieSeries { objectName: \"p\"; pieSize: 0.2; horizontalPosition: 0.9; verticalPosition: 0.1;"
            "    PieSlice { value: 1 } }\n"
            "}");
    auto *sc = s.find<QQuickGraphsScatterSeries>("sc");
    auto *p = s.find<QQuickGraphsPieSeries>("p");
    CHECK(sc && p);
    if (!sc || !p)
        return;
    s.grab();
    s.click(QPointF(155, 185));
    CHECK(s.eval("sc.last.x").toDouble() == 1 && s.eval("sc.last.y").toDouble() == 2);
    CHECK(sc->isPointSelected(0));
    // Dragging the second point, at (305, 75), moves it.
    s.mouse(QEvent::MouseButtonPress, QPointF(305, 75));
    s.mouse(QEvent::MouseMove, QPointF(230, 130));
    s.mouse(QEvent::MouseButtonRelease, QPointF(230, 130));
    CHECK(near(sc->at(1).x(), 2, 1e-9) && near(sc->at(1).y(), 4, 1e-9));
    int pieClicks = 0;
    QObject::connect(p, &QQuickGraphsPieSeries::clicked,
                     [&](QQuickGraphsPieSlice *slice) { pieClicks += slice == p->at(0) ? 1 : 100; });
    s.click(QPointF(80 + 0.9 * 300, 20 + 0.1 * 220));
    CHECK(pieClicks == 1);
}

static void testDelegatesAndMappers() {
    Scene s("GraphsView { id: g; objectName: \"g\"; anchors.fill: parent\n"
            "  axisX: ValueAxis { max: 4 } axisY: ValueAxis { max: 8 }\n"
            "  LineSeries { id: l; objectName: \"l\"\n"
            "    pointDelegate: Rectangle { objectName: \"dot\"; width: 10; height: 10; property color pointColor;"
            "      property int pointIndex; color: pointColor }\n"
            "    XYPoint { x: 0; y: 0 } XYPoint { x: 2; y: 4 } }\n"
            "  BarSeries { id: b; objectName: \"b\" }\n"
            "}\n"
            "XYModelMapper { objectName: \"xym\"; series: l; xSection: 0; ySection: 1 }\n"
            "BarModelMapper { objectName: \"bm\"; series: b; firstBarSetSection: 0; lastBarSetSection: 1 }");
    auto *g = s.find<QQuickGraphsView>("g");
    CHECK(g);
    if (!g)
        return;
    s.grab();
    QList<QQuickItem *> dots;
    for (QQuickItem *child : g->childItems())
        if (child->objectName() == QStringLiteral("dot") && child->isVisible())
            dots.append(child);
    CHECK(dots.size() == 2);
    if (dots.size() == 2) {
        CHECK(near(dots[1]->x(), 80 + 150 - 5) && near(dots[1]->y(), 20 + 110 - 5));
        CHECK(dots[1]->property("pointIndex").toInt() == 1);
        CHECK(colorNear(dots[1]->property("pointColor").value<QColor>(), 0xd5f8e7, 0));
    }
    QStandardItemModel model(3, 2);
    for (int r = 0; r < 3; ++r) {
        model.setItem(r, 0, new QStandardItem(QString::number(r)));
        model.setItem(r, 1, new QStandardItem(QString::number(r * 2)));
    }
    auto *xym = s.find<QQuickGraphsXYModelMapper>("xym");
    auto *bm = s.find<QQuickGraphsBarModelMapper>("bm");
    auto *l = s.find<QQuickGraphsLineSeries>("l");
    auto *b = s.find<QQuickGraphsBarSeries>("b");
    CHECK(xym && bm && l && b);
    if (!xym || !bm || !l || !b)
        return;
    xym->setModel(&model);
    CHECK(l->points() == QList<QPointF>({{0, 0}, {1, 2}, {2, 4}}));
    model.setItem(1, 1, new QStandardItem(QStringLiteral("7")));
    CHECK(l->at(1) == QPointF(1, 7));
    bm->setModel(&model);
    CHECK(b->count() == 2 && b->at(1)->values() == QList<qreal>({0, 7, 4}));
    xym->setModel(nullptr);
    bm->setModel(nullptr);
    // The delegates go with their series, and with the view.
    QPointer<QQuickItem> dot = dots.value(0);
    CHECK(dot);
    delete l;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(!dot && g->series().size() == 1);

    auto view = std::make_unique<Scene>("GraphsView { objectName: \"g\"; anchors.fill: parent\n"
                                        "  axisX: ValueAxis { labelDelegate: Item { objectName: \"label\" } }\n"
                                        "  axisY: ValueAxis {} }");
    view->grab();
    QPointer<QQuickItem> label;
    if (auto *labelled = view->find<QQuickGraphsView>("g"))
        for (QQuickItem *child : labelled->childItems())
            if (child->objectName() == QStringLiteral("label"))
                label = child;
    CHECK(label);
    view.reset();
    CHECK(!label);
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    g_dir = dir.path();
    testTheme();
    testValueAxis();
    testCategoryAndDateAxes();
    testXYSeries();
    testBarsAndPies();
    testLayoutAndPixels();
    testBarsPainted();
    testInteraction();
    testDelegatesAndMappers();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all Nt Graphs tests passed\n");
    return 0;
}
