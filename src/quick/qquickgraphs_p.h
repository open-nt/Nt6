// MIT License - see LICENSE
#pragma once

// QtGraphs, the 2D part: GraphsView draws its axes and series with QPainter, with the look and layout of Qt Graphs
// measured from what Qt draws. The C++ classes are private: their Qt names (QLineSeries, QBarSet...) are those of
// Nt Charts, so they carry a QQuickGraphs prefix here and are used from QML only.

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQuick/qquickpainteditem.h>

class QQuickGraphsView;
class QQuickGraphsAbstractSeries;

// --- Theme ---------------------------------------------------------------------------------------------------------

// GraphsLine: the colours and widths of the grid or of an axis. A colour that is not set comes from the theme.
class QGraphsThemeLine : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor mainColor READ mainColor WRITE setMainColor NOTIFY mainColorChanged)
    Q_PROPERTY(QColor subColor READ subColor WRITE setSubColor NOTIFY subColorChanged)
    Q_PROPERTY(qreal mainWidth READ mainWidth WRITE setMainWidth NOTIFY mainWidthChanged)
    Q_PROPERTY(qreal subWidth READ subWidth WRITE setSubWidth NOTIFY subWidthChanged)
    Q_PROPERTY(QColor labelTextColor READ labelTextColor WRITE setLabelTextColor NOTIFY labelTextColorChanged)

public:
    explicit QGraphsThemeLine(QObject *parent = nullptr) : QObject(parent) {}

    QColor mainColor() const { return m_mainSet ? m_main : m_mainDefault; }
    void setMainColor(const QColor &color);
    QColor subColor() const { return m_subSet ? m_sub : m_subDefault; }
    void setSubColor(const QColor &color);
    qreal mainWidth() const { return m_mainWidth; }
    void setMainWidth(qreal width);
    qreal subWidth() const { return m_subWidth; }
    void setSubWidth(qreal width);
    QColor labelTextColor() const { return m_labelSet ? m_label : m_labelDefault; }
    void setLabelTextColor(const QColor &color);

    // The colours of the theme, used where none is set.
    void setDefaults(const QColor &main, const QColor &sub, const QColor &label);

signals:
    void mainColorChanged() { emitSignal(&QGraphsThemeLine::mainColorChanged); }
    void subColorChanged() { emitSignal(&QGraphsThemeLine::subColorChanged); }
    void mainWidthChanged() { emitSignal(&QGraphsThemeLine::mainWidthChanged); }
    void subWidthChanged() { emitSignal(&QGraphsThemeLine::subWidthChanged); }
    void labelTextColorChanged() { emitSignal(&QGraphsThemeLine::labelTextColorChanged); }
    // Any change.
    void update() { emitSignal(&QGraphsThemeLine::update); }

private:
    QColor m_main, m_sub, m_label;
    QColor m_mainDefault, m_subDefault, m_labelDefault;
    qreal m_mainWidth = 2.0;
    qreal m_subWidth = 1.0;
    bool m_mainSet = false;
    bool m_subSet = false;
    bool m_labelSet = false;
};

class QGraphsTheme : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(ColorScheme colorScheme READ colorScheme WRITE setColorScheme NOTIFY colorSchemeChanged)
    Q_PROPERTY(Theme theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(ColorStyle colorStyle READ colorStyle WRITE setColorStyle NOTIFY colorStyleChanged)
    Q_PROPERTY(QColor backgroundColor READ backgroundColor WRITE setBackgroundColor NOTIFY backgroundColorChanged)
    Q_PROPERTY(
        bool backgroundVisible READ isBackgroundVisible WRITE setBackgroundVisible NOTIFY backgroundVisibleChanged)
    Q_PROPERTY(QColor plotAreaBackgroundColor READ plotAreaBackgroundColor WRITE setPlotAreaBackgroundColor NOTIFY
                   plotAreaBackgroundColorChanged)
    Q_PROPERTY(bool plotAreaBackgroundVisible READ isPlotAreaBackgroundVisible WRITE setPlotAreaBackgroundVisible NOTIFY
                   plotAreaBackgroundVisibleChanged)
    Q_PROPERTY(bool gridVisible READ isGridVisible WRITE setGridVisible NOTIFY gridVisibleChanged)
    Q_PROPERTY(QGraphsThemeLine *grid READ grid CONSTANT)
    Q_PROPERTY(QGraphsThemeLine *axisX READ axisX CONSTANT)
    Q_PROPERTY(QGraphsThemeLine *axisY READ axisY CONSTANT)
    Q_PROPERTY(QGraphsThemeLine *axisZ READ axisZ CONSTANT)
    Q_PROPERTY(QFont labelFont READ labelFont WRITE setLabelFont NOTIFY labelFontChanged)
    Q_PROPERTY(QFont axisXLabelFont READ axisXLabelFont WRITE setAxisXLabelFont NOTIFY axisXLabelFontChanged)
    Q_PROPERTY(QFont axisYLabelFont READ axisYLabelFont WRITE setAxisYLabelFont NOTIFY axisYLabelFontChanged)
    Q_PROPERTY(QFont axisZLabelFont READ axisZLabelFont WRITE setAxisZLabelFont NOTIFY axisZLabelFontChanged)
    Q_PROPERTY(QColor labelTextColor READ labelTextColor WRITE setLabelTextColor NOTIFY labelTextColorChanged)
    Q_PROPERTY(QColor labelBackgroundColor READ labelBackgroundColor WRITE setLabelBackgroundColor NOTIFY
                   labelBackgroundColorChanged)
    Q_PROPERTY(bool labelBackgroundVisible READ isLabelBackgroundVisible WRITE setLabelBackgroundVisible NOTIFY
                   labelBackgroundVisibleChanged)
    Q_PROPERTY(
        bool labelBorderVisible READ isLabelBorderVisible WRITE setLabelBorderVisible NOTIFY labelBorderVisibleChanged)
    Q_PROPERTY(bool labelsVisible READ labelsVisible WRITE setLabelsVisible NOTIFY labelsVisibleChanged)
    Q_PROPERTY(QVariantList seriesColors READ seriesColorList WRITE setSeriesColorList NOTIFY seriesColorsChanged)
    Q_PROPERTY(QVariantList borderColors READ borderColorList WRITE setBorderColorList NOTIFY borderColorsChanged)
    Q_PROPERTY(qreal borderWidth READ borderWidth WRITE setBorderWidth NOTIFY borderWidthChanged)
    Q_PROPERTY(QColor singleHighlightColor READ singleHighlightColor WRITE setSingleHighlightColor NOTIFY
                   singleHighlightColorChanged)
    Q_PROPERTY(QColor multiHighlightColor READ multiHighlightColor WRITE setMultiHighlightColor NOTIFY
                   multiHighlightColorChanged)

public:
    enum class ColorScheme { Automatic, Light, Dark };
    Q_ENUM(ColorScheme)
    enum class ColorStyle { Uniform, ObjectGradient, RangeGradient };
    Q_ENUM(ColorStyle)
    enum class Theme {
        QtGreen,
        QtGreenNeon,
        MixSeries,
        OrangeSeries,
        YellowSeries,
        BlueSeries,
        PurpleSeries,
        GreySeries,
        UserDefined
    };
    Q_ENUM(Theme)

    explicit QGraphsTheme(QObject *parent = nullptr);
    ~QGraphsTheme() override;

    ColorScheme colorScheme() const { return m_colorScheme; }
    void setColorScheme(ColorScheme scheme);
    Theme theme() const { return m_theme; }
    void setTheme(Theme theme);
    ColorStyle colorStyle() const { return m_colorStyle; }
    void setColorStyle(ColorStyle style);

    QColor backgroundColor() const { return m_backgroundSet ? m_background : (dark() ? dark0() : light0()); }
    void setBackgroundColor(const QColor &color);
    bool isBackgroundVisible() const { return m_backgroundVisible; }
    void setBackgroundVisible(bool visible);
    QColor plotAreaBackgroundColor() const;
    void setPlotAreaBackgroundColor(const QColor &color);
    bool isPlotAreaBackgroundVisible() const { return m_plotAreaBackgroundVisible; }
    void setPlotAreaBackgroundVisible(bool visible);
    bool isGridVisible() const { return m_gridVisible; }
    void setGridVisible(bool visible);
    QGraphsThemeLine *grid() const { return m_grid; }
    QGraphsThemeLine *axisX() const { return m_axisX; }
    QGraphsThemeLine *axisY() const { return m_axisY; }
    QGraphsThemeLine *axisZ() const { return m_axisZ; }

    QFont labelFont() const { return m_labelFont; }
    void setLabelFont(const QFont &font);
    QFont axisXLabelFont() const { return m_axisXLabelFont; }
    void setAxisXLabelFont(const QFont &font);
    QFont axisYLabelFont() const { return m_axisYLabelFont; }
    void setAxisYLabelFont(const QFont &font);
    QFont axisZLabelFont() const { return m_axisZLabelFont; }
    void setAxisZLabelFont(const QFont &font);
    // The font of the labels of an axis: its own font once set, then labelFont once set, then the font of the
    // application, which is what Qt Graphs draws them with.
    QFont axisFont(Qt::Orientation orientation) const;
    // The font of the other text, the labels of bars and slices and the titles of axes.
    QFont textFont() const;

    QColor labelTextColor() const;
    void setLabelTextColor(const QColor &color);
    QColor labelBackgroundColor() const;
    void setLabelBackgroundColor(const QColor &color);
    bool isLabelBackgroundVisible() const { return m_labelBackgroundVisible; }
    void setLabelBackgroundVisible(bool visible);
    bool isLabelBorderVisible() const { return m_labelBorderVisible; }
    void setLabelBorderVisible(bool visible);
    bool labelsVisible() const { return m_labelsVisible; }
    void setLabelsVisible(bool visible);

    QList<QColor> seriesColors() const;
    QVariantList seriesColorList() const;
    void setSeriesColorList(const QVariantList &colors);
    QList<QColor> borderColors() const;
    QVariantList borderColorList() const;
    void setBorderColorList(const QVariantList &colors);
    qreal borderWidth() const { return m_borderWidth; }
    void setBorderWidth(qreal width);
    QColor singleHighlightColor() const;
    void setSingleHighlightColor(const QColor &color);
    QColor multiHighlightColor() const;
    void setMultiHighlightColor(const QColor &color);

    // Whether the colours are those of the dark scheme: Automatic follows the desktop.
    bool dark() const;

    void classBegin() override {}
    void componentComplete() override {}

signals:
    void colorSchemeChanged() { emitSignal(&QGraphsTheme::colorSchemeChanged); }
    void themeChanged() { emitSignal(&QGraphsTheme::themeChanged); }
    void colorStyleChanged() { emitSignal(&QGraphsTheme::colorStyleChanged); }
    void backgroundColorChanged() { emitSignal(&QGraphsTheme::backgroundColorChanged); }
    void backgroundVisibleChanged() { emitSignal(&QGraphsTheme::backgroundVisibleChanged); }
    void plotAreaBackgroundColorChanged() { emitSignal(&QGraphsTheme::plotAreaBackgroundColorChanged); }
    void plotAreaBackgroundVisibleChanged() { emitSignal(&QGraphsTheme::plotAreaBackgroundVisibleChanged); }
    void gridVisibleChanged() { emitSignal(&QGraphsTheme::gridVisibleChanged); }
    void labelFontChanged() { emitSignal(&QGraphsTheme::labelFontChanged); }
    void axisXLabelFontChanged() { emitSignal(&QGraphsTheme::axisXLabelFontChanged); }
    void axisYLabelFontChanged() { emitSignal(&QGraphsTheme::axisYLabelFontChanged); }
    void axisZLabelFontChanged() { emitSignal(&QGraphsTheme::axisZLabelFontChanged); }
    void labelTextColorChanged() { emitSignal(&QGraphsTheme::labelTextColorChanged); }
    void labelBackgroundColorChanged() { emitSignal(&QGraphsTheme::labelBackgroundColorChanged); }
    void labelBackgroundVisibleChanged() { emitSignal(&QGraphsTheme::labelBackgroundVisibleChanged); }
    void labelBorderVisibleChanged() { emitSignal(&QGraphsTheme::labelBorderVisibleChanged); }
    void labelsVisibleChanged() { emitSignal(&QGraphsTheme::labelsVisibleChanged); }
    void seriesColorsChanged() { emitSignal(&QGraphsTheme::seriesColorsChanged); }
    void borderColorsChanged() { emitSignal(&QGraphsTheme::borderColorsChanged); }
    void borderWidthChanged() { emitSignal(&QGraphsTheme::borderWidthChanged); }
    void singleHighlightColorChanged() { emitSignal(&QGraphsTheme::singleHighlightColorChanged); }
    void multiHighlightColorChanged() { emitSignal(&QGraphsTheme::multiHighlightColorChanged); }
    // Any change that the graphs that use the theme draw.
    void update() { emitSignal(&QGraphsTheme::update); }

private:
    static QColor light0() { return QColor(0xf2, 0xf2, 0xf2); }
    static QColor dark0() { return QColor(0x26, 0x26, 0x26); }
    void updateLineDefaults();
    void changed();

    QGraphsThemeLine *m_grid;
    QGraphsThemeLine *m_axisX;
    QGraphsThemeLine *m_axisY;
    QGraphsThemeLine *m_axisZ;
    ColorScheme m_colorScheme = ColorScheme::Automatic;
    Theme m_theme = Theme::QtGreen;
    ColorStyle m_colorStyle = ColorStyle::Uniform;
    QColor m_background, m_plotArea, m_labelText, m_labelBackground, m_singleHighlight, m_multiHighlight;
    bool m_backgroundSet = false;
    bool m_plotAreaSet = false;
    bool m_labelTextSet = false;
    bool m_labelBackgroundSet = false;
    bool m_singleHighlightSet = false;
    bool m_multiHighlightSet = false;
    bool m_backgroundVisible = true;
    bool m_plotAreaBackgroundVisible = true;
    bool m_gridVisible = true;
    bool m_labelBackgroundVisible = true;
    bool m_labelBorderVisible = true;
    bool m_labelsVisible = true;
    QFont m_labelFont;
    QFont m_axisXLabelFont, m_axisYLabelFont, m_axisZLabelFont;
    bool m_axisXFontSet = false;
    bool m_axisYFontSet = false;
    bool m_axisZFontSet = false;
    bool m_labelFontSet = false;
    QList<QColor> m_seriesColors, m_borderColors;
    bool m_seriesColorsSet = false;
    bool m_borderColorsSet = false;
    qreal m_borderWidth = 1.0;
};

