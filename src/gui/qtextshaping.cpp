// MIT License - see LICENSE
#include "qtextshaping_p.h"
#include "qtextlayout_p.h"

#include <QtCore/qchar.h>

#include <algorithm>
#include <cstddef>

namespace QtPrivate {

namespace {

// One code point of a line: where it is in the text and how the bidirectional algorithm sees it.
struct Char {
    char32_t cp = 0;
    qsizetype pos = 0; // UTF-16 index
    qsizetype size = 1;
    QChar::Direction original = QChar::DirL;
    QChar::Direction type = QChar::DirL; // resolved
    unsigned char level = 0;
};

bool isMark(char32_t cp) {
    const QChar::Category c = QChar::category(cp);
    return c == QChar::Mark_NonSpacing || c == QChar::Mark_SpacingCombining || c == QChar::Mark_Enclosing;
}

// Explicit embeddings, overrides and isolates are not followed: they count as boundary neutrals, as BN does.
bool isBoundaryNeutral(QChar::Direction d) {
    switch (d) {
    case QChar::DirBN:
    case QChar::DirLRE:
    case QChar::DirRLE:
    case QChar::DirLRO:
    case QChar::DirRLO:
    case QChar::DirPDF:
    case QChar::DirLRI:
    case QChar::DirRLI:
    case QChar::DirFSI:
    case QChar::DirPDI:
        return true;
    default:
        return false;
    }
}

// A character that has nothing to draw: marks for the bidirectional algorithm and other format characters.
bool isInvisible(const Char &c) {
    return isBoundaryNeutral(c.original) || c.cp == 0x200e || c.cp == 0x200f || c.cp == 0x061c ||
           QChar::category(c.cp) == QChar::Other_Format;
}

bool isNeutral(QChar::Direction d) {
    return d == QChar::DirB || d == QChar::DirS || d == QChar::DirWS || d == QChar::DirON;
}

// The strong direction that a resolved type counts as next to neutrals: numbers count as right to left.
QChar::Direction strongOf(QChar::Direction d) { return d == QChar::DirL ? QChar::DirL : QChar::DirR; }

std::vector<Char> charsOf(const QString &text) {
    std::vector<Char> chars;
    chars.reserve(static_cast<std::size_t>(text.size()));
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n; ++i) {
        Char c;
        c.pos = i;
        c.cp = text.at(i).unicode();
        if (c.cp >= 0xd800 && c.cp < 0xdc00 && i + 1 < n) {
            const char32_t low = text.at(i + 1).unicode();
            if (low >= 0xdc00 && low < 0xe000) {
                c.cp = 0x10000 + ((c.cp - 0xd800) << 10) + (low - 0xdc00);
                c.size = 2;
                ++i;
            }
        }
        c.original = QChar::direction(c.cp);
        chars.push_back(c);
    }
    return chars;
}

// The paragraph level and the level of each character, by rules P2 to L1 of the Unicode bidirectional algorithm
// (UAX #9) without the explicit embeddings.
unsigned char resolveLevels(std::vector<Char> &chars) {
    const std::size_t n = chars.size();
    unsigned char paragraph = 0;
    for (const Char &c : chars) {
        if (c.original == QChar::DirL)
            break;
        if (c.original == QChar::DirR || c.original == QChar::DirAL) {
            paragraph = 1;
            break;
        }
    }
    const QChar::Direction sor = paragraph ? QChar::DirR : QChar::DirL;
    for (Char &c : chars)
        c.type = isBoundaryNeutral(c.original) ? QChar::DirNSM : c.original;

    // W1: a mark, or a boundary neutral, takes the type of the character before it.
    for (std::size_t i = 0; i < n; ++i)
        if (chars[i].type == QChar::DirNSM)
            chars[i].type = i == 0 ? sor : chars[i - 1].type;
    // W2: a European number after Arabic letters is an Arabic number. W3: Arabic letters are right to left.
    QChar::Direction lastStrong = sor;
    for (Char &c : chars) {
        if (c.type == QChar::DirL || c.type == QChar::DirR || c.type == QChar::DirAL)
            lastStrong = c.type;
        else if (c.type == QChar::DirEN && lastStrong == QChar::DirAL)
            c.type = QChar::DirAN;
    }
    for (Char &c : chars)
        if (c.type == QChar::DirAL)
            c.type = QChar::DirR;
    // W4: one separator between two numbers of a kind joins them.
    for (std::size_t i = 1; i + 1 < n; ++i) {
        const QChar::Direction before = chars[i - 1].type;
        const QChar::Direction after = chars[i + 1].type;
        if (chars[i].type == QChar::DirES && before == QChar::DirEN && after == QChar::DirEN)
            chars[i].type = QChar::DirEN;
        else if (chars[i].type == QChar::DirCS && before == after && (before == QChar::DirEN || before == QChar::DirAN))
            chars[i].type = before;
    }
    // W5: terminators next to a European number are part of it.
    for (std::size_t i = 0; i < n;) {
        if (chars[i].type != QChar::DirET) {
            ++i;
            continue;
        }
        std::size_t end = i;
        while (end < n && chars[end].type == QChar::DirET)
            ++end;
        if ((i > 0 && chars[i - 1].type == QChar::DirEN) || (end < n && chars[end].type == QChar::DirEN))
            for (std::size_t k = i; k < end; ++k)
                chars[k].type = QChar::DirEN;
        i = end;
    }
    // W6: the separators and terminators left are other neutrals. W7: a European number in left-to-right text is
    // left to right.
    lastStrong = sor;
    for (Char &c : chars) {
        if (c.type == QChar::DirES || c.type == QChar::DirET || c.type == QChar::DirCS)
            c.type = QChar::DirON;
        if (c.type == QChar::DirL || c.type == QChar::DirR)
            lastStrong = c.type;
        else if (c.type == QChar::DirEN && lastStrong == QChar::DirL)
            c.type = QChar::DirL;
    }
    // N1 and N2: neutrals between two of one direction take it, the others the direction of the paragraph.
    for (std::size_t i = 0; i < n;) {
        if (!isNeutral(chars[i].type)) {
            ++i;
            continue;
        }
        std::size_t end = i;
        while (end < n && isNeutral(chars[end].type))
            ++end;
        const QChar::Direction before = i == 0 ? sor : strongOf(chars[i - 1].type);
        const QChar::Direction after = end == n ? sor : strongOf(chars[end].type);
        for (std::size_t k = i; k < end; ++k)
            chars[k].type = before == after ? before : sor;
        i = end;
    }
    // I1 and I2.
    for (Char &c : chars) {
        c.level = paragraph;
        if (paragraph == 0) {
            if (c.type == QChar::DirR)
                c.level = 1;
            else if (c.type == QChar::DirAN || c.type == QChar::DirEN)
                c.level = 2;
        } else if (c.type == QChar::DirL || c.type == QChar::DirEN || c.type == QChar::DirAN) {
            c.level = 2;
        }
    }
    // L1: tabs, and the white space before a tab and at the end of the line, are at the paragraph level.
    bool trailing = true;
    for (std::size_t i = n; i-- > 0;) {
        const QChar::Direction d = chars[i].original;
        if (d == QChar::DirS || d == QChar::DirB) {
            chars[i].level = paragraph;
            trailing = true;
        } else if (d == QChar::DirWS || isBoundaryNeutral(d)) {
            if (trailing)
                chars[i].level = paragraph;
        } else {
            trailing = false;
        }
    }
    return paragraph;
}

// L2: the order in which `count` items with `levelOf(i)` are shown, left to right.
template <typename LevelOf> std::vector<std::size_t> visualOrder(std::size_t count, LevelOf levelOf) {
    std::vector<std::size_t> order(count);
    unsigned char highest = 0;
    unsigned char lowestOdd = 255;
    for (std::size_t i = 0; i < count; ++i) {
        order[i] = i;
        const unsigned char level = levelOf(i);
        highest = std::max(highest, level);
        if (level % 2)
            lowestOdd = std::min(lowestOdd, level);
    }
    for (unsigned level = highest; level >= lowestOdd && level > 0; --level) {
        for (std::size_t i = 0; i < count;) {
            if (levelOf(order[i]) < level) {
                ++i;
                continue;
            }
            std::size_t end = i;
            while (end < count && levelOf(order[end]) >= level)
                ++end;
            std::reverse(order.begin() + static_cast<std::ptrdiff_t>(i),
                         order.begin() + static_cast<std::ptrdiff_t>(end));
            i = end;
        }
    }
    return order;
}

// Arabic letters U+0621 to U+064A (less U+063B to U+0640) have their presentation forms one after the other from
// U+FE80: isolated, then final, then initial and medial for letters that join on both sides.
int arabicFormCount(char32_t cp) {
    static const unsigned char counts[] = {
        1, 2, 2, 2, 2, 4, 2, 4, 2, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, // U+0621 to U+063A
        0, 0, 0, 0, 0, 0,                                                                // U+063B to U+0640
        4, 4, 4, 4, 4, 4, 4, 2, 2, 4,                                                    // U+0641 to U+064A
    };
    return cp >= 0x0621 && cp <= 0x064a ? counts[cp - 0x0621] : 0;
}

char32_t arabicForm(char32_t cp, int form) {
    char32_t first = 0xfe80;
    for (char32_t c = 0x0621; c < cp; ++c)
        first += static_cast<char32_t>(arabicFormCount(c));
    return first + static_cast<char32_t>(std::min(form, arabicFormCount(cp) - 1));
}

bool joinsOnRight(QChar::JoiningType t) {
    return t == QChar::Joining_Dual || t == QChar::Joining_Right || t == QChar::Joining_Causing;
}

bool joinsOnLeft(QChar::JoiningType t) {
    return t == QChar::Joining_Dual || t == QChar::Joining_Left || t == QChar::Joining_Causing;
}

// Where there is no shaper: the code point to draw for each character, with Arabic letters in their presentation
// forms and lam with alef as one ligature (the alef then draws nothing, as 0), where `engine` has those glyphs.
std::vector<char32_t> presentationForms(QFontEngine &engine, const std::vector<Char> &chars) {
    std::vector<char32_t> shown(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i)
        shown[i] = chars[i].cp;
    const auto neighbour = [&](std::size_t i, int step) -> std::ptrdiff_t {
        for (auto k = static_cast<std::ptrdiff_t>(i) + step; k >= 0 && k < static_cast<std::ptrdiff_t>(chars.size());
             k += step)
            if (QChar::joiningType(chars[static_cast<std::size_t>(k)].cp) != QChar::Joining_Transparent)
                return k;
        return -1;
    };
    const auto has = [&](char32_t cp) { return engine.engineFor(cp)->hasGlyph(cp); };
    for (std::size_t i = 0; i < chars.size(); ++i) {
        const char32_t cp = chars[i].cp;
        if (arabicFormCount(cp) == 0 || shown[i] == 0)
            continue;
        const QChar::JoiningType self = QChar::joiningType(cp);
        const std::ptrdiff_t before = neighbour(i, -1);
        const std::ptrdiff_t after = neighbour(i, 1);
        const bool joinBefore = before >= 0 && joinsOnRight(self) &&
                                joinsOnLeft(QChar::joiningType(chars[static_cast<std::size_t>(before)].cp));
        const bool joinAfter = after >= 0 && joinsOnLeft(self) &&
                               joinsOnRight(QChar::joiningType(chars[static_cast<std::size_t>(after)].cp));
        if (cp == 0x0644 && after == static_cast<std::ptrdiff_t>(i) + 1) {
            const char32_t alef = chars[i + 1].cp;
            const int which = alef == 0x0622 ? 0 : alef == 0x0623 ? 1 : alef == 0x0625 ? 2 : alef == 0x0627 ? 3 : -1;
            if (which >= 0) {
                const char32_t ligature = 0xfef5 + static_cast<char32_t>(which * 2 + (joinBefore ? 1 : 0));
                if (has(ligature)) {
                    shown[i] = ligature;
                    shown[i + 1] = 0;
                    continue;
                }
            }
        }
        const int form = joinBefore && joinAfter ? 3 : joinAfter ? 2 : joinBefore ? 1 : 0;
        const char32_t presentation = arabicForm(cp, form);
        if (has(presentation))
            shown[i] = presentation;
    }
    return shown;
}

// A run of characters [begin, end) of one level, drawn with one engine; a tab is a run of its own.
struct Run {
    std::size_t begin = 0;
    std::size_t end = 0;
    unsigned char level = 0;
    QFontEngine *engine = nullptr;
    bool tab = false;
};

std::vector<Run> runsOf(QFontEngine &engine, const std::vector<Char> &chars) {
    std::vector<Run> runs;
    QFontEngine *previous = nullptr;
    for (std::size_t i = 0; i < chars.size(); ++i) {
        const Char &c = chars[i];
        const bool tab = c.cp == '\t';
        QFontEngine *e = &engine;
        if (!tab) {
            const QChar::Script script = QChar::script(c.cp);
            const bool follows =
                isInvisible(c) || isMark(c.cp) || script == QChar::Script_Common || script == QChar::Script_Inherited;
            // Marks, spaces and punctuation stay with the font of the characters before them, which shapes them
            // together, when it has them.
            if (previous && follows && (isInvisible(c) || previous->hasGlyph(c.cp)))
                e = previous;
            else
                e = engine.engineFor(c.cp);
        }
        if (runs.empty() || tab || runs.back().tab || runs.back().level != c.level || runs.back().engine != e)
            runs.push_back({i, i + 1, c.level, e, tab});
        else
            runs.back().end = i + 1;
        previous = tab ? nullptr : e;
    }
    return runs;
}

} // namespace

