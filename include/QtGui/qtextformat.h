// MIT License - see LICENSE
#pragma once

#include <QtCore/qmap.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtGui/qbrush.h>
#include <QtGui/qfont.h>

class QTextBlockFormat;
class QTextCharFormat;
class QTextListFormat;
class QTextFrameFormat;
class QTextTableFormat;
class QTextImageFormat;

class QTextFormat {
public:
    /*!
        \enum QTextFormat::FormatType

        The kinds of formats.

        \value InvalidFormat A format that was default-constructed.
        \value BlockFormat The format of a paragraph; see QTextBlockFormat.
        \value CharFormat The format of characters; see QTextCharFormat.
        \value ListFormat The format of a list; see QTextListFormat.
        \value FrameFormat The format of a frame or a table; see QTextFrameFormat and QTextTableFormat.
        \value UserFormat The first number for formats of an application.
    */
    enum FormatType {
        InvalidFormat = -1,
        BlockFormat = 1,
        CharFormat = 2,
        ListFormat = 3,
        FrameFormat = 5,
        UserFormat = 100
    };

    /*!
        \enum QTextFormat::Property

        The properties that a format can have, by the numbers that Qt gives
        them. Nt has the ones listed here.

        \value BackgroundBrush The brush behind the text.
        \value ForegroundBrush The brush that the text is drawn with.
        \value BlockAlignment The alignment of a paragraph.
        \value BlockTopMargin The space above a paragraph, in pixels.
        \value BlockBottomMargin The space below a paragraph.
        \value BlockLeftMargin The space left of a paragraph.
        \value BlockRightMargin The space right of a paragraph.
        \value TextIndent The indentation of the first line of a paragraph.
        \value BlockIndent The number of steps that a paragraph is indented by.
        \value HeadingLevel The level of a heading, 1 to 6; 0 for a paragraph that is none.
        \value BlockMarker The checkbox of an item of a task list; see QTextBlockFormat::MarkerType.
        \value FontFamilies The families of the font, in order of preference.
        \value FontPointSize The size of the font in points.
        \value FontWeight The weight of the font.
        \value FontItalic Whether the font is italic.
        \value FontUnderline Whether the text is underlined.
        \value FontStrikeOut Whether the text is struck out.
        \value FontFixedPitch Whether the font has a fixed pitch.
        \value TextVerticalAlignment How the text or the inline image sits on the line; see
               QTextCharFormat::VerticalAlignment. (Since 6.3.)
        \value IsAnchor Whether the text is a link.
        \value AnchorHref The target of the link.
        \value ListStyle The style of a list; see QTextListFormat::Style.
        \value ListIndent The number of steps that a list is indented by.
        \value ObjectType The kind of object that a frame format is for; see ObjectTypes.
        \value FrameBorder The width of the border of a frame, in pixels.
        \value FrameMargin The space around a frame.
        \value FramePadding The space inside the border of a frame.
        \value FrameWidth The width of a frame.
        \value FrameHeight The height of a frame.
        \value FrameBorderBrush The brush that the border of a frame is drawn with.
        \value FrameBorderStyle The style of the border of a frame.
        \value TableColumns The number of columns of a table.
        \value TableCellSpacing The space between the cells of a table.
        \value TableCellPadding The space inside the cells of a table.
        \value TableHeaderRowCount The number of rows at the top of a table that are its header.
        \value TableBorderCollapse Whether the borders of the cells of a table are drawn as one line.
        \value ImageName The name of an image: the URL of its resource; see QTextImageFormat.
        \value ImageTitle The title of an image, from the \c title attribute of its HTML.
        \value ImageAltText The text that stands for an image, from the \c alt attribute of its HTML.
        \value ImageWidth The width of an image, in pixels.
        \value ImageHeight The height of an image, in pixels.
        \value ImageQuality The quality of an image when it is saved, 0 to 100.
        \value FullWidthSelection Makes the background of an extra selection of an editor cover the width of the
               editor; see QPlainTextEdit::setExtraSelections().
        \value UserProperty The first number for properties of an application.
    */
    enum Property {
        BackgroundBrush = 0x820,
        ForegroundBrush = 0x821,
        BlockAlignment = 0x1010,
        BlockTopMargin = 0x1030,
        BlockBottomMargin = 0x1031,
        BlockLeftMargin = 0x1032,
        BlockRightMargin = 0x1033,
        TextIndent = 0x1034,
        BlockIndent = 0x1040,
        HeadingLevel = 0x1070,
        BlockMarker = 0x10A0,
        FontFamilies = 0x1FE0,
        FontPointSize = 0x2001,
        FontWeight = 0x2003,
        FontItalic = 0x2004,
        FontUnderline = 0x2005,
        FontStrikeOut = 0x2007,
        FontFixedPitch = 0x2008,
        TextVerticalAlignment = 0x2021,
        IsAnchor = 0x2030,
        AnchorHref = 0x2031,
        ListStyle = 0x3000,
        ListIndent = 0x3001,
        ObjectType = 0x2f00,
        FrameBorder = 0x4000,
        FrameMargin = 0x4001,
        FramePadding = 0x4002,
        FrameWidth = 0x4003,
        FrameHeight = 0x4004,
        FrameBorderBrush = 0x4009,
        FrameBorderStyle = 0x4010,
        TableColumns = 0x4100,
        TableCellSpacing = 0x4102,
        TableCellPadding = 0x4103,
        TableHeaderRowCount = 0x4104,
        TableBorderCollapse = 0x4105,
        ImageName = 0x5000,
        ImageTitle = 0x5001,
        ImageAltText = 0x5002,
        ImageWidth = 0x5010,
        ImageHeight = 0x5011,
        ImageQuality = 0x5014,
        FullWidthSelection = 0x06000,
        UserProperty = 0x100000
    };

