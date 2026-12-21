// MIT License - see LICENSE
#include <QtCore/qabstractitemmodel.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>

#include "../qprintfnumber_p.h"
#include "qquickgraphs_p.h"

#include <algorithm>
#include <cmath>

namespace {

QColor rgb(unsigned v) { return QColor::fromRgb(v); }

// The colours of the series of each theme, as Qt Graphs gives them.
QList<QColor> themeSeriesColors(QGraphsTheme::Theme theme) {
    switch (theme) {
    case QGraphsTheme::Theme::QtGreen:
        return {rgb(0xd5f8e7), rgb(0xabf2ce), rgb(0x7be6b1), rgb(0x51e098), rgb(0x22d478)};
    case QGraphsTheme::Theme::QtGreenNeon:
        return {rgb(0x22d478), rgb(0x00af80), rgb(0x00897b), rgb(0x006468), rgb(0x00414a)};
    case QGraphsTheme::Theme::MixSeries:
        return {rgb(0xffa615), rgb(0x5e45df), rgb(0x759f1c), rgb(0xf92759), rgb(0x0128f8)};
    case QGraphsTheme::Theme::OrangeSeries:
        return {rgb(0xffc290), rgb(0xff9c4d), rgb(0xff7200), rgb(0xd86000), rgb(0xa24900)};
    case QGraphsTheme::Theme::YellowSeries:
        return {rgb(0xffe380), rgb(0xffc500), rgb(0xe2b000), rgb(0xb88f00), rgb(0x8c6d02)};
    case QGraphsTheme::Theme::BlueSeries:
        return {rgb(0x86afff), rgb(0x4a86fc), rgb(0x2b6ef1), rgb(0x0750e9), rgb(0x0023db)};
    case QGraphsTheme::Theme::PurpleSeries:
        return {rgb(0xe682e7), rgb(0xb646b7), rgb(0x9035b4), rgb(0x6c2ba0), rgb(0x3d2582)};
    case QGraphsTheme::Theme::GreySeries:
        return {rgb(0xccd0d6), rgb(0xa7aebb), rgb(0x7a869a), rgb(0x566070), rgb(0x3e4654)};
    case QGraphsTheme::Theme::UserDefined:
        break;
    }
    return {QColor(Qt::black)};
}

QList<QColor> toColors(const QVariantList &list) {
    QList<QColor> colors;
    for (const QVariant &v : list) {
        QColor c = v.metaType() == QMetaType::fromType<QColor>() ? v.value<QColor>() : QColor(v.toString());
        colors.append(c);
    }
    return colors;
}

QVariantList fromColors(const QList<QColor> &colors) {
    QVariantList list;
    for (const QColor &c : colors)
        list.append(QVariant::fromValue(c));
    return list;
}

QList<int> toIndexes(const QVariantList &list) {
    QList<int> indexes;
    for (const QVariant &v : list)
        indexes.append(v.toInt());
    return indexes;
}

QVariantList fromIndexes(const QList<int> &indexes) {
    QVariantList list;
    for (int i : indexes)
        list.append(i);
    return list;
}

// A "nice" interval for about ten ticks over \a range: the tenth rounded to one significant digit.
double niceInterval(double range) {
    if (!(range > 0) || !std::isfinite(range))
        return 1.0;
    const double step = range / 10.0;
    const double magnitude = std::pow(10.0, std::floor(std::log10(step)));
    const double rounded = std::round(step / magnitude) * magnitude;
    return rounded > 0 ? rounded : magnitude;
}

QVariantMap legendEntry(const QColor &color, const QColor &border, const QString &label) {
    return {{QStringLiteral("color"), QVariant::fromValue(color)},
            {QStringLiteral("borderColor"), QVariant::fromValue(border)},
            {QStringLiteral("label"), label}};
}

} // namespace

// --- GraphsLine ----------------------------------------------------------------------------------------------------

void QGraphsThemeLine::setMainColor(const QColor &color) {
    if (m_mainSet && m_main == color)
        return;
    m_main = color;
    m_mainSet = true;
    emit mainColorChanged();
    emit update();
}

void QGraphsThemeLine::setSubColor(const QColor &color) {
    if (m_subSet && m_sub == color)
        return;
    m_sub = color;
    m_subSet = true;
    emit subColorChanged();
    emit update();
}

void QGraphsThemeLine::setMainWidth(qreal width) {
    width = std::max<qreal>(0, width);
    if (qFuzzyCompare(m_mainWidth, width))
        return;
    m_mainWidth = width;
    emit mainWidthChanged();
    emit update();
}

void QGraphsThemeLine::setSubWidth(qreal width) {
    width = std::max<qreal>(0, width);
    if (qFuzzyCompare(m_subWidth, width))
        return;
    m_subWidth = width;
    emit subWidthChanged();
    emit update();
}

void QGraphsThemeLine::setLabelTextColor(const QColor &color) {
    if (m_labelSet && m_label == color)
        return;
    m_label = color;
    m_labelSet = true;
    emit labelTextColorChanged();
    emit update();
}

void QGraphsThemeLine::setDefaults(const QColor &main, const QColor &sub, const QColor &label) {
    const bool changed = m_mainDefault != main || m_subDefault != sub || m_labelDefault != label;
    m_mainDefault = main;
    m_subDefault = sub;
    m_labelDefault = label;
    if (!changed)
        return;
    if (!m_mainSet)
        emit mainColorChanged();
    if (!m_subSet)
        emit subColorChanged();
    if (!m_labelSet)
        emit labelTextColorChanged();
}

// --- GraphsTheme ---------------------------------------------------------------------------------------------------

QGraphsTheme::QGraphsTheme(QObject *parent)
    : QObject(parent), m_grid(new QGraphsThemeLine(this)), m_axisX(new QGraphsThemeLine(this)),
      m_axisY(new QGraphsThemeLine(this)), m_axisZ(new QGraphsThemeLine(this)),
      m_labelFont(QStringLiteral("Arial"), 12), m_axisXLabelFont(QGuiApplication::font()),
      m_axisYLabelFont(QGuiApplication::font()), m_axisZLabelFont(QGuiApplication::font()) {
    for (QGraphsThemeLine *line : {m_grid, m_axisX, m_axisY, m_axisZ})
        connect(line, &QGraphsThemeLine::update, this, &QGraphsTheme::update);
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        connect(app->styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
            if (m_colorScheme == ColorScheme::Automatic)
                changed();
        });
    updateLineDefaults();
}

QGraphsTheme::~QGraphsTheme() = default;

bool QGraphsTheme::dark() const {
    if (m_colorScheme == ColorScheme::Automatic) {
        auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance());
        return app && app->styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    }
    return m_colorScheme == ColorScheme::Dark;
}

void QGraphsTheme::updateLineDefaults() {
    const bool d = dark();
    const QColor main = d ? rgb(0xaeabab) : rgb(0x545151);
    const QColor sub = d ? rgb(0x6a6a6a) : rgb(0xafafaf);
    const QColor label = d ? rgb(0xaeaeae) : rgb(0x6a6a6a);
    m_grid->setDefaults(main, sub, label);
    m_axisX->setDefaults(main, sub, label);
    m_axisY->setDefaults(main, sub, label);
    m_axisZ->setDefaults(main, sub, label);
}

void QGraphsTheme::changed() {
    updateLineDefaults();
    emit backgroundColorChanged();
    emit plotAreaBackgroundColorChanged();
    emit labelTextColorChanged();
    emit labelBackgroundColorChanged();
    emit update();
}

void QGraphsTheme::setColorScheme(ColorScheme scheme) {
    if (m_colorScheme == scheme)
        return;
    m_colorScheme = scheme;
    emit colorSchemeChanged();
    changed();
}

void QGraphsTheme::setTheme(Theme theme) {
    if (m_theme == theme)
        return;
    m_theme = theme;
    emit themeChanged();
    if (!m_seriesColorsSet)
        emit seriesColorsChanged();
    if (!m_borderColorsSet)
        emit borderColorsChanged();
    emit update();
}

void QGraphsTheme::setColorStyle(ColorStyle style) {
    if (m_colorStyle == style)
        return;
    m_colorStyle = style;
    emit colorStyleChanged();
    emit update();
}

#define NT_GRAPHS_SET_COLOR(member, flag, signal)                                                                      \
    if (flag && member == color)                                                                                       \
        return;                                                                                                        \
    member = color;                                                                                                    \
    flag = true;                                                                                                       \
    emit signal();                                                                                                     \
    emit update();

#define NT_GRAPHS_SET(member, value, signal)                                                                           \
    if (member == value)                                                                                               \
        return;                                                                                                        \
    member = value;                                                                                                    \
    emit signal();                                                                                                     \
    emit update();

void QGraphsTheme::setBackgroundColor(const QColor &color) {
    NT_GRAPHS_SET_COLOR(m_background, m_backgroundSet, backgroundColorChanged)
}

void QGraphsTheme::setBackgroundVisible(bool visible){
    NT_GRAPHS_SET(m_backgroundVisible, visible, backgroundVisibleChanged)}

QColor QGraphsTheme::plotAreaBackgroundColor() const {
    return m_plotAreaSet ? m_plotArea : dark() ? rgb(0x1f1f1f) : rgb(0xfcfcfc);
}

void QGraphsTheme::setPlotAreaBackgroundColor(const QColor &color) {
    NT_GRAPHS_SET_COLOR(m_plotArea, m_plotAreaSet, plotAreaBackgroundColorChanged)
}

void QGraphsTheme::setPlotAreaBackgroundVisible(bool visible) {
    NT_GRAPHS_SET(m_plotAreaBackgroundVisible, visible, plotAreaBackgroundVisibleChanged)
}