// --- Axes ----------------------------------------------------------------------------------------------------------

class QQuickGraphsAbstractAxis : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool lineVisible READ isLineVisible WRITE setLineVisible NOTIFY lineVisibleChanged)
    Q_PROPERTY(bool labelsVisible READ labelsVisible WRITE setLabelsVisible NOTIFY labelsVisibleChanged)
    Q_PROPERTY(qreal labelsAngle READ labelsAngle WRITE setLabelsAngle NOTIFY labelsAngleChanged)
    Q_PROPERTY(QQmlComponent *labelDelegate READ labelDelegate WRITE setLabelDelegate NOTIFY labelDelegateChanged)
    Q_PROPERTY(bool gridVisible READ isGridVisible WRITE setGridVisible NOTIFY gridVisibleChanged)
    Q_PROPERTY(bool subGridVisible READ isSubGridVisible WRITE setSubGridVisible NOTIFY subGridVisibleChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor subColor READ subColor WRITE setSubColor NOTIFY subColorChanged)
    Q_PROPERTY(QString titleText READ titleText WRITE setTitleText NOTIFY titleTextChanged)
    Q_PROPERTY(QColor titleColor READ titleColor WRITE setTitleColor NOTIFY titleColorChanged)
    Q_PROPERTY(bool titleVisible READ isTitleVisible WRITE setTitleVisible NOTIFY titleVisibleChanged)
    Q_PROPERTY(QFont titleFont READ titleFont WRITE setTitleFont NOTIFY titleFontChanged)
    Q_PROPERTY(int alignment READ alignment WRITE setAlignment NOTIFY alignmentChanged)
    Q_PROPERTY(int textElideMode READ textElideMode WRITE setTextElideMode NOTIFY textElideModeChanged)

public:
    explicit QQuickGraphsAbstractAxis(QObject *parent = nullptr) : QObject(parent) {}

    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    bool isLineVisible() const { return m_lineVisible; }
    void setLineVisible(bool visible);
    bool labelsVisible() const { return m_labelsVisible; }
    void setLabelsVisible(bool visible);
    qreal labelsAngle() const { return m_labelsAngle; }
    void setLabelsAngle(qreal angle);
    QQmlComponent *labelDelegate() const { return m_labelDelegate; }
    void setLabelDelegate(QQmlComponent *delegate);
    bool isGridVisible() const { return m_gridVisible; }
    void setGridVisible(bool visible);
    bool isSubGridVisible() const { return m_subGridVisible; }
    void setSubGridVisible(bool visible);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor subColor() const { return m_subColor; }
    void setSubColor(const QColor &color);
    QString titleText() const { return m_titleText; }
    void setTitleText(const QString &text);
    QColor titleColor() const { return m_titleColor; }
    void setTitleColor(const QColor &color);
    bool isTitleVisible() const { return m_titleVisible; }
    void setTitleVisible(bool visible);
    QFont titleFont() const { return m_titleFont; }
    void setTitleFont(const QFont &font);
    int alignment() const { return m_alignment; }
    void setAlignment(int alignment);
    int textElideMode() const { return m_textElideMode; }
    void setTextElideMode(int mode);
    bool titleFontSet() const { return m_titleFontSet; }

    // The ticks of the axis between \a min and \a max of its values, where it has values: a ValueAxis or a
    // DateTimeAxis.
    struct Tick {
        double value;
        QString label;
    };

signals:
    void visibleChanged(bool visible) { emitSignal(&QQuickGraphsAbstractAxis::visibleChanged, visible); }
    void lineVisibleChanged(bool visible) { emitSignal(&QQuickGraphsAbstractAxis::lineVisibleChanged, visible); }
    void labelsVisibleChanged(bool visible) { emitSignal(&QQuickGraphsAbstractAxis::labelsVisibleChanged, visible); }
    void labelsAngleChanged(qreal angle) { emitSignal(&QQuickGraphsAbstractAxis::labelsAngleChanged, angle); }
    void labelDelegateChanged() { emitSignal(&QQuickGraphsAbstractAxis::labelDelegateChanged); }
    void gridVisibleChanged(bool visible) { emitSignal(&QQuickGraphsAbstractAxis::gridVisibleChanged, visible); }
    void subGridVisibleChanged(bool visible) { emitSignal(&QQuickGraphsAbstractAxis::subGridVisibleChanged, visible); }
    void colorChanged(const QColor &color) { emitSignal(&QQuickGraphsAbstractAxis::colorChanged, color); }
    void subColorChanged(const QColor &color) { emitSignal(&QQuickGraphsAbstractAxis::subColorChanged, color); }
    void titleTextChanged(const QString &text) { emitSignal(&QQuickGraphsAbstractAxis::titleTextChanged, text); }
    void titleColorChanged(const QColor &color) { emitSignal(&QQuickGraphsAbstractAxis::titleColorChanged, color); }
    void titleVisibleChanged(bool visible) { emitSignal(&QQuickGraphsAbstractAxis::titleVisibleChanged, visible); }
    void titleFontChanged(const QFont &font) { emitSignal(&QQuickGraphsAbstractAxis::titleFontChanged, font); }
    void alignmentChanged() { emitSignal(&QQuickGraphsAbstractAxis::alignmentChanged); }
    void textElideModeChanged(int mode) { emitSignal(&QQuickGraphsAbstractAxis::textElideModeChanged, mode); }
    // Any change that the graph draws.
    void update() { emitSignal(&QQuickGraphsAbstractAxis::update); }

private:
    QPointer<QQmlComponent> m_labelDelegate;
    QColor m_color, m_subColor, m_titleColor;
    QString m_titleText;
    QFont m_titleFont;
    qreal m_labelsAngle = 0;
    int m_alignment = 0;
    int m_textElideMode = Qt::ElideNone;
    bool m_visible = true;
    bool m_lineVisible = true;
    bool m_labelsVisible = true;
    bool m_gridVisible = true;
    bool m_subGridVisible = true;
    bool m_titleVisible = true;
    bool m_titleFontSet = false;
};

class QQuickGraphsValueAxis : public QQuickGraphsAbstractAxis {
    Q_OBJECT
    Q_PROPERTY(qreal min READ min WRITE setMin NOTIFY minChanged)
    Q_PROPERTY(qreal max READ max WRITE setMax NOTIFY maxChanged)
    Q_PROPERTY(QString labelFormat READ labelFormat WRITE setLabelFormat NOTIFY labelFormatChanged)
    Q_PROPERTY(int labelDecimals READ labelDecimals WRITE setLabelDecimals NOTIFY labelDecimalsChanged)
    Q_PROPERTY(int subTickCount READ subTickCount WRITE setSubTickCount NOTIFY subTickCountChanged)
    Q_PROPERTY(qreal tickAnchor READ tickAnchor WRITE setTickAnchor NOTIFY tickAnchorChanged)
    Q_PROPERTY(qreal tickInterval READ tickInterval WRITE setTickInterval NOTIFY tickIntervalChanged)
    Q_PROPERTY(qreal pan READ pan WRITE setPan NOTIFY panChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)

public:
    explicit QQuickGraphsValueAxis(QObject *parent = nullptr) : QQuickGraphsAbstractAxis(parent) {}

    qreal min() const { return m_min; }
    void setMin(qreal min);
    qreal max() const { return m_max; }
    void setMax(qreal max);
    QString labelFormat() const { return m_labelFormat; }
    void setLabelFormat(const QString &format);
    int labelDecimals() const { return m_labelDecimals; }
    void setLabelDecimals(int decimals);
    int subTickCount() const { return m_subTickCount; }
    void setSubTickCount(int count);
    qreal tickAnchor() const { return m_tickAnchor; }
    void setTickAnchor(qreal anchor);
    qreal tickInterval() const { return m_tickInterval; }
    void setTickInterval(qreal interval);
    qreal pan() const { return m_pan; }
    void setPan(qreal pan);
    qreal zoom() const { return m_zoom; }
    void setZoom(qreal zoom);

