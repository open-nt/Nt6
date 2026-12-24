// MIT License - see LICENSE
#include <QtGui/qstatictext.h>

#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qtextdocument.h>

#include "qstatictext_p.h"

struct QStaticText::Data {
    QString text;
    Qt::TextFormat format = Qt::AutoText;
    qreal width = -1;
    QTextOption option;
    PerformanceHint hint = ModerateCaching;
    QFont font;
    // The layout: worked out for laidFont the first time the size is asked for or the text is drawn.
    mutable bool laidOut = false;
    mutable QFont laidFont;
    mutable QSizeF size;
};

namespace {

bool isRichStaticText(const QString &text, Qt::TextFormat format) {
    return format == Qt::RichText || format == Qt::MarkdownText ||
           (format == Qt::AutoText && Qt::mightBeRichText(text));
}

// The flags of QPainter::drawText() that lay the text out as its option says.
int staticTextFlags(const QTextOption &option, qreal width) {
    int flags = static_cast<int>(option.alignment() & Qt::AlignHorizontal_Mask) | Qt::AlignTop;
    if (width >= 0 && option.wrapMode() != QTextOption::NoWrap)
        flags |= option.wrapMode() == QTextOption::WrapAnywhere ? Qt::TextWrapAnywhere : Qt::TextWordWrap;
    return flags;
}

void fillStaticDocument(QTextDocument &document, const QString &text, Qt::TextFormat format, const QFont &font,
                        qreal width) {
    document.setDefaultFont(font);
    document.setDocumentMargin(0);
    if (format == Qt::MarkdownText)
        document.setMarkdown(text);
    else
        document.setHtml(text);
    document.setTextWidth(width);
}

} // namespace

/*!
    \class QStaticText
    \inmodule NtGui
    \since 4.7
    \brief The QStaticText class enables optimized drawing of text when the text and its layout is updated rarely.

    A QStaticText keeps the layout of its text, so that drawing it again with QPainter::drawStaticText() does not lay
    it out again. It suits labels and readouts that are drawn on every frame but change seldom:

    \code
    QStaticText label(QStringLiteral("Speed"));
    label.setTextWidth(120);
    painter.drawStaticText(QPointF(10, 10), label);
    \endcode

    The text is laid out with the font of the painter that draws it, or with the font given to prepare(). Rich text,
    and text that Qt::mightBeRichText() takes for rich text when the format is Qt::AutoText, is laid out as a
    QTextDocument.

    \differences
    The layout is kept, but the glyphs are drawn again each time, so drawing is no faster than QPainter::drawText()
    with the same rectangle. The transformation given to prepare() is not used, and the performance hint changes
    nothing.
    \enddifferences

    \sa QPainter::drawStaticText(), QTextDocument
*/

/*!
    Constructs an empty static text.
*/
QStaticText::QStaticText() : d(std::make_shared<Data>()) {}

/*!
    Constructs a static text holding \a text.
*/
QStaticText::QStaticText(const QString &text) : QStaticText() { d->text = text; }

/*!
    Constructs a copy of \a other; the two share the layout until one of them changes.
*/
QStaticText::QStaticText(const QStaticText &other) = default;

/*!
    Constructs a static text that takes the contents of \a other.
*/
QStaticText::QStaticText(QStaticText &&other) noexcept : d(std::exchange(other.d, std::make_shared<Data>())) {}

/*!
    Makes this text a copy of \a other and returns a reference to it.
*/
QStaticText &QStaticText::operator=(const QStaticText &other) = default;