void QGraphsTheme::setGridVisible(bool visible) { NT_GRAPHS_SET(m_gridVisible, visible, gridVisibleChanged) }

void QGraphsTheme::setLabelFont(const QFont &font) {
    m_labelFontSet = true;
    NT_GRAPHS_SET(m_labelFont, font, labelFontChanged)
}

void QGraphsTheme::setAxisXLabelFont(const QFont &font) {
    m_axisXFontSet = true;
    NT_GRAPHS_SET(m_axisXLabelFont, font, axisXLabelFontChanged)
}

void QGraphsTheme::setAxisYLabelFont(const QFont &font) {
    m_axisYFontSet = true;
    NT_GRAPHS_SET(m_axisYLabelFont, font, axisYLabelFontChanged)
}

void QGraphsTheme::setAxisZLabelFont(const QFont &font) {
    m_axisZFontSet = true;
    NT_GRAPHS_SET(m_axisZLabelFont, font, axisZLabelFontChanged)
}

QFont QGraphsTheme::axisFont(Qt::Orientation orientation) const {
    if (orientation == Qt::Horizontal ? m_axisXFontSet : m_axisYFontSet)
        return orientation == Qt::Horizontal ? m_axisXLabelFont : m_axisYLabelFont;
    return textFont();
}

QFont QGraphsTheme::textFont() const { return m_labelFontSet ? m_labelFont : QGuiApplication::font(); }

QColor QGraphsTheme::labelTextColor() const {
    return m_labelTextSet ? m_labelText : dark() ? rgb(0xaeaeae) : rgb(0x6a6a6a);
}

void QGraphsTheme::setLabelTextColor(const QColor &color){
    NT_GRAPHS_SET_COLOR(m_labelText, m_labelTextSet, labelTextColorChanged)}

QColor QGraphsTheme::labelBackgroundColor() const {
    return m_labelBackgroundSet ? m_labelBackground : dark() ? rgb(0x2e2e2e) : rgb(0xe7e7e7);
}

void QGraphsTheme::setLabelBackgroundColor(const QColor &color) {
    NT_GRAPHS_SET_COLOR(m_labelBackground, m_labelBackgroundSet, labelBackgroundColorChanged)
}

void QGraphsTheme::setLabelBackgroundVisible(bool visible) {
    NT_GRAPHS_SET(m_labelBackgroundVisible, visible, labelBackgroundVisibleChanged)
}

void QGraphsTheme::setLabelBorderVisible(bool visible) {
    NT_GRAPHS_SET(m_labelBorderVisible, visible, labelBorderVisibleChanged)
}

void QGraphsTheme::setLabelsVisible(bool visible){NT_GRAPHS_SET(m_labelsVisible, visible, labelsVisibleChanged)}

QList<QColor> QGraphsTheme::seriesColors() const {
    return m_seriesColorsSet ? m_seriesColors : themeSeriesColors(m_theme);
}

QVariantList QGraphsTheme::seriesColorList() const { return fromColors(seriesColors()); }

void QGraphsTheme::setSeriesColorList(const QVariantList &colors) {
    m_seriesColors = toColors(colors);
    m_seriesColorsSet = true;
    emit seriesColorsChanged();
    emit update();
}

QList<QColor> QGraphsTheme::borderColors() const {
    return m_borderColorsSet ? m_borderColors : themeSeriesColors(m_theme);
}

QVariantList QGraphsTheme::borderColorList() const { return fromColors(borderColors()); }

void QGraphsTheme::setBorderColorList(const QVariantList &colors) {
    m_borderColors = toColors(colors);
    m_borderColorsSet = true;
    emit borderColorsChanged();
    emit update();
}

void QGraphsTheme::setBorderWidth(qreal width){NT_GRAPHS_SET(m_borderWidth, width, borderWidthChanged)}

QColor QGraphsTheme::singleHighlightColor() const {
    return m_singleHighlightSet ? m_singleHighlight : dark() ? rgb(0xdbeb00) : rgb(0xccdc00);
}

void QGraphsTheme::setSingleHighlightColor(const QColor &color){
    NT_GRAPHS_SET_COLOR(m_singleHighlight, m_singleHighlightSet, singleHighlightColorChanged)}

QColor QGraphsTheme::multiHighlightColor() const {
    return m_multiHighlightSet ? m_multiHighlight : dark() ? rgb(0x22d489) : rgb(0x22d47b);
}

void QGraphsTheme::setMultiHighlightColor(const QColor &color){
    NT_GRAPHS_SET_COLOR(m_multiHighlight, m_multiHighlightSet, multiHighlightColorChanged)}

#undef NT_GRAPHS_SET_COLOR

// --- Axes ----------------------------------------------------------------------------------------------------------

#define NT_GRAPHS_SET_ARG(member, value, signal)                                                                       \
    if (member == value)                                                                                               \
        return;                                                                                                        \
    member = value;                                                                                                    \
    emit signal(value);                                                                                                \
    emit update();

void QQuickGraphsAbstractAxis::setVisible(bool visible) {
    NT_GRAPHS_SET_ARG(m_visible, visible, visibleChanged)
}

void QQuickGraphsAbstractAxis::setLineVisible(bool visible) {
    NT_GRAPHS_SET_ARG(m_lineVisible, visible, lineVisibleChanged)
}

void QQuickGraphsAbstractAxis::setLabelsVisible(bool visible) {
    NT_GRAPHS_SET_ARG(m_labelsVisible, visible, labelsVisibleChanged)
}

void QQuickGraphsAbstractAxis::setLabelsAngle(qreal angle) {
    NT_GRAPHS_SET_ARG(m_labelsAngle, angle, labelsAngleChanged)
}

void QQuickGraphsAbstractAxis::setLabelDelegate(QQmlComponent *delegate) {
    if (m_labelDelegate == delegate)
        return;
    m_labelDelegate = delegate;
    emit labelDelegateChanged();
    emit update();
}

void QQuickGraphsAbstractAxis::setGridVisible(bool visible) {
    NT_GRAPHS_SET_ARG(m_gridVisible, visible, gridVisibleChanged)
}

void QQuickGraphsAbstractAxis::setSubGridVisible(bool visible) {
    NT_GRAPHS_SET_ARG(m_subGridVisible, visible, subGridVisibleChanged)
}

void QQuickGraphsAbstractAxis::setColor(const QColor &color) { NT_GRAPHS_SET_ARG(m_color, color, colorChanged) }

void QQuickGraphsAbstractAxis::setSubColor(const QColor &color) {
    NT_GRAPHS_SET_ARG(m_subColor, color, subColorChanged)
}

void QQuickGraphsAbstractAxis::setTitleText(const QString &text) {
    NT_GRAPHS_SET_ARG(m_titleText, text, titleTextChanged)
}

void QQuickGraphsAbstractAxis::setTitleColor(const QColor &color) {
    NT_GRAPHS_SET_ARG(m_titleColor, color, titleColorChanged)
}

void QQuickGraphsAbstractAxis::setTitleVisible(bool visible) {
    NT_GRAPHS_SET_ARG(m_titleVisible, visible, titleVisibleChanged)
}

void QQuickGraphsAbstractAxis::setTitleFont(const QFont &font) {
    m_titleFontSet = true;
    NT_GRAPHS_SET_ARG(m_titleFont, font, titleFontChanged)
}

void QQuickGraphsAbstractAxis::setAlignment(int alignment) { NT_GRAPHS_SET(m_alignment, alignment, alignmentChanged) }

void QQuickGraphsAbstractAxis::setTextElideMode(int mode) {
    NT_GRAPHS_SET_ARG(m_textElideMode, mode, textElideModeChanged)
}

void QQuickGraphsValueAxis::setRange(qreal min, qreal max) {
    const bool minChange = !qFuzzyCompare(m_min, min);
    const bool maxChange = !qFuzzyCompare(m_max, max);
    if (!minChange && !maxChange)
        return;
    m_min = min;
    m_max = max;
    if (minChange)
        emit minChanged(min);
    if (maxChange)
        emit maxChanged(max);
    emit rangeChanged(min, max);
    emit update();
}

void QQuickGraphsValueAxis::setMin(qreal min) { setRange(min, std::max(min, m_max)); }

void QQuickGraphsValueAxis::setMax(qreal max) { setRange(std::min(m_min, max), max); }

void QQuickGraphsValueAxis::setLabelFormat(const QString &format) {
    NT_GRAPHS_SET_ARG(m_labelFormat, format, labelFormatChanged)
}

void QQuickGraphsValueAxis::setLabelDecimals(int decimals) {
    NT_GRAPHS_SET_ARG(m_labelDecimals, decimals, labelDecimalsChanged)
}

void QQuickGraphsValueAxis::setSubTickCount(int count) {
    count = std::max(0, count);
    NT_GRAPHS_SET_ARG(m_subTickCount, count, subTickCountChanged)
}

void QQuickGraphsValueAxis::setTickAnchor(qreal anchor) { NT_GRAPHS_SET_ARG(m_tickAnchor, anchor, tickAnchorChanged) }

void QQuickGraphsValueAxis::setTickInterval(qreal interval) {
    NT_GRAPHS_SET_ARG(m_tickInterval, interval, tickIntervalChanged)
}

void QQuickGraphsValueAxis::setPan(qreal pan) { NT_GRAPHS_SET_ARG(m_pan, pan, panChanged) }

void QQuickGraphsValueAxis::setZoom(qreal zoom) {
    if (!(zoom > 0))
        return;
    NT_GRAPHS_SET_ARG(m_zoom, zoom, zoomChanged)
}

