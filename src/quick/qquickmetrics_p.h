// MIT License - see LICENSE
#pragma once

// FontMetrics, TextMetrics, FontLoader and SystemPalette of QtQuick.

#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qpalette.h>

class QQuickFontMetrics : public QObject {
    Q_OBJECT
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(qreal ascent READ ascent NOTIFY fontChanged)
    Q_PROPERTY(qreal descent READ descent NOTIFY fontChanged)
    Q_PROPERTY(qreal height READ height NOTIFY fontChanged)
    Q_PROPERTY(qreal leading READ leading NOTIFY fontChanged)
    Q_PROPERTY(qreal lineSpacing READ lineSpacing NOTIFY fontChanged)
    Q_PROPERTY(qreal minimumLeftBearing READ minimumLeftBearing NOTIFY fontChanged)
    Q_PROPERTY(qreal minimumRightBearing READ minimumRightBearing NOTIFY fontChanged)
    Q_PROPERTY(qreal maximumCharacterWidth READ maximumCharacterWidth NOTIFY fontChanged)
    Q_PROPERTY(qreal xHeight READ xHeight NOTIFY fontChanged)
    Q_PROPERTY(qreal averageCharacterWidth READ averageCharacterWidth NOTIFY fontChanged)
    Q_PROPERTY(qreal underlinePosition READ underlinePosition NOTIFY fontChanged)
    Q_PROPERTY(qreal overlinePosition READ overlinePosition NOTIFY fontChanged)
    Q_PROPERTY(qreal strikeOutPosition READ strikeOutPosition NOTIFY fontChanged)
    Q_PROPERTY(qreal lineWidth READ lineWidth NOTIFY fontChanged)

public:
    explicit QQuickFontMetrics(QObject *parent = nullptr);
    ~QQuickFontMetrics() override;

    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    qreal ascent() const;
    qreal descent() const;
    qreal height() const;
    qreal leading() const;
    qreal lineSpacing() const;
    qreal minimumLeftBearing() const;
    qreal minimumRightBearing() const;
    qreal maximumCharacterWidth() const;
    qreal xHeight() const;
    qreal averageCharacterWidth() const;
    qreal underlinePosition() const;
    qreal overlinePosition() const;
    qreal strikeOutPosition() const;
    qreal lineWidth() const;

    Q_INVOKABLE qreal advanceWidth(const QString &text) const;
    Q_INVOKABLE QRectF boundingRect(const QString &text) const;
    Q_INVOKABLE QRectF tightBoundingRect(const QString &text) const;
    Q_INVOKABLE QString elidedText(const QString &text, Qt::TextElideMode mode, qreal width, int flags = 0) const;

signals:
    void fontChanged(const QFont &font) { emitSignal(&QQuickFontMetrics::fontChanged, font); }

private:
    QFont m_font;
};

class QQuickTextMetrics : public QObject {
    Q_OBJECT
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(qreal advanceWidth READ advanceWidth NOTIFY metricsChanged)
    Q_PROPERTY(QRectF boundingRect READ boundingRect NOTIFY metricsChanged)
    Q_PROPERTY(qreal width READ width NOTIFY metricsChanged)
    Q_PROPERTY(qreal height READ height NOTIFY metricsChanged)
    Q_PROPERTY(QRectF tightBoundingRect READ tightBoundingRect NOTIFY metricsChanged)
    Q_PROPERTY(QString elidedText READ elidedText NOTIFY metricsChanged)
    Q_PROPERTY(Qt::TextElideMode elide READ elide WRITE setElide NOTIFY elideChanged)
    Q_PROPERTY(qreal elideWidth READ elideWidth WRITE setElideWidth NOTIFY elideWidthChanged)

public:
    explicit QQuickTextMetrics(QObject *parent = nullptr);
    ~QQuickTextMetrics() override;

    QFont font() const { return m_font; }
    void setFont(const QFont &font);
    QString text() const { return m_text; }
    void setText(const QString &text);
    Qt::TextElideMode elide() const { return m_elide; }
    void setElide(Qt::TextElideMode elide);
    qreal elideWidth() const { return m_elideWidth; }
    void setElideWidth(qreal width);

