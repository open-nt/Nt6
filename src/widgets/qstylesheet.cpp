// MIT License - see LICENSE
#include "qstylesheet_p.h"

#include "qwidget_p.h"

#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtWidgets/qabstractbutton.h>
#include <QtWidgets/qabstractscrollarea.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qtoolbutton.h>
#include <QtWidgets/qstatusbar.h>

#include <algorithm>
#include <map>
#include <vector>

namespace QtPrivate {
namespace {

bool g_inUse = false;

// One simple selector: a type or "*", perhaps an object name, and the states asked for.
struct SimpleSelector {
    QString type;
    QString name;
    QStringList states;
};

struct Declaration {
    QString property;
    QString value;
};

struct Rule {
    // From the outermost ancestor to the widget itself; empty for declarations without a selector.
    std::vector<SimpleSelector> selector;
    int specificity = 0;
    std::vector<Declaration> declarations;
};

std::vector<Declaration> parseDeclarations(const QString &body) {
    std::vector<Declaration> result;
    for (const QString &part : body.split(QChar(';'), Qt::SkipEmptyParts)) {
        const qsizetype colon = part.indexOf(QChar(':'));
        if (colon > 0)
            result.push_back({part.left(colon).trimmed().toLower(), part.mid(colon + 1).trimmed()});
    }
    return result;
}

// False for a selector that uses what Nt does not know (sub-controls, attributes, the child combinator): its rule
// must not apply to the whole widget instead.
bool parseSelector(const QString &text, Rule *rule) {
    if (text.contains(QLatin1String("::")) || text.contains(QChar('[')) || text.contains(QChar('>')))
        return false;
    for (const QString &word : text.simplified().split(QChar(' '), Qt::SkipEmptyParts)) {
        SimpleSelector simple;
        QStringList states = word.split(QChar(':'));
        QString head = states.takeFirst();
        const qsizetype hash = head.indexOf(QChar('#'));
        if (hash >= 0) {
            simple.name = head.mid(hash + 1);
            head = head.left(hash);
            rule->specificity += 100;
        }
        if (head.startsWith(QChar('.')))
            head = head.mid(1);
        if (head == QLatin1String("*"))
            head.clear();
        if (!head.isEmpty())
            rule->specificity += 1;
        simple.type = head;
        simple.states = states;
        rule->specificity += 10 * static_cast<int>(states.size());
        rule->selector.push_back(simple);
    }
    return !rule->selector.empty();
}

std::vector<Rule> parseSheet(QString sheet) {
    qsizetype from = sheet.indexOf(QLatin1String("/*"));
    while (from >= 0) {
        const qsizetype to = sheet.indexOf(QLatin1String("*/"), from + 2);
        sheet = sheet.left(from) + (to < 0 ? QString() : sheet.mid(to + 2));
        from = sheet.indexOf(QLatin1String("/*"));
    }
    std::vector<Rule> rules;
    if (!sheet.contains(QChar('{'))) {
        Rule rule;
        rule.declarations = parseDeclarations(sheet);
        rules.push_back(rule);
        return rules;
    }
    qsizetype at = 0;
    while (at < sheet.size()) {
        const qsizetype open = sheet.indexOf(QChar('{'), at);
        if (open < 0)
            break;
        qsizetype close = sheet.indexOf(QChar('}'), open);
        if (close < 0)
            close = sheet.size();
        const std::vector<Declaration> declarations = parseDeclarations(sheet.mid(open + 1, close - open - 1));
        for (const QString &selector : sheet.mid(at, open - at).split(QChar(','), Qt::SkipEmptyParts)) {
            Rule rule;
            if (!parseSelector(selector, &rule))
                continue;
            rule.declarations = declarations;
            rules.push_back(rule);
        }
        at = close + 1;
    }
    return rules;
}

// Programs set the same few sheets over and over, so each is parsed once. Only the GUI thread comes here.
const std::vector<Rule> &parsed(const QString &sheet) {
    static std::map<QString, std::vector<Rule>> cache;
    auto found = cache.find(sheet);
    if (found == cache.end()) {
        // A program that makes up a new sheet for every value must not grow the cache without end.
        if (cache.size() >= 256)
            cache.clear();
        found = cache.emplace(sheet, parseSheet(sheet)).first;
    }
    return found->second;
}

bool isA(const QWidget *widget, const QString &type) {
    for (const QMetaObject *meta = widget->metaObject(); meta; meta = meta->superClass()) {
        if (type == QLatin1String(meta->className()))
            return true;
    }
    return false;
}

bool inState(const QWidget *widget, const QString &state, bool withStates) {
    if (!withStates)
        return false;
    if (state == QLatin1String("hover"))
        return widget->underMouse() && widget->isEnabled();
    if (state == QLatin1String("disabled"))
        return !widget->isEnabled();
    if (state == QLatin1String("enabled"))
        return widget->isEnabled();
    if (state == QLatin1String("focus"))
        return widget->hasFocus();
    const auto *button = qobject_cast<const QAbstractButton *>(widget);
    if (state == QLatin1String("pressed"))
        return button && button->isDown();
    if (state == QLatin1String("checked"))
        return button && button->isChecked();
    return false;
}

bool matches(const QWidget *widget, const SimpleSelector &selector, bool withStates) {
    if (!selector.type.isEmpty() && !isA(widget, selector.type))
        return false;
    if (!selector.name.isEmpty() && widget->objectName() != selector.name)
        return false;
    return std::all_of(selector.states.begin(), selector.states.end(),
                       [&](const QString &state) { return inState(widget, state, withStates); });
}

bool matches(const QWidget *widget, const Rule &rule, bool withStates) {
    if (rule.selector.empty())
        return true;
    if (!matches(widget, rule.selector.back(), withStates))
        return false;
    // The rest of the selector names ancestors, the nearest last.
    const QWidget *ancestor = widget->parentWidget();
    for (std::size_t i = rule.selector.size() - 1; i-- > 0;) {
        while (ancestor && !matches(ancestor, rule.selector[i], withStates))
            ancestor = ancestor->parentWidget();
        if (!ancestor)
            return false;
        ancestor = ancestor->parentWidget();
    }
    return true;
}

// A length in pixels, as "3px" or "3"; nullopt for anything else.
std::optional<int> pixels(QString value) {
    value = value.trimmed().toLower();
    if (value.endsWith(QLatin1String("px")))
        value.chop(2);
    bool ok = false;
    const double number = value.toDouble(&ok);
    if (!ok || !(number >= 0 && number < 10000))
        return std::nullopt;
    return qRound(number);
}

std::optional<QColor> colorOf(const QString &value) {
    const QString text = value.trimmed().toLower();
    if (text == QLatin1String("transparent") || text == QLatin1String("none"))
        return QColor(0, 0, 0, 0);
    if (text.startsWith(QLatin1String("rgb"))) {
        const qsizetype open = text.indexOf(QChar('('));
        const qsizetype close = text.lastIndexOf(QChar(')'));
        if (open < 0 || close < open)
            return std::nullopt;
        const QStringList parts = text.mid(open + 1, close - open - 1).split(QChar(','));
        if (parts.size() != 3 && parts.size() != 4)
            return std::nullopt;
        int channels[4] = {0, 0, 0, 255};
        for (qsizetype i = 0; i < parts.size(); ++i) {
            bool ok = false;
            const double number = parts.at(i).trimmed().toDouble(&ok);
            if (!ok)
                return std::nullopt;
            // An alpha with a fraction is from 0 to 1, as in CSS.
            const double scaled = i == 3 && parts.at(i).contains(QChar('.')) ? number * 255 : number;
            channels[i] = std::clamp(qRound(scaled), 0, 255);
        }
        return QColor(channels[0], channels[1], channels[2], channels[3]);
    }
    if (!QColor::isValidColor(text))
        return std::nullopt;
    return QColor::fromString(text);
}

// The words of a value, with a function such as "rgb(1, 2, 3)" kept as one.
QStringList wordsOf(const QString &value) {
    QStringList words;
    QString word;
    int depth = 0;
    for (const QChar c : value) {
        if (c == QChar('('))
            ++depth;
        else if (c == QChar(')'))
            --depth;
        if (c.isSpace() && depth <= 0) {
            if (!word.isEmpty())
                words << word;
            word.clear();
        } else {
            word += c;
        }
    }
    if (!word.isEmpty())
        words << word;
    return words;
}

void applyBorder(const QString &value, StyleSheetRule *rule) {
    for (const QString &word : wordsOf(value)) {
        if (word.compare(QLatin1String("none"), Qt::CaseInsensitive) == 0)
            rule->borderWidth = 0;
        else if (const auto width = pixels(word))
            rule->borderWidth = width;
        else if (const auto color = colorOf(word))
            rule->borderColor = *color;
        else if (!rule->borderWidth)
            rule->borderWidth = 1; // a style, such as "solid": drawn solid
    }
}

void apply(const Declaration &d, StyleSheetRule *rule) {
    const QString &p = d.property;
    const QString lower = d.value.trimmed().toLower();
    if (p == QLatin1String("color")) {
        if (const auto c = colorOf(d.value))
            rule->color = *c;
    } else if (p == QLatin1String("background") || p == QLatin1String("background-color")) {
        if (const auto c = colorOf(d.value))
            rule->background = *c;
    } else if (p == QLatin1String("selection-background-color")) {
        if (const auto c = colorOf(d.value))
            rule->selectionBackground = *c;
    } else if (p == QLatin1String("selection-color")) {
        if (const auto c = colorOf(d.value))
            rule->selectionColor = *c;
    } else if (p == QLatin1String("border")) {
        applyBorder(d.value, rule);
    } else if (p == QLatin1String("border-color")) {
        if (const auto c = colorOf(d.value))
            rule->borderColor = *c;
    } else if (p == QLatin1String("border-width")) {
        if (const auto n = pixels(d.value))
            rule->borderWidth = n;
    } else if (p == QLatin1String("border-radius")) {
        if (const auto n = pixels(d.value))
            rule->borderRadius = n;
    } else if (p == QLatin1String("padding")) {
        // One to four lengths: top, right, bottom, left, the missing ones copied from the opposite side.
        std::vector<int> n;
        for (const QString &word : wordsOf(d.value)) {
            if (const auto length = pixels(word))
                n.push_back(*length);
        }
        if (n.empty() || n.size() > 4)
            return;
        const int top = n[0];
        const int right = n.size() > 1 ? n[1] : top;
        const int bottom = n.size() > 2 ? n[2] : top;
        const int left = n.size() > 3 ? n[3] : right;
        const int sides[4] = {left, top, right, bottom};
        for (int i = 0; i < 4; ++i)
            rule->padding[i] = sides[i];
    } else if (p.startsWith(QLatin1String("padding-"))) {
        static const char *const names[4] = {"padding-left", "padding-top", "padding-right", "padding-bottom"};
        for (int i = 0; i < 4; ++i) {
            if (p == QLatin1String(names[i])) {
                if (const auto n = pixels(d.value))
                    rule->padding[i] = n;
            }
        }
    } else if (p == QLatin1String("font-weight")) {
        bool ok = false;
        const int number = lower.toInt(&ok);
        if (ok && number >= 1 && number <= 1000)
            rule->fontWeight = number;
        else if (lower == QLatin1String("bold"))
            rule->fontWeight = QFont::Bold;
        else if (lower == QLatin1String("normal"))
            rule->fontWeight = QFont::Normal;
    } else if (p == QLatin1String("font-style")) {
        rule->italic = lower == QLatin1String("italic") || lower == QLatin1String("oblique");
    } else if (p == QLatin1String("font-size")) {
        if (lower.endsWith(QLatin1String("pt"))) {
            bool ok = false;
            const double size = lower.left(lower.size() - 2).toDouble(&ok);
            if (ok && size > 0 && size < 1000) {
                rule->pointSize = size;
                rule->pixelSize.reset();
            }
        } else if (const auto n = pixels(lower); n && *n > 0) {
            rule->pixelSize = n;
            rule->pointSize.reset();
        }
    } else if (p == QLatin1String("font-family")) {
        QString family = d.value.split(QChar(',')).first().trimmed();
        family.remove(QChar('"'));
        family.remove(QChar('\''));
        rule->fontFamily = family;
    }
}

// The widgets that draw a box of their own for a sheet; others, as in Qt, only do so when subclassed to.
bool drawsBox(const QWidget *widget) {
    return widget->metaObject() == &QWidget::staticMetaObject || qobject_cast<const QFrame *>(widget) ||
           qobject_cast<const QPushButton *>(widget) || qobject_cast<const QToolButton *>(widget) ||
           qobject_cast<const QDialog *>(widget) ||
           qobject_cast<const QMainWindow *>(widget) || qobject_cast<const QStatusBar *>(widget) ||
           widget->testAttribute(Qt::WA_StyledBackground);
}

} // namespace

QMargins StyleSheetRule::boxMargins() const {
    const int border = borderWidth.value_or(0);
    return QMargins(border + padding[0].value_or(0), border + padding[1].value_or(0), border + padding[2].value_or(0),
                    border + padding[3].value_or(0));
}

bool styleSheetsInUse() { return g_inUse; }

void noteStyleSheet(const QString &sheet) {
    if (!sheet.isEmpty())
        g_inUse = true;
}

StyleSheetRule styleSheetRule(const QWidget *widget, bool withStates) {
    StyleSheetRule result;
    if (!g_inUse || !widget)
        return result;
    // The application's sheet, then those of the ancestors from the window down, then the widget's own: what comes
    // later wins.
    std::vector<QString> sheets;
    for (const QWidget *w = widget; w; w = w->parentWidget()) {
        if (const QString sheet = w->styleSheet(); !sheet.isEmpty())
            sheets.push_back(sheet);
    }
    if (const auto *app = qobject_cast<const QApplication *>(QCoreApplication::instance())) {
        if (const QString sheet = app->styleSheet(); !sheet.isEmpty())
            sheets.push_back(sheet);
    }
    for (auto sheet = sheets.rbegin(); sheet != sheets.rend(); ++sheet) {
        std::vector<const Rule *> matching;
        for (const Rule &rule : parsed(*sheet)) {
            if (matches(widget, rule, withStates))
                matching.push_back(&rule);
        }
        std::stable_sort(matching.begin(), matching.end(),
                         [](const Rule *a, const Rule *b) { return a->specificity < b->specificity; });
        for (const Rule *rule : matching) {
            for (const Declaration &declaration : rule->declarations)
                apply(declaration, &result);
        }
    }
    return result;
}

void paintStyleSheetBox(QWidget *widget) {
    if (!g_inUse || !drawsBox(widget))
        return;
    const StyleSheetRule rule = styleSheetRule(widget, true);
    if (!rule.hasBox())
        return;
    const QColor fill = rule.background.value_or(QColor(0, 0, 0, 0));
    const int border = rule.borderWidth.value_or(0);
    const qreal radius = rule.borderRadius.value_or(0);
    QPainter painter(widget);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box(widget->rect());
    if (fill.alpha() > 0) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(box, radius, radius);
    }
    if (border > 0) {
        const QColor line =
            rule.borderColor.value_or(rule.color.value_or(widget->palette().color(QPalette::WindowText)));
        const qreal half = border / 2.0;
        painter.setPen(QPen(line, border));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box.adjusted(half, half, -half, -half), std::max(0.0, radius - half),
                                std::max(0.0, radius - half));
    }
}