qreal QQuickGraphsValueAxis::visualMin() const {
    const qreal centre = (m_min + m_max) / 2 + m_pan;
    return centre - (m_max - m_min) / 2 / m_zoom;
}

qreal QQuickGraphsValueAxis::visualMax() const {
    const qreal centre = (m_min + m_max) / 2 + m_pan;
    return centre + (m_max - m_min) / 2 / m_zoom;
}

double QQuickGraphsValueAxis::effectiveInterval() const {
    if (m_tickInterval > 0)
        return m_tickInterval;
    return niceInterval(visualMax() - visualMin());
}

QString QQuickGraphsValueAxis::formatValue(double value) const {
    if (!m_labelFormat.isEmpty())
        return QtPrivate::formatPrintfNumber(m_labelFormat, value);
    int decimals = m_labelDecimals;
    if (decimals < 0) {
        // The decimals of the automatic interval, whatever tickInterval is.
        const double interval = niceInterval(visualMax() - visualMin());
        decimals = std::clamp(static_cast<int>(-std::floor(std::log10(interval) + 1e-9)), 0, 10);
    }
    if (std::fabs(value) < 0.5 * std::pow(10.0, -decimals))
        value = 0; // no "-0.0"
    return QString::number(value, 'f', decimals);
}

QList<QQuickGraphsAbstractAxis::Tick> QQuickGraphsValueAxis::ticks() const {
    QList<Tick> ticks;
    const double lo = visualMin();
    const double hi = visualMax();
    const double interval = effectiveInterval();
    if (!(hi > lo) || !(interval > 0) || (hi - lo) / interval > 10000)
        return ticks;
    const double eps = interval * 1e-6;
    const double first = m_tickAnchor + std::ceil((lo - m_tickAnchor - eps) / interval) * interval;
    for (int i = 0;; ++i) {
        const double v = first + i * interval;
        if (v > hi + eps)
            break;
        ticks.append({v, formatValue(v)});
    }
    return ticks;
}

QList<double> QQuickGraphsValueAxis::subTicks() const {
    QList<double> values;
    if (m_subTickCount <= 0)
        return values;
    const double lo = visualMin();
    const double hi = visualMax();
    const double interval = effectiveInterval();
    if (!(hi > lo) || !(interval > 0) || (hi - lo) / interval * (m_subTickCount + 1) > 20000)
        return values;
    const double sub = interval / (m_subTickCount + 1);
    const double first = m_tickAnchor + std::floor((lo - m_tickAnchor) / interval) * interval;
    for (int i = 0;; ++i) {
        const double base = first + i * interval;
        if (base > hi)
            break;
        for (int k = 1; k <= m_subTickCount; ++k) {
            const double v = base + k * sub;
            if (v > lo && v < hi)
                values.append(v);
        }
    }
    return values;
}

void QQuickGraphsBarCategoryAxis::changed(int oldCount) {
    emit categoriesChanged();
    if (oldCount != count())
        emit countChanged();
    emit update();
}

void QQuickGraphsBarCategoryAxis::setCategories(const QStringList &categories) {
    if (m_categories == categories)
        return;
    const int old = count();
    m_categories.clear();
    for (const QString &c : categories)
        if (!m_categories.contains(c))
            m_categories.append(c);
    changed(old);
    setRange(m_categories.value(0), m_categories.isEmpty() ? QString() : m_categories.last());
}

void QQuickGraphsBarCategoryAxis::setRange(const QString &min, const QString &max) {
    const bool minChange = m_min != min;
    const bool maxChange = m_max != max;
    if (!minChange && !maxChange)
        return;
    m_min = min;
    m_max = max;
    if (minChange)
        emit minChanged(min);
    if (maxChange)
        emit maxChanged(max);
    emit categoryRangeChanged(min, max);
    emit update();
}

void QQuickGraphsBarCategoryAxis::setMin(const QString &min) {
    if (m_categories.contains(min))
        setRange(min, m_max);
}

void QQuickGraphsBarCategoryAxis::setMax(const QString &max) {
    if (m_categories.contains(max))
        setRange(m_min, max);
}

void QQuickGraphsBarCategoryAxis::append(const QVariant &categories) {
    const QStringList list = categories.metaType() == QMetaType::fromType<QString>()
                                 ? QStringList{categories.toString()}
                                 : categories.toStringList();
    const int old = count();
    const bool wasEmpty = m_categories.isEmpty();
    for (const QString &c : list)
        if (!c.isEmpty() && !m_categories.contains(c))
            m_categories.append(c);
    if (count() == old)
        return;
    changed(old);
    setRange(wasEmpty ? m_categories.first() : m_min, m_categories.last());
}

void QQuickGraphsBarCategoryAxis::clear() {
    if (m_categories.isEmpty())
        return;
    const int old = count();
    m_categories.clear();
    changed(old);
    setRange(QString(), QString());
}

void QQuickGraphsBarCategoryAxis::insert(int index, const QString &category) {
    if (category.isEmpty() || m_categories.contains(category))
        return;
    const int old = count();
    index = std::clamp(index, 0, old);
    m_categories.insert(index, category);
    changed(old);
    if (index == 0)
        setRange(category, m_max.isEmpty() ? category : m_max);
    else if (index == old)
        setRange(m_min, category);
}

void QQuickGraphsBarCategoryAxis::remove(const QVariant &category) {
    const int index = category.metaType() == QMetaType::fromType<QString>()
                          ? static_cast<int>(m_categories.indexOf(category.toString()))
                          : category.toInt();
    if (index < 0 || index >= count())
        return;
    const QString removed = m_categories.takeAt(index);
    changed(count() + 1);
    if (m_categories.isEmpty())
        setRange(QString(), QString());
    else if (removed == m_min || removed == m_max)
        setRange(removed == m_min ? m_categories.value(std::min<int>(index, count() - 1)) : m_min,
                 removed == m_max ? m_categories.value(std::max(0, index - 1)) : m_max);
}

void QQuickGraphsBarCategoryAxis::replace(const QString &oldCategory, const QString &newCategory) {
    const qsizetype index = m_categories.indexOf(oldCategory);
    if (index < 0 || newCategory.isEmpty() || m_categories.contains(newCategory))
        return;
    m_categories[index] = newCategory;
    changed(count());
    setRange(m_min == oldCategory ? newCategory : m_min, m_max == oldCategory ? newCategory : m_max);
}

int QQuickGraphsBarCategoryAxis::firstShown() const {
    const qsizetype i = m_categories.indexOf(m_min);
    return i < 0 ? 0 : static_cast<int>(i);
}

QStringList QQuickGraphsBarCategoryAxis::shownCategories() const {
    const int first = firstShown();
    qsizetype last = m_categories.indexOf(m_max);
    if (last < first)
        last = m_categories.size() - 1;
    return m_categories.mid(first, last - first + 1);
}

QQuickGraphsDateTimeAxis::QQuickGraphsDateTimeAxis(QObject *parent)
    : QQuickGraphsAbstractAxis(parent), m_min(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC),
      m_max(QDate(1980, 1, 1), QTime(0, 0), Qt::UTC) {}

void QQuickGraphsDateTimeAxis::setMin(const QDateTime &min) {
    if (m_min == min || !min.isValid())
        return;
    m_min = min.toUTC();
    emit minChanged(m_min);
    emit rangeChanged(minValue(), maxValue());
    emit update();
}

void QQuickGraphsDateTimeAxis::setMax(const QDateTime &max) {
    if (m_max == max || !max.isValid())
        return;
    m_max = max.toUTC();
    emit maxChanged(m_max);
    emit rangeChanged(minValue(), maxValue());
    emit update();
}

void QQuickGraphsDateTimeAxis::setLabelFormat(const QString &format) {
    NT_GRAPHS_SET_ARG(m_labelFormat, format, labelFormatChanged)
}

void QQuickGraphsDateTimeAxis::setSubTickCount(int count) {
    count = std::max(0, count);
    NT_GRAPHS_SET_ARG(m_subTickCount, count, subTickCountChanged)
}

void QQuickGraphsDateTimeAxis::setTickInterval(qreal interval){
    NT_GRAPHS_SET_ARG(m_tickInterval, interval, tickIntervalChanged)}

// The ticks divide the range in tickInterval parts, ten when it is 0, labelled in UTC as Qt Graphs does.
QList<QQuickGraphsAbstractAxis::Tick> QQuickGraphsDateTimeAxis::ticks() const {
    QList<Tick> ticks;
    const double lo = minValue();
    const double hi = maxValue();
    const int parts = m_tickInterval >= 1 ? std::min(1000, static_cast<int>(m_tickInterval)) : 10;
    if (!(hi > lo))
        return ticks;
    for (int i = 0; i <= parts; ++i) {
        const double v = lo + (hi - lo) * i / parts;
        const QDateTime dt = QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(std::llround(v)), Qt::UTC);
        ticks.append({v, dt.toString(m_labelFormat)});
    }
    return ticks;
}

QList<double> QQuickGraphsDateTimeAxis::subTicks() const {
    QList<double> values;
    const QList<Tick> main = ticks();
    for (qsizetype i = 0; i + 1 < main.size(); ++i)
        for (int k = 1; k <= m_subTickCount; ++k)
            values.append(main[i].value + (main[i + 1].value - main[i].value) * k / (m_subTickCount + 1));
    return values;
}

#undef NT_GRAPHS_SET_ARG

// --- Series --------------------------------------------------------------------------------------------------------

QQuickGraphsAbstractSeries::~QQuickGraphsAbstractSeries() = default;

void QQuickGraphsAbstractSeries::setName(const QString &name) {
    NT_GRAPHS_SET(m_name, name, nameChanged)
    emit legendDataChanged();
}

