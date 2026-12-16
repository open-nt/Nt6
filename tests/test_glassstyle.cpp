// MIT License - see LICENSE
//
// Tests for the Liquid Glass styles, "iOS" and "macOS": the glass material (its blur, its edges and its fallback),
// the colors and sizes, and the controls they draw, on the offscreen platform. With NT_GLASS_SHOTS set to a folder,
// the test also saves pictures of the controls there, in both styles and both color schemes.
#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtWidgets/QtWidgets>

#include "platforms/offscreen/qoffscreenintegration_p.h"
#include "qglass_p.h"
#include "qglassstyle_p.h"
#include "qwidget_p.h"
#include "qwindow_p.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QtPrivate;

static void settle() {
    for (int i = 0; i < 5; ++i)
        QCoreApplication::processEvents();
}

static QOffscreenIntegration *offscreen() {
    return dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
}

static double contrast(const QColor &a, const QColor &b) {
    const double la = glassLuminance(a), lb = glassLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

static QColor over(const QColor &top, const QColor &bottom) {
    const double a = top.alphaF();
    return QColor::fromRgbF(top.redF() * a + bottom.redF() * (1 - a), top.greenF() * a + bottom.greenF() * (1 - a),
                            top.blueF() * a + bottom.blueF() * (1 - a));
}

// The blur keeps a flat image flat, spreads a point and keeps its weight.
static void testBlur() {
    QImage flat(40, 30, QImage::Format_ARGB32_Premultiplied);
    flat.fill(QColor(90, 140, 200));
    const QImage blurred = glassBlur(flat, 6);
    CHECK(blurred.size() == flat.size());
    for (const QPoint at : {QPoint(0, 0), QPoint(20, 15), QPoint(39, 29)}) {
        const QColor c = blurred.pixelColor(at);
        CHECK(std::abs(c.red() - 90) <= 1 && std::abs(c.green() - 140) <= 1 && std::abs(c.blue() - 200) <= 1);
    }
    QImage point(41, 41, QImage::Format_ARGB32_Premultiplied);
    point.fill(Qt::black);
    point.setPixelColor(20, 20, Qt::white);
    const QImage spread = glassBlur(point, 3);
    CHECK(spread.pixelColor(20, 20).red() < 255);
    CHECK(spread.pixelColor(23, 20).red() > 0);
    CHECK(spread.pixelColor(20, 20).red() >= spread.pixelColor(24, 20).red());
    double total = 0;
    for (int y = 0; y < spread.height(); ++y)
        for (int x = 0; x < spread.width(); ++x)
            total += spread.pixelColor(x, y).redF();
    CHECK(std::abs(total - 1.0) < 0.15);
}

// Glass shows the blurred backdrop inside its shape and leaves everything outside it alone.
static void testMaterial() {
    QImage image(200, 100, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(220, 30, 30));
    {
        QPainter p(&image);
        p.fillRect(QRect(100, 0, 100, 100), QColor(30, 30, 220));
    }
    const QImage before = image;
    GlassOptions o;
    o.tint = QColor(255, 255, 255, 40);
    o.shadow = QColor();
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    const GlassResult result = drawGlass(&painter, QRectF(60, 30, 80, 40), 20, o);
    painter.end();
    CHECK(result.sampled);
    CHECK(before.pixelColor(5, 5) == image.pixelColor(5, 5));
    CHECK(before.pixelColor(195, 95) == image.pixelColor(195, 95));
    CHECK(before.pixelColor(100, 10) == image.pixelColor(100, 10)); // above the shape: untouched without a shadow
    // Inside, near the seam, the two colors are blurred together, and lightened by the tint.
    const QColor middle = image.pixelColor(100, 50);
    CHECK(middle.red() > 60 && middle.blue() > 60);
    const QColor left = image.pixelColor(75, 50);
    CHECK(left.red() > left.blue());
    CHECK(left.green() > 30); // the tint
    CHECK(result.luminance > 0.02 && result.luminance < 0.5);

    // Where no backdrop can be read (here, a turned painter), the glass is an opaque frosted fill.
    QImage turned(100, 100, QImage::Format_ARGB32_Premultiplied);
    turned.fill(Qt::red);
    QPainter rotated(&turned);
    rotated.translate(50, 50);
    rotated.rotate(30);
    GlassOptions fallback;
    fallback.shadow = QColor();
    const GlassResult flat = drawGlass(&rotated, QRectF(-20, -10, 40, 20), 10, fallback);
    rotated.end();
    CHECK(!flat.sampled);
    const QColor fill = turned.pixelColor(50, 50);
    CHECK(fill.green() > 200 && fill.blue() > 200); // light frosted fill, no red shows through

    // A backdrop given by the caller, for a window of its own over another.
    QImage under(300, 200, QImage::Format_ARGB32_Premultiplied);
    under.fill(QColor(20, 200, 40));
    QImage popup(100, 60, QImage::Format_ARGB32_Premultiplied);
    popup.fill(Qt::transparent);
    QPainter onPopup(&popup);
    GlassOptions clear;
    clear.tint = QColor(255, 255, 255, 0);
    clear.shadow = QColor();
    const GlassResult shown = drawGlass(&onPopup, QRectF(0, 0, 100, 60), 12, clear, &under, QPoint(-50, -40));
    onPopup.end();
    CHECK(shown.sampled);
    CHECK(popup.pixelColor(50, 30).green() > 150 && popup.pixelColor(50, 30).red() < 80);
}

static void testLegibility() {
    CHECK(std::abs(glassLuminance(Qt::white) - 1) < 1e-6);
    CHECK(glassLuminance(Qt::black) < 1e-6);
    CHECK(glassWantsDarkContent(0.9, false));
    CHECK(!glassWantsDarkContent(0.05, true));
    // Near the middle, the content keeps what it was, so that it does not flicker.
    CHECK(glassWantsDarkContent(0.36, true));
    CHECK(!glassWantsDarkContent(0.36, false));
}

static void testTokens() {
    CHECK(glassSystemBlue(false) == QColor(0x00, 0x7A, 0xFF));
    CHECK(glassSystemBlue(true) == QColor(0x0A, 0x84, 0xFF));
    for (const GlassPlatform platform : {GlassPlatform::IOS, GlassPlatform::MacOS}) {
        for (const bool dark : {false, true}) {
            const GlassColors c = glassColors(platform, dark);
            CHECK(c.dark == dark);
            CHECK(contrast(over(c.label, c.content), c.content) >= 7);
            CHECK(contrast(over(c.label, c.window), c.window) >= 7);
            CHECK(contrast(over(c.secondaryLabel, c.content), c.content) >= 3);
            CHECK(contrast(c.onAccent, c.accent) >= 3);
            const QPalette palette = glassPalette(platform, c);
            CHECK(palette.color(QPalette::Active, QPalette::Window) == c.window);
            CHECK(palette.color(QPalette::Active, QPalette::Base) == c.content);
            CHECK(palette.color(QPalette::Active, QPalette::Accent) == c.accent);
            CHECK(palette.color(QPalette::Active, QPalette::Highlight).isValid());
        }
        const QColor orange(255, 149, 0);
        CHECK(glassColors(platform, false, orange).accent == orange);
    }
    CHECK(glassMetrics(GlassPlatform::IOS).minimumTarget == 44);
    CHECK(glassMetrics(GlassPlatform::IOS).bodySize == 17);
    CHECK(glassMetrics(GlassPlatform::MacOS).bodySize == 13);
    CHECK(glassFont(GlassPlatform::MacOS, QFont()).pixelSize() == 13);
}

static void testFactory() {
    const QStringList keys = QStyleFactory::keys();
    CHECK(keys.contains(QStringLiteral("iOS")));
    CHECK(keys.contains(QStringLiteral("macOS")));
    for (const char *key : {"iOS", "ios", "Glass", "macOS", "MACOS"}) {
        std::unique_ptr<QStyle> style(QStyleFactory::create(QString::fromLatin1(key)));
        CHECK(style != nullptr);
        CHECK(glassStyle(style.get()) != nullptr);
    }
    std::unique_ptr<QStyle> glass(QStyleFactory::create(QStringLiteral("Glass")));
    CHECK(glass->name() == QStringLiteral("iOS"));
    std::unique_ptr<QStyle> mac(QStyleFactory::create(QStringLiteral("macos")));
    CHECK(mac->name() == QStringLiteral("macOS"));
    CHECK(glassStyle(mac.get())->platform() == GlassPlatform::MacOS);
    CHECK(mac->styleHint(QStyle::SH_DialogButtonLayout) == QDialogButtonBox::MacLayout);
    CHECK(mac->styleHint(QStyle::SH_ScrollBar_Transient) == 1);
    QProxyStyle proxy(QStyleFactory::create(QStringLiteral("iOS")));
    CHECK(glassStyle(&proxy) != nullptr);
}

// A backdrop of strong colors, as a wallpaper or a photo under the controls.
class Backdrop : public QWidget {
public:
    explicit Backdrop(bool dark, QWidget *parent = nullptr) : QWidget(parent), m_dark(dark) {}

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient sky(0, 0, width(), height());
        if (m_dark) {
            sky.setColorAt(0, QColor(0x10, 0x1C, 0x4A));
            sky.setColorAt(0.55, QColor(0x3E, 0x1F, 0x6B));
            sky.setColorAt(1, QColor(0x0B, 0x3B, 0x4F));
        } else {
            sky.setColorAt(0, QColor(0xFF, 0xC3, 0x7A));
            sky.setColorAt(0.5, QColor(0xFF, 0x7E, 0x9D));
            sky.setColorAt(1, QColor(0x7F, 0x8C, 0xFF));
        }
        p.fillRect(rect(), sky);
        const QColor spots[] = {m_dark ? QColor(0xFF, 0x6B, 0x4A) : QColor(0xFF, 0xE0, 0x5C),
                                m_dark ? QColor(0x2E, 0xC4, 0xB6) : QColor(0x34, 0xC7, 0x99),
                                m_dark ? QColor(0x5A, 0x7C, 0xFF) : QColor(0x4A, 0x9B, 0xFF)};
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 9; ++i) {
            QColor spot = spots[i % 3];
            spot.setAlpha(200);
            p.setBrush(spot);
            const double r = 28 + (i * 37) % 50;
            p.drawEllipse(QPointF((i * 131) % std::max(1, width()), (i * 89 + 40) % std::max(1, height())), r, r);
        }
        // Stripes, which show the bending of the glass at its edges.
        p.setBrush(m_dark ? QColor(255, 255, 255, 50) : QColor(255, 255, 255, 110));
        for (int x = -height(); x < width(); x += 46)
            p.drawPolygon(QPolygonF{QPointF(x, height()), QPointF(x + 14, height()), QPointF(x + 14 + height(), 0),
                                    QPointF(x + height(), 0)});
    }

