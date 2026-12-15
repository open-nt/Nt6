// MIT License - see LICENSE

#include "printout.h"

#include "datamodel.h"
#include "phrasebook.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qfileinfo.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpen.h>
#include <QtPrintSupport/qprinter.h>
#include <QtWidgets/qapplication.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace NtLinguistApp {

namespace {

// The measures of Qt Linguist's printouts, in units of 1/96 inch, as it prints them.
constexpr int kHeaderRule = 34;    // the rule under the header
constexpr int kBodyTop = 48;       // the first row of a page
constexpr int kRowGap = 4;         // under a row, to the rule
constexpr int kRuleGap = 2;        // under a dotted rule, to the next row
constexpr int kContextGap = 16;    // from the end of a context to the rule above the next one
constexpr int kContextRuleGap = 4; // from that rule to the context's name
constexpr int kContextBelow = 11;  // from the context's name to the rule under it
constexpr int kBottom = 53;        // a row ends this far above the bottom of the page, at most
constexpr int kStatusRightGap = 2; // the state column ends this far from the right edge
constexpr int kExtraGap = 4;       // above the disambiguation

} // namespace

PrintLayout::PrintLayout(int width, int height, Advance advance, int lineHeight, int smallLineHeight)
    : m_width(width), m_height(height), m_advance(std::move(advance)), m_lineHeight(lineHeight),
      m_smallLineHeight(smallLineHeight) {}

void PrintLayout::setHeader(const QString &title, const QString &date) {
    m_title = title;
    m_date = date;
}

int PrintLayout::limit() const { return m_height - kBottom; }

void PrintLayout::newPage() {
    Page page;
    page.texts.append({QRect(0, 0, m_width, m_lineHeight), m_title, Font::Normal, false});
    page.texts.append({QRect(0, 0, m_width, m_lineHeight), QString::number(m_pages.size() + 1), Font::Normal, true});
    page.texts.append({QRect(0, m_lineHeight, m_width, m_smallLineHeight), m_date, Font::Small, false});
    page.rules.append({kHeaderRule, true});
    m_pages.append(page);
    m_cursor = kBodyTop;
    m_atTop = true;
}

QStringList PrintLayout::wrap(Font font, const QString &text, int width) const {
    QStringList lines;
    const QStringList paragraphs = text.split(QLatin1Char('\n'));
    for (const QString &paragraph : paragraphs) {
        QString line;
        const QStringList words = paragraph.split(QLatin1Char(' '));
        for (qsizetype w = 0; w < words.size(); ++w) {
            const QString &word = words.at(w);
            const QString candidate = w == 0 ? word : line + QLatin1Char(' ') + word;
            if (w == 0 || m_advance(font, candidate) <= width) {
                line = candidate;
            } else {
                lines.append(line);
                line = word;
            }
            // A word wider than the column is broken where it reaches the edge.
            while (line.size() > 1 && m_advance(font, line) > width) {
                qsizetype fit = 1;
                while (fit < line.size() && m_advance(font, line.left(fit + 1)) <= width)
                    ++fit;
                lines.append(line.left(fit));
                line = line.mid(fit);
            }
        }
        lines.append(line);
    }
    return lines;
}

int PrintLayout::cellHeight(const Cell &cell, int lineHeight) {
    // The italic lines stand a little apart from the text above them.
    return int(cell.lines.size() + cell.extra.size()) * lineHeight + (cell.extra.isEmpty() ? 0 : kExtraGap);
}

void PrintLayout::placeRow(const QList<Cell> &cells, int top) {
    Page &page = m_pages.last();
    for (const Cell &cell : cells) {
        int y = top;
        for (const QString &line : cell.lines) {
            page.texts.append({QRect(cell.x, y, cell.width, m_lineHeight), line, cell.font, cell.alignRight});
            y += m_lineHeight;
        }
        if (!cell.extra.isEmpty())
            y += kExtraGap;
        for (const QString &line : cell.extra) {
            page.texts.append(
                {QRect(cell.x + cell.indent, y, cell.width - cell.indent, m_lineHeight), line, Font::Italic, false});
            y += m_lineHeight;
        }
    }
}