    // The range shown, after the pan and zoom.
    qreal visualMin() const;
    qreal visualMax() const;
    // The interval of the main ticks: tickInterval, or a round tenth of the range shown.
    double effectiveInterval() const;
    QList<Tick> ticks() const;
    // The values of the sub-ticks between the main ticks.
    QList<double> subTicks() const;
    QString formatValue(double value) const;

signals:
    void minChanged(qreal min) { emitSignal(&QQuickGraphsValueAxis::minChanged, min); }
    void maxChanged(qreal max) { emitSignal(&QQuickGraphsValueAxis::maxChanged, max); }
    void rangeChanged(qreal min, qreal max) { emitSignal(&QQuickGraphsValueAxis::rangeChanged, min, max); }
    void labelFormatChanged(const QString &format) { emitSignal(&QQuickGraphsValueAxis::labelFormatChanged, format); }
    void labelDecimalsChanged(int decimals) { emitSignal(&QQuickGraphsValueAxis::labelDecimalsChanged, decimals); }
    void subTickCountChanged(int count) { emitSignal(&QQuickGraphsValueAxis::subTickCountChanged, count); }
    void tickAnchorChanged(qreal anchor) { emitSignal(&QQuickGraphsValueAxis::tickAnchorChanged, anchor); }
    void tickIntervalChanged(qreal interval) { emitSignal(&QQuickGraphsValueAxis::tickIntervalChanged, interval); }
    void panChanged(qreal pan) { emitSignal(&QQuickGraphsValueAxis::panChanged, pan); }
    void zoomChanged(qreal zoom) { emitSignal(&QQuickGraphsValueAxis::zoomChanged, zoom); }

private:
    void setRange(qreal min, qreal max);

    QString m_labelFormat;
    qreal m_min = 0;
    qreal m_max = 10;
    qreal m_tickAnchor = 0;
    qreal m_tickInterval = 0;
    qreal m_pan = 0;
    qreal m_zoom = 1;
    int m_labelDecimals = -1;
    int m_subTickCount = 0;
};

class QQuickGraphsBarCategoryAxis : public QQuickGraphsAbstractAxis {
    Q_OBJECT
    Q_PROPERTY(QStringList categories READ categories WRITE setCategories NOTIFY categoriesChanged)
    Q_PROPERTY(QString min READ min WRITE setMin NOTIFY minChanged)
    Q_PROPERTY(QString max READ max WRITE setMax NOTIFY maxChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit QQuickGraphsBarCategoryAxis(QObject *parent = nullptr) : QQuickGraphsAbstractAxis(parent) {}

    QStringList categories() const { return m_categories; }
    void setCategories(const QStringList &categories);
    QString min() const { return m_min; }
    void setMin(const QString &min);
    QString max() const { return m_max; }
    void setMax(const QString &max);
    int count() const { return static_cast<int>(m_categories.size()); }

    Q_INVOKABLE void append(const QVariant &categories);
    Q_INVOKABLE QString at(int index) const { return m_categories.value(index); }
    Q_INVOKABLE void clear();
    Q_INVOKABLE void insert(int index, const QString &category);
    Q_INVOKABLE void remove(const QVariant &category);
    Q_INVOKABLE void replace(const QString &oldCategory, const QString &newCategory);

    // The categories shown, from min to max.
    QStringList shownCategories() const;
    // The first category, by index into categories, and how many are shown.
    int firstShown() const;

signals:
    void categoriesChanged() { emitSignal(&QQuickGraphsBarCategoryAxis::categoriesChanged); }
    void minChanged(const QString &min) { emitSignal(&QQuickGraphsBarCategoryAxis::minChanged, min); }
    void maxChanged(const QString &max) { emitSignal(&QQuickGraphsBarCategoryAxis::maxChanged, max); }
    void categoryRangeChanged(const QString &min, const QString &max) {
        emitSignal(&QQuickGraphsBarCategoryAxis::categoryRangeChanged, min, max);
    }
    void countChanged() { emitSignal(&QQuickGraphsBarCategoryAxis::countChanged); }

private:
    void changed(int oldCount);
    void setRange(const QString &min, const QString &max);

    QStringList m_categories;
    QString m_min, m_max;
};

class QQuickGraphsDateTimeAxis : public QQuickGraphsAbstractAxis {
    Q_OBJECT
    Q_PROPERTY(QDateTime min READ min WRITE setMin NOTIFY minChanged)
    Q_PROPERTY(QDateTime max READ max WRITE setMax NOTIFY maxChanged)
    Q_PROPERTY(QString labelFormat READ labelFormat WRITE setLabelFormat NOTIFY labelFormatChanged)
    Q_PROPERTY(int subTickCount READ subTickCount WRITE setSubTickCount NOTIFY subTickCountChanged)
    Q_PROPERTY(qreal tickInterval READ tickInterval WRITE setTickInterval NOTIFY tickIntervalChanged)

public:
    explicit QQuickGraphsDateTimeAxis(QObject *parent = nullptr);

    QDateTime min() const { return m_min; }
    void setMin(const QDateTime &min);
    QDateTime max() const { return m_max; }
    void setMax(const QDateTime &max);
    QString labelFormat() const { return m_labelFormat; }
    void setLabelFormat(const QString &format);
    int subTickCount() const { return m_subTickCount; }
    void setSubTickCount(int count);
    qreal tickInterval() const { return m_tickInterval; }
    void setTickInterval(qreal interval);

    // The range in milliseconds since the epoch, the values of the series.
    double minValue() const { return static_cast<double>(m_min.toMSecsSinceEpoch()); }
    double maxValue() const { return static_cast<double>(m_max.toMSecsSinceEpoch()); }
    QList<Tick> ticks() const;
    QList<double> subTicks() const;

signals:
    void minChanged(const QDateTime &min) { emitSignal(&QQuickGraphsDateTimeAxis::minChanged, min); }
    void maxChanged(const QDateTime &max) { emitSignal(&QQuickGraphsDateTimeAxis::maxChanged, max); }
    void rangeChanged(qreal min, qreal max) { emitSignal(&QQuickGraphsDateTimeAxis::rangeChanged, min, max); }
    void labelFormatChanged(const QString &format) {
        emitSignal(&QQuickGraphsDateTimeAxis::labelFormatChanged, format);
    }
    void subTickCountChanged(int count) { emitSignal(&QQuickGraphsDateTimeAxis::subTickCountChanged, count); }
    void tickIntervalChanged(qreal interval) { emitSignal(&QQuickGraphsDateTimeAxis::tickIntervalChanged, interval); }

private:
    QDateTime m_min, m_max;
    QString m_labelFormat = QStringLiteral("dd-MMMM-yy");
    qreal m_tickInterval = 0;
    int m_subTickCount = 0;
};

// --- Series --------------------------------------------------------------------------------------------------------

class QQuickGraphsAbstractSeries : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(SeriesType type READ type CONSTANT)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool selectable READ isSelectable WRITE setSelectable NOTIFY selectableChanged)
    Q_PROPERTY(bool hoverable READ isHoverable WRITE setHoverable NOTIFY hoverableChanged)
    Q_PROPERTY(bool hovered READ isHovered NOTIFY hoveredChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(qreal valuesMultiplier READ valuesMultiplier WRITE setValuesMultiplier NOTIFY valuesMultiplierChanged)
    Q_PROPERTY(QVariantList legendData READ legendData NOTIFY legendDataChanged)
    Q_PROPERTY(QQuickGraphsAbstractAxis *axisX READ axisX WRITE setAxisX NOTIFY axisXChanged)
    Q_PROPERTY(QQuickGraphsAbstractAxis *axisY READ axisY WRITE setAxisY NOTIFY axisYChanged)
    Q_PROPERTY(int zValue READ zValue WRITE setZValue NOTIFY zValueChanged)

public:
    enum class SeriesType { Line, Bar, Scatter, Pie, Spline, Area, Custom };
    Q_ENUM(SeriesType)

    explicit QQuickGraphsAbstractSeries(QObject *parent = nullptr) : QObject(parent) {}
    ~QQuickGraphsAbstractSeries() override;

    virtual SeriesType type() const { return SeriesType::Custom; }
    QString name() const { return m_name; }
    void setName(const QString &name);
    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);
    bool isSelectable() const { return m_selectable; }
    void setSelectable(bool selectable);
    bool isHoverable() const { return m_hoverable; }
    void setHoverable(bool hoverable);
    bool isHovered() const { return m_hovered; }
    void setHovered(bool hovered);
    qreal opacity() const { return m_opacity; }
    void setOpacity(qreal opacity);
    qreal valuesMultiplier() const { return m_valuesMultiplier; }
    void setValuesMultiplier(qreal multiplier);
    virtual QVariantList legendData() const;
    QQuickGraphsAbstractAxis *axisX() const { return m_axisX; }
    void setAxisX(QQuickGraphsAbstractAxis *axis);
    QQuickGraphsAbstractAxis *axisY() const { return m_axisY; }
    void setAxisY(QQuickGraphsAbstractAxis *axis);
    int zValue() const { return m_zValue; }
    void setZValue(int z);

    QQuickGraphsView *graph() const { return m_graph; }
    void setGraph(QQuickGraphsView *graph);
    bool isComplete() const { return m_complete; }

    void classBegin() override {}
    void componentComplete() override;

signals:
    void nameChanged() { emitSignal(&QQuickGraphsAbstractSeries::nameChanged); }
    void visibleChanged() { emitSignal(&QQuickGraphsAbstractSeries::visibleChanged); }
    void selectableChanged() { emitSignal(&QQuickGraphsAbstractSeries::selectableChanged); }
    void hoverableChanged() { emitSignal(&QQuickGraphsAbstractSeries::hoverableChanged); }
    void hoveredChanged() { emitSignal(&QQuickGraphsAbstractSeries::hoveredChanged); }
    void opacityChanged() { emitSignal(&QQuickGraphsAbstractSeries::opacityChanged); }
    void valuesMultiplierChanged() { emitSignal(&QQuickGraphsAbstractSeries::valuesMultiplierChanged); }
    void legendDataChanged() { emitSignal(&QQuickGraphsAbstractSeries::legendDataChanged); }
    void axisXChanged(QQuickGraphsAbstractAxis *axis) { emitSignal(&QQuickGraphsAbstractSeries::axisXChanged, axis); }
    void axisYChanged(QQuickGraphsAbstractAxis *axis) { emitSignal(&QQuickGraphsAbstractSeries::axisYChanged, axis); }
    void zValueChanged(int z) { emitSignal(&QQuickGraphsAbstractSeries::zValueChanged, z); }
    // Any change that the graph draws.
    void update() { emitSignal(&QQuickGraphsAbstractSeries::update); }

protected:
    QPointer<QQuickGraphsView> m_graph;

private:
    QPointer<QQuickGraphsAbstractAxis> m_axisX, m_axisY;
    QString m_name;
    qreal m_opacity = 1.0;
    qreal m_valuesMultiplier = 1.0;
    int m_zValue = 0;
    bool m_visible = true;
    bool m_selectable = false;
    bool m_hoverable = false;
    bool m_hovered = false;
    bool m_complete = false;
};