void QQuickGraphsAbstractSeries::setVisible(bool visible) { NT_GRAPHS_SET(m_visible, visible, visibleChanged) }

void QQuickGraphsAbstractSeries::setSelectable(bool selectable) {
    NT_GRAPHS_SET(m_selectable, selectable, selectableChanged)
}

void QQuickGraphsAbstractSeries::setHoverable(bool hoverable) {
    NT_GRAPHS_SET(m_hoverable, hoverable, hoverableChanged)
}

void QQuickGraphsAbstractSeries::setHovered(bool hovered) {
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    emit hoveredChanged();
}

void QQuickGraphsAbstractSeries::setOpacity(qreal opacity) {
    opacity = std::clamp<qreal>(opacity, 0, 1);
    NT_GRAPHS_SET(m_opacity, opacity, opacityChanged)
}

void QQuickGraphsAbstractSeries::setValuesMultiplier(qreal multiplier) {
    multiplier = std::clamp<qreal>(multiplier, 0, 1);
    NT_GRAPHS_SET(m_valuesMultiplier, multiplier, valuesMultiplierChanged)
}

QVariantList QQuickGraphsAbstractSeries::legendData() const { return {}; }

void QQuickGraphsAbstractSeries::setAxisX(QQuickGraphsAbstractAxis *axis) {
    if (m_axisX == axis)
        return;
    m_axisX = axis;
    emit axisXChanged(axis);
    emit update();
}

void QQuickGraphsAbstractSeries::setAxisY(QQuickGraphsAbstractAxis *axis) {
    if (m_axisY == axis)
        return;
    m_axisY = axis;
    emit axisYChanged(axis);
    emit update();
}

void QQuickGraphsAbstractSeries::setZValue(int z) {
    if (m_zValue == z)
        return;
    m_zValue = z;
    emit zValueChanged(z);
    emit update();
}

void QQuickGraphsAbstractSeries::setGraph(QQuickGraphsView *graph) {
    m_graph = graph;
    emit legendDataChanged();
}

void QQuickGraphsAbstractSeries::componentComplete() {
    m_complete = true;
    emit update();
}

void QQuickGraphsXYPoint::setX(qreal x) {
    if (qFuzzyCompare(m_x, x))
        return;
    m_x = x;
    emit xChanged();
}

void QQuickGraphsXYPoint::setY(qreal y) {
    if (qFuzzyCompare(m_y, y))
        return;
    m_y = y;
    emit yChanged();
}

bool QQuickGraphsXYSeries::toPoint(const QVariant &value, QPointF *point) {
    if (value.metaType() == QMetaType::fromType<QPointF>() || value.metaType() == QMetaType::fromType<QPoint>()) {
        *point = value.toPointF();
        return true;
    }
    if (value.metaType() == QMetaType::fromType<QVariantMap>()) {
        const QVariantMap map = value.toMap();
        if (!map.contains(QStringLiteral("x")) || !map.contains(QStringLiteral("y")))
            return false;
        *point = QPointF(map.value(QStringLiteral("x")).toDouble(), map.value(QStringLiteral("y")).toDouble());
        return true;
    }
    if (auto *p = qobject_cast<QQuickGraphsXYPoint *>(value.value<QObject *>())) {
        *point = QPointF(p->x(), p->y());
        return true;
    }
    return false;
}

void QQuickGraphsXYSeries::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    emit colorChanged(color);
    emit legendDataChanged();
    emit update();
}

void QQuickGraphsXYSeries::setSelectedColor(const QColor &color) {
    if (m_selectedColor == color)
        return;
    m_selectedColor = color;
    emit selectedColorChanged(color);
    emit update();
}

void QQuickGraphsXYSeries::setPointDelegate(QQmlComponent *delegate) {
    if (m_pointDelegate == delegate)
        return;
    m_pointDelegate = delegate;
    emit pointDelegateChanged();
    emit update();
}

void QQuickGraphsXYSeries::setDraggable(bool draggable){NT_GRAPHS_SET(m_draggable, draggable, draggableChanged)}

QVariantList QQuickGraphsXYSeries::selectedPointList() const {
    return fromIndexes(m_selected);
}

QQmlListProperty<QObject> QQuickGraphsXYSeries::seriesChildren() {
    return {this,
            nullptr,
            &QQuickGraphsXYSeries::appendChild,
            &QQuickGraphsXYSeries::childCount,
            &QQuickGraphsXYSeries::childAt,
            nullptr};
}

void QQuickGraphsXYSeries::appendChild(QQmlListProperty<QObject> *list, QObject *child) {
    auto *self = static_cast<QQuickGraphsXYSeries *>(list->object);
    self->m_children.append(child);
    if (auto *point = qobject_cast<QQuickGraphsXYPoint *>(child)) {
        if (self->isComplete())
            self->append(QVariant(QPointF(point->x(), point->y())));
    }
}

qsizetype QQuickGraphsXYSeries::childCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuickGraphsXYSeries *>(list->object)->m_children.size();
}

QObject *QQuickGraphsXYSeries::childAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuickGraphsXYSeries *>(list->object)->m_children.value(index);
}

void QQuickGraphsXYSeries::componentComplete() {
    // The XYPoint children are the first points, before those that JavaScript adds.
    QList<QPointF> declared;
    for (QObject *child : std::as_const(m_children))
        if (auto *point = qobject_cast<QQuickGraphsXYPoint *>(child))
            declared.append(QPointF(point->x(), point->y()));
    if (!declared.isEmpty()) {
        m_points = declared + m_points;
        emit pointsAdded(0, static_cast<int>(declared.size()) - 1);
        emit countChanged();
    }
    QQuickGraphsAbstractSeries::componentComplete();
}

QVariantList QQuickGraphsXYSeries::legendData() const { return {legendEntry(m_color, m_color, name())}; }

void QQuickGraphsXYSeries::pointsChanged() { emit update(); }

void QQuickGraphsXYSeries::append(const QVariant &pointOrPoints) {
    QList<QPointF> added;
    QPointF p;
    if (toPoint(pointOrPoints, &p)) {
        added.append(p);
    } else {
        for (const QVariant &v : pointOrPoints.toList())
            if (toPoint(v, &p))
                added.append(p);
    }
    if (added.isEmpty())
        return;
    const int start = count();
    m_points.append(added);
    for (int i = start; i < count(); ++i)
        emit pointAdded(i);
    emit pointsAdded(start, count() - 1);
    emit countChanged();
    pointsChanged();
}

void QQuickGraphsXYSeries::clear() {
    if (m_points.isEmpty())
        return;
    removeMultiple(0, count());
}

int QQuickGraphsXYSeries::find(const QVariant &point) const {
    QPointF p;
    if (!toPoint(point, &p))
        return -1;
    for (int i = 0; i < count(); ++i)
        if (qFuzzyCompare(m_points[i].x(), p.x()) && qFuzzyCompare(m_points[i].y(), p.y()))
            return i;
    return -1;
}

void QQuickGraphsXYSeries::insert(int index, const QVariant &point) {
    QPointF p;
    if (!toPoint(point, &p))
        return;
    index = std::clamp(index, 0, count());
    m_points.insert(index, p);
    for (int &s : m_selected)
        if (s >= index)
            ++s;
    emit pointAdded(index);
    emit pointsAdded(index, index);
    emit countChanged();
    pointsChanged();
}

void QQuickGraphsXYSeries::removeSelectedFrom(int index, int count) {
    const qsizetype before = m_selected.size();
    QList<int> kept;
    for (int s : std::as_const(m_selected)) {
        if (s < index)
            kept.append(s);
        else if (s >= index + count)
            kept.append(s - count);
    }
    const bool changed = kept != m_selected;
    m_selected = kept;
    if (changed || before != m_selected.size())
        emit selectedPointsChanged();
}

void QQuickGraphsXYSeries::remove(const QVariant &indexOrPoint) {
    QPointF p;
    const int index = toPoint(indexOrPoint, &p) ? find(indexOrPoint) : indexOrPoint.toInt();
    if (index < 0 || index >= count())
        return;
    removeMultiple(index, 1);
}

void QQuickGraphsXYSeries::removeMultiple(int index, int count) {
    if (index < 0 || count <= 0 || index + count > this->count())
        return;
    m_points.remove(index, count);
    removeSelectedFrom(index, count);
    if (count == 1)
        emit pointRemoved(index);
    emit pointsRemoved(index, count);
    emit countChanged();
    pointsChanged();
}

void QQuickGraphsXYSeries::replace(const QVariant &points) {
    QList<QPointF> list;
    QPointF p;
    for (const QVariant &v : points.toList())
        if (toPoint(v, &p))
            list.append(p);
    const bool countChange = list.size() != m_points.size();
    m_points = list;
    if (!m_selected.isEmpty()) {
        m_selected.clear();
        emit selectedPointsChanged();
    }
    emit pointsReplaced();
    if (countChange)
        emit countChanged();
    pointsChanged();
}

void QQuickGraphsXYSeries::replace(const QVariant &oldPointOrIndex, const QVariant &newPoint) {
    QPointF p, q;
    if (!toPoint(newPoint, &q))
        return;
    const int index = toPoint(oldPointOrIndex, &p) ? find(oldPointOrIndex) : oldPointOrIndex.toInt();
    if (index < 0 || index >= count())
        return;
    m_points[index] = q;
    emit pointReplaced(index);
    pointsChanged();
}

bool QQuickGraphsXYSeries::take(const QVariant &point) {
    const int index = find(point);
    if (index < 0)
        return false;
    removeMultiple(index, 1);
    return true;
}