private:
    bool m_dark;
};

static void use(const char *key, bool dark) {
    QGuiApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
    QApplication::setStyle(QString::fromLatin1(key));
    settle();
}

static QWidget *labelled(const QString &text, QWidget *control) {
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *label = new QLabel(text);
    label->setMinimumWidth(80);
    layout->addWidget(label);
    layout->addWidget(control, 1);
    return row;
}

// The pages of the gallery, each made in the style that is set.
static QWidget *buttonsPage(bool dark) {
    auto *page = new Backdrop(dark);
    auto *grid = new QGridLayout(page);
    grid->setContentsMargins(24, 24, 24, 24);
    grid->setSpacing(14);
    auto *prominent = new QPushButton(QStringLiteral("Continue"));
    prominent->setDefault(true);
    grid->addWidget(prominent, 0, 0);
    grid->addWidget(new QPushButton(QStringLiteral("Share")), 0, 1);
    auto *plain = new QPushButton(QStringLiteral("Learn More"));
    plain->setProperty("materialButton", QStringLiteral("text"));
    grid->addWidget(plain, 0, 2);
    auto *destroy = new QPushButton(QStringLiteral("Delete"));
    destroy->setProperty("ntDestructive", true);
    grid->addWidget(destroy, 1, 0);
    auto *off = new QPushButton(QStringLiteral("Disabled"));
    off->setEnabled(false);
    grid->addWidget(off, 1, 1);
    auto *filled = new QPushButton(QStringLiteral("Done"));
    filled->setProperty("materialButton", QStringLiteral("filled"));
    filled->setEnabled(false);
    grid->addWidget(filled, 1, 2);
    auto *tools = new QWidget;
    auto *row = new QHBoxLayout(tools);
    row->setContentsMargins(0, 0, 0, 0);
    for (const char *text : {"Bold", "Italic", "Link"}) {
        auto *tool = new QToolButton;
        tool->setText(QString::fromLatin1(text));
        tool->setAutoRaise(false);
        tool->setCheckable(true);
        tool->setChecked(QByteArray(text) == "Bold");
        row->addWidget(tool);
    }
    row->addStretch();
    grid->addWidget(tools, 2, 0, 1, 3);
    page->resize(480, 210);
    return page;
}