    QTextFormat();
    explicit QTextFormat(int type);

    void merge(const QTextFormat &other);
    bool isValid() const { return m_type != InvalidFormat; }
    bool isEmpty() const { return m_properties.isEmpty(); }
    int type() const { return m_type; }

    bool boolProperty(int propertyId) const;
    int intProperty(int propertyId) const;
    qreal doubleProperty(int propertyId) const;
    QString stringProperty(int propertyId) const;
    QBrush brushProperty(int propertyId) const;
    QVariant property(int propertyId) const;
    void setProperty(int propertyId, const QVariant &value);
    void clearProperty(int propertyId);
    bool hasProperty(int propertyId) const;
    int propertyCount() const { return static_cast<int>(m_properties.size()); }
    QMap<int, QVariant> properties() const { return m_properties; }

    bool isCharFormat() const { return m_type == CharFormat; }
    bool isBlockFormat() const { return m_type == BlockFormat; }
    bool isListFormat() const { return m_type == ListFormat; }
    bool isFrameFormat() const { return m_type == FrameFormat; }
    bool isTableFormat() const { return m_type == FrameFormat && intProperty(ObjectType) == TableObject; }
    bool isImageFormat() const { return m_type == CharFormat && intProperty(ObjectType) == ImageObject; }

    /*!
        \enum QTextFormat::ObjectTypes

        The kinds of objects that a frame format is for.

        \value NoObject A plain frame.
        \value ImageObject An image in the text; see QTextImageFormat.
        \value TableObject A table.
        \value TableCellObject A cell of a table; Nt has none.
        \value UserObject The first number for objects of an application.
    */
    enum ObjectTypes { NoObject, ImageObject, TableObject, TableCellObject, UserObject = 0x1000 };
    void setObjectType(int type) { setProperty(ObjectType, type); }
    int objectType() const { return intProperty(ObjectType); }

    QTextBlockFormat toBlockFormat() const;
    QTextCharFormat toCharFormat() const;
    QTextListFormat toListFormat() const;
    QTextFrameFormat toFrameFormat() const;
    QTextTableFormat toTableFormat() const;
    QTextImageFormat toImageFormat() const;

    void setBackground(const QBrush &brush) { setProperty(BackgroundBrush, QVariant::fromValue(brush)); }
    QBrush background() const { return brushProperty(BackgroundBrush); }
    void clearBackground() { clearProperty(BackgroundBrush); }
    void setForeground(const QBrush &brush) { setProperty(ForegroundBrush, QVariant::fromValue(brush)); }
    QBrush foreground() const { return brushProperty(ForegroundBrush); }
    void clearForeground() { clearProperty(ForegroundBrush); }

    bool operator==(const QTextFormat &other) const;
    /*!
        Returns \c true if this format differs from \a other; otherwise
        returns \c false.
    */
    bool operator!=(const QTextFormat &other) const { return !operator==(other); }

private:
    int m_type;
    QMap<int, QVariant> m_properties;
};

class QTextCharFormat : public QTextFormat {
public:
    /*!
        \enum QTextCharFormat::VerticalAlignment
        \since 6.3

        How characters, or an inline image, sit on the line.

        \value AlignNormal On the baseline: an image stands on it.
        \value AlignSuperScript Raised, as a superscript.
        \value AlignSubScript Lowered, as a subscript.
        \value AlignMiddle An image centred on the middle of the text's x-height: half of it above that line and
               half below.
        \value AlignTop The top of an image at the top of the line.
        \value AlignBottom The bottom of an image at the bottom of the line.
        \value AlignBaseline On the baseline, as AlignNormal.
    */
    enum VerticalAlignment {
        AlignNormal = 0,
        AlignSuperScript,
        AlignSubScript,
        AlignMiddle,
        AlignTop,
        AlignBottom,
        AlignBaseline
    };