void PrintLayout::addContext(const QString &name) {
    m_pendingContext = name;
    m_hasPendingContext = true;
}

void PrintLayout::addMessage(const QString &source, const QString &comment, const QStringList &translations,
                             const QString &state) {
    if (m_pages.isEmpty())
        newPage();
    // The columns: the source text, the translation and the state, at 0, 44 % and the right edge; the texts wrap at
    // 40 % of the width, and the disambiguation is indented by the remaining 4 %.
    const int column = m_width * 40 / 100;
    const int indent = m_width * 4 / 100;
    Cell sourceCell{0, column, wrap(Font::Normal, source, column), Font::Normal, false, indent, {}};
    if (!comment.isEmpty())
        sourceCell.extra = wrap(Font::Italic, comment, column - indent);
    Cell translationCell{m_width * 44 / 100, column, {}, Font::Normal, false, 0, {}};
    for (const QString &t : translations)
        translationCell.lines += wrap(Font::Normal, t, column);
    if (translationCell.lines.isEmpty())
        translationCell.lines.append(QString());
    const int stateRight = m_width - kStatusRightGap;
    Cell stateCell{m_width * 88 / 100, stateRight - m_width * 88 / 100, {state}, Font::Normal, true, 0, {}};
    const QList<Cell> cells{sourceCell, translationCell, stateCell};
    int height = 0;
    for (const Cell &c : cells)
        height = std::max(height, cellHeight(c, m_lineHeight));

    if (m_hasPendingContext) {
        m_hasPendingContext = false;
        // The context's name and its first message go on the same page.
        const int nameBlock = m_lineHeight + kContextBelow + kContextRuleGap;
        int top = m_atTop ? m_cursor : m_cursor + kContextGap + kContextRuleGap;
        if (top + nameBlock + height + kRowGap > limit()) {
            newPage();
            top = m_cursor;
        }
        Page &page = m_pages.last();
        if (!m_atTop)
            page.rules.append({top - kContextRuleGap, true});
        page.texts.append({QRect(0, top, m_width, m_lineHeight),
                           QCoreApplication::translate("PrintLayout", "Context: %1").arg(m_pendingContext), Font::Bold,
                           false});
        page.rules.append({top + m_lineHeight + kContextBelow, true});
        m_cursor = top + nameBlock;
        m_firstInContext = true;
        m_atTop = false;
    }

    int top = m_firstInContext || m_atTop ? m_cursor : m_cursor + kRuleGap;
    if (top + height + kRowGap > limit()) {
        newPage();
        top = m_cursor;
    } else if (!m_firstInContext && !m_atTop) {
        m_pages.last().rules.append({m_cursor, false});
    }
    placeRow(cells, top);
    m_cursor = top + height + kRowGap;
    m_firstInContext = false;
    m_atTop = false;
}

void PrintLayout::addPhrase(const QString &source, const QString &target, const QString &definition) {
    if (m_pages.isEmpty())
        newPage();
    // Three columns, a third of the width apart, the texts wrapping at 31 % of it.
    const int column = m_width * 31 / 100;
    const int second = m_width * 240 / 731;
    const int third = m_width * 480 / 731;
    const QList<Cell> cells{{0, column, wrap(Font::Normal, source, column), Font::Normal, false, 0, {}},
                            {second, column, wrap(Font::Normal, target, column), Font::Normal, false, 0, {}},
                            {third, column, wrap(Font::Italic, definition, column), Font::Italic, false, 0, {}}};
    int height = 0;
    for (const Cell &c : cells)
        height = std::max(height, cellHeight(c, m_lineHeight));
    int top = m_cursor;
    if (!m_atTop && top + height + kRowGap > limit()) {
        newPage();
        top = m_cursor;
    }
    placeRow(cells, top);
    m_cursor = top + height + kRowGap;
    m_atTop = false;
}