// XYPoint { x: 1; y: 2 }, a point of an XY series declared in QML.
class QQuickGraphsXYPoint : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)

public:
    explicit QQuickGraphsXYPoint(QObject *parent = nullptr) : QObject(parent) {}
    qreal x() const { return m_x; }
    void setX(qreal x);
    qreal y() const { return m_y; }
    void setY(qreal y);

signals:
    void xChanged() { emitSignal(&QQuickGraphsXYPoint::xChanged); }
    void yChanged() { emitSignal(&QQuickGraphsXYPoint::yChanged); }

private:
    qreal m_x = 0;
    qreal m_y = 0;
};

class QQuickGraphsXYSeries : public QQuickGraphsAbstractSeries {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged)
    Q_PROPERTY(QQmlComponent *pointDelegate READ pointDelegate WRITE setPointDelegate NOTIFY pointDelegateChanged)
    Q_PROPERTY(bool draggable READ isDraggable WRITE setDraggable NOTIFY draggableChanged)
    Q_PROPERTY(QVariantList selectedPoints READ selectedPointList NOTIFY selectedPointsChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QQmlListProperty<QObject> seriesChildren READ seriesChildren)
    Q_CLASSINFO("DefaultProperty", "seriesChildren")

public:
    explicit QQuickGraphsXYSeries(QObject *parent = nullptr) : QQuickGraphsAbstractSeries(parent) {}

    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor selectedColor() const { return m_selectedColor; }
    void setSelectedColor(const QColor &color);
    QQmlComponent *pointDelegate() const { return m_pointDelegate; }
    void setPointDelegate(QQmlComponent *delegate);
    bool isDraggable() const { return m_draggable; }
    void setDraggable(bool draggable);
    QVariantList selectedPointList() const;
    const QList<int> &selectedPoints() const { return m_selected; }
    int count() const { return static_cast<int>(m_points.size()); }
    QQmlListProperty<QObject> seriesChildren();
    const QList<QPointF> &points() const { return m_points; }

    Q_INVOKABLE void append(const QVariant &pointOrPoints);
    Q_INVOKABLE void append(qreal x, qreal y) { append(QVariant(QPointF(x, y))); }
    Q_INVOKABLE QPointF at(int index) const { return m_points.value(index); }
    Q_INVOKABLE void clear();
    Q_INVOKABLE int find(const QVariant &point) const;
    Q_INVOKABLE void insert(int index, const QVariant &point);
    Q_INVOKABLE void remove(const QVariant &indexOrPoint);
    Q_INVOKABLE void remove(qreal x, qreal y) { remove(QVariant(QPointF(x, y))); }
    Q_INVOKABLE void removeMultiple(int index, int count);
    Q_INVOKABLE void replace(const QVariant &points);
    Q_INVOKABLE void replace(const QVariant &oldPointOrIndex, const QVariant &newPoint);
    Q_INVOKABLE void replace(int index, qreal newX, qreal newY) { replace(QVariant(index), QPointF(newX, newY)); }
    Q_INVOKABLE void replace(qreal oldX, qreal oldY, qreal newX, qreal newY) {
        replace(QVariant(QPointF(oldX, oldY)), QPointF(newX, newY));
    }
    Q_INVOKABLE bool take(const QVariant &point);
    Q_INVOKABLE bool isPointSelected(int index) const { return m_selected.contains(index); }
    Q_INVOKABLE void selectPoint(int index) { setPointSelected(index, true); }
    Q_INVOKABLE void deselectPoint(int index) { setPointSelected(index, false); }
    Q_INVOKABLE void setPointSelected(int index, bool selected);
    Q_INVOKABLE void selectAllPoints();
    Q_INVOKABLE void deselectAllPoints();
    Q_INVOKABLE void selectPoints(const QVariantList &indexes);
    Q_INVOKABLE void deselectPoints(const QVariantList &indexes);
    Q_INVOKABLE void toggleSelection(const QVariantList &indexes);

    void componentComplete() override;
    QVariantList legendData() const override;

    // The point of a JavaScript point, Qt.point() or { x, y }.
    static bool toPoint(const QVariant &value, QPointF *point);

signals:
    void colorChanged(const QColor &color) { emitSignal(&QQuickGraphsXYSeries::colorChanged, color); }
    void selectedColorChanged(const QColor &color) { emitSignal(&QQuickGraphsXYSeries::selectedColorChanged, color); }
    void pointDelegateChanged() { emitSignal(&QQuickGraphsXYSeries::pointDelegateChanged); }
    void draggableChanged() { emitSignal(&QQuickGraphsXYSeries::draggableChanged); }
    void selectedPointsChanged() { emitSignal(&QQuickGraphsXYSeries::selectedPointsChanged); }
    void countChanged() { emitSignal(&QQuickGraphsXYSeries::countChanged); }
    void pointReplaced(int index) { emitSignal(&QQuickGraphsXYSeries::pointReplaced, index); }
    void pointsReplaced() { emitSignal(&QQuickGraphsXYSeries::pointsReplaced); }
    void pointAdded(int index) { emitSignal(&QQuickGraphsXYSeries::pointAdded, index); }
    void pointsAdded(int start, int end) { emitSignal(&QQuickGraphsXYSeries::pointsAdded, start, end); }
    void pointRemoved(int index) { emitSignal(&QQuickGraphsXYSeries::pointRemoved, index); }
    void pointsRemoved(int index, int count) { emitSignal(&QQuickGraphsXYSeries::pointsRemoved, index, count); }
    void clicked(const QPointF &point) { emitSignal(&QQuickGraphsXYSeries::clicked, point); }
    void doubleClicked(const QPointF &point) { emitSignal(&QQuickGraphsXYSeries::doubleClicked, point); }
    void pressed(const QPointF &point) { emitSignal(&QQuickGraphsXYSeries::pressed, point); }
    void released(const QPointF &point) { emitSignal(&QQuickGraphsXYSeries::released, point); }

private:
    static void appendChild(QQmlListProperty<QObject> *list, QObject *child);
    static qsizetype childCount(QQmlListProperty<QObject> *list);
    static QObject *childAt(QQmlListProperty<QObject> *list, qsizetype index);
    void pointsChanged();
    void removeSelectedFrom(int index, int count);

    QList<QPointF> m_points;
    QList<QObject *> m_children;
    QList<int> m_selected;
    QColor m_color, m_selectedColor;
    QPointer<QQmlComponent> m_pointDelegate;
    bool m_draggable = false;
};

class QQuickGraphsLineSeries : public QQuickGraphsXYSeries {
    Q_OBJECT
    Q_PROPERTY(qreal width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(int capStyle READ capStyle WRITE setCapStyle NOTIFY capStyleChanged)

public:
    explicit QQuickGraphsLineSeries(QObject *parent = nullptr) : QQuickGraphsXYSeries(parent) {}
    SeriesType type() const override { return SeriesType::Line; }
    qreal width() const { return m_width; }
    void setWidth(qreal width);
    int capStyle() const { return m_capStyle; }
    void setCapStyle(int style);

    // The value at the point \a x, \a y of the graph.
    Q_INVOKABLE QPointF dataPointCoordinatesAt(qreal x, qreal y) const;

signals:
    void widthChanged() { emitSignal(&QQuickGraphsLineSeries::widthChanged); }
    void capStyleChanged() { emitSignal(&QQuickGraphsLineSeries::capStyleChanged); }

protected:
    qreal m_width = 2.0;
    int m_capStyle = Qt::SquareCap;
};

class QQuickGraphsSplineSeries : public QQuickGraphsLineSeries {
    Q_OBJECT

public:
    explicit QQuickGraphsSplineSeries(QObject *parent = nullptr) : QQuickGraphsLineSeries(parent) { m_width = 1.0; }
    SeriesType type() const override { return SeriesType::Spline; }
};

class QQuickGraphsScatterSeries : public QQuickGraphsXYSeries {
    Q_OBJECT

public:
    explicit QQuickGraphsScatterSeries(QObject *parent = nullptr) : QQuickGraphsXYSeries(parent) {}
    SeriesType type() const override { return SeriesType::Scatter; }
};

class QQuickGraphsAreaSeries : public QQuickGraphsAbstractSeries {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged)
    Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY borderColorChanged)
    Q_PROPERTY(QColor selectedBorderColor READ selectedBorderColor WRITE setSelectedBorderColor NOTIFY
                   selectedBorderColorChanged)
    Q_PROPERTY(qreal borderWidth READ borderWidth WRITE setBorderWidth NOTIFY borderWidthChanged)
    Q_PROPERTY(bool selected READ isSelected WRITE setSelected NOTIFY selectedChanged)
    Q_PROPERTY(QQuickGraphsXYSeries *upperSeries READ upperSeries WRITE setUpperSeries NOTIFY upperSeriesChanged)
    Q_PROPERTY(QQuickGraphsXYSeries *lowerSeries READ lowerSeries WRITE setLowerSeries NOTIFY lowerSeriesChanged)

public:
    explicit QQuickGraphsAreaSeries(QObject *parent = nullptr) : QQuickGraphsAbstractSeries(parent) {}
    SeriesType type() const override { return SeriesType::Area; }

    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor selectedColor() const { return m_selectedColor; }
    void setSelectedColor(const QColor &color);
    QColor borderColor() const { return m_borderColor; }
    void setBorderColor(const QColor &color);
    QColor selectedBorderColor() const { return m_selectedBorderColor; }
    void setSelectedBorderColor(const QColor &color);
    qreal borderWidth() const { return m_borderWidth; }
    void setBorderWidth(qreal width);
    bool isSelected() const { return m_selected; }
    void setSelected(bool selected);
    QQuickGraphsXYSeries *upperSeries() const { return m_upper; }
    void setUpperSeries(QQuickGraphsXYSeries *series);
    QQuickGraphsXYSeries *lowerSeries() const { return m_lower; }
    void setLowerSeries(QQuickGraphsXYSeries *series);
    QVariantList legendData() const override;

signals:
    void colorChanged(const QColor &color) { emitSignal(&QQuickGraphsAreaSeries::colorChanged, color); }
    void selectedColorChanged(const QColor &color) { emitSignal(&QQuickGraphsAreaSeries::selectedColorChanged, color); }
    void borderColorChanged(const QColor &color) { emitSignal(&QQuickGraphsAreaSeries::borderColorChanged, color); }
    void selectedBorderColorChanged(const QColor &color) {
        emitSignal(&QQuickGraphsAreaSeries::selectedBorderColorChanged, color);
    }
    void borderWidthChanged() { emitSignal(&QQuickGraphsAreaSeries::borderWidthChanged); }
    void selectedChanged() { emitSignal(&QQuickGraphsAreaSeries::selectedChanged); }
    void upperSeriesChanged() { emitSignal(&QQuickGraphsAreaSeries::upperSeriesChanged); }
    void lowerSeriesChanged() { emitSignal(&QQuickGraphsAreaSeries::lowerSeriesChanged); }
    void clicked(const QPointF &point) { emitSignal(&QQuickGraphsAreaSeries::clicked, point); }
    void doubleClicked(const QPointF &point) { emitSignal(&QQuickGraphsAreaSeries::doubleClicked, point); }
    void pressed(const QPointF &point) { emitSignal(&QQuickGraphsAreaSeries::pressed, point); }
    void released(const QPointF &point) { emitSignal(&QQuickGraphsAreaSeries::released, point); }