static QWidget *togglesPage(bool dark) {
    auto *page = new Backdrop(dark);
    auto *grid = new QGridLayout(page);
    grid->setContentsMargins(24, 20, 24, 20);
    grid->setHorizontalSpacing(24);
    auto *on = new QCheckBox(QStringLiteral("Wi-Fi"));
    on->setChecked(true);
    grid->addWidget(on, 0, 0);
    grid->addWidget(new QCheckBox(QStringLiteral("Bluetooth")), 1, 0);
    auto *disabled = new QCheckBox(QStringLiteral("AirDrop"));
    disabled->setChecked(true);
    disabled->setEnabled(false);
    grid->addWidget(disabled, 2, 0);
    auto *partly = new QCheckBox(QStringLiteral("Some files"));
    partly->setTristate(true);
    partly->setCheckState(Qt::PartiallyChecked);
    grid->addWidget(partly, 3, 0);
    auto *first = new QRadioButton(QStringLiteral("Automatic"));
    first->setChecked(true);
    grid->addWidget(first, 0, 1);
    grid->addWidget(new QRadioButton(QStringLiteral("Light")), 1, 1);
    grid->addWidget(new QRadioButton(QStringLiteral("Dark")), 2, 1);
    auto *toggle = new QCheckBox(QStringLiteral("Switch"));
    toggle->setProperty("materialSwitch", true);
    toggle->setChecked(true);
    grid->addWidget(toggle, 3, 1);
    page->resize(480, 230);
    return page;
}