void QQuickGraphsXYSeries::setPointSelected(int index, bool selected) {
    if (index < 0 || index >= count() || m_selected.contains(index) == selected)
        return;
    if (selected)
        m_selected.append(index);
    else
        m_selected.removeAll(index);
    emit selectedPointsChanged();
    emit update();
}

void QQuickGraphsXYSeries::selectAllPoints() {
    QList<int> all;
    for (int i = 0; i < count(); ++i)
        all.append(i);
    if (all == m_selected)
        return;
    m_selected = all;
    emit selectedPointsChanged();
    emit update();
}

void QQuickGraphsXYSeries::deselectAllPoints() {
    if (m_selected.isEmpty())
        return;
    m_selected.clear();
    emit selectedPointsChanged();
    emit update();
}

void QQuickGraphsXYSeries::selectPoints(const QVariantList &indexes) {
    for (int i : toIndexes(indexes))
        setPointSelected(i, true);
}

void QQuickGraphsXYSeries::deselectPoints(const QVariantList &indexes) {
    for (int i : toIndexes(indexes))
        setPointSelected(i, false);
}

void QQuickGraphsXYSeries::toggleSelection(const QVariantList &indexes) {
    for (int i : toIndexes(indexes))
        setPointSelected(i, !isPointSelected(i));
}

void QQuickGraphsLineSeries::setWidth(qreal width) {
    width = std::max<qreal>(0, width);
    NT_GRAPHS_SET(m_width, width, widthChanged)
}

void QQuickGraphsLineSeries::setCapStyle(int style){NT_GRAPHS_SET(m_capStyle, style, capStyleChanged)}

QPointF QQuickGraphsLineSeries::dataPointCoordinatesAt(qreal x, qreal y) const {
    return m_graph ? m_graph->mapFromGraph(this, QPointF(x, y)) : QPointF();
}

void QQuickGraphsAreaSeries::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    emit colorChanged(color);
    emit legendDataChanged();
    emit update();
}

void QQuickGraphsAreaSeries::setSelectedColor(const QColor &color) {
    if (m_selectedColor == color)
        return;
    m_selectedColor = color;
    emit selectedColorChanged(color);
    emit update();
}

void QQuickGraphsAreaSeries::setBorderColor(const QColor &color) {
    if (m_borderColor == color)
        return;
    m_borderColor = color;
    emit borderColorChanged(color);
    emit legendDataChanged();
    emit update();
}

void QQuickGraphsAreaSeries::setSelectedBorderColor(const QColor &color) {
    if (m_selectedBorderColor == color)
        return;
    m_selectedBorderColor = color;
    emit selectedBorderColorChanged(color);
    emit update();
}

void QQuickGraphsAreaSeries::setBorderWidth(qreal width) { NT_GRAPHS_SET(m_borderWidth, width, borderWidthChanged) }

void QQuickGraphsAreaSeries::setSelected(bool selected) { NT_GRAPHS_SET(m_selected, selected, selectedChanged) }

void QQuickGraphsAreaSeries::watch(QQuickGraphsXYSeries *series) {
    if (series)
        connect(series, &QQuickGraphsAbstractSeries::update, this, &QQuickGraphsAbstractSeries::update,
                Qt::UniqueConnection);
}

void QQuickGraphsAreaSeries::setUpperSeries(QQuickGraphsXYSeries *series) {
    if (m_upper == series)
        return;
    if (m_upper)
        disconnect(m_upper, nullptr, this, nullptr);
    m_upper = series;
    watch(series);
    emit upperSeriesChanged();
    emit update();
}

void QQuickGraphsAreaSeries::setLowerSeries(QQuickGraphsXYSeries *series) {
    if (m_lower == series)
        return;
    if (m_lower)
        disconnect(m_lower, nullptr, this, nullptr);
    m_lower = series;
    watch(series);
    emit lowerSeriesChanged();
    emit update();
}

QVariantList QQuickGraphsAreaSeries::legendData() const { return {legendEntry(m_color, m_borderColor, name())}; }

// --- Bars ----------------------------------------------------------------------------------------------------------

void QQuickGraphsBarSet::setLabel(const QString &label){NT_GRAPHS_SET(m_label, label, labelChanged)}

#define NT_GRAPHS_SET_SET(member, value, signal)                                                                       \
    if (member == value)                                                                                               \
        return;                                                                                                        \
    member = value;                                                                                                    \
    emit signal(value);                                                                                                \
    emit update();

void QQuickGraphsBarSet::setColor(const QColor &color) {
    NT_GRAPHS_SET_SET(m_color, color, colorChanged)
}

void QQuickGraphsBarSet::setBorderColor(const QColor &color) {
    NT_GRAPHS_SET_SET(m_borderColor, color, borderColorChanged)
}

void QQuickGraphsBarSet::setBorderWidth(qreal width) { NT_GRAPHS_SET_SET(m_borderWidth, width, borderWidthChanged) }

void QQuickGraphsBarSet::setLabelColor(const QColor &color) {
    NT_GRAPHS_SET_SET(m_labelColor, color, labelColorChanged)
}

void QQuickGraphsBarSet::setSelectedColor(const QColor &color){
    NT_GRAPHS_SET_SET(m_selectedColor, color, selectedColorChanged)}

#undef NT_GRAPHS_SET_SET

QVariantList QQuickGraphsBarSet::valueList() const {
    QVariantList list;
    for (qreal v : m_values)
        list.append(v);
    return list;
}

// Numbers, or points whose x is the index of the value: the missing values between are 0.
void QQuickGraphsBarSet::setValueList(const QVariantList &values) {
    QList<qreal> list;
    for (const QVariant &v : values) {
        QPointF p;
        if (QQuickGraphsXYSeries::toPoint(v, &p)) {
            const qsizetype index = static_cast<qsizetype>(std::max(0.0, p.x()));
            if (index >= 100000)
                continue;
            if (list.size() <= index)
                list.resize(index + 1, 0.0);
            list[index] = p.y();
        } else {
            list.append(v.toDouble());
        }
    }
    const bool countChange = list.size() != m_values.size();
    m_values = list;
    emit valuesChanged();
    if (countChange)
        emit countChanged();
    emit update();
}

QVariantList QQuickGraphsBarSet::selectedBarList() const { return fromIndexes(m_selected); }

void QQuickGraphsBarSet::valuesEdited() {
    emit valuesChanged();
    emit updatedBars();
    emit update();
}

void QQuickGraphsBarSet::append(const QVariant &valueOrValues) {
    QList<qreal> added;
    if (valueOrValues.metaType() == QMetaType::fromType<QVariantList>()) {
        for (const QVariant &v : valueOrValues.toList())
            added.append(v.toDouble());
    } else {
        added.append(valueOrValues.toDouble());
    }
    if (added.isEmpty())
        return;
    const int index = count();
    m_values.append(added);
    const int n = static_cast<int>(added.size());
    if (n == 1)
        emit valueAdded(index, 1);
    emit valuesAdded(index, n);
    emit countChanged();
    valuesEdited();
}

void QQuickGraphsBarSet::insert(int index, qreal value) {
    index = std::clamp(index, 0, count());
    m_values.insert(index, value);
    for (int &s : m_selected)
        if (s >= index)
            ++s;
    emit valueAdded(index, 1);
    emit valuesAdded(index, 1);
    emit countChanged();
    valuesEdited();
}

void QQuickGraphsBarSet::remove(int index, int count) {
    if (index < 0 || index >= this->count() || count <= 0)
        return;
    count = std::min(count, this->count() - index);
    m_values.remove(index, count);
    QList<int> kept;
    for (int s : std::as_const(m_selected))
        if (s < index)
            kept.append(s);
        else if (s >= index + count)
            kept.append(s - count);
    if (kept != m_selected) {
        m_selected = kept;
        emit selectedBarsChanged(fromIndexes(m_selected));
    }
    if (count == 1)
        emit valueRemoved(index, 1);
    emit valuesRemoved(index, count);
    emit countChanged();
    valuesEdited();
}

void QQuickGraphsBarSet::replace(int index, qreal value) {
    if (index < 0 || index >= count())
        return;
    m_values[index] = value;
    emit valueChanged(index);
    valuesEdited();
}

qreal QQuickGraphsBarSet::sum() const {
    qreal total = 0;
    for (qreal v : m_values)
        total += v;
    return total;
}

void QQuickGraphsBarSet::clear() { remove(0, count()); }

void QQuickGraphsBarSet::setBarSelected(int index, bool selected) {
    if (index < 0 || index >= count() || m_selected.contains(index) == selected)
        return;
    if (selected)
        m_selected.append(index);
    else
        m_selected.removeAll(index);
    emit selectedBarsChanged(fromIndexes(m_selected));
    emit update();
}

void QQuickGraphsBarSet::selectAllBars() {
    for (int i = 0; i < count(); ++i)
        setBarSelected(i, true);
}

void QQuickGraphsBarSet::deselectAllBars() {
    if (m_selected.isEmpty())
        return;
    m_selected.clear();
    emit selectedBarsChanged({});
    emit update();
}

void QQuickGraphsBarSet::selectBars(const QVariantList &indexes) {
    for (int i : toIndexes(indexes))
        setBarSelected(i, true);
}

void QQuickGraphsBarSet::deselectBars(const QVariantList &indexes) {
    for (int i : toIndexes(indexes))
        setBarSelected(i, false);
}

void QQuickGraphsBarSet::toggleSelection(const QVariantList &indexes) {
    for (int i : toIndexes(indexes))
        setBarSelected(i, !isBarSelected(i));
}

