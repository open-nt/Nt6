// MIT License - see LICENSE
//
// The printouts of ntlinguist, laid out as Qt Linguist prints them: File > Print gives the messages of one translation
// file, context by context, with the source text (and its disambiguation in italics), the translation and the state;
// Phrases > Print Phrase Book gives the phrases of a book in three columns. Each page has a header with the file's name,
// the page number and the date.
//
// The layout is made in units of 1/96 inch and is kept apart from the painting, so that it can be checked against
// what Qt Linguist prints.
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>

#include <functional>

class QPrinter;

namespace NtLinguistApp {

class MultiDataModel;
class PhraseBook;

class PrintLayout {
public:
    enum class Font { Normal, Bold, Italic, Small };
    struct Text {
        QRect rect; // in units; the text is drawn at its top, aligned left or right
        QString text;
        Font font = Font::Normal;
        bool alignRight = false;
    };
    struct Rule {
        int y = 0;
        bool thick = false; // a solid black line; otherwise a dotted light grey one
    };
    struct Page {
        QList<Text> texts;
        QList<Rule> rules;
    };
    // The width of `text` in `font`, in units.
    using Advance = std::function<int(Font font, const QString &text)>;

    // Lays out pages of `width` x `height` units (inside the printer's margins), with the fonts measured by `advance`
    // and lines of `lineHeight` and `smallLineHeight` units.
    PrintLayout(int width, int height, Advance advance, int lineHeight = 15, int smallLineHeight = 13);

    void setHeader(const QString &title, const QString &date);

    // The messages: a context starts a new section; each message is a row.
    void addContext(const QString &name);
    void addMessage(const QString &source, const QString &comment, const QStringList &translations,
                    const QString &state);
    // A phrase is a row of three columns.
    void addPhrase(const QString &source, const QString &target, const QString &definition);

    const QList<Page> &pages() const { return m_pages; }

    // The lines `text` takes in `font` within `width` units: broken at its line breaks, then between words.
    QStringList wrap(Font font, const QString &text, int width) const;

private:
    struct Cell {
        int x = 0;
        int width = 0;
        QStringList lines;
        Font font = Font::Normal;
        bool alignRight = false;
        int indent = 0;    // of the lines of `extra`
        QStringList extra; // more lines in italics, under `lines`
    };
    static int cellHeight(const Cell &cell, int lineHeight);
    void newPage();
    void placeRow(const QList<Cell> &cells, int top);
    int limit() const;

    int m_width;
    int m_height;
    Advance m_advance;
    int m_lineHeight;
    int m_smallLineHeight;
    QString m_title;
    QString m_date;
    QList<Page> m_pages;
    int m_cursor = 0;
    bool m_atTop = true;
    bool m_firstInContext = false;
    QString m_pendingContext;
    bool m_hasPendingContext = false;
};

// Lays out the messages of the file `model` of `data`.
void layoutMessages(PrintLayout *layout, const MultiDataModel &data, int model);
// Lays out the phrases of `book`.
void layoutPhraseBook(PrintLayout *layout, const PhraseBook &book);

// Lays out a printout with the header `title`, filled by `fill`, and paints it on `printer`, which must be set up;
// returns false if it cannot be painted on.
bool paintPages(QPrinter *printer, const QString &title, const std::function<void(PrintLayout *)> &fill);

} // namespace NtLinguistApp