static QWidget *fieldsPage(bool dark) {
    auto *page = new Backdrop(dark);
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(24, 20, 24, 20);
    column->setSpacing(10);
    auto *search = new QLineEdit;
    search->setProperty("materialTextField", QStringLiteral("search"));
    search->setPlaceholderText(QStringLiteral("Search"));
    column->addWidget(search);
    auto *name = new QLineEdit(QStringLiteral("Ada Lovelace"));
    column->addWidget(labelled(QStringLiteral("Name"), name));
    auto *combo = new QComboBox;
    combo->addItems({QStringLiteral("Every Day"), QStringLiteral("Weekdays"), QStringLiteral("Never")});
    column->addWidget(labelled(QStringLiteral("Repeat"), combo));
    auto *spin = new QSpinBox;
    spin->setRange(0, 99);
    spin->setValue(12);
    column->addWidget(labelled(QStringLiteral("Copies"), spin));
    page->resize(480, 260);
    return page;
}

static QWidget *rangesPage(bool dark) {
    auto *page = new Backdrop(dark);
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(24, 20, 24, 20);
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 100);
    slider->setValue(62);
    column->addWidget(labelled(QStringLiteral("Volume"), slider));
    auto *ticks = new QSlider(Qt::Horizontal);
    ticks->setRange(0, 10);
    ticks->setValue(3);
    ticks->setTickPosition(QSlider::TicksBelow);
    ticks->setTickInterval(1);
    column->addWidget(labelled(QStringLiteral("Detail"), ticks));
    auto *progress = new QProgressBar;
    progress->setValue(40);
    progress->setTextVisible(false);
    column->addWidget(labelled(QStringLiteral("Upload"), progress));
    page->resize(480, 190);
    return page;
}

static QWidget *tabsPage(bool dark) {
    auto *page = new Backdrop(dark);
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(24, 20, 24, 20);
    auto *tabs = new QTabBar;
    tabs->addTab(QStringLiteral("Day"));
    tabs->addTab(QStringLiteral("Week"));
    tabs->addTab(QStringLiteral("Month"));
    tabs->addTab(QStringLiteral("Year"));
    tabs->setCurrentIndex(1);
    tabs->setExpanding(true);
    column->addWidget(tabs);
    auto *widget = new QTabWidget;
    auto *inside = new QWidget;
    auto *rows = new QVBoxLayout(inside);
    rows->addWidget(new QLabel(QStringLiteral("A tab widget's pane is a card.")));
    auto *list = new QListWidget;
    list->addItems({QStringLiteral("Inbox"), QStringLiteral("Drafts"), QStringLiteral("Sent")});
    list->setCurrentRow(0);
    rows->addWidget(list);
    widget->addTab(inside, QStringLiteral("General"));
    widget->addTab(new QWidget, QStringLiteral("Advanced"));
    column->addWidget(widget, 1);
    page->resize(480, 300);
    return page;
}