void layoutMessages(PrintLayout *layout, const MultiDataModel &data, int model) {
    for (int c = 0; c < int(data.contexts().size()); ++c) {
        bool started = false;
        const MultiDataModel::MultiContext &context = data.contexts().at(c);
        for (int i = 0; i < int(context.messages.size()); ++i) {
            const Message *m = data.message(c, i, model);
            if (!m)
                continue;
            if (!started) {
                layout->addContext(context.name);
                started = true;
            }
            QStringList translations;
            for (const QString &t : m->translations)
                translations.append(t.section(NtLinguist::kVariantSeparator, 0, 0));
            QString state;
            switch (m->type) {
            case Message::Type::Finished:
                state = QCoreApplication::translate("PrintLayout", "finished");
                break;
            case Message::Type::Unfinished:
                state = QCoreApplication::translate("PrintLayout", "unfinished");
                break;
            case Message::Type::Obsolete:
            case Message::Type::Vanished:
                state = QCoreApplication::translate("PrintLayout", "obsolete");
                break;
            }
            layout->addMessage(m->sourceText, m->comment, translations, state);
        }
    }
}

void layoutPhraseBook(PrintLayout *layout, const PhraseBook &book) {
    for (const Phrase &p : book.phrases())
        layout->addPhrase(p.source, p.target, p.definition);
}

bool paintPages(QPrinter *printer, const QString &title, const std::function<void(PrintLayout *)> &fill) {
    QPainter painter;
    if (!painter.begin(printer))
        return false;
    // The units are 1/96 inch; the fonts are the interface's, at 10 and 8 points.
    const qreal scale = qreal(printer->logicalDpiY()) / 96.0;
    QFont fonts[4];
    for (QFont &f : fonts)
        f = QApplication::font();
    fonts[0].setPixelSize(qRound(13 * scale));
    fonts[1] = fonts[0];
    fonts[1].setBold(true);
    fonts[2] = fonts[0];
    fonts[2].setItalic(true);
    fonts[3].setPixelSize(qRound(11 * scale));
    auto advance = [&fonts, scale](PrintLayout::Font font, const QString &text) {
        return int(std::ceil(QFontMetrics(fonts[int(font)]).horizontalAdvance(text) / scale));
    };
    const QRect area = printer->pageRect(QPrinter::DevicePixel).toRect();
    const int margin = 18;
    const int width = int(area.width() / scale) - 2 * margin;
    PrintLayout layout(width, int(area.height() / scale), advance);
    layout.setHeader(title, QDateTime::currentDateTime().toString());
    fill(&layout);

    const QList<PrintLayout::Page> &pages = layout.pages();
    for (qsizetype p = 0; p < pages.size(); ++p) {
        if (p > 0 && !printer->newPage())
            return false;
        const PrintLayout::Page &page = pages.at(p);
        for (const PrintLayout::Rule &rule : page.rules) {
            const qreal y = rule.y * scale;
            const qreal x = margin * scale;
            const qreal right = (margin + width) * scale;
            if (rule.thick)
                painter.setPen(QPen(Qt::black, scale));
            else
                painter.setPen(QPen(Qt::lightGray, 0, Qt::DotLine));
            painter.drawLine(QPointF(x, y), QPointF(right, y));
        }
        for (const PrintLayout::Text &text : page.texts) {
            if (text.text.isEmpty())
                continue;
            const QFont &font = fonts[int(text.font)];
            painter.setFont(font);
            painter.setPen(Qt::black);
            const QFontMetrics metrics(font);
            const qreal left = (margin + text.rect.left()) * scale;
            const qreal x = text.alignRight
                                ? (margin + text.rect.right() + 1) * scale - metrics.horizontalAdvance(text.text)
                                : left;
            painter.drawText(QPointF(x, text.rect.top() * scale + metrics.ascent()), text.text);
        }
    }
    return painter.end();
}

} // namespace NtLinguistApp