/*!
    Makes this text take the contents of \a other and returns a reference to it.
*/
QStaticText &QStaticText::operator=(QStaticText &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    Destroys the static text.
*/
QStaticText::~QStaticText() = default;

void QStaticText::detach() {
    if (d.use_count() > 1)
        d = std::make_shared<Data>(*d);
    d->laidOut = false;
}

/*!
    Sets the text to \a text.

    \sa text()
*/
void QStaticText::setText(const QString &text) {
    detach();
    d->text = text;
}

/*!
    Returns the text.

    \sa setText()
*/
QString QStaticText::text() const { return d->text; }

/*!
    Sets how the text is read to \a textFormat: as plain text, rich text, Markdown, or rich text if it looks like it
    (Qt::AutoText, the default).

    \sa textFormat()
*/
void QStaticText::setTextFormat(Qt::TextFormat textFormat) {
    detach();
    d->format = textFormat;
}

/*!
    Returns how the text is read.

    \sa setTextFormat()
*/
Qt::TextFormat QStaticText::textFormat() const { return d->format; }

/*!
    Sets the width at which the text wraps to \a textWidth; a negative width, the default, does not wrap it.

    \sa textWidth()
*/
void QStaticText::setTextWidth(qreal textWidth) {
    detach();
    d->width = textWidth;
}

/*!
    Returns the width at which the text wraps, or -1 if it does not wrap.

    \sa setTextWidth()
*/
qreal QStaticText::textWidth() const { return d->width; }

/*!
    Sets the alignment and wrapping of the text to those of \a textOption.

    \sa textOption()
*/
void QStaticText::setTextOption(const QTextOption &textOption) {
    detach();
    d->option = textOption;
}

/*!
    Returns the alignment and wrapping of the text.

    \sa setTextOption()
*/
QTextOption QStaticText::textOption() const { return d->option; }

/*!
    Returns the size of the laid-out text: the font of the last prepare(), of the painter that last drew it, or the
    default font.

    \sa prepare()
*/
QSizeF QStaticText::size() const {
    if (!d->laidOut)
        ensureLayout(d->font);
    return d->size;
}

/*!
    Lays the text out with \a font, so that the first drawing does not have to. \a matrix is accepted for
    compatibility.
*/
void QStaticText::prepare(const QTransform &matrix, const QFont &font) {
    Q_UNUSED(matrix);
    if (d.use_count() > 1)
        d = std::make_shared<Data>(*d);
    d->font = font;
    ensureLayout(font);
}

/*!
    Sets how much the text keeps to draw faster to \a performanceHint.

    \sa performanceHint()
*/
void QStaticText::setPerformanceHint(PerformanceHint performanceHint) {
    if (d.use_count() > 1)
        d = std::make_shared<Data>(*d);
    d->hint = performanceHint;
}

/*!
    Returns how much the text keeps to draw faster.

    \sa setPerformanceHint()
*/
QStaticText::PerformanceHint QStaticText::performanceHint() const { return d->hint; }

/*!
    Returns \c true if this text and \a other have the same text, format, width, option and hint.
*/
bool QStaticText::operator==(const QStaticText &other) const {
    return d == other.d || (d->text == other.d->text && d->format == other.d->format && d->width == other.d->width &&
                            d->option.alignment() == other.d->option.alignment() &&
                            d->option.wrapMode() == other.d->option.wrapMode() && d->hint == other.d->hint);
}

QFont QStaticText::font() const { return d->font; }

void QStaticText::ensureLayout(const QFont &font) const {
    if (d->laidOut && d->laidFont == font)
        return;
    d->laidFont = font;
    d->laidOut = true;
    if (isRichStaticText(d->text, d->format)) {
        QTextDocument document;
        fillStaticDocument(document, d->text, d->format, font, d->width);
        d->size = document.size();
        return;
    }
    const QFontMetricsF metrics(font);
    const qreal width = d->width >= 0 ? d->width : 1e6;
    const QRectF bounds = metrics.boundingRect(QRectF(0, 0, width, 1e6), staticTextFlags(d->option, d->width), d->text);
    d->size = QSizeF(d->width >= 0 ? d->width : bounds.width(), bounds.height());
}

void QtPrivate::drawStaticText(QPainter *painter, const QPointF &topLeft, const QStaticText &text) {
    text.ensureLayout(painter->font());
    const QSizeF size = text.size();
    if (isRichStaticText(text.text(), text.textFormat())) {
        QTextDocument document;
        fillStaticDocument(document, text.text(), text.textFormat(), painter->font(), text.textWidth());
        painter->save();
        painter->translate(topLeft);
        document.drawContents(painter);
        painter->restore();
        return;
    }
    painter->drawText(QRectF(topLeft, size), staticTextFlags(text.textOption(), text.textWidth()), text.text());
}