    qreal advanceWidth() const;
    QRectF boundingRect() const;
    qreal width() const { return boundingRect().width(); }
    qreal height() const { return boundingRect().height(); }
    QRectF tightBoundingRect() const;
    QString elidedText() const;

signals:
    void fontChanged() { emitSignal(&QQuickTextMetrics::fontChanged); }
    void textChanged() { emitSignal(&QQuickTextMetrics::textChanged); }
    void elideChanged() { emitSignal(&QQuickTextMetrics::elideChanged); }
    void elideWidthChanged() { emitSignal(&QQuickTextMetrics::elideWidthChanged); }
    void metricsChanged() { emitSignal(&QQuickTextMetrics::metricsChanged); }

private:
    QFont m_font;
    QString m_text;
    Qt::TextElideMode m_elide = Qt::ElideNone;
    qreal m_elideWidth = 0;
};

class QQuickFontLoader : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QFont font READ font NOTIFY fontChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)

public:
    enum Status { Null = 0, Ready, Loading, Error };
    Q_ENUM(Status)

    explicit QQuickFontLoader(QObject *parent = nullptr);
    ~QQuickFontLoader() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    QString name() const { return m_name; }
    QFont font() const { return m_font; }
    Status status() const { return m_status; }

signals:
    void sourceChanged() { emitSignal(&QQuickFontLoader::sourceChanged); }
    void nameChanged() { emitSignal(&QQuickFontLoader::nameChanged); }
    void fontChanged() { emitSignal(&QQuickFontLoader::fontChanged); }
    void statusChanged() { emitSignal(&QQuickFontLoader::statusChanged); }

private:
    void load();

    QUrl m_source;
    QString m_name;
    QFont m_font;
    Status m_status = Null;
};

class QQuickSystemPalette : public QObject {
    Q_OBJECT
    Q_PROPERTY(ColorGroup colorGroup READ colorGroup WRITE setColorGroup NOTIFY paletteChanged)
    Q_PROPERTY(QColor window READ window NOTIFY paletteChanged)
    Q_PROPERTY(QColor windowText READ windowText NOTIFY paletteChanged)
    Q_PROPERTY(QColor base READ base NOTIFY paletteChanged)
    Q_PROPERTY(QColor text READ text NOTIFY paletteChanged)
    Q_PROPERTY(QColor alternateBase READ alternateBase NOTIFY paletteChanged)
    Q_PROPERTY(QColor button READ button NOTIFY paletteChanged)
    Q_PROPERTY(QColor buttonText READ buttonText NOTIFY paletteChanged)
    Q_PROPERTY(QColor light READ light NOTIFY paletteChanged)
    Q_PROPERTY(QColor midlight READ midlight NOTIFY paletteChanged)
    Q_PROPERTY(QColor dark READ dark NOTIFY paletteChanged)
    Q_PROPERTY(QColor mid READ mid NOTIFY paletteChanged)
    Q_PROPERTY(QColor shadow READ shadow NOTIFY paletteChanged)
    Q_PROPERTY(QColor highlight READ highlight NOTIFY paletteChanged)
    Q_PROPERTY(QColor highlightedText READ highlightedText NOTIFY paletteChanged)
    Q_PROPERTY(QColor placeholderText READ placeholderText NOTIFY paletteChanged)
    Q_PROPERTY(QColor accent READ accent NOTIFY paletteChanged)

public:
    enum ColorGroup { Active = QPalette::Active, Inactive = QPalette::Inactive, Disabled = QPalette::Disabled };
    Q_ENUM(ColorGroup)

    explicit QQuickSystemPalette(QObject *parent = nullptr);
    ~QQuickSystemPalette() override;

    ColorGroup colorGroup() const { return m_group; }
    void setColorGroup(ColorGroup group);
    QColor window() const { return color(QPalette::Window); }
    QColor windowText() const { return color(QPalette::WindowText); }
    QColor base() const { return color(QPalette::Base); }
    QColor text() const { return color(QPalette::Text); }
    QColor alternateBase() const { return color(QPalette::AlternateBase); }
    QColor button() const { return color(QPalette::Button); }
    QColor buttonText() const { return color(QPalette::ButtonText); }
    QColor light() const { return color(QPalette::Light); }
    QColor midlight() const { return color(QPalette::Midlight); }
    QColor dark() const { return color(QPalette::Dark); }
    QColor mid() const { return color(QPalette::Mid); }
    QColor shadow() const { return color(QPalette::Shadow); }
    QColor highlight() const { return color(QPalette::Highlight); }
    QColor highlightedText() const { return color(QPalette::HighlightedText); }
    QColor placeholderText() const { return color(QPalette::PlaceholderText); }
    QColor accent() const { return color(QPalette::Accent); }

signals:
    void paletteChanged() { emitSignal(&QQuickSystemPalette::paletteChanged); }

private:
    QColor color(QPalette::ColorRole role) const;

    ColorGroup m_group = Active;
};