// A form on the window's own background, as a settings window has it.
static QWidget *formPage() {
    auto *page = new QWidget;
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(20, 16, 20, 16);
    auto *group = new QGroupBox(QStringLiteral("Notifications"));
    auto *inside = new QVBoxLayout(group);
    auto *allow = new QCheckBox(QStringLiteral("Allow Notifications"));
    allow->setChecked(true);
    inside->addWidget(allow);
    auto *sounds = new QCheckBox(QStringLiteral("Sounds"));
    inside->addWidget(sounds);
    auto *style = new QComboBox;
    style->addItems({QStringLiteral("Banners"), QStringLiteral("Alerts")});
    inside->addWidget(labelled(QStringLiteral("Style"), style));
    column->addWidget(group);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    column->addWidget(buttons);
    page->resize(480, 290);
    return page;
}

// An icon drawn for the gallery: a plain shape in the text's color, as an SF Symbol would be.
static QIcon galleryIcon(int kind, const QColor &color) {
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    switch (kind % 5) {
    case 0: // a house
        p.drawPolyline(QPolygonF{QPointF(6, 15), QPointF(16, 6), QPointF(26, 15)});
        p.drawRect(QRectF(9, 14, 14, 12));
        break;
    case 1: // a magnifier
        p.drawEllipse(QPointF(14, 14), 7, 7);
        p.drawLine(QPointF(19, 19), QPointF(26, 26));
        break;
    case 2: // a star
        p.drawPolygon(QPolygonF{QPointF(16, 5), QPointF(19, 13), QPointF(27, 13), QPointF(21, 18), QPointF(23, 26),
                                QPointF(16, 21), QPointF(9, 26), QPointF(11, 18), QPointF(5, 13), QPointF(13, 13)});
        break;
    case 3: // a gear, as a circle and its spokes
        p.drawEllipse(QPointF(16, 16), 5, 5);
        for (int i = 0; i < 8; ++i) {
            const double a = i * 3.14159265 / 4;
            p.drawLine(QPointF(16 + 8 * std::cos(a), 16 + 8 * std::sin(a)),
                       QPointF(16 + 11 * std::cos(a), 16 + 11 * std::sin(a)));
        }
        break;
    default: // a plus
        p.drawLine(QPointF(16, 7), QPointF(16, 25));
        p.drawLine(QPointF(7, 16), QPointF(25, 16));
        break;
    }
    p.end();
    return QIcon(pixmap);
}

// A window with a tool bar over its content and a status bar under it.
static QWidget *barsPage(bool dark) {
    auto *window = new QMainWindow;
    const QColor ink = window->palette().color(QPalette::WindowText);
    auto *bar = window->addToolBar(QStringLiteral("Main"));
    bar->setMovable(false);
    bar->addAction(galleryIcon(0, ink), QStringLiteral("Home"));
    bar->addAction(galleryIcon(2, ink), QStringLiteral("Favourite"))->setCheckable(true);
    bar->addSeparator();
    bar->addAction(galleryIcon(4, ink), QStringLiteral("Add"));
    bar->addAction(galleryIcon(3, ink), QStringLiteral("Settings"));
    auto *search = new QLineEdit;
    search->setProperty("materialTextField", QStringLiteral("search"));
    search->setPlaceholderText(QStringLiteral("Search"));
    search->setMaximumWidth(160);
    bar->addWidget(search);
    window->setCentralWidget(new Backdrop(dark));
    window->statusBar()->showMessage(QStringLiteral("12 items"));
    window->resize(480, 260);
    return window;
}

// An iPhone-like screen: content, and a tab bar at the bottom.
static QWidget *tabBarPage(bool dark) {
    auto *page = new Backdrop(dark);
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(16, 16, 16, 12);
    column->addStretch();
    auto *tabs = new QTabBar;
    tabs->setShape(QTabBar::RoundedSouth);
    const QColor ink = page->palette().color(QPalette::WindowText);
    tabs->addTab(galleryIcon(0, ink), QStringLiteral("Home"));
    tabs->addTab(galleryIcon(1, ink), QStringLiteral("Search"));
    tabs->addTab(galleryIcon(2, ink), QStringLiteral("Saved"));
    tabs->addTab(galleryIcon(3, ink), QStringLiteral("Settings"));
    tabs->setIconSize(QSize(22, 22));
    tabs->setExpanding(true);
    column->addWidget(tabs);
    page->resize(400, 300);
    return page;
}