private:
    void watch(QQuickGraphsXYSeries *series);

    QPointer<QQuickGraphsXYSeries> m_upper, m_lower;
    QColor m_color, m_selectedColor, m_borderColor, m_selectedBorderColor;
    qreal m_borderWidth = -1;
    bool m_selected = false;
};

class QQuickGraphsBarSet : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY borderColorChanged)
    Q_PROPERTY(qreal borderWidth READ borderWidth WRITE setBorderWidth NOTIFY borderWidthChanged)
    Q_PROPERTY(QColor labelColor READ labelColor WRITE setLabelColor NOTIFY labelColorChanged)
    Q_PROPERTY(QColor selectedColor READ selectedColor WRITE setSelectedColor NOTIFY selectedColorChanged)
    Q_PROPERTY(QVariantList values READ valueList WRITE setValueList NOTIFY valuesChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QVariantList selectedBars READ selectedBarList NOTIFY selectedBarsChanged)

public:
    explicit QQuickGraphsBarSet(QObject *parent = nullptr) : QObject(parent) {}

    QString label() const { return m_label; }
    void setLabel(const QString &label);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor borderColor() const { return m_borderColor; }
    void setBorderColor(const QColor &color);
    qreal borderWidth() const { return m_borderWidth; }
    void setBorderWidth(qreal width);
    QColor labelColor() const { return m_labelColor; }
    void setLabelColor(const QColor &color);
    QColor selectedColor() const { return m_selectedColor; }
    void setSelectedColor(const QColor &color);
    QVariantList valueList() const;
    void setValueList(const QVariantList &values);
    const QList<qreal> &values() const { return m_values; }
    QVariantList selectedBarList() const;

    Q_INVOKABLE int count() const { return static_cast<int>(m_values.size()); }
    Q_INVOKABLE void append(const QVariant &valueOrValues);
    Q_INVOKABLE void insert(int index, qreal value);
    Q_INVOKABLE void remove(int index, int count = 1);
    Q_INVOKABLE void replace(int index, qreal value);
    Q_INVOKABLE qreal at(int index) const { return m_values.value(index); }
    Q_INVOKABLE qreal sum() const;
    Q_INVOKABLE void clear();
    Q_INVOKABLE bool isBarSelected(int index) const { return m_selected.contains(index); }
    Q_INVOKABLE void selectBar(int index) { setBarSelected(index, true); }
    Q_INVOKABLE void deselectBar(int index) { setBarSelected(index, false); }
    Q_INVOKABLE void setBarSelected(int index, bool selected);
    Q_INVOKABLE void selectAllBars();
    Q_INVOKABLE void deselectAllBars();
    Q_INVOKABLE void selectBars(const QVariantList &indexes);
    Q_INVOKABLE void deselectBars(const QVariantList &indexes);
    Q_INVOKABLE void toggleSelection(const QVariantList &indexes);

signals:
    void labelChanged() { emitSignal(&QQuickGraphsBarSet::labelChanged); }
    void colorChanged(const QColor &color) { emitSignal(&QQuickGraphsBarSet::colorChanged, color); }
    void borderColorChanged(const QColor &color) { emitSignal(&QQuickGraphsBarSet::borderColorChanged, color); }
    void borderWidthChanged(qreal width) { emitSignal(&QQuickGraphsBarSet::borderWidthChanged, width); }
    void labelColorChanged(const QColor &color) { emitSignal(&QQuickGraphsBarSet::labelColorChanged, color); }
    void selectedColorChanged(const QColor &color) { emitSignal(&QQuickGraphsBarSet::selectedColorChanged, color); }
    void valuesChanged() { emitSignal(&QQuickGraphsBarSet::valuesChanged); }
    void countChanged() { emitSignal(&QQuickGraphsBarSet::countChanged); }
    void selectedBarsChanged(const QVariantList &indexes) {
        emitSignal(&QQuickGraphsBarSet::selectedBarsChanged, indexes);
    }
    void valueAdded(int index, int count) { emitSignal(&QQuickGraphsBarSet::valueAdded, index, count); }
    void valuesAdded(int index, int count) { emitSignal(&QQuickGraphsBarSet::valuesAdded, index, count); }
    void valueRemoved(int index, int count) { emitSignal(&QQuickGraphsBarSet::valueRemoved, index, count); }
    void valuesRemoved(int index, int count) { emitSignal(&QQuickGraphsBarSet::valuesRemoved, index, count); }
    void valueChanged(int index) { emitSignal(&QQuickGraphsBarSet::valueChanged, index); }
    void updatedBars() { emitSignal(&QQuickGraphsBarSet::updatedBars); }
    // Any change that the graph draws.
    void update() { emitSignal(&QQuickGraphsBarSet::update); }

private:
    void valuesEdited();

    QList<qreal> m_values;
    QList<int> m_selected;
    QString m_label;
    QColor m_color, m_borderColor, m_labelColor, m_selectedColor;
    qreal m_borderWidth = -1;
};

class QQuickGraphsBarSeries : public QQuickGraphsAbstractSeries {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QQuickGraphsBarSet> barSets READ barSets)
    Q_PROPERTY(QVariantList seriesColors READ seriesColorList WRITE setSeriesColorList NOTIFY seriesColorsChanged)
    Q_PROPERTY(QVariantList borderColors READ borderColorList WRITE setBorderColorList NOTIFY borderColorsChanged)
    Q_PROPERTY(BarsType barsType READ barsType WRITE setBarsType NOTIFY barsTypeChanged)
    Q_PROPERTY(qreal barWidth READ barWidth WRITE setBarWidth NOTIFY barWidthChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool labelsVisible READ labelsVisible WRITE setLabelsVisible NOTIFY labelsVisibleChanged)
    Q_PROPERTY(QString labelsFormat READ labelsFormat WRITE setLabelsFormat NOTIFY labelsFormatChanged)
    Q_PROPERTY(LabelsPosition labelsPosition READ labelsPosition WRITE setLabelsPosition NOTIFY labelsPositionChanged)
    Q_PROPERTY(qreal labelsMargin READ labelsMargin WRITE setLabelsMargin NOTIFY labelsMarginChanged)
    Q_PROPERTY(qreal labelsAngle READ labelsAngle WRITE setLabelsAngle NOTIFY labelsAngleChanged)
    Q_PROPERTY(int labelsPrecision READ labelsPrecision WRITE setLabelsPrecision NOTIFY labelsPrecisionChanged)
    Q_PROPERTY(QQmlComponent *barDelegate READ barDelegate WRITE setBarDelegate NOTIFY barDelegateChanged)
    Q_CLASSINFO("DefaultProperty", "barSets")

public:
    enum class BarsType { Groups, Stacked, StackedPercent };
    Q_ENUM(BarsType)
    enum class LabelsPosition { Center, InsideEnd, InsideBase, OutsideEnd };
    Q_ENUM(LabelsPosition)

    explicit QQuickGraphsBarSeries(QObject *parent = nullptr) : QQuickGraphsAbstractSeries(parent) {}
    SeriesType type() const override { return SeriesType::Bar; }

    QQmlListProperty<QQuickGraphsBarSet> barSets();
    const QList<QQuickGraphsBarSet *> &sets() const { return m_sets; }
    QVariantList seriesColorList() const;
    void setSeriesColorList(const QVariantList &colors);
    const QList<QColor> &seriesColors() const { return m_seriesColors; }
    QVariantList borderColorList() const;
    void setBorderColorList(const QVariantList &colors);
    const QList<QColor> &borderColors() const { return m_borderColors; }
    BarsType barsType() const { return m_barsType; }
    void setBarsType(BarsType type);
    qreal barWidth() const { return m_barWidth; }
    void setBarWidth(qreal width);
    int count() const { return static_cast<int>(m_sets.size()); }
    bool labelsVisible() const { return m_labelsVisible; }
    void setLabelsVisible(bool visible);
    QString labelsFormat() const { return m_labelsFormat; }
    void setLabelsFormat(const QString &format);
    LabelsPosition labelsPosition() const { return m_labelsPosition; }
    void setLabelsPosition(LabelsPosition position);
    qreal labelsMargin() const { return m_labelsMargin; }
    void setLabelsMargin(qreal margin);
    qreal labelsAngle() const { return m_labelsAngle; }
    void setLabelsAngle(qreal angle);
    int labelsPrecision() const { return m_labelsPrecision; }
    void setLabelsPrecision(int precision);
    QQmlComponent *barDelegate() const { return m_barDelegate; }
    void setBarDelegate(QQmlComponent *delegate);
    QVariantList legendData() const override;

    Q_INVOKABLE QQuickGraphsBarSet *at(int index) const { return m_sets.value(index); }
    Q_INVOKABLE bool append(QQuickGraphsBarSet *set);
    Q_INVOKABLE bool insert(int index, QQuickGraphsBarSet *set);
    Q_INVOKABLE bool remove(const QVariant &setOrIndex);
    Q_INVOKABLE void removeMultiple(int index, int count);
    Q_INVOKABLE bool replace(const QVariant &sets);
    Q_INVOKABLE bool replace(const QVariant &oldSetOrIndex, QQuickGraphsBarSet *newSet);
    Q_INVOKABLE int find(QQuickGraphsBarSet *set) const { return static_cast<int>(m_sets.indexOf(set)); }
    Q_INVOKABLE void clear();

    // The text of a bar's label for \a value.
    QString labelText(qreal value) const;

signals:
    void seriesColorsChanged() { emitSignal(&QQuickGraphsBarSeries::seriesColorsChanged); }
    void borderColorsChanged() { emitSignal(&QQuickGraphsBarSeries::borderColorsChanged); }
    void barsTypeChanged() { emitSignal(&QQuickGraphsBarSeries::barsTypeChanged); }
    void barWidthChanged() { emitSignal(&QQuickGraphsBarSeries::barWidthChanged); }
    void countChanged() { emitSignal(&QQuickGraphsBarSeries::countChanged); }
    void labelsVisibleChanged(bool visible) { emitSignal(&QQuickGraphsBarSeries::labelsVisibleChanged, visible); }
    void labelsFormatChanged(const QString &format) { emitSignal(&QQuickGraphsBarSeries::labelsFormatChanged, format); }
    void labelsPositionChanged() { emitSignal(&QQuickGraphsBarSeries::labelsPositionChanged); }
    void labelsMarginChanged(qreal margin) { emitSignal(&QQuickGraphsBarSeries::labelsMarginChanged, margin); }
    void labelsAngleChanged(qreal angle) { emitSignal(&QQuickGraphsBarSeries::labelsAngleChanged, angle); }
    void labelsPrecisionChanged(int precision) {
        emitSignal(&QQuickGraphsBarSeries::labelsPrecisionChanged, precision);
    }
    void barDelegateChanged() { emitSignal(&QQuickGraphsBarSeries::barDelegateChanged); }
    void barsetsAdded() { emitSignal(&QQuickGraphsBarSeries::barsetsAdded); }
    void barsetsRemoved() { emitSignal(&QQuickGraphsBarSeries::barsetsRemoved); }
    void barsetsReplaced() { emitSignal(&QQuickGraphsBarSeries::barsetsReplaced); }
    void clicked(int index, QQuickGraphsBarSet *set) { emitSignal(&QQuickGraphsBarSeries::clicked, index, set); }
    void doubleClicked(int index, QQuickGraphsBarSet *set) {
        emitSignal(&QQuickGraphsBarSeries::doubleClicked, index, set);
    }
    void pressed(int index, QQuickGraphsBarSet *set) { emitSignal(&QQuickGraphsBarSeries::pressed, index, set); }
    void released(int index, QQuickGraphsBarSet *set) { emitSignal(&QQuickGraphsBarSeries::released, index, set); }