bool needsShaping(const QString &text) {
    bool needs = false;
    forEachCodePoint(text, [&](char32_t cp) {
        if (needs || cp < 0x0300)
            return;
        if ((cp >= 0x0590 && cp <= 0x08ff) ||   // Hebrew, Arabic, Syriac, Thaana, NKo and others right to left
            (cp >= 0x0900 && cp <= 0x0fff) ||   // the Indic scripts, Sinhala, Thai, Lao and Tibetan
            (cp >= 0x1000 && cp <= 0x109f) ||   // Myanmar
            (cp >= 0x1100 && cp <= 0x11ff) ||   // conjoining Hangul jamo
            (cp >= 0x1700 && cp <= 0x18af) ||   // the Philippine scripts, Khmer and Mongolian
            (cp >= 0x1900 && cp <= 0x1cff) ||   // Limbu to the Vedic extensions
            (cp >= 0x200c && cp <= 0x200f) ||   // joiners and direction marks
            (cp >= 0x202a && cp <= 0x202e) ||   // embeddings and overrides
            (cp >= 0x2066 && cp <= 0x2069) ||   // isolates
            (cp >= 0xa800 && cp <= 0xabff) ||   // Syloti Nagri to Meetei Mayek
            (cp >= 0xfb1d && cp <= 0xfdff) ||   // Hebrew and Arabic presentation forms
            (cp >= 0xfe70 && cp <= 0xfeff) ||   // Arabic presentation forms B
            (cp >= 0x10800 && cp <= 0x10fff) || // right-to-left scripts of the supplementary plane
            (cp >= 0x11000 && cp <= 0x11fff) || // Brahmi and the scripts that came from it
            (cp >= 0x1e800 && cp <= 0x1efff)) { // Adlam and other right-to-left scripts
            needs = true;
            return;
        }
        const QChar::Direction d = QChar::direction(cp);
        if (d == QChar::DirR || d == QChar::DirAL || d == QChar::DirAN || isBoundaryNeutral(d) || isMark(cp))
            needs = true;
    });
    return needs;
}