// Trees, tables and a split between them.
static QWidget *viewsPage() {
    auto *page = new QWidget;
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(12, 12, 12, 12);
    auto *split = new QSplitter(Qt::Horizontal);
    auto *tree = new QTreeWidget;
    tree->setHeaderLabels({QStringLiteral("Name"), QStringLiteral("Size")});
    auto *docs = new QTreeWidgetItem(tree, {QStringLiteral("Documents"), QString()});
    new QTreeWidgetItem(docs, {QStringLiteral("Report.pdf"), QStringLiteral("2 MB")});
    new QTreeWidgetItem(docs, {QStringLiteral("Notes.txt"), QStringLiteral("4 KB")});
    new QTreeWidgetItem(tree, {QStringLiteral("Pictures"), QString()});
    new QTreeWidgetItem(tree, {QStringLiteral("Music"), QString()});
    docs->setExpanded(true);
    tree->setCurrentItem(docs->child(0));
    tree->setSortingEnabled(true);
    tree->sortByColumn(0, Qt::AscendingOrder);
    split->addWidget(tree);
    auto *table = new QTableWidget(4, 2);
    table->setHorizontalHeaderLabels({QStringLiteral("City"), QStringLiteral("Temp")});
    const char *cities[] = {"Brisbane", "Sydney", "Perth", "Hobart"};
    for (int i = 0; i < 4; ++i) {
        table->setItem(i, 0, new QTableWidgetItem(QString::fromLatin1(cities[i])));
        table->setItem(i, 1, new QTableWidgetItem(QString::number(18 + i * 3)));
    }
    table->setAlternatingRowColors(true);
    table->selectRow(1);
    split->addWidget(table);
    column->addWidget(split);
    page->resize(520, 260);
    return page;
}

// The rest of the controls.
static QWidget *morePage() {
    auto *page = new QWidget;
    auto *grid = new QGridLayout(page);
    grid->setContentsMargins(16, 12, 16, 12);
    auto *dial = new QDial;
    dial->setRange(0, 100);
    dial->setValue(30);
    dial->setNotchesVisible(true);
    dial->setFixedSize(90, 90);
    grid->addWidget(dial, 0, 0, 2, 1);
    auto *date = new QDateTimeEdit(QDateTime(QDate(2026, 12, 16), QTime(17, 45)));
    grid->addWidget(date, 0, 1);
    auto *keys = new QKeySequenceEdit(QKeySequence(QStringLiteral("Ctrl+Shift+K")));
    grid->addWidget(keys, 1, 1);
    auto *link = new QCommandLinkButton(QStringLiteral("Open Recent"), QStringLiteral("Pick up where you left off"));
    grid->addWidget(link, 2, 0, 1, 2);
    auto *tabs = new QTabBar;
    tabs->setTabsClosable(true);
    tabs->setDocumentMode(true);
    tabs->addTab(QStringLiteral("main.cpp"));
    tabs->addTab(QStringLiteral("window.h"));
    grid->addWidget(tabs, 3, 0, 1, 2);
    auto *text = new QTextEdit(QStringLiteral("A text view, in its frame."));
    text->setMaximumHeight(60);
    grid->addWidget(text, 4, 0, 1, 2);
    auto *lcd = new QLCDNumber(5);
    lcd->display(QStringLiteral("17:45"));
    grid->addWidget(lcd, 0, 2);
    auto *busy = new QProgressBar;
    busy->setRange(0, 0);
    busy->setTextVisible(false);
    grid->addWidget(busy, 1, 2);
    auto *box = new QToolBox;
    box->addItem(new QLabel(QStringLiteral("General settings")), QStringLiteral("General"));
    box->addItem(new QLabel(QStringLiteral("Privacy settings")), QStringLiteral("Privacy"));
    grid->addWidget(box, 2, 2, 3, 1);
    page->resize(560, 340);
    return page;
}

// A calendar.
static QWidget *calendarPage() {
    auto *calendar = new QCalendarWidget;
    calendar->setSelectedDate(QDate(2026, 12, 16));
    calendar->setGridVisible(false);
    calendar->resize(360, 260);
    return calendar;
}