private:
    static void appendSet(QQmlListProperty<QQuickGraphsBarSet> *list, QQuickGraphsBarSet *set);
    static qsizetype setCount(QQmlListProperty<QQuickGraphsBarSet> *list);
    static QQuickGraphsBarSet *setAt(QQmlListProperty<QQuickGraphsBarSet> *list, qsizetype index);
    static void clearSets(QQmlListProperty<QQuickGraphsBarSet> *list);
    void adopt(QQuickGraphsBarSet *set);
    void setsChanged();

    QList<QQuickGraphsBarSet *> m_sets;
    QList<QColor> m_seriesColors, m_borderColors;
    QString m_labelsFormat;
    QPointer<QQmlComponent> m_barDelegate;
    qreal m_barWidth = 0.5;
    qreal m_labelsMargin = 0;
    qreal m_labelsAngle = 0;
    int m_labelsPrecision = 6;
    BarsType m_barsType = BarsType::Groups;
    LabelsPosition m_labelsPosition = LabelsPosition::Center;
    bool m_labelsVisible = false;
};

class QQuickGraphsPieSeries;

class QQuickGraphsPieSlice : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(qreal value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(bool labelVisible READ isLabelVisible WRITE setLabelVisible NOTIFY labelVisibleChanged)
    Q_PROPERTY(LabelPosition labelPosition READ labelPosition WRITE setLabelPosition NOTIFY labelPositionChanged)
    Q_PROPERTY(QColor labelColor READ labelColor WRITE setLabelColor NOTIFY labelColorChanged)
    Q_PROPERTY(QFont labelFont READ labelFont WRITE setLabelFont NOTIFY labelFontChanged)
    Q_PROPERTY(qreal labelArmLengthFactor READ labelArmLengthFactor WRITE setLabelArmLengthFactor NOTIFY
                   labelArmLengthFactorChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY borderColorChanged)
    Q_PROPERTY(qreal borderWidth READ borderWidth WRITE setBorderWidth NOTIFY borderWidthChanged)
    Q_PROPERTY(bool exploded READ isExploded WRITE setExploded NOTIFY explodedChanged)
    Q_PROPERTY(qreal explodeDistanceFactor READ explodeDistanceFactor WRITE setExplodeDistanceFactor NOTIFY
                   explodeDistanceFactorChanged)
    Q_PROPERTY(qreal percentage READ percentage NOTIFY percentageChanged)
    Q_PROPERTY(qreal startAngle READ startAngle NOTIFY startAngleChanged)
    Q_PROPERTY(qreal angleSpan READ angleSpan NOTIFY angleSpanChanged)

public:
    enum class LabelPosition { Outside, InsideHorizontal, InsideTangential, InsideNormal };
    Q_ENUM(LabelPosition)

    explicit QQuickGraphsPieSlice(QObject *parent = nullptr) : QObject(parent) {}

    QString label() const { return m_label; }
    void setLabel(const QString &label);
    qreal value() const { return m_value; }
    void setValue(qreal value);
    bool isLabelVisible() const { return m_labelVisible; }
    void setLabelVisible(bool visible);
    LabelPosition labelPosition() const { return m_labelPosition; }
    void setLabelPosition(LabelPosition position);
    QColor labelColor() const { return m_labelColor; }
    void setLabelColor(const QColor &color);
    QFont labelFont() const { return m_labelFont; }
    void setLabelFont(const QFont &font);
    bool labelFontSet() const { return m_labelFontSet; }
    qreal labelArmLengthFactor() const { return m_labelArmLengthFactor; }
    void setLabelArmLengthFactor(qreal factor);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QColor borderColor() const { return m_borderColor; }
    void setBorderColor(const QColor &color);
    qreal borderWidth() const { return m_borderWidth; }
    void setBorderWidth(qreal width);
    bool isExploded() const { return m_exploded; }
    void setExploded(bool exploded);
    qreal explodeDistanceFactor() const { return m_explodeDistanceFactor; }
    void setExplodeDistanceFactor(qreal factor);
    qreal percentage() const { return m_percentage; }
    qreal startAngle() const { return m_startAngle; }
    qreal angleSpan() const { return m_angleSpan; }

    QQuickGraphsPieSeries *series() const { return m_series; }
    void setSeries(QQuickGraphsPieSeries *series) { m_series = series; }
    // Sets what the series works out.
    void setLayout(qreal percentage, qreal startAngle, qreal angleSpan);

signals:
    void labelChanged() { emitSignal(&QQuickGraphsPieSlice::labelChanged); }
    void valueChanged() { emitSignal(&QQuickGraphsPieSlice::valueChanged); }
    void labelVisibleChanged() { emitSignal(&QQuickGraphsPieSlice::labelVisibleChanged); }
    void labelPositionChanged() { emitSignal(&QQuickGraphsPieSlice::labelPositionChanged); }
    void labelColorChanged() { emitSignal(&QQuickGraphsPieSlice::labelColorChanged); }
    void labelFontChanged() { emitSignal(&QQuickGraphsPieSlice::labelFontChanged); }
    void labelArmLengthFactorChanged() { emitSignal(&QQuickGraphsPieSlice::labelArmLengthFactorChanged); }
    void colorChanged() { emitSignal(&QQuickGraphsPieSlice::colorChanged); }
    void borderColorChanged() { emitSignal(&QQuickGraphsPieSlice::borderColorChanged); }
    void borderWidthChanged() { emitSignal(&QQuickGraphsPieSlice::borderWidthChanged); }
    void explodedChanged() { emitSignal(&QQuickGraphsPieSlice::explodedChanged); }
    void explodeDistanceFactorChanged() { emitSignal(&QQuickGraphsPieSlice::explodeDistanceFactorChanged); }
    void percentageChanged() { emitSignal(&QQuickGraphsPieSlice::percentageChanged); }
    void startAngleChanged() { emitSignal(&QQuickGraphsPieSlice::startAngleChanged); }
    void angleSpanChanged() { emitSignal(&QQuickGraphsPieSlice::angleSpanChanged); }
    void sliceChanged() { emitSignal(&QQuickGraphsPieSlice::sliceChanged); }

private:
    QPointer<QQuickGraphsPieSeries> m_series;
    QString m_label;
    QColor m_labelColor, m_color, m_borderColor;
    QFont m_labelFont;
    qreal m_value = 0;
    qreal m_labelArmLengthFactor = 0.15;
    qreal m_borderWidth = 0;
    qreal m_explodeDistanceFactor = 0.15;
    qreal m_percentage = 0;
    qreal m_startAngle = 0;
    qreal m_angleSpan = 0;
    LabelPosition m_labelPosition = LabelPosition::Outside;
    bool m_labelVisible = false;
    bool m_exploded = false;
    bool m_labelFontSet = false;
};

class QQuickGraphsPieSeries : public QQuickGraphsAbstractSeries {
    Q_OBJECT
    Q_PROPERTY(
        qreal horizontalPosition READ horizontalPosition WRITE setHorizontalPosition NOTIFY horizontalPositionChanged)
    Q_PROPERTY(qreal verticalPosition READ verticalPosition WRITE setVerticalPosition NOTIFY verticalPositionChanged)
    Q_PROPERTY(qreal pieSize READ pieSize WRITE setPieSize NOTIFY pieSizeChanged)
    Q_PROPERTY(qreal startAngle READ startAngle WRITE setStartAngle NOTIFY startAngleChanged)
    Q_PROPERTY(qreal endAngle READ endAngle WRITE setEndAngle NOTIFY endAngleChanged)
    Q_PROPERTY(qreal holeSize READ holeSize WRITE setHoleSize NOTIFY holeSizeChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(qreal sum READ sum NOTIFY sumChanged)
    Q_PROPERTY(LabelVisibility angleSpanLabelVisibility READ angleSpanLabelVisibility WRITE setAngleSpanLabelVisibility
                   NOTIFY angleSpanLabelVisibilityChanged)
    Q_PROPERTY(qreal angleSpanVisibleLimit READ angleSpanVisibleLimit WRITE setAngleSpanVisibleLimit NOTIFY
                   angleSpanVisibleLimitChanged)
    Q_PROPERTY(QQmlListProperty<QQuickGraphsPieSlice> slices READ slices)
    Q_PROPERTY(QQmlListProperty<QObject> seriesChildren READ seriesChildren)
    Q_CLASSINFO("DefaultProperty", "seriesChildren")

public:
    enum class LabelVisibility { None, First, Even, Odd };
    Q_ENUM(LabelVisibility)

    explicit QQuickGraphsPieSeries(QObject *parent = nullptr) : QQuickGraphsAbstractSeries(parent) {}
    SeriesType type() const override { return SeriesType::Pie; }

    qreal horizontalPosition() const { return m_horizontalPosition; }
    void setHorizontalPosition(qreal position);
    qreal verticalPosition() const { return m_verticalPosition; }
    void setVerticalPosition(qreal position);
    qreal pieSize() const { return m_pieSize; }
    void setPieSize(qreal size);
    qreal startAngle() const { return m_startAngle; }
    void setStartAngle(qreal angle);
    qreal endAngle() const { return m_endAngle; }
    void setEndAngle(qreal angle);
    qreal holeSize() const { return m_holeSize; }
    void setHoleSize(qreal size);
    int count() const { return static_cast<int>(m_slices.size()); }
    qreal sum() const { return m_sum; }
    LabelVisibility angleSpanLabelVisibility() const { return m_labelVisibility; }
    void setAngleSpanLabelVisibility(LabelVisibility visibility);
    qreal angleSpanVisibleLimit() const { return m_angleSpanVisibleLimit; }
    void setAngleSpanVisibleLimit(qreal limit);
    QQmlListProperty<QQuickGraphsPieSlice> slices();
    // The slices, and other objects such as a PieModelMapper, declared in the series.
    QQmlListProperty<QObject> seriesChildren();
    const QList<QQuickGraphsPieSlice *> &sliceList() const { return m_slices; }
    QVariantList legendData() const override;
    // Whether the label of the slice at \a index is drawn, by angleSpanVisibleLimit.
    bool labelShown(int index) const;

    Q_INVOKABLE QQuickGraphsPieSlice *append(const QString &label, qreal value);
    Q_INVOKABLE QQuickGraphsPieSlice *at(int index) const { return m_slices.value(index); }
    Q_INVOKABLE QQuickGraphsPieSlice *find(const QString &label) const;
    Q_INVOKABLE bool remove(const QVariant &sliceOrIndex);
    Q_INVOKABLE void removeMultiple(int index, int count);
    Q_INVOKABLE bool replace(const QVariant &slices);
    Q_INVOKABLE bool replace(const QVariant &oldSliceOrIndex, QQuickGraphsPieSlice *newSlice);
    Q_INVOKABLE bool take(QQuickGraphsPieSlice *slice);
    Q_INVOKABLE void clear();

    void componentComplete() override;

signals:
    void horizontalPositionChanged() { emitSignal(&QQuickGraphsPieSeries::horizontalPositionChanged); }
    void verticalPositionChanged() { emitSignal(&QQuickGraphsPieSeries::verticalPositionChanged); }
    void pieSizeChanged() { emitSignal(&QQuickGraphsPieSeries::pieSizeChanged); }
    void startAngleChanged() { emitSignal(&QQuickGraphsPieSeries::startAngleChanged); }
    void endAngleChanged() { emitSignal(&QQuickGraphsPieSeries::endAngleChanged); }
    void holeSizeChanged() { emitSignal(&QQuickGraphsPieSeries::holeSizeChanged); }
    void countChanged() { emitSignal(&QQuickGraphsPieSeries::countChanged); }
    void sumChanged() { emitSignal(&QQuickGraphsPieSeries::sumChanged); }
    void angleSpanLabelVisibilityChanged(LabelVisibility visibility) {
        emitSignal(&QQuickGraphsPieSeries::angleSpanLabelVisibilityChanged, visibility);
    }
    void angleSpanVisibleLimitChanged(qreal limit) {
        emitSignal(&QQuickGraphsPieSeries::angleSpanVisibleLimitChanged, limit);
    }
    void added(const QVariantList &slices) { emitSignal(&QQuickGraphsPieSeries::added, slices); }
    void removed(const QVariantList &slices) { emitSignal(&QQuickGraphsPieSeries::removed, slices); }
    void clicked(QQuickGraphsPieSlice *slice) { emitSignal(&QQuickGraphsPieSeries::clicked, slice); }
    void doubleClicked(QQuickGraphsPieSlice *slice) { emitSignal(&QQuickGraphsPieSeries::doubleClicked, slice); }
    void pressed(QQuickGraphsPieSlice *slice) { emitSignal(&QQuickGraphsPieSeries::pressed, slice); }
    void released(QQuickGraphsPieSlice *slice) { emitSignal(&QQuickGraphsPieSeries::released, slice); }

private:
    static void appendSlice(QQmlListProperty<QQuickGraphsPieSlice> *list, QQuickGraphsPieSlice *slice);
    static qsizetype sliceCount(QQmlListProperty<QQuickGraphsPieSlice> *list);
    static QQuickGraphsPieSlice *sliceAt(QQmlListProperty<QQuickGraphsPieSlice> *list, qsizetype index);
    static void clearSlices(QQmlListProperty<QQuickGraphsPieSlice> *list);
    static void appendChild(QQmlListProperty<QObject> *list, QObject *child);
    static qsizetype childCount(QQmlListProperty<QObject> *list);
    static QObject *childAt(QQmlListProperty<QObject> *list, qsizetype index);
    void adopt(QQuickGraphsPieSlice *slice);
    void detach(QQuickGraphsPieSlice *slice);
    void relayout();

    QList<QQuickGraphsPieSlice *> m_slices;
    QList<QObject *> m_children;
    qreal m_horizontalPosition = 0.5;
    qreal m_verticalPosition = 0.5;
    qreal m_pieSize = 0.7;
    qreal m_startAngle = 0;
    qreal m_endAngle = 360;
    qreal m_holeSize = 0;
    qreal m_sum = 0;
    qreal m_angleSpanVisibleLimit = 0;
    LabelVisibility m_labelVisibility = LabelVisibility::First;
};

// --- Model mappers -------------------------------------------------------------------------------------------------

// The base of the model mappers: watches a model and refills a series from it.
class QQuickGraphsModelMapper : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QAbstractItemModel *model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(int first READ first WRITE setFirst NOTIFY firstChanged)
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged)

