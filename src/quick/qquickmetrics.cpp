// MIT License - see LICENSE
#include "qquickmetrics_p.h"

#include <QtCore/qdebug.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qguiapplication.h>

#include <algorithm>
#include <cmath>

// QQuickFontMetrics

QQuickFontMetrics::QQuickFontMetrics(QObject *parent) : QObject(parent) {}
QQuickFontMetrics::~QQuickFontMetrics() = default;

void QQuickFontMetrics::setFont(const QFont &font) {
    if (font == m_font)
        return;
    m_font = font;
    emit fontChanged(m_font);
}

qreal QQuickFontMetrics::ascent() const { return QFontMetricsF(m_font).ascent(); }
qreal QQuickFontMetrics::descent() const { return QFontMetricsF(m_font).descent(); }
qreal QQuickFontMetrics::height() const { return QFontMetricsF(m_font).height(); }
qreal QQuickFontMetrics::leading() const { return QFontMetricsF(m_font).leading(); }
qreal QQuickFontMetrics::lineSpacing() const { return QFontMetricsF(m_font).lineSpacing(); }
qreal QQuickFontMetrics::xHeight() const { return QFontMetricsF(m_font).xHeight(); }
qreal QQuickFontMetrics::averageCharacterWidth() const { return QFontMetricsF(m_font).averageCharWidth(); }

// Nt's font metrics have no bearings: glyphs are taken to start and end at their advance.
qreal QQuickFontMetrics::minimumLeftBearing() const { return 0; }
qreal QQuickFontMetrics::minimumRightBearing() const { return 0; }

// The widest of the printable ASCII characters.
qreal QQuickFontMetrics::maximumCharacterWidth() const {
    const QFontMetricsF fm(m_font);
    qreal widest = 0;
    for (char c = ' '; c <= '~'; ++c)
        widest = std::max(widest, fm.horizontalAdvance(QChar::fromLatin1(c)));
    return widest;
}

// The line width and the positions of the lines are worked out from the size of the font, in the proportions that
// most fonts use, since Nt's font metrics do not read them from the font.
qreal QQuickFontMetrics::lineWidth() const { return std::max<qreal>(1.0, std::round(height() / 24.0)); }
qreal QQuickFontMetrics::underlinePosition() const { return std::max<qreal>(1.0, std::round(descent() / 2.0)); }
qreal QQuickFontMetrics::overlinePosition() const { return ascent() - lineWidth(); }
qreal QQuickFontMetrics::strikeOutPosition() const { return std::round(xHeight() / 2.0); }

qreal QQuickFontMetrics::advanceWidth(const QString &text) const {
    return QFontMetricsF(m_font).horizontalAdvance(text);
}

QRectF QQuickFontMetrics::boundingRect(const QString &text) const { return QFontMetricsF(m_font).boundingRect(text); }

QRectF QQuickFontMetrics::tightBoundingRect(const QString &text) const { return boundingRect(text); }

QString QQuickFontMetrics::elidedText(const QString &text, Qt::TextElideMode mode, qreal width, int flags) const {
    return QFontMetricsF(m_font).elidedText(text, mode, width, flags);
}

// QQuickTextMetrics

QQuickTextMetrics::QQuickTextMetrics(QObject *parent) : QObject(parent) {}
QQuickTextMetrics::~QQuickTextMetrics() = default;

void QQuickTextMetrics::setFont(const QFont &font) {
    if (font == m_font)
        return;
    m_font = font;
    emit fontChanged();
    emit metricsChanged();
}

void QQuickTextMetrics::setText(const QString &text) {
    if (text == m_text)
        return;
    m_text = text;
    emit textChanged();
    emit metricsChanged();
}

void QQuickTextMetrics::setElide(Qt::TextElideMode elide) {
    if (elide == m_elide)
        return;
    m_elide = elide;
    emit elideChanged();
    emit metricsChanged();
}

void QQuickTextMetrics::setElideWidth(qreal width) {
    if (width == m_elideWidth)
        return;
    m_elideWidth = width;
    emit elideWidthChanged();
    emit metricsChanged();
}

qreal QQuickTextMetrics::advanceWidth() const { return QFontMetricsF(m_font).horizontalAdvance(m_text); }
QRectF QQuickTextMetrics::boundingRect() const { return QFontMetricsF(m_font).boundingRect(m_text); }
QRectF QQuickTextMetrics::tightBoundingRect() const { return boundingRect(); }

QString QQuickTextMetrics::elidedText() const {
    if (m_elide == Qt::ElideNone)
        return m_text;
    return QFontMetricsF(m_font).elidedText(m_text, m_elide, m_elideWidth);
}

// QQuickFontLoader

QQuickFontLoader::QQuickFontLoader(QObject *parent) : QObject(parent) {}
QQuickFontLoader::~QQuickFontLoader() = default;

void QQuickFontLoader::setSource(const QUrl &source) {
    if (source == m_source)
        return;
    m_source = source;
    emit sourceChanged();
    load();
}

// Loads the font file named by the source: a local file or a resource. Fonts stay registered for as long as the
// application runs, and a file loaded twice is registered once.
void QQuickFontLoader::load() {
    QString family;
    Status status = Null;
    if (!m_source.isEmpty()) {
        QString path;
        const QString scheme = m_source.scheme();
        if (scheme.isEmpty())
            path = m_source.path();
        else if (scheme == QLatin1String("file"))
            path = m_source.toLocalFile();
        else if (scheme == QLatin1String("qrc"))
            path = QLatin1Char(':') + m_source.path();
        status = Error;
        if (!path.isEmpty()) {
            const int id = QFontDatabase::addApplicationFont(path);
            const QStringList families = id < 0 ? QStringList() : QFontDatabase::applicationFontFamilies(id);
            if (!families.isEmpty()) {
                family = families.first();
                status = Ready;
            }
        }
        if (status == Error)
            qWarning().noquote() << "FontLoader: cannot load font:" << m_source.toString();
    }
    if (family != m_name) {
        m_name = family;
        m_font = family.isEmpty() ? QFont() : QFont(family);
        emit nameChanged();
        emit fontChanged();
    }
    if (status != m_status) {
        m_status = status;
        emit statusChanged();
    }
}

// QQuickSystemPalette

QQuickSystemPalette::QQuickSystemPalette(QObject *parent) : QObject(parent) {}
QQuickSystemPalette::~QQuickSystemPalette() = default;

void QQuickSystemPalette::setColorGroup(ColorGroup group) {
    if (group == m_group)
        return;
    m_group = group;
    emit paletteChanged();
}

QColor QQuickSystemPalette::color(QPalette::ColorRole role) const {
    return QGuiApplication::palette().color(static_cast<QPalette::ColorGroup>(m_group), role);
}

#include "moc_qquickmetrics_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