// Document windows, a dock and a window's size grip.
static QWidget *windowsPage(bool dark) {
    auto *window = new QMainWindow;
    auto *area = new QMdiArea;
    area->setBackground(dark ? QColor(0x2A, 0x2A, 0x2E) : QColor(0xD8, 0xD8, 0xDE));
    for (int i = 0; i < 2; ++i) {
        auto *inside = new QLabel(QStringLiteral("Document %1").arg(i + 1));
        inside->setAlignment(Qt::AlignCenter);
        QMdiSubWindow *sub = area->addSubWindow(inside);
        sub->setWindowTitle(QStringLiteral("Untitled %1").arg(i + 1));
        sub->setGeometry(16 + i * 110, 14 + i * 60, 220, 130);
        sub->show();
    }
    window->setCentralWidget(area);
    auto *dock = new QDockWidget(QStringLiteral("Inspector"));
    dock->setWidget(new QLabel(QStringLiteral("  Nothing selected")));
    window->addDockWidget(Qt::RightDockWidgetArea, dock);
    window->statusBar()->setSizeGripEnabled(true);
    window->resize(560, 300);
    return window;
}

static QImage shot(QWidget *page) {
    page->show();
    settle();
    const QImage picture = page->grab().toImage();
    page->hide();
    return picture;
}

// A menu open over a window.
static QImage menuShot(bool dark) {
    Backdrop backdrop(dark);
    Backdrop *window = &backdrop;
    window->resize(420, 300);
    window->show();
    settle();
    QMenu menu(window);
    menu.addAction(QStringLiteral("New Window"))->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
    menu.addAction(QStringLiteral("Open…"))->setShortcut(QKeySequence(QStringLiteral("Ctrl+O")));
    QAction *chosen = menu.addAction(QStringLiteral("Show Sidebar"));
    chosen->setCheckable(true);
    chosen->setChecked(true);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Close"));
    const QPoint at = window->mapToGlobal(QPoint(60, 40));
    menu.popup(at);
    settle();
    menu.setActiveAction(menu.actions().at(1));
    settle();
    // A menu is a child of the window it opens in, so the window's picture has it.
    const QImage picture = window->grab().toImage();
    menu.hide();
    return picture;
}

// Each page in each style and scheme; with `folder`, also saved there as <style>-<page>-<scheme>.png.
static void testGallery(const QString &folder) {
    QOffscreenIntegration *platform = offscreen();
    if (platform)
        platform->desktop.animations = false;
    for (const char *key : {"iOS", "macOS"}) {
        for (const bool dark : {false, true}) {
            use(key, dark);
            const GlassColors c = glassColors(
                QString::fromLatin1(key) == QLatin1String("iOS") ? GlassPlatform::IOS : GlassPlatform::MacOS, dark);
            struct Page {
                const char *name;
                QWidget *widget;
            };
            const Page pages[] = {
                {"buttons", buttonsPage(dark)}, {"toggles", togglesPage(dark)}, {"fields", fieldsPage(dark)},
                {"ranges", rangesPage(dark)},   {"tabs", tabsPage(dark)},       {"form", formPage()},
                {"bars", barsPage(dark)},       {"tabbar", tabBarPage(dark)},   {"views", viewsPage()},
                {"more", morePage()},           {"calendar", calendarPage()},   {"windows", windowsPage(dark)}};
            for (const Page &page : pages) {
                const QImage picture = shot(page.widget);
                CHECK(!picture.isNull());
                if (!folder.isEmpty())
                    picture.save(QStringLiteral("%1/%2-%3-%4.png")
                                     .arg(folder, QString::fromLatin1(key).toLower(), QString::fromLatin1(page.name),
                                          QLatin1String(dark ? "dark" : "light")));
                if (QByteArray(page.name) == "form") {
                    // The window of a form has the style's own background.
                    CHECK(picture.pixelColor(4, 4) == c.window);
                }
                delete page.widget;
            }
            const QImage menu = menuShot(dark);
            if (!folder.isEmpty())
                menu.save(QStringLiteral("%1/%2-menu-%3.png")
                              .arg(folder, QString::fromLatin1(key).toLower(), QLatin1String(dark ? "dark" : "light")));
        }
    }
    QGuiApplication::styleHints()->unsetColorScheme();
    if (platform)
        platform->desktop = {};
}