QQmlListProperty<QQuickGraphsBarSet> QQuickGraphsBarSeries::barSets() {
    return {this,
            nullptr,
            &QQuickGraphsBarSeries::appendSet,
            &QQuickGraphsBarSeries::setCount,
            &QQuickGraphsBarSeries::setAt,
            &QQuickGraphsBarSeries::clearSets};
}

void QQuickGraphsBarSeries::appendSet(QQmlListProperty<QQuickGraphsBarSet> *list, QQuickGraphsBarSet *set) {
    static_cast<QQuickGraphsBarSeries *>(list->object)->append(set);
}

qsizetype QQuickGraphsBarSeries::setCount(QQmlListProperty<QQuickGraphsBarSet> *list) {
    return static_cast<QQuickGraphsBarSeries *>(list->object)->m_sets.size();
}

QQuickGraphsBarSet *QQuickGraphsBarSeries::setAt(QQmlListProperty<QQuickGraphsBarSet> *list, qsizetype index) {
    return static_cast<QQuickGraphsBarSeries *>(list->object)->m_sets.value(index);
}

void QQuickGraphsBarSeries::clearSets(QQmlListProperty<QQuickGraphsBarSet> *list) {
    static_cast<QQuickGraphsBarSeries *>(list->object)->clear();
}

void QQuickGraphsBarSeries::adopt(QQuickGraphsBarSet *set) {
    if (!set->parent())
        set->setParent(this);
    connect(set, &QQuickGraphsBarSet::update, this, &QQuickGraphsAbstractSeries::update, Qt::UniqueConnection);
    connect(set, &QQuickGraphsBarSet::labelChanged, this, &QQuickGraphsAbstractSeries::legendDataChanged,
            Qt::UniqueConnection);
}

void QQuickGraphsBarSeries::setsChanged() {
    emit countChanged();
    emit legendDataChanged();
    emit update();
}

QVariantList QQuickGraphsBarSeries::seriesColorList() const { return fromColors(m_seriesColors); }

void QQuickGraphsBarSeries::setSeriesColorList(const QVariantList &colors) {
    m_seriesColors = toColors(colors);
    emit seriesColorsChanged();
    emit legendDataChanged();
    emit update();
}

QVariantList QQuickGraphsBarSeries::borderColorList() const { return fromColors(m_borderColors); }

void QQuickGraphsBarSeries::setBorderColorList(const QVariantList &colors) {
    m_borderColors = toColors(colors);
    emit borderColorsChanged();
    emit update();
}

void QQuickGraphsBarSeries::setBarsType(BarsType type) { NT_GRAPHS_SET(m_barsType, type, barsTypeChanged) }

void QQuickGraphsBarSeries::setBarWidth(qreal width) {
    width = std::clamp<qreal>(width, 0, 1);
    NT_GRAPHS_SET(m_barWidth, width, barWidthChanged)
}

#define NT_GRAPHS_SET_BARS(member, value, signal)                                                                      \
    if (member == value)                                                                                               \
        return;                                                                                                        \
    member = value;                                                                                                    \
    emit signal(value);                                                                                                \
    emit update();

void QQuickGraphsBarSeries::setLabelsVisible(bool visible) {
    NT_GRAPHS_SET_BARS(m_labelsVisible, visible, labelsVisibleChanged)
}

void QQuickGraphsBarSeries::setLabelsFormat(const QString &format) {
    NT_GRAPHS_SET_BARS(m_labelsFormat, format, labelsFormatChanged)
}

void QQuickGraphsBarSeries::setLabelsPosition(LabelsPosition position) {
    NT_GRAPHS_SET(m_labelsPosition, position, labelsPositionChanged)
}

void QQuickGraphsBarSeries::setLabelsMargin(qreal margin) {
    NT_GRAPHS_SET_BARS(m_labelsMargin, margin, labelsMarginChanged)
}

void QQuickGraphsBarSeries::setLabelsAngle(qreal angle) { NT_GRAPHS_SET_BARS(m_labelsAngle, angle, labelsAngleChanged) }

void QQuickGraphsBarSeries::setLabelsPrecision(int precision) {
    NT_GRAPHS_SET_BARS(m_labelsPrecision, precision, labelsPrecisionChanged)
}

#undef NT_GRAPHS_SET_BARS

void QQuickGraphsBarSeries::setBarDelegate(QQmlComponent *delegate) {
    if (m_barDelegate == delegate)
        return;
    m_barDelegate = delegate;
    emit barDelegateChanged();
    emit update();
}

QVariantList QQuickGraphsBarSeries::legendData() const {
    QVariantList list;
    for (qsizetype i = 0; i < m_sets.size(); ++i) {
        const QQuickGraphsBarSet *set = m_sets[i];
        QColor color = set->color();
        if (!color.isValid() && !m_seriesColors.isEmpty())
            color = m_seriesColors[i % m_seriesColors.size()];
        QColor border = set->borderColor();
        if (!border.isValid() && !m_borderColors.isEmpty())
            border = m_borderColors[i % m_borderColors.size()];
        list.append(legendEntry(color, border, set->label()));
    }
    return list;
}

bool QQuickGraphsBarSeries::append(QQuickGraphsBarSet *set) { return insert(count(), set); }

bool QQuickGraphsBarSeries::insert(int index, QQuickGraphsBarSet *set) {
    if (!set || m_sets.contains(set))
        return false;
    index = std::clamp(index, 0, count());
    m_sets.insert(index, set);
    adopt(set);
    emit barsetsAdded();
    setsChanged();
    return true;
}

bool QQuickGraphsBarSeries::remove(const QVariant &setOrIndex) {
    auto *set = qobject_cast<QQuickGraphsBarSet *>(setOrIndex.value<QObject *>());
    const qsizetype index = set ? m_sets.indexOf(set) : setOrIndex.toInt();
    if (index < 0 || index >= m_sets.size())
        return false;
    set = m_sets.takeAt(index);
    disconnect(set, nullptr, this, nullptr);
    if (set->parent() == this)
        set->deleteLater();
    emit barsetsRemoved();
    setsChanged();
    return true;
}

void QQuickGraphsBarSeries::removeMultiple(int index, int count) {
    if (index < 0 || count <= 0 || index + count > this->count())
        return;
    for (int i = 0; i < count; ++i) {
        QQuickGraphsBarSet *set = m_sets.takeAt(index);
        disconnect(set, nullptr, this, nullptr);
        if (set->parent() == this)
            set->deleteLater();
    }
    emit barsetsRemoved();
    setsChanged();
}

bool QQuickGraphsBarSeries::replace(const QVariant &sets) {
    QList<QQuickGraphsBarSet *> list;
    for (const QVariant &v : sets.toList())
        if (auto *set = qobject_cast<QQuickGraphsBarSet *>(v.value<QObject *>()))
            list.append(set);
    for (QQuickGraphsBarSet *set : std::as_const(m_sets)) {
        disconnect(set, nullptr, this, nullptr);
        if (!list.contains(set) && set->parent() == this)
            set->deleteLater();
    }
    m_sets = list;
    for (QQuickGraphsBarSet *set : std::as_const(m_sets))
        adopt(set);
    emit barsetsReplaced();
    setsChanged();
    return true;
}

bool QQuickGraphsBarSeries::replace(const QVariant &oldSetOrIndex, QQuickGraphsBarSet *newSet) {
    auto *old = qobject_cast<QQuickGraphsBarSet *>(oldSetOrIndex.value<QObject *>());
    const qsizetype index = old ? m_sets.indexOf(old) : oldSetOrIndex.toInt();
    if (!newSet || index < 0 || index >= m_sets.size() || m_sets.contains(newSet))
        return false;
    old = m_sets[index];
    disconnect(old, nullptr, this, nullptr);
    if (old->parent() == this)
        old->deleteLater();
    m_sets[index] = newSet;
    adopt(newSet);
    emit barsetsReplaced();
    setsChanged();
    return true;
}

void QQuickGraphsBarSeries::clear() {
    if (m_sets.isEmpty())
        return;
    removeMultiple(0, count());
}

QString QQuickGraphsBarSeries::labelText(qreal value) const {
    QString number = QString::number(value, 'f', std::clamp(m_labelsPrecision, 0, 17));
    if (m_labelsFormat.isEmpty())
        return number;
    QString text = m_labelsFormat;
    return text.replace(QStringLiteral("@value"), number);
}

// --- Pies ----------------------------------------------------------------------------------------------------------

#define NT_GRAPHS_SET_SLICE(member, value, signal)                                                                     \
    if (member == value)                                                                                               \
        return;                                                                                                        \
    member = value;                                                                                                    \
    emit signal();                                                                                                     \
    emit sliceChanged();

void QQuickGraphsPieSlice::setLabel(const QString &label) { NT_GRAPHS_SET_SLICE(m_label, label, labelChanged) }

void QQuickGraphsPieSlice::setValue(qreal value) {
    value = std::fabs(value);
    NT_GRAPHS_SET_SLICE(m_value, value, valueChanged)
}

void QQuickGraphsPieSlice::setLabelVisible(bool visible) {
    NT_GRAPHS_SET_SLICE(m_labelVisible, visible, labelVisibleChanged)
}

void QQuickGraphsPieSlice::setLabelPosition(LabelPosition position) {
    NT_GRAPHS_SET_SLICE(m_labelPosition, position, labelPositionChanged)
}

void QQuickGraphsPieSlice::setLabelColor(const QColor &color) {
    NT_GRAPHS_SET_SLICE(m_labelColor, color, labelColorChanged)
}

void QQuickGraphsPieSlice::setLabelFont(const QFont &font) {
    m_labelFontSet = true;
    NT_GRAPHS_SET_SLICE(m_labelFont, font, labelFontChanged)
}

