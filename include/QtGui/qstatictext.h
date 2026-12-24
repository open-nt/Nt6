// MIT License - see LICENSE
#pragma once

#include <QtCore/qnamespace.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qfont.h>
#include <QtGui/qtextoption.h>
#include <QtGui/qtransform.h>

#include <memory>

class QStaticText {
public:
    /*!
        \enum QStaticText::PerformanceHint

        This enum tells how much the text keeps to draw faster.

        \value ModerateCaching Keep little.
        \value AggressiveCaching Keep more, to draw faster.
    */
    enum PerformanceHint { ModerateCaching, AggressiveCaching };

    QStaticText();
    explicit QStaticText(const QString &text);
    QStaticText(const QStaticText &other);
    QStaticText(QStaticText &&other) noexcept;
    QStaticText &operator=(const QStaticText &other);
    QStaticText &operator=(QStaticText &&other) noexcept;
    ~QStaticText();

    /*! Swaps this text with \a other. */
    void swap(QStaticText &other) noexcept { d.swap(other.d); }

    void setText(const QString &text);
    QString text() const;
    void setTextFormat(Qt::TextFormat textFormat);
    Qt::TextFormat textFormat() const;
    void setTextWidth(qreal textWidth);
    qreal textWidth() const;
    void setTextOption(const QTextOption &textOption);
    QTextOption textOption() const;
    QSizeF size() const;
    void prepare(const QTransform &matrix = QTransform(), const QFont &font = QFont());
    void setPerformanceHint(PerformanceHint performanceHint);
    PerformanceHint performanceHint() const;

    bool operator==(const QStaticText &other) const;
    /*! Returns \c true if this text differs from \a other. */
    bool operator!=(const QStaticText &other) const { return !(*this == other); }

    /*!
        \internal
        Returns the font of the last prepare(), or the font set by the painter that last drew the text.
    */
    QFont font() const;
    /*!
        \internal
        Lays the text out again with \a font if it is not the font of the last layout.
    */
    void ensureLayout(const QFont &font) const;

private:
    struct Data;
    std::shared_ptr<Data> d;
    void detach();
};