// The glass of a button shows what is under it: over red it is reddish, over blue bluish.
static void testButtonsShowTheBackdrop() {
    use("iOS", false);
    QWidget window;
    window.resize(300, 80);
    QPalette palette = window.palette();
    window.setAutoFillBackground(true);
    auto *red = new QWidget(&window);
    red->setAutoFillBackground(true);
    QPalette redPalette = palette;
    redPalette.setColor(QPalette::Window, QColor(150, 10, 10));
    red->setPalette(redPalette);
    red->setGeometry(0, 0, 150, 80);
    auto *blue = new QWidget(&window);
    blue->setAutoFillBackground(true);
    QPalette bluePalette = palette;
    bluePalette.setColor(QPalette::Window, QColor(10, 10, 150));
    blue->setPalette(bluePalette);
    blue->setGeometry(150, 0, 150, 80);
    auto *left = new QPushButton(QStringLiteral("A"), red);
    left->setGeometry(20, 10, 110, 60);
    auto *right = new QPushButton(QStringLiteral("B"), blue);
    right->setGeometry(20, 10, 110, 60);
    window.show();
    settle();
    const QImage picture = window.grab().toImage();
    const QColor onRed = picture.pixelColor(40, 40), onBlue = picture.pixelColor(190, 40);
    CHECK(onRed.red() > onRed.blue() + 30);
    CHECK(onBlue.blue() > onBlue.red() + 30);
    CHECK(onRed != QColor(150, 10, 10)); // tinted, not the bare backdrop
    // Over these dark colors the label is light.
    const QGlassStyle *style = glassStyle(QApplication::style());
    CHECK(style && !style->contentIsDark(left));
}

static void testControls() {
    use("iOS", false);
    const QGlassStyle *ios = glassStyle(QApplication::style());
    CHECK(ios && ios->platform() == GlassPlatform::IOS);
    QCheckBox box(QStringLiteral("Wi-Fi"));
    CHECK(ios->isSwitch(&box));
    box.setTristate(true);
    CHECK(!ios->isSwitch(&box));
    QPushButton button(QStringLiteral("OK"));
    CHECK(button.sizeHint().height() >= 44);
    QCheckBox toggle(QStringLiteral("Wi-Fi"));
    CHECK(toggle.sizeHint().height() >= 44);
    QSlider slider(Qt::Horizontal);
    CHECK(slider.sizeHint().height() >= 44);
    CHECK(QApplication::font().pixelSize() == 17);

    // The track of a switch that is on is green, on iOS.
    QOffscreenIntegration *platform = offscreen();
    if (platform)
        platform->desktop.animations = false;
    QWidget window;
    window.resize(200, 60);
    auto *on = new QCheckBox(&window);
    on->setChecked(true);
    on->setGeometry(10, 8, 80, 44);
    window.show();
    settle();
    const QImage picture = window.grab().toImage();
    const GlassColors c = glassColors(GlassPlatform::IOS, false);
    const QColor track = picture.pixelColor(10 + 8, 30);
    CHECK(std::abs(track.red() - c.green.red()) < 12 && std::abs(track.green() - c.green.green()) < 12);
    window.hide();

    use("macOS", false);
    const QGlassStyle *mac = glassStyle(QApplication::style());
    CHECK(mac && mac->platform() == GlassPlatform::MacOS);
    QCheckBox square(QStringLiteral("Remember"));
    CHECK(!mac->isSwitch(&square));
    square.setProperty("materialSwitch", true);
    CHECK(mac->isSwitch(&square));
    QPushButton small(QStringLiteral("OK"));
    CHECK(small.sizeHint().height() < 40);
    CHECK(small.sizeHint().width() >= 70);
    CHECK(QApplication::font().pixelSize() == 13);
    CHECK(mac->switchPosition(&square, true) == 1);

    // Back to Fusion: the font that the application had comes back.
    QApplication::setStyle(QStringLiteral("Fusion"));
    CHECK(QApplication::font().pixelSize() != 13 || QApplication::font().pointSize() > 0);
    if (platform)
        platform->desktop = {};
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    testBlur();
    testMaterial();
    testLegibility();
    testTokens();
    testFactory();
    testButtonsShowTheBackdrop();
    testControls();
    testGallery(QString::fromLocal8Bit(qgetenv("NT_GLASS_SHOTS")));
    std::printf(g_failures ? "FAILED\n" : "all Liquid Glass style tests passed\n");
    return g_failures ? 1 : 0;
}