void QQuickGraphsPieSlice::setLabelArmLengthFactor(qreal factor) {
    NT_GRAPHS_SET_SLICE(m_labelArmLengthFactor, factor, labelArmLengthFactorChanged)
}

void QQuickGraphsPieSlice::setColor(const QColor &color) { NT_GRAPHS_SET_SLICE(m_color, color, colorChanged) }

void QQuickGraphsPieSlice::setBorderColor(const QColor &color) {
    NT_GRAPHS_SET_SLICE(m_borderColor, color, borderColorChanged)
}

void QQuickGraphsPieSlice::setBorderWidth(qreal width) { NT_GRAPHS_SET_SLICE(m_borderWidth, width, borderWidthChanged) }

void QQuickGraphsPieSlice::setExploded(bool exploded) { NT_GRAPHS_SET_SLICE(m_exploded, exploded, explodedChanged) }

void QQuickGraphsPieSlice::setExplodeDistanceFactor(qreal factor) {
    NT_GRAPHS_SET_SLICE(m_explodeDistanceFactor, factor, explodeDistanceFactorChanged)
}

#undef NT_GRAPHS_SET_SLICE

void QQuickGraphsPieSlice::setLayout(qreal percentage, qreal startAngle, qreal angleSpan) {
    if (!qFuzzyCompare(m_percentage + 1, percentage + 1)) {
        m_percentage = percentage;
        emit percentageChanged();
    }
    if (!qFuzzyCompare(m_startAngle + 1, startAngle + 1)) {
        m_startAngle = startAngle;
        emit startAngleChanged();
    }
    if (!qFuzzyCompare(m_angleSpan + 1, angleSpan + 1)) {
        m_angleSpan = angleSpan;
        emit angleSpanChanged();
    }
}

#define NT_GRAPHS_SET_PIE(member, value, signal)                                                                       \
    if (member == value)                                                                                               \
        return;                                                                                                        \
    member = value;                                                                                                    \
    emit signal();                                                                                                     \
    relayout();

void QQuickGraphsPieSeries::setHorizontalPosition(qreal position) {
    position = std::clamp<qreal>(position, 0, 1);
    NT_GRAPHS_SET_PIE(m_horizontalPosition, position, horizontalPositionChanged)
}

void QQuickGraphsPieSeries::setVerticalPosition(qreal position) {
    position = std::clamp<qreal>(position, 0, 1);
    NT_GRAPHS_SET_PIE(m_verticalPosition, position, verticalPositionChanged)
}

void QQuickGraphsPieSeries::setPieSize(qreal size) {
    size = std::clamp<qreal>(size, 0, 1);
    NT_GRAPHS_SET_PIE(m_pieSize, size, pieSizeChanged)
    if (m_holeSize > m_pieSize)
        setHoleSize(m_pieSize);
}

void QQuickGraphsPieSeries::setStartAngle(qreal angle) { NT_GRAPHS_SET_PIE(m_startAngle, angle, startAngleChanged) }

void QQuickGraphsPieSeries::setEndAngle(qreal angle) { NT_GRAPHS_SET_PIE(m_endAngle, angle, endAngleChanged) }

void QQuickGraphsPieSeries::setHoleSize(qreal size) {
    size = std::clamp<qreal>(size, 0, m_pieSize);
    NT_GRAPHS_SET_PIE(m_holeSize, size, holeSizeChanged)
}

#undef NT_GRAPHS_SET_PIE

void QQuickGraphsPieSeries::setAngleSpanLabelVisibility(LabelVisibility visibility) {
    if (m_labelVisibility == visibility)
        return;
    m_labelVisibility = visibility;
    emit angleSpanLabelVisibilityChanged(visibility);
    emit update();
}

void QQuickGraphsPieSeries::setAngleSpanVisibleLimit(qreal limit) {
    if (qFuzzyCompare(m_angleSpanVisibleLimit + 1, limit + 1))
        return;
    m_angleSpanVisibleLimit = limit;
    emit angleSpanVisibleLimitChanged(limit);
    emit update();
}

bool QQuickGraphsPieSeries::labelShown(int index) const {
    const QQuickGraphsPieSlice *slice = m_slices.value(index);
    if (!slice || !slice->isLabelVisible())
        return false;
    if (m_angleSpanVisibleLimit <= 0 || slice->angleSpan() >= m_angleSpanVisibleLimit)
        return true;
    // Where the slice is in its run of small slices decides.
    int run = 0;
    for (int i = index - 1; i >= 0 && m_slices[i]->angleSpan() < m_angleSpanVisibleLimit; --i)
        ++run;
    switch (m_labelVisibility) {
    case LabelVisibility::None:
        return false;
    case LabelVisibility::First:
        return run == 0;
    case LabelVisibility::Even:
        return run % 2 == 0;
    case LabelVisibility::Odd:
        return run % 2 == 1;
    }
    return true;
}

QQmlListProperty<QQuickGraphsPieSlice> QQuickGraphsPieSeries::slices() {
    return {this,
            nullptr,
            &QQuickGraphsPieSeries::appendSlice,
            &QQuickGraphsPieSeries::sliceCount,
            &QQuickGraphsPieSeries::sliceAt,
            &QQuickGraphsPieSeries::clearSlices};
}

void QQuickGraphsPieSeries::appendSlice(QQmlListProperty<QQuickGraphsPieSlice> *list, QQuickGraphsPieSlice *slice) {
    auto *self = static_cast<QQuickGraphsPieSeries *>(list->object);
    if (!slice || self->m_slices.contains(slice))
        return;
    self->m_slices.append(slice);
    self->adopt(slice);
    emit self->added({QVariant::fromValue(static_cast<QObject *>(slice))});
    emit self->countChanged();
    self->relayout();
}

qsizetype QQuickGraphsPieSeries::sliceCount(QQmlListProperty<QQuickGraphsPieSlice> *list) {
    return static_cast<QQuickGraphsPieSeries *>(list->object)->m_slices.size();
}

QQuickGraphsPieSlice *QQuickGraphsPieSeries::sliceAt(QQmlListProperty<QQuickGraphsPieSlice> *list, qsizetype index) {
    return static_cast<QQuickGraphsPieSeries *>(list->object)->m_slices.value(index);
}

void QQuickGraphsPieSeries::clearSlices(QQmlListProperty<QQuickGraphsPieSlice> *list) {
    static_cast<QQuickGraphsPieSeries *>(list->object)->clear();
}

QQmlListProperty<QObject> QQuickGraphsPieSeries::seriesChildren() {
    return {this,
            nullptr,
            &QQuickGraphsPieSeries::appendChild,
            &QQuickGraphsPieSeries::childCount,
            &QQuickGraphsPieSeries::childAt,
            nullptr};
}

void QQuickGraphsPieSeries::appendChild(QQmlListProperty<QObject> *list, QObject *child) {
    auto *self = static_cast<QQuickGraphsPieSeries *>(list->object);
    self->m_children.append(child);
    if (auto *slice = qobject_cast<QQuickGraphsPieSlice *>(child)) {
        QQmlListProperty<QQuickGraphsPieSlice> slices = self->slices();
        appendSlice(&slices, slice);
    } else if (auto *mapper = qobject_cast<QQuickGraphsPieModelMapper *>(child)) {
        if (!mapper->series())
            mapper->setSeries(self);
    }
}

qsizetype QQuickGraphsPieSeries::childCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuickGraphsPieSeries *>(list->object)->m_children.size();
}

QObject *QQuickGraphsPieSeries::childAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuickGraphsPieSeries *>(list->object)->m_children.value(index);
}

void QQuickGraphsPieSeries::adopt(QQuickGraphsPieSlice *slice) {
    if (!slice->parent())
        slice->setParent(this);
    slice->setSeries(this);
    connect(slice, &QQuickGraphsPieSlice::sliceChanged, this, &QQuickGraphsPieSeries::relayout, Qt::UniqueConnection);
}

void QQuickGraphsPieSeries::detach(QQuickGraphsPieSlice *slice) {
    disconnect(slice, nullptr, this, nullptr);
    slice->setSeries(nullptr);
}

void QQuickGraphsPieSeries::relayout() {
    qreal total = 0;
    for (const QQuickGraphsPieSlice *s : std::as_const(m_slices))
        total += s->value();
    if (!qFuzzyCompare(m_sum + 1, total + 1)) {
        m_sum = total;
        emit sumChanged();
    }
    const qreal span = m_endAngle - m_startAngle;
    qreal angle = m_startAngle;
    for (QQuickGraphsPieSlice *s : std::as_const(m_slices)) {
        const qreal fraction = total > 0 ? s->value() / total : 0;
        s->setLayout(fraction, angle, fraction * span);
        angle += fraction * span;
    }
    emit legendDataChanged();
    emit update();
}

void QQuickGraphsPieSeries::componentComplete() {
    relayout();
    QQuickGraphsAbstractSeries::componentComplete();
}

QVariantList QQuickGraphsPieSeries::legendData() const {
    QVariantList list;
    for (const QQuickGraphsPieSlice *s : m_slices)
        list.append(legendEntry(s->color(), s->borderColor(), s->label()));
    return list;
}

QQuickGraphsPieSlice *QQuickGraphsPieSeries::append(const QString &label, qreal value) {
    auto *slice = new QQuickGraphsPieSlice(this);
    slice->setLabel(label);
    slice->setValue(value);
    QQmlListProperty<QQuickGraphsPieSlice> list = slices();
    appendSlice(&list, slice);
    return slice;
}