public:
    explicit QQuickGraphsModelMapper(QObject *parent = nullptr) : QObject(parent) {}

    QAbstractItemModel *model() const { return m_model; }
    void setModel(QAbstractItemModel *model);
    int orientation() const { return m_orientation; }
    void setOrientation(int orientation);
    int first() const { return m_first; }
    void setFirst(int first);
    int count() const { return m_count; }
    void setCount(int count);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void modelChanged() { emitSignal(&QQuickGraphsModelMapper::modelChanged); }
    void orientationChanged() { emitSignal(&QQuickGraphsModelMapper::orientationChanged); }
    void firstChanged() { emitSignal(&QQuickGraphsModelMapper::firstChanged); }
    void countChanged() { emitSignal(&QQuickGraphsModelMapper::countChanged); }

protected:
    // Refills the series from the model.
    virtual void map() = 0;
    void remap();
    // The item of the model at \a item along the mapper's direction and \a section across it.
    QVariant data(int item, int section) const;
    // How many items there are to map along the mapper's direction.
    int itemCount() const;
    int sectionCount() const;

    QPointer<QAbstractItemModel> m_model;
    int m_orientation = Qt::Vertical;
    int m_first = 0;
    int m_count = -1;
    bool m_complete = false;
};

class QQuickGraphsXYModelMapper : public QQuickGraphsModelMapper {
    Q_OBJECT
    Q_PROPERTY(QQuickGraphsXYSeries *series READ series WRITE setSeries NOTIFY seriesChanged)
    Q_PROPERTY(int xSection READ xSection WRITE setXSection NOTIFY xSectionChanged)
    Q_PROPERTY(int ySection READ ySection WRITE setYSection NOTIFY ySectionChanged)

public:
    explicit QQuickGraphsXYModelMapper(QObject *parent = nullptr) : QQuickGraphsModelMapper(parent) {}
    QQuickGraphsXYSeries *series() const { return m_series; }
    void setSeries(QQuickGraphsXYSeries *series);
    int xSection() const { return m_xSection; }
    void setXSection(int section);
    int ySection() const { return m_ySection; }
    void setYSection(int section);

signals:
    void seriesChanged() { emitSignal(&QQuickGraphsXYModelMapper::seriesChanged); }
    void xSectionChanged() { emitSignal(&QQuickGraphsXYModelMapper::xSectionChanged); }
    void ySectionChanged() { emitSignal(&QQuickGraphsXYModelMapper::ySectionChanged); }

protected:
    void map() override;

private:
    QPointer<QQuickGraphsXYSeries> m_series;
    int m_xSection = -1;
    int m_ySection = -1;
};

class QQuickGraphsBarModelMapper : public QQuickGraphsModelMapper {
    Q_OBJECT
    Q_PROPERTY(QQuickGraphsBarSeries *series READ series WRITE setSeries NOTIFY seriesChanged)
    Q_PROPERTY(
        int firstBarSetSection READ firstBarSetSection WRITE setFirstBarSetSection NOTIFY firstBarSetSectionChanged)
    Q_PROPERTY(int lastBarSetSection READ lastBarSetSection WRITE setLastBarSetSection NOTIFY lastBarSetSectionChanged)

public:
    explicit QQuickGraphsBarModelMapper(QObject *parent = nullptr) : QQuickGraphsModelMapper(parent) {}
    QQuickGraphsBarSeries *series() const { return m_series; }
    void setSeries(QQuickGraphsBarSeries *series);
    int firstBarSetSection() const { return m_firstSection; }
    void setFirstBarSetSection(int section);
    int lastBarSetSection() const { return m_lastSection; }
    void setLastBarSetSection(int section);

signals:
    void seriesChanged() { emitSignal(&QQuickGraphsBarModelMapper::seriesChanged); }
    void firstBarSetSectionChanged() { emitSignal(&QQuickGraphsBarModelMapper::firstBarSetSectionChanged); }
    void lastBarSetSectionChanged() { emitSignal(&QQuickGraphsBarModelMapper::lastBarSetSectionChanged); }

protected:
    void map() override;

private:
    QPointer<QQuickGraphsBarSeries> m_series;
    int m_firstSection = -1;
    int m_lastSection = -1;
};

class QQuickGraphsPieModelMapper : public QQuickGraphsModelMapper {
    Q_OBJECT
    Q_PROPERTY(QQuickGraphsPieSeries *series READ series WRITE setSeries NOTIFY seriesChanged)
    Q_PROPERTY(int valuesSection READ valuesSection WRITE setValuesSection NOTIFY valuesSectionChanged)
    Q_PROPERTY(int labelsSection READ labelsSection WRITE setLabelsSection NOTIFY labelsSectionChanged)

public:
    explicit QQuickGraphsPieModelMapper(QObject *parent = nullptr) : QQuickGraphsModelMapper(parent) {}
    QQuickGraphsPieSeries *series() const { return m_series; }
    void setSeries(QQuickGraphsPieSeries *series);
    int valuesSection() const { return m_valuesSection; }
    void setValuesSection(int section);
    int labelsSection() const { return m_labelsSection; }
    void setLabelsSection(int section);
    void componentComplete() override;

signals:
    void seriesChanged() { emitSignal(&QQuickGraphsPieModelMapper::seriesChanged); }
    void valuesSectionChanged() { emitSignal(&QQuickGraphsPieModelMapper::valuesSectionChanged); }
    void labelsSectionChanged() { emitSignal(&QQuickGraphsPieModelMapper::labelsSectionChanged); }

protected:
    void map() override;

private:
    QPointer<QQuickGraphsPieSeries> m_series;
    int m_valuesSection = -1;
    int m_labelsSection = -1;
};

// --- The view ------------------------------------------------------------------------------------------------------

class QQuickGraphsView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QGraphsTheme *theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QQmlListProperty<QObject> seriesList READ seriesList)
    Q_PROPERTY(QQuickGraphsAbstractAxis *axisX READ axisX WRITE setAxisX NOTIFY axisXChanged)
    Q_PROPERTY(QQuickGraphsAbstractAxis *axisY READ axisY WRITE setAxisY NOTIFY axisYChanged)
    Q_PROPERTY(qreal marginTop READ marginTop WRITE setMarginTop NOTIFY marginTopChanged)
    Q_PROPERTY(qreal marginBottom READ marginBottom WRITE setMarginBottom NOTIFY marginBottomChanged)
    Q_PROPERTY(qreal marginLeft READ marginLeft WRITE setMarginLeft NOTIFY marginLeftChanged)
    Q_PROPERTY(qreal marginRight READ marginRight WRITE setMarginRight NOTIFY marginRightChanged)
    Q_PROPERTY(QRectF plotArea READ plotArea NOTIFY plotAreaChanged)
    Q_PROPERTY(int orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool clipPlotArea READ clipPlotArea WRITE setClipPlotArea NOTIFY clipPlotAreaChanged)
    Q_PROPERTY(qreal axisXSmoothing READ axisXSmoothing WRITE setAxisXSmoothing NOTIFY axisXSmoothingChanged)
    Q_PROPERTY(qreal axisYSmoothing READ axisYSmoothing WRITE setAxisYSmoothing NOTIFY axisYSmoothingChanged)
    Q_PROPERTY(qreal gridSmoothing READ gridSmoothing WRITE setGridSmoothing NOTIFY gridSmoothingChanged)
    Q_PROPERTY(bool shadowVisible READ isShadowVisible WRITE setShadowVisible NOTIFY shadowVisibleChanged)
    Q_PROPERTY(QColor shadowColor READ shadowColor WRITE setShadowColor NOTIFY shadowColorChanged)
    Q_PROPERTY(qreal shadowBarWidth READ shadowBarWidth WRITE setShadowBarWidth NOTIFY shadowBarWidthChanged)
    Q_PROPERTY(qreal shadowXOffset READ shadowXOffset WRITE setShadowXOffset NOTIFY shadowXOffsetChanged)
    Q_PROPERTY(qreal shadowYOffset READ shadowYOffset WRITE setShadowYOffset NOTIFY shadowYOffsetChanged)
    Q_PROPERTY(qreal shadowSmoothing READ shadowSmoothing WRITE setShadowSmoothing NOTIFY shadowSmoothingChanged)
    Q_PROPERTY(PanStyle panStyle READ panStyle WRITE setPanStyle NOTIFY panStyleChanged)
    Q_PROPERTY(ZoomStyle zoomStyle READ zoomStyle WRITE setZoomStyle NOTIFY zoomStyleChanged)
    Q_PROPERTY(qreal zoomSensitivity READ zoomSensitivity WRITE setZoomSensitivity NOTIFY zoomSensitivityChanged)
    Q_PROPERTY(bool zoomAreaEnabled READ zoomAreaEnabled WRITE setZoomAreaEnabled NOTIFY zoomAreaEnabledChanged)
    Q_PROPERTY(
        QQmlComponent *zoomAreaDelegate READ zoomAreaDelegate WRITE setZoomAreaDelegate NOTIFY zoomAreaDelegateChanged)
    Q_CLASSINFO("DefaultProperty", "seriesList")