void WidgetAccess::polishStyleSheet(QWidget *widget) {
    QWidget::Data &d = data(widget);
    // Put back what the last polish replaced, so that a sheet that no longer says something leaves no trace.
    if (const std::unique_ptr<StyleSheetSaved> saved = std::move(d.styleSheetSaved)) {
        if (saved->paletteChanged) {
            widget->setPalette(saved->palette);
            d.paletteSet = saved->paletteSet;
        }
        if (saved->fontChanged) {
            widget->setFont(saved->font);
            d.fontSet = saved->fontSet;
        }
        if (saved->marginsChanged)
            widget->setContentsMargins(saved->margins);
        if ((saved->paletteChanged && !saved->paletteSet) || (saved->fontChanged && !saved->fontSet))
            widget->update();
    }
    const StyleSheetRule rule = styleSheetRule(widget, false);
    // The buttons place their label themselves.
    const bool boxed = !qobject_cast<QPushButton *>(widget) && !qobject_cast<QToolButton *>(widget) &&
                       drawsBox(widget) && !rule.boxMargins().isNull();
    // As in Qt, the background of a line edit, and of a scroll area (an item view, a text edit), whose viewport
    // shows it, is the Base of the palette, which these paint.
    const bool base = rule.background && (qobject_cast<QAbstractScrollArea *>(widget) != nullptr ||
                                          qobject_cast<QLineEdit *>(widget) != nullptr);
    const bool recolour = rule.color || rule.selectionBackground || rule.selectionColor || base;
    if (!recolour && !rule.hasFont() && !boxed)
        return;
    auto saved = std::make_unique<StyleSheetSaved>();
    if (recolour) {
        saved->paletteChanged = true;
        saved->paletteSet = d.paletteSet;
        saved->palette = d.paletteSet ? d.palette : widget->palette();
        QPalette palette = widget->palette();
        if (rule.color) {
            for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
                palette.setColor(role, *rule.color);
        }
        if (base)
            palette.setColor(QPalette::Base, *rule.background);
        if (rule.selectionBackground)
            palette.setColor(QPalette::Highlight, *rule.selectionBackground);
        if (rule.selectionColor)
            palette.setColor(QPalette::HighlightedText, *rule.selectionColor);
        widget->setPalette(palette);
    }
    if (rule.hasFont()) {
        saved->fontChanged = true;
        saved->fontSet = d.fontSet;
        saved->font = d.fontSet ? d.font : widget->font();
        QFont font = widget->font();
        if (!rule.fontFamily.isEmpty())
            font.setFamily(rule.fontFamily);
        if (rule.pointSize)
            font.setPointSizeF(*rule.pointSize);
        if (rule.pixelSize)
            font.setPixelSize(*rule.pixelSize);
        if (rule.fontWeight)
            font.setWeight(static_cast<QFont::Weight>(*rule.fontWeight));
        if (rule.italic)
            font.setItalic(*rule.italic);
        widget->setFont(font);
    }
    if (boxed) {
        saved->marginsChanged = true;
        saved->margins = widget->contentsMargins();
        widget->setContentsMargins(rule.boxMargins());
    }
    d.styleSheetSaved = std::move(saved);
}

void WidgetAccess::polishStyleSheetTree(QWidget *widget) {
    polishStyleSheet(widget);
    for (QObject *child : widget->children()) {
        if (auto *w = qobject_cast<QWidget *>(child))
            polishStyleSheetTree(w);
    }
}

} // namespace QtPrivate