QQuickGraphsPieSlice *QQuickGraphsPieSeries::find(const QString &label) const {
    for (QQuickGraphsPieSlice *s : m_slices)
        if (s->label() == label)
            return s;
    return nullptr;
}

bool QQuickGraphsPieSeries::remove(const QVariant &sliceOrIndex) {
    auto *slice = qobject_cast<QQuickGraphsPieSlice *>(sliceOrIndex.value<QObject *>());
    const qsizetype index = slice ? m_slices.indexOf(slice) : sliceOrIndex.toInt();
    if (index < 0 || index >= m_slices.size())
        return false;
    slice = m_slices.takeAt(index);
    detach(slice);
    emit removed({QVariant::fromValue(static_cast<QObject *>(slice))});
    if (slice->parent() == this)
        slice->deleteLater();
    emit countChanged();
    relayout();
    return true;
}

void QQuickGraphsPieSeries::removeMultiple(int index, int count) {
    if (index < 0 || count <= 0 || index + count > this->count())
        return;
    QVariantList gone;
    for (int i = 0; i < count; ++i) {
        QQuickGraphsPieSlice *slice = m_slices.takeAt(index);
        detach(slice);
        gone.append(QVariant::fromValue(static_cast<QObject *>(slice)));
        if (slice->parent() == this)
            slice->deleteLater();
    }
    emit removed(gone);
    emit countChanged();
    relayout();
}

bool QQuickGraphsPieSeries::replace(const QVariant &slices) {
    QList<QQuickGraphsPieSlice *> list;
    for (const QVariant &v : slices.toList())
        if (auto *s = qobject_cast<QQuickGraphsPieSlice *>(v.value<QObject *>()))
            list.append(s);
    if (list.isEmpty())
        return false;
    for (QQuickGraphsPieSlice *s : std::as_const(m_slices)) {
        detach(s);
        if (!list.contains(s) && s->parent() == this)
            s->deleteLater();
    }
    m_slices = list;
    for (QQuickGraphsPieSlice *s : std::as_const(m_slices))
        adopt(s);
    emit countChanged();
    relayout();
    return true;
}

bool QQuickGraphsPieSeries::replace(const QVariant &oldSliceOrIndex, QQuickGraphsPieSlice *newSlice) {
    auto *old = qobject_cast<QQuickGraphsPieSlice *>(oldSliceOrIndex.value<QObject *>());
    const qsizetype index = old ? m_slices.indexOf(old) : oldSliceOrIndex.toInt();
    if (!newSlice || index < 0 || index >= m_slices.size() || m_slices.contains(newSlice))
        return false;
    old = m_slices[index];
    detach(old);
    if (old->parent() == this)
        old->deleteLater();
    m_slices[index] = newSlice;
    adopt(newSlice);
    relayout();
    return true;
}

bool QQuickGraphsPieSeries::take(QQuickGraphsPieSlice *slice) {
    const qsizetype index = m_slices.indexOf(slice);
    if (index < 0)
        return false;
    m_slices.removeAt(index);
    detach(slice);
    emit removed({QVariant::fromValue(static_cast<QObject *>(slice))});
    emit countChanged();
    relayout();
    return true;
}

void QQuickGraphsPieSeries::clear() {
    if (!m_slices.isEmpty())
        removeMultiple(0, count());
}

#undef NT_GRAPHS_SET

// --- Model mappers -------------------------------------------------------------------------------------------------

void QQuickGraphsModelMapper::setModel(QAbstractItemModel *model) {
    if (m_model == model)
        return;
    if (m_model)
        disconnect(m_model, nullptr, this, nullptr);
    m_model = model;
    if (model) {
        connect(model, &QAbstractItemModel::dataChanged, this, &QQuickGraphsModelMapper::remap);
        connect(model, &QAbstractItemModel::rowsInserted, this, &QQuickGraphsModelMapper::remap);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &QQuickGraphsModelMapper::remap);
        connect(model, &QAbstractItemModel::columnsInserted, this, &QQuickGraphsModelMapper::remap);
        connect(model, &QAbstractItemModel::columnsRemoved, this, &QQuickGraphsModelMapper::remap);
        connect(model, &QAbstractItemModel::modelReset, this, &QQuickGraphsModelMapper::remap);
        connect(model, &QAbstractItemModel::layoutChanged, this, &QQuickGraphsModelMapper::remap);
    }
    emit modelChanged();
    remap();
}

void QQuickGraphsModelMapper::setOrientation(int orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    emit orientationChanged();
    remap();
}

void QQuickGraphsModelMapper::setFirst(int first) {
    first = std::max(0, first);
    if (m_first == first)
        return;
    m_first = first;
    emit firstChanged();
    remap();
}

void QQuickGraphsModelMapper::setCount(int count) {
    count = std::max(-1, count);
    if (m_count == count)
        return;
    m_count = count;
    emit countChanged();
    remap();
}

void QQuickGraphsModelMapper::componentComplete() {
    m_complete = true;
    remap();
}

void QQuickGraphsModelMapper::remap() {
    // A mapper with no model leaves its series as it is.
    if (m_complete && m_model)
        map();
}

QVariant QQuickGraphsModelMapper::data(int item, int section) const {
    if (!m_model)
        return {};
    const QModelIndex index =
        m_orientation == Qt::Vertical ? m_model->index(item, section) : m_model->index(section, item);
    return m_model->data(index, Qt::DisplayRole);
}

int QQuickGraphsModelMapper::itemCount() const {
    if (!m_model)
        return 0;
    const int total = m_orientation == Qt::Vertical ? m_model->rowCount() : m_model->columnCount();
    const int available = std::max(0, total - m_first);
    return m_count < 0 ? available : std::min(m_count, available);
}

int QQuickGraphsModelMapper::sectionCount() const {
    if (!m_model)
        return 0;
    return m_orientation == Qt::Vertical ? m_model->columnCount() : m_model->rowCount();
}

void QQuickGraphsXYModelMapper::setSeries(QQuickGraphsXYSeries *series) {
    if (m_series == series)
        return;
    m_series = series;
    emit seriesChanged();
    remap();
}

void QQuickGraphsXYModelMapper::setXSection(int section) {
    if (m_xSection == section)
        return;
    m_xSection = section;
    emit xSectionChanged();
    remap();
}

void QQuickGraphsXYModelMapper::setYSection(int section) {
    if (m_ySection == section)
        return;
    m_ySection = section;
    emit ySectionChanged();
    remap();
}

void QQuickGraphsXYModelMapper::map() {
    if (!m_series)
        return;
    QVariantList points;
    if (m_model && m_xSection >= 0 && m_ySection >= 0 && m_xSection < sectionCount() && m_ySection < sectionCount()) {
        const int n = itemCount();
        for (int i = 0; i < n; ++i)
            points.append(QPointF(data(m_first + i, m_xSection).toDouble(), data(m_first + i, m_ySection).toDouble()));
    }
    m_series->replace(QVariant(points));
}

void QQuickGraphsBarModelMapper::setSeries(QQuickGraphsBarSeries *series) {
    if (m_series == series)
        return;
    m_series = series;
    emit seriesChanged();
    remap();
}

void QQuickGraphsBarModelMapper::setFirstBarSetSection(int section) {
    if (m_firstSection == section)
        return;
    m_firstSection = section;
    emit firstBarSetSectionChanged();
    remap();
}

void QQuickGraphsBarModelMapper::setLastBarSetSection(int section) {
    if (m_lastSection == section)
        return;
    m_lastSection = section;
    emit lastBarSetSectionChanged();
    remap();
}

void QQuickGraphsBarModelMapper::map() {
    if (!m_series)
        return;
    m_series->clear();
    if (!m_model || m_firstSection < 0 || m_lastSection < m_firstSection)
        return;
    const int last = std::min(m_lastSection, sectionCount() - 1);
    const int n = itemCount();
    for (int section = m_firstSection; section <= last; ++section) {
        auto *set = new QQuickGraphsBarSet(m_series);
        const QVariant header = m_model->headerData(
            section, m_orientation == Qt::Vertical ? Qt::Horizontal : Qt::Vertical, Qt::DisplayRole);
        set->setLabel(header.toString());
        QVariantList values;
        for (int i = 0; i < n; ++i)
            values.append(data(m_first + i, section).toDouble());
        set->setValueList(values);
        m_series->append(set);
    }
}

void QQuickGraphsPieModelMapper::setSeries(QQuickGraphsPieSeries *series) {
    if (m_series == series)
        return;
    m_series = series;
    emit seriesChanged();
    remap();
}

void QQuickGraphsPieModelMapper::setValuesSection(int section) {
    if (m_valuesSection == section)
        return;
    m_valuesSection = section;
    emit valuesSectionChanged();
    remap();
}

void QQuickGraphsPieModelMapper::setLabelsSection(int section) {
    if (m_labelsSection == section)
        return;
    m_labelsSection = section;
    emit labelsSectionChanged();
    remap();
}

void QQuickGraphsPieModelMapper::componentComplete() {
    // A mapper declared in a PieSeries maps to it.
    if (!m_series)
        m_series = qobject_cast<QQuickGraphsPieSeries *>(parent());
    QQuickGraphsModelMapper::componentComplete();
}

void QQuickGraphsPieModelMapper::map() {
    if (!m_series)
        return;
    m_series->clear();
    if (!m_model || m_valuesSection < 0 || m_valuesSection >= sectionCount())
        return;
    const int n = itemCount();
    for (int i = 0; i < n; ++i) {
        const QString label = m_labelsSection >= 0 ? data(m_first + i, m_labelsSection).toString() : QString();
        m_series->append(label, data(m_first + i, m_valuesSection).toDouble());
    }
}

#include "moc_qquickgraphs_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