    QTextCharFormat();

    void setFont(const QFont &font);
    QFont font() const;

    void setFontFamilies(const QStringList &families) { setProperty(FontFamilies, families); }
    QStringList fontFamilies() const { return property(FontFamilies).toStringList(); }
    void setFontPointSize(qreal size) { setProperty(FontPointSize, size); }
    qreal fontPointSize() const { return doubleProperty(FontPointSize); }
    void setFontWeight(int weight) { setProperty(FontWeight, weight); }
    int fontWeight() const { return hasProperty(FontWeight) ? intProperty(FontWeight) : int(QFont::Normal); }
    void setFontItalic(bool italic) { setProperty(FontItalic, italic); }
    bool fontItalic() const { return boolProperty(FontItalic); }
    void setFontUnderline(bool underline) { setProperty(FontUnderline, underline); }
    bool fontUnderline() const { return boolProperty(FontUnderline); }
    void setFontStrikeOut(bool strikeOut) { setProperty(FontStrikeOut, strikeOut); }
    bool fontStrikeOut() const { return boolProperty(FontStrikeOut); }
    void setFontFixedPitch(bool fixedPitch) { setProperty(FontFixedPitch, fixedPitch); }
    bool fontFixedPitch() const { return boolProperty(FontFixedPitch); }

    void setVerticalAlignment(VerticalAlignment alignment) { setProperty(TextVerticalAlignment, int(alignment)); }
    VerticalAlignment verticalAlignment() const {
        return static_cast<VerticalAlignment>(intProperty(TextVerticalAlignment));
    }

    void setAnchor(bool anchor) { setProperty(IsAnchor, anchor); }
    bool isAnchor() const { return boolProperty(IsAnchor); }
    void setAnchorHref(const QString &value) { setProperty(AnchorHref, value); }
    QString anchorHref() const { return stringProperty(AnchorHref); }
};

class QTextImageFormat : public QTextCharFormat {
public:
    QTextImageFormat();

    bool isValid() const { return isImageFormat(); }
    void setName(const QString &name) { setProperty(ImageName, name); }
    QString name() const { return stringProperty(ImageName); }
    void setWidth(qreal width) { setProperty(ImageWidth, width); }
    qreal width() const { return doubleProperty(ImageWidth); }
    void setHeight(qreal height) { setProperty(ImageHeight, height); }
    qreal height() const { return doubleProperty(ImageHeight); }
    void setQuality(int quality) { setProperty(ImageQuality, quality); }
    int quality() const { return hasProperty(ImageQuality) ? intProperty(ImageQuality) : 100; }

protected:
    explicit QTextImageFormat(const QTextFormat &format);

private:
    friend class QTextFormat;
};

class QTextBlockFormat : public QTextFormat {
public:
    /*!
        \enum QTextBlockFormat::MarkerType
        \since 6.3

        What is drawn in place of the bullet of a list item: the checkbox of a task list.

        \value NoMarker The item's bullet or number.
        \value Unchecked An empty checkbox: a task to do.
        \value Checked A checked checkbox: a task done.
    */
    enum class MarkerType { NoMarker = 0, Unchecked = 1, Checked = 2 };

    QTextBlockFormat();

    void setAlignment(Qt::Alignment alignment) { setProperty(BlockAlignment, static_cast<int>(alignment)); }
    Qt::Alignment alignment() const;
    void setTopMargin(qreal margin) { setProperty(BlockTopMargin, margin); }
    qreal topMargin() const { return doubleProperty(BlockTopMargin); }
    void setBottomMargin(qreal margin) { setProperty(BlockBottomMargin, margin); }
    qreal bottomMargin() const { return doubleProperty(BlockBottomMargin); }
    void setLeftMargin(qreal margin) { setProperty(BlockLeftMargin, margin); }
    qreal leftMargin() const { return doubleProperty(BlockLeftMargin); }
    void setRightMargin(qreal margin) { setProperty(BlockRightMargin, margin); }
    qreal rightMargin() const { return doubleProperty(BlockRightMargin); }
    void setTextIndent(qreal indent) { setProperty(TextIndent, indent); }
    qreal textIndent() const { return doubleProperty(TextIndent); }
    void setIndent(int indent) { setProperty(BlockIndent, indent); }
    int indent() const { return intProperty(BlockIndent); }
    void setHeadingLevel(int level) { setProperty(HeadingLevel, level); }
    int headingLevel() const { return intProperty(HeadingLevel); }
    void setMarker(MarkerType marker) { setProperty(BlockMarker, static_cast<int>(marker)); }
    MarkerType marker() const { return static_cast<MarkerType>(intProperty(BlockMarker)); }
};