QString presentationForms(QFontEngine &engine, const QString &text) {
    const std::vector<Char> chars = charsOf(text);
    QString out;
    const std::vector<char32_t> shown = presentationForms(engine, chars);
    for (const char32_t cp : shown) {
        if (cp == 0)
            continue;
        if (cp >= 0x10000) {
            out.append(QChar(static_cast<char16_t>(0xd800 + ((cp - 0x10000) >> 10))));
            out.append(QChar(static_cast<char16_t>(0xdc00 + ((cp - 0x10000) & 0x3ff))));
        } else {
            out.append(QChar(static_cast<char16_t>(cp)));
        }
    }
    return out;
}

std::vector<unsigned char> bidiLevels(const QString &text) {
    std::vector<Char> chars = charsOf(text);
    resolveLevels(chars);
    std::vector<unsigned char> levels(static_cast<std::size_t>(text.size()), 0);
    for (const Char &c : chars)
        for (qsizetype k = 0; k < c.size; ++k)
            levels[static_cast<std::size_t>(c.pos + k)] = c.level;
    return levels;
}

ShapedLine shapeLine(QFontEngine &engine, const QString &text) {
    ShapedLine line;
    std::vector<Char> chars = charsOf(text);
    // Control characters other than tabs take no room, as in the rest of Nt's text.
    chars.erase(std::remove_if(chars.begin(), chars.end(), [](const Char &c) { return c.cp < 0x20 && c.cp != '\t'; }),
                chars.end());
    if (chars.empty())
        return line;
    resolveLevels(chars);
    const std::vector<Run> runs = runsOf(engine, chars);
    const std::vector<std::size_t> order = visualOrder(runs.size(), [&](std::size_t i) { return runs[i].level; });
    std::vector<char32_t> shown; // made on the first run that is not shaped
    long long pen = 0;
    for (const std::size_t r : order) {
        const Run &run = runs[r];
        if (run.tab) {
            pen += advance64(engine, '\t');
            continue;
        }
        const bool rightToLeft = run.level % 2;
        std::vector<QFontEngine::ShapedGlyph> glyphs;
        const qsizetype start = chars[run.begin].pos;
        const qsizetype end = chars[run.end - 1].pos + chars[run.end - 1].size;
        if (run.engine->shape(text, start, end - start, rightToLeft, glyphs)) {
            for (const QFontEngine::ShapedGlyph &g : glyphs) {
                const char32_t source = g.cluster < text.size() ? text.at(g.cluster).unicode() : 0;
                line.glyphs.push_back({run.engine, source, static_cast<int>(g.index), pen + g.xOffset64, g.yOffset64});
                pen += g.xAdvance64 != 0 ? engine.spacedAdvance64(source, g.xAdvance64) : 0;
            }
            continue;
        }
        if (shown.empty())
            shown = presentationForms(engine, chars);
        // Clusters of a character and the marks after it, in visual order; within a cluster the marks are drawn
        // after their base, which they are placed over.
        std::vector<std::pair<std::size_t, std::size_t>> clusters;
        for (std::size_t i = run.begin; i < run.end; ++i) {
            if (clusters.empty() || !(isMark(chars[i].cp) || isInvisible(chars[i])))
                clusters.emplace_back(i, i + 1);
            else
                clusters.back().second = i + 1;
        }
        if (rightToLeft)
            std::reverse(clusters.begin(), clusters.end());
        char32_t previous = 0;
        for (const auto &[from, to] : clusters) {
            for (std::size_t i = from; i < to; ++i) {
                char32_t cp = shown[i];
                if (cp == 0 || isInvisible(chars[i]))
                    continue;
                if (rightToLeft)
                    cp = QChar::mirroredChar(cp);
                else
                    pen += kerning64(engine, previous, cp);
                previous = cp;
                line.glyphs.push_back({&engine, cp, -1, pen, 0});
                pen += advance64(engine, cp);
            }
        }
    }
    line.width64 = pen;
    return line;
}

} // namespace QtPrivate