public:
    enum class PanStyle { None, Drag };
    Q_ENUM(PanStyle)
    enum class ZoomStyle { None, Center };
    Q_ENUM(ZoomStyle)

    explicit QQuickGraphsView(QQuickItem *parent = nullptr);
    ~QQuickGraphsView() override;

    QGraphsTheme *theme() const;
    void setTheme(QGraphsTheme *theme);
    QQmlListProperty<QObject> seriesList();
    const QList<QQuickGraphsAbstractSeries *> &series() const { return m_series; }
    QQuickGraphsAbstractAxis *axisX() const { return m_axisX; }
    void setAxisX(QQuickGraphsAbstractAxis *axis);
    QQuickGraphsAbstractAxis *axisY() const { return m_axisY; }
    void setAxisY(QQuickGraphsAbstractAxis *axis);
    qreal marginTop() const { return m_marginTop; }
    void setMarginTop(qreal margin);
    qreal marginBottom() const { return m_marginBottom; }
    void setMarginBottom(qreal margin);
    qreal marginLeft() const { return m_marginLeft; }
    void setMarginLeft(qreal margin);
    qreal marginRight() const { return m_marginRight; }
    void setMarginRight(qreal margin);
    QRectF plotArea() const;
    int orientation() const { return m_orientation; }
    void setOrientation(int orientation);
    bool clipPlotArea() const { return m_clipPlotArea; }
    void setClipPlotArea(bool clip);
    qreal axisXSmoothing() const { return m_axisXSmoothing; }
    void setAxisXSmoothing(qreal smoothing);
    qreal axisYSmoothing() const { return m_axisYSmoothing; }
    void setAxisYSmoothing(qreal smoothing);
    qreal gridSmoothing() const { return m_gridSmoothing; }
    void setGridSmoothing(qreal smoothing);
    bool isShadowVisible() const { return m_shadowVisible; }
    void setShadowVisible(bool visible);
    QColor shadowColor() const { return m_shadowColor; }
    void setShadowColor(const QColor &color);
    qreal shadowBarWidth() const { return m_shadowBarWidth; }
    void setShadowBarWidth(qreal width);
    qreal shadowXOffset() const { return m_shadowXOffset; }
    void setShadowXOffset(qreal offset);
    qreal shadowYOffset() const { return m_shadowYOffset; }
    void setShadowYOffset(qreal offset);
    qreal shadowSmoothing() const { return m_shadowSmoothing; }
    void setShadowSmoothing(qreal smoothing);
    PanStyle panStyle() const { return m_panStyle; }
    void setPanStyle(PanStyle style);
    ZoomStyle zoomStyle() const { return m_zoomStyle; }
    void setZoomStyle(ZoomStyle style);
    qreal zoomSensitivity() const { return m_zoomSensitivity; }
    void setZoomSensitivity(qreal sensitivity);
    bool zoomAreaEnabled() const { return m_zoomAreaEnabled; }
    void setZoomAreaEnabled(bool enabled);
    QQmlComponent *zoomAreaDelegate() const { return m_zoomAreaDelegate; }
    void setZoomAreaDelegate(QQmlComponent *delegate);

    Q_INVOKABLE void addSeries(QObject *series);
    Q_INVOKABLE void insertSeries(int index, QObject *series);
    Q_INVOKABLE void removeSeries(const QVariant &seriesOrIndex);
    Q_INVOKABLE bool hasSeries(QObject *series) const;

    // The axes that a series uses: its own, otherwise those of the view, otherwise defaults.
    QQuickGraphsAbstractAxis *seriesAxisX(const QQuickGraphsAbstractSeries *series) const;
    QQuickGraphsAbstractAxis *seriesAxisY(const QQuickGraphsAbstractSeries *series) const;
    // Maps a value of \a series to the graph, and back.
    QPointF mapToGraph(const QQuickGraphsAbstractSeries *series, const QPointF &value) const;
    QPointF mapFromGraph(const QQuickGraphsAbstractSeries *series, const QPointF &point) const;

    void paint(QPainter *painter) override;
    // Asks for the graph to be drawn again, and its delegates to be placed again.
    void scheduleUpdate();

signals:
    void themeChanged() { emitSignal(&QQuickGraphsView::themeChanged); }
    void axisXChanged() { emitSignal(&QQuickGraphsView::axisXChanged); }
    void axisYChanged() { emitSignal(&QQuickGraphsView::axisYChanged); }
    void marginTopChanged() { emitSignal(&QQuickGraphsView::marginTopChanged); }
    void marginBottomChanged() { emitSignal(&QQuickGraphsView::marginBottomChanged); }
    void marginLeftChanged() { emitSignal(&QQuickGraphsView::marginLeftChanged); }
    void marginRightChanged() { emitSignal(&QQuickGraphsView::marginRightChanged); }
    void plotAreaChanged() { emitSignal(&QQuickGraphsView::plotAreaChanged); }
    void orientationChanged() { emitSignal(&QQuickGraphsView::orientationChanged); }
    void clipPlotAreaChanged() { emitSignal(&QQuickGraphsView::clipPlotAreaChanged); }
    void axisXSmoothingChanged() { emitSignal(&QQuickGraphsView::axisXSmoothingChanged); }
    void axisYSmoothingChanged() { emitSignal(&QQuickGraphsView::axisYSmoothingChanged); }
    void gridSmoothingChanged() { emitSignal(&QQuickGraphsView::gridSmoothingChanged); }
    void shadowVisibleChanged() { emitSignal(&QQuickGraphsView::shadowVisibleChanged); }
    void shadowColorChanged() { emitSignal(&QQuickGraphsView::shadowColorChanged); }
    void shadowBarWidthChanged() { emitSignal(&QQuickGraphsView::shadowBarWidthChanged); }
    void shadowXOffsetChanged() { emitSignal(&QQuickGraphsView::shadowXOffsetChanged); }
    void shadowYOffsetChanged() { emitSignal(&QQuickGraphsView::shadowYOffsetChanged); }
    void shadowSmoothingChanged() { emitSignal(&QQuickGraphsView::shadowSmoothingChanged); }
    void panStyleChanged() { emitSignal(&QQuickGraphsView::panStyleChanged); }
    void zoomStyleChanged() { emitSignal(&QQuickGraphsView::zoomStyleChanged); }
    void zoomSensitivityChanged() { emitSignal(&QQuickGraphsView::zoomSensitivityChanged); }
    void zoomAreaEnabledChanged() { emitSignal(&QQuickGraphsView::zoomAreaEnabledChanged); }
    void zoomAreaDelegateChanged() { emitSignal(&QQuickGraphsView::zoomAreaDelegateChanged); }

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void updatePolish() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct Hit {
        QQuickGraphsAbstractSeries *series = nullptr;
        int index = -1;         // the point, bar or slice
        QObject *set = nullptr; // the bar set
        QPointF value;          // the point of an XY or area series
    };
    friend class QQuickGraphsPainter;

    static void appendSeries(QQmlListProperty<QObject> *list, QObject *object);
    static qsizetype seriesCount(QQmlListProperty<QObject> *list);
    static QObject *seriesAt(QQmlListProperty<QObject> *list, qsizetype index);
    static void clearSeries(QQmlListProperty<QObject> *list);
    void attach(QQuickGraphsAbstractSeries *series);
    void detach(QQuickGraphsAbstractSeries *series);
    void watchAxis(QQuickGraphsAbstractAxis *axis);
    void updateHoverable();
    // The series and its item under \a pos, the topmost first.
    Hit hitTest(const QPointF &pos) const;
    void emitHit(const Hit &hit, int kind);
    // The delegates of points and bars, made and placed again.
    void updateDelegates();
    // The axis of the value axis that pan and zoom move, or null.
    QQuickGraphsValueAxis *valueAxis(Qt::Orientation orientation) const;

    QList<QQuickGraphsAbstractSeries *> m_series;
    QList<QObject *> m_otherChildren;
    QPointer<QGraphsTheme> m_theme;
    QGraphsTheme *m_defaultTheme = nullptr;
    QPointer<QQuickGraphsAbstractAxis> m_axisX, m_axisY;
    QQuickGraphsValueAxis *m_defaultAxisX = nullptr;
    QQuickGraphsValueAxis *m_defaultAxisY = nullptr;
    QQuickGraphsBarCategoryAxis *m_defaultCategoryAxis = nullptr;
    QHash<QObject *, QList<QQuickItem *>> m_delegateItems;
    QPointer<QQmlComponent> m_zoomAreaDelegate;
    QQuickItem *m_zoomAreaItem = nullptr;
    QColor m_shadowColor = Qt::black;
    qreal m_marginTop = 20;
    qreal m_marginBottom = 20;
    qreal m_marginLeft = 20;
    qreal m_marginRight = 20;
    qreal m_axisXSmoothing = 1.0;
    qreal m_axisYSmoothing = 1.0;
    qreal m_gridSmoothing = 1.0;
    qreal m_shadowBarWidth = 2.0;
    qreal m_shadowXOffset = 0;
    qreal m_shadowYOffset = 0;
    qreal m_shadowSmoothing = 4.0;
    qreal m_zoomSensitivity = 1.0;
    int m_orientation = Qt::Vertical;
    PanStyle m_panStyle = PanStyle::None;
    ZoomStyle m_zoomStyle = ZoomStyle::None;
    Hit m_pressed;
    Hit m_dragged;
    QPointF m_pressPos, m_lastPos;
    QRectF m_lastPlotArea;
    bool m_clipPlotArea = true;
    bool m_shadowVisible = false;
    bool m_zoomAreaEnabled = false;
    bool m_panning = false;
    bool m_zoomDragging = false;
};