class QTextListFormat : public QTextFormat {
public:
    /*!
        \enum QTextListFormat::Style

        What the items of a list are marked with.

        \value ListDisc A filled circle.
        \value ListCircle An empty circle.
        \value ListSquare A filled square.
        \value ListDecimal Numbers: 1, 2, 3.
        \value ListLowerAlpha Small letters: a, b, c.
        \value ListUpperAlpha Capital letters: A, B, C.
        \omitvalue ListStyleUndefined
    */
    enum Style {
        ListDisc = -1,
        ListCircle = -2,
        ListSquare = -3,
        ListDecimal = -4,
        ListLowerAlpha = -5,
        ListUpperAlpha = -6,
        ListStyleUndefined = 0
    };

    QTextListFormat();

    void setStyle(Style style) { setProperty(ListStyle, static_cast<int>(style)); }
    Style style() const { return static_cast<Style>(intProperty(ListStyle)); }
    void setIndent(int indent) { setProperty(ListIndent, indent); }
    int indent() const { return intProperty(ListIndent); }
};

class QTextFrameFormat : public QTextFormat {
public:
    /*!
        \enum QTextFrameFormat::BorderStyle

        How the border of a frame is drawn. Nt draws every style as a solid line.

        \value BorderStyle_None No border.
        \value BorderStyle_Dotted Dots.
        \value BorderStyle_Dashed Dashes.
        \value BorderStyle_Solid A line.
        \value BorderStyle_Double Two lines.
        \value BorderStyle_DotDash Dots and dashes.
        \value BorderStyle_DotDotDash Two dots and a dash.
        \value BorderStyle_Groove A groove.
        \value BorderStyle_Ridge A ridge.
        \value BorderStyle_Inset Sunken.
        \value BorderStyle_Outset Raised.
    */
    enum BorderStyle {
        BorderStyle_None,
        BorderStyle_Dotted,
        BorderStyle_Dashed,
        BorderStyle_Solid,
        BorderStyle_Double,
        BorderStyle_DotDash,
        BorderStyle_DotDotDash,
        BorderStyle_Groove,
        BorderStyle_Ridge,
        BorderStyle_Inset,
        BorderStyle_Outset
    };

    QTextFrameFormat();

    bool isValid() const { return isFrameFormat(); }
    void setBorder(qreal border) { setProperty(FrameBorder, border); }
    qreal border() const { return doubleProperty(FrameBorder); }
    void setBorderBrush(const QBrush &brush) { setProperty(FrameBorderBrush, QVariant::fromValue(brush)); }
    QBrush borderBrush() const { return brushProperty(FrameBorderBrush); }
    void setBorderStyle(BorderStyle style) { setProperty(FrameBorderStyle, static_cast<int>(style)); }
    BorderStyle borderStyle() const { return static_cast<BorderStyle>(intProperty(FrameBorderStyle)); }
    void setMargin(qreal margin) { setProperty(FrameMargin, margin); }
    qreal margin() const { return doubleProperty(FrameMargin); }
    void setPadding(qreal padding) { setProperty(FramePadding, padding); }
    qreal padding() const { return doubleProperty(FramePadding); }
    void setWidth(qreal width) { setProperty(FrameWidth, width); }
    void setHeight(qreal height) { setProperty(FrameHeight, height); }
};

class QTextTableFormat : public QTextFrameFormat {
public:
    QTextTableFormat();

    bool isValid() const { return isTableFormat(); }
    int columns() const { return intProperty(TableColumns); }
    void setColumns(int columns) { setProperty(TableColumns, columns); }
    qreal cellSpacing() const { return doubleProperty(TableCellSpacing); }
    void setCellSpacing(qreal spacing) { setProperty(TableCellSpacing, spacing); }
    qreal cellPadding() const { return doubleProperty(TableCellPadding); }
    void setCellPadding(qreal padding) { setProperty(TableCellPadding, padding); }
    void setAlignment(Qt::Alignment alignment) { setProperty(BlockAlignment, static_cast<int>(alignment)); }
    Qt::Alignment alignment() const { return Qt::Alignment::fromInt(intProperty(BlockAlignment)); }
    void setHeaderRowCount(int count) { setProperty(TableHeaderRowCount, count); }
    int headerRowCount() const { return intProperty(TableHeaderRowCount); }
    void setBorderCollapse(bool borderCollapse) { setProperty(TableBorderCollapse, borderCollapse); }
    bool borderCollapse() const { return boolProperty(TableBorderCollapse); }
};
