// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qglobal.h>
#include <QtCore/qnamespace.h>

class QTextOption {
public:
    /*!
        \enum QTextOption::WrapMode

        How the lines of a text are broken.

        \value NoWrap Not at all: a line ends only where the text has a line break.
        \value WordWrap Between words. A word that is longer than a line sticks out.
        \value ManualWrap The same as \c NoWrap.
        \value WrapAnywhere Wherever the line is full, also inside a word.
        \value WrapAtWordBoundaryOrAnywhere Between words, and inside a word only if the word is longer than a line. This is the default.
    */
    enum WrapMode { NoWrap, WordWrap, ManualWrap, WrapAnywhere, WrapAtWordBoundaryOrAnywhere };

    /*!
        \enum QTextOption::Flag

        What else a text shows, and how its white space counts.

        \value IncludeTrailingSpaces The spaces at the end of a line count in its width.
        \value ShowTabsAndSpaces Spaces show as a middle dot and tabs as an arrow. QPlainTextEdit and QTextEdit draw
            them from the flags of their document's default text option.
        \value ShowLineAndParagraphSeparators The end of each paragraph shows as a pilcrow, a line break inside one
            as a return arrow.
        \value ShowDocumentTerminator The end of the document shows as a degree sign.
        \value AddSpaceForLineAndParagraphSeparators Room is left for the separators that would show.
        \value SuppressColors The colors of the text's formats are not drawn.
        \omitvalue ShowDefaultIgnorables

        \since 6.0
    */
    enum Flag : unsigned {
        ShowTabsAndSpaces = 0x1,
        ShowLineAndParagraphSeparators = 0x2,
        AddSpaceForLineAndParagraphSeparators = 0x4,
        SuppressColors = 0x8,
        ShowDocumentTerminator = 0x10,
        ShowDefaultIgnorables = 0x20,
        IncludeTrailingSpaces = 0x80000000,
    };
    Q_DECLARE_FLAGS(Flags, Flag)

    /*!
        Constructs a text option that aligns text to the left and wraps it
        with \c WrapAtWordBoundaryOrAnywhere.
    */
    QTextOption() = default;
    /*!
        Constructs a text option with the alignment \a alignment.
    */
    QTextOption(Qt::Alignment alignment) : m_alignment(alignment) {}

    /*!
        Sets the alignment of the lines to \a alignment.

        \sa alignment()
    */
    void setAlignment(Qt::Alignment alignment) { m_alignment = alignment; }
    /*!
        Returns the alignment of the lines.

        \sa setAlignment()
    */
    Qt::Alignment alignment() const { return m_alignment; }
    /*!
        Sets how lines are broken to \a wrap.

        \sa wrapMode()
    */
    void setWrapMode(WrapMode wrap) { m_wrap = wrap; }
    /*!
        Returns how lines are broken.

        \sa setWrapMode()
    */
    WrapMode wrapMode() const { return m_wrap; }
    /*!
        Sets the distance between tab stops to \a tabStopDistance pixels.
        A distance that is not positive stands for eight spaces of the
        font, which is the default.

        \sa tabStopDistance()
    */
    void setTabStopDistance(qreal tabStopDistance) { m_tab = tabStopDistance; }
    /*!
        Returns the distance between tab stops, or -1 for eight spaces of
        the font.

        \sa setTabStopDistance()
    */
    qreal tabStopDistance() const { return m_tab; }
    /*!
        Sets the flags of the text option to \a flags.

        \since 6.0
        \sa flags()
    */
    void setFlags(Flags flags) { m_flags = flags; }
    /*!
        Returns the flags of the text option; none by default.

        \since 6.0
        \sa setFlags()
    */
    Flags flags() const { return m_flags; }

private:
    Qt::Alignment m_alignment = Qt::AlignLeft;
    WrapMode m_wrap = WrapAtWordBoundaryOrAnywhere;
    qreal m_tab = -1;
    Flags m_flags;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QTextOption::Flags)
