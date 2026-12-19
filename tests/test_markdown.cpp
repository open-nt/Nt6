// MIT License - see LICENSE
//
// Tests for Markdown in Nt GUI: the language of code blocks, link references, Qt::MarkdownText in QLabel, and the
// diagrams that setMarkdown() draws (Mermaid, Graphviz and Svgbob) and its formulas. They run on the offscreen
// platform and draw into images.
#include <QtCore>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtGui/qtextdocument.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qlabel.h>

#include "qdiagram_p.h"
#include "qmermaid_p.h"
#include "qtextmarkdown_p.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

QString html(const QString &markdown) { return QtPrivate::markdownToHtml(markdown, true, false); }

// The number of pixels of `image` that are not transparent.
int inked(const QImage &image) {
    int n = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) > 0)
                ++n;
        }
    }
    return n;
}

bool drawable(const QString &source) {
    QString error;
    const bool ok = QtPrivate::mermaidCheck(source, &error);
    if (!ok)
        std::printf("  %s\n", qPrintable(error));
    return ok;
}

QImage draw(const QString &source, bool dark = false) {
    return QtPrivate::mermaidImage(source, QFont(), QtPrivate::mermaidTheme(dark), 1.0);
}

void testCodeLanguages() {
    CHECK(html(QStringLiteral("```cpp\nint x;\n```\n")).contains(QStringLiteral("<code class=\"language-cpp\">")));
    CHECK(html(QStringLiteral("``` python title=\"x\"\npass\n```\n"))
              .contains(QStringLiteral("<code class=\"language-python\">")));
    CHECK(html(QStringLiteral("```\nplain\n```\n")).contains(QStringLiteral("<pre><code>plain")));
}

void testReferences() {
    const QString out = html(QStringLiteral("See [Nt][site], [Site][] and [SITE].\n\n"
                                            "[site]: https://open-nt.org \"Nt\"\n"));
    CHECK(out.count(QStringLiteral("href=\"https://open-nt.org\"")) == 3);
    CHECK(!out.contains(QStringLiteral("[site]:")));
    // Labels are matched without case and with runs of spaces as one.
    CHECK(html(QStringLiteral("[A  Link]\n\n[a link]: /x\n")).contains(QStringLiteral("href=\"/x\"")));
    // An image by reference.
    CHECK(html(QStringLiteral("![logo][l]\n\n[l]: logo.png\n")).contains(QStringLiteral("<img src=\"logo.png\"")));
    // Not inside code, and an undefined label stays text.
    const QString code = html(QStringLiteral("```\n[x]: /not-a-link\n```\n\n[x]\n"));
    CHECK(code.contains(QStringLiteral("[x]: /not-a-link")));
    CHECK(!code.contains(QStringLiteral("href")));
    // A definition cannot interrupt a paragraph.
    CHECK(html(QStringLiteral("text\n[y]: /y\n")).contains(QStringLiteral("[y]: /y")));
}

void testMermaidMarkdown() {
    const QString source = QStringLiteral("graph TD\n  A --> B\n");
    const QString out = html(QStringLiteral("```mermaid\n") + source + QStringLiteral("```\n"));
    CHECK(out.contains(QStringLiteral("<img src=\"") + QtPrivate::mermaidUrl(source.chopped(1))));
    // Not in CommonMark: a code block.
    CHECK(QtPrivate::markdownToHtml(QStringLiteral("```mermaid\ngraph TD\nA-->B\n```\n"), false, false)
              .contains(QStringLiteral("language-mermaid")));
    // A diagram that cannot be read stays code, with the reason.
    const QString broken = html(QStringLiteral("```mermaid\ngraph TD\n  A[open --> B\n```\n"));
    CHECK(broken.contains(QStringLiteral("<code class=\"language-mermaid\">")));
    CHECK(broken.contains(QStringLiteral("Mermaid: line 2")));
    const QString other = html(QStringLiteral("```mermaid\njourney\n  title Plan\n```\n"));
    CHECK(other.contains(QStringLiteral("journey diagrams are not drawn yet")));

    // The URL keeps any text.
    const QString text = QStringLiteral("graph LR\n  a[\"Größe ✓ / 100%\"] --> b");
    QString back;
    CHECK(QtPrivate::mermaidSource(QUrl(QtPrivate::mermaidUrl(text)), &back));
    CHECK(back == text);
    CHECK(!QtPrivate::mermaidSource(QUrl(QStringLiteral("https://example.org/a.png")), &back));
}

void testFlowchartSyntax() {
    CHECK(drawable(QStringLiteral("graph TD\nA-->B")));
    CHECK(drawable(QStringLiteral("graph TD; A-->B; B-->C")));
    CHECK(drawable(QStringLiteral("flowchart LR\n  a([stadium]) --> b[[sub]] --> c[(db)] --> d((circle))\n"
                                  "  d --> e>flag] --> f{rhombus} --> g{{hex}} --> h[/lean/] --> i[\\back\\]\n"
                                  "  i --> j[/trap\\] --> k[\\trap/] --> l(((double))) --> m(round)")));
    CHECK(
        drawable(QStringLiteral("graph TD\n  A -- text --> B\n  A -->|pipe| C\n  A -. dots .-> D\n  A == thick ==> E\n"
                                "  A --- F\n  A -.- G\n  A ==> H\n  A --x I\n  A --o J\n  A <--> K\n  A ---> L")));
    CHECK(drawable(QStringLiteral("graph TD\n  A & B --> C & D\n  my-node --> A")));
    CHECK(drawable(QStringLiteral("graph TB\n  subgraph one [The first]\n    a1 --> a2\n  end\n"
                                  "  subgraph two\n    direction LR\n    b1 --> b2\n    subgraph inner\n      c1\n"
                                  "    end\n  end\n  a2 --> b1\n  c1 --> a1")));
    CHECK(drawable(QStringLiteral("graph TD\n  A:::hot --> B\n  classDef hot fill:#f96,stroke:#333,stroke-width:4px\n"
                                  "  classDef default fill:rgb(240, 240, 255)\n  class B hot\n"
                                  "  style A fill:#bbf,stroke-dasharray: 5 5\n  linkStyle 0 stroke:red\n"
                                  "  click A callback \"Tooltip\"\n  %% a comment")));
    CHECK(drawable(QStringLiteral("---\ntitle: A title\n---\nflowchart TD\n  A[\"quoted #quot;text#quot;\"] --> B")));
    CHECK(drawable(QStringLiteral("graph TD\n  A --> A\n  A --> B --> A")));

    QString error;
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("graph TD\n  end"), &error));
    CHECK(error.contains(QStringLiteral("line 2")));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("graph TD\n  subgraph x\n  A"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("graph TD\n  A -->"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("graph XY\n  A-->B"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("  \n"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("hello world"), &error));
    CHECK(error.contains(QStringLiteral("not a Mermaid diagram")));
}

void testFlowchartLayout() {
    const QImage down = draw(QStringLiteral("graph TD\n  A --> B --> C --> D"));
    const QImage across = draw(QStringLiteral("graph LR\n  A --> B --> C --> D"));
    CHECK(!down.isNull() && !across.isNull());
    CHECK(down.height() > down.width());
    CHECK(across.width() > across.height());
    CHECK(inked(down) > 500);
    // A title makes it taller; a label makes the link longer.
    CHECK(draw(QStringLiteral("---\ntitle: Steps\n---\ngraph TD\n  A --> B")).height() >
          draw(QStringLiteral("graph TD\n  A --> B")).height());
    CHECK(draw(QStringLiteral("graph TD\n  A -- a long label on the link --> B")).height() >
          draw(QStringLiteral("graph TD\n  A --> B")).height());
    // Two children side by side under a parent.
    const QImage tree = draw(QStringLiteral("graph TD\n  A --> B\n  A --> C"));
    CHECK(tree.width() > draw(QStringLiteral("graph TD\n  A --> B")).width());
    // A cycle and a node linked to itself are drawn.
    CHECK(!draw(QStringLiteral("graph TD\n  A --> B --> C --> A\n  C --> C")).isNull());
    // The dark theme uses other colours.
    const QImage dark = draw(QStringLiteral("graph TD\n  A --> B --> C --> D"), true);
    CHECK(dark.size() == down.size() && dark != down);
    // The pixel ratio scales the image, not the layout.
    const QImage sharp = QtPrivate::mermaidImage(QStringLiteral("graph TD\n  A --> B --> C --> D"), QFont(),
                                                 QtPrivate::mermaidTheme(false), 2.0);
    CHECK(sharp.devicePixelRatio() == 2.0);
    CHECK(qAbs(sharp.width() - 2 * down.width()) <= 2);
}

void testSequenceAndPie() {
    const QString sequence = QStringLiteral(
        "sequenceDiagram\n  autonumber\n  title Login\n  actor U as User\n  participant S as Server\n"
        "  U->>+S: Log in\n  S-->>-U: Token\n  U-)S: Event\n  U-xS: Lost\n  S->>S: Check\n"
        "  Note right of S: a note\n  Note over U,S: across\n  Note left of U: left\n"
        "  loop Every minute\n    U->>S: Ping\n  end\n  alt ok\n    S->>U: Pong\n  else not ok\n    S--xU: Error\n  "
        "end\n"
        "  opt maybe\n    activate S\n    S->U: open\n    deactivate S\n  end\n  par one\n    U->>S: a\n  and two\n"
        "    U->>S: b\n  end\n  rect rgb(200, 220, 255)\n    U->>S: in a rect\n  end");
    CHECK(drawable(sequence));
    const QImage image = draw(sequence);
    CHECK(!image.isNull() && image.height() > image.width());
    QString error;
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("sequenceDiagram\n  A->>B: x\n  end"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("sequenceDiagram\n  loop x\n  A->>B: y"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("sequenceDiagram\n  what is this"), &error));
    CHECK(error.contains(QStringLiteral("line 2")));

    const QString pie = QStringLiteral("pie showData title Pets\n  \"Dogs\" : 386\n  \"Cats\" : 85.5\n  \"Rats\" : 15");
    CHECK(drawable(pie));
    const QImage chart = draw(pie);
    CHECK(!chart.isNull() && chart.width() > chart.height());
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("pie\n  \"None\" : 0"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("pie\n  Dogs : 3"), &error));
}

void testClassDiagram() {
    const QString animals = QStringLiteral(
        "---\ntitle: Animals\n---\nclassDiagram\n  note \"From Duck till Zebra\"\n  Animal <|-- Duck\n"
        "  note for Duck \"can fly<br>can swim\"\n  Animal <|-- Fish\n  Animal : +int age\n  Animal: +isMammal() bool\n"
        "  class Duck{\n    +String beakColor\n    +swim()\n  }\n  class Fish {\n  }\n  <<abstract>> Animal\n");
    CHECK(drawable(animals));
    const QImage tree = draw(animals);
    CHECK(!tree.isNull() && tree.height() > 150);
    // Every kind of relation, with multiplicities and labels, generics, classifiers and an annotation.
    const QString relations = QStringLiteral(
        "classDiagram\n  direction LR\n  class Shape {\n    <<interface>>\n    +area()* double\n    +count()$ int\n  "
        "}\n"
        "  class Square~T~ {\n    -List~List~T~~ cells\n  }\n  Shape <|.. Square\n"
        "  Customer \"1\" --> \"*\" Ticket : buys\n  Student \"1\" --o \"1..*\" Course\n  Car *-- Wheel\n"
        "  Logger ..> Shape\n  Lamp --() Switchable\n  A -- B\n  C .. D\n  E <--> F\n  Zoo --> Zoo\n"
        "  class Big[\"A label\"]\n  style Big fill:#f96\n  classDef hot fill:#f00\n  cssClass \"A,B\" hot\n"
        "  C:::hot\n  click A href \"https://example.org\"\n");
    CHECK(drawable(relations));
    const QImage wide = draw(relations);
    CHECK(!wide.isNull());
    // Namespaces are boxes around their classes.
    const QString spaces = QStringLiteral(
        "classDiagram\n  namespace Billing {\n    class Invoice\n    class Payment\n  }\n  Invoice *-- Payment\n"
        "  namespace Shop {\n    class Cart\n  }\n  Cart --> Invoice\n");
    CHECK(drawable(spaces));
    QString error;
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("classDiagram\n  class A {\n  +x"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("classDiagram\n  }"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("classDiagram\n  A ==> B"), &error));
    CHECK(error.contains(QStringLiteral("line 2")));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("classDiagram LR\n  A --> B"), &error));
}

void testStateDiagram() {
    const QString simple = QStringLiteral(
        "stateDiagram-v2\n  [*] --> Still\n  Still --> [*]\n  Still --> Moving : go\n  Moving --> Still\n"
        "  note right of Moving : a note\n  note left of Still\n    two\n    lines\n  end note\n");
    CHECK(drawable(simple));
    const QImage tall = draw(simple);
    CHECK(!tall.isNull() && tall.height() > tall.width());
    // Labels, descriptions, choices, forks and joins, styles, and the first version's header.
    const QString kinds = QStringLiteral(
        "stateDiagram\n  state \"Waiting\" as Idle\n  Idle : Shows the prompt\n  [*] --> Idle\n"
        "  state check <<choice>>\n  Idle --> check\n  check --> Done : ok\n  check --> Idle : not ok\n"
        "  state split <<fork>>\n  Done --> split\n  split --> A\n  split --> B\n  state merge <<join>>\n"
        "  A --> merge\n  B --> merge\n  merge --> [*]\n  classDef bad fill:#f96\n  class A, B bad\n"
        "  Done:::bad\n  style Idle fill:#9f9\n  hide empty description\n");
    CHECK(drawable(kinds));
    // Composite states, nested, with concurrent regions, entered and left; an empty one.
    const QString composite = QStringLiteral(
        "stateDiagram-v2\n  direction LR\n  [*] --> Off\n  Off --> On : power\n  state On {\n"
        "    [*] --> NumOff\n    NumOff --> NumOn\n    --\n    [*] --> CapsOff\n    CapsOff --> CapsOn\n"
        "    state Deep {\n      [*] --> x\n    }\n  }\n  On --> Off\n  On --> Empty\n  state Empty {\n  }\n");
    CHECK(drawable(composite));
    const QImage wide = draw(composite);
    CHECK(!wide.isNull() && wide.width() > wide.height());
    QString error;
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("stateDiagram-v2\n  state A {\n  B"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("stateDiagram-v2\n  }"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("stateDiagram-v2\n  --"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("stateDiagram-v2\n  A -> B"), &error));
    CHECK(error.contains(QStringLiteral("line 2")));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("stateDiagram-v2\n  note left of A\n  text"), &error));
}

void testErDiagram() {
    const QString orders = QStringLiteral(
        "erDiagram\n  CUSTOMER ||--o{ ORDER : places\n  ORDER ||--|{ LINE-ITEM : contains\n"
        "  CUSTOMER }|..|{ DELIVERY-ADDRESS : uses\n  PRODUCT |o--o| LINE-ITEM : \"ordered in\"\n"
        "  CUSTOMER {\n    string name\n    string custNumber PK\n  }\n"
        "  ORDER {\n    int orderNumber PK\n    string address FK \"where it goes\"\n    varchar(255) note\n"
        "    string[] tags\n    int id PK, UK\n  }\n  EMPTY {\n  }\n");
    CHECK(drawable(orders));
    const QImage image = draw(orders);
    CHECK(!image.isNull() && image.height() > 300);
    // Aliases, cardinalities in words, a relationship with itself, a direction and styles.
    const QString words = QStringLiteral(
        "erDiagram\n  direction LR\n  p[Person] {\n    string name\n  }\n  a[\"Customer Account\"]\n"
        "  p only one to zero or more a : has\n  a one or more optionally to 1 p : uses\n  a |o--o| a : refers\n"
        "  VEHICLE:::blue\n  classDef blue fill:#9cf\n  class p blue\n  style a fill:#fc9\n");
    CHECK(drawable(words));
    const QImage wide = draw(words);
    CHECK(!wide.isNull() && wide.width() > wide.height());
    QString error;
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("erDiagram\n  A {\n    string"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("erDiagram\n  A {\n    string name\n"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("erDiagram\n  A ||--> B : x"), &error));
    CHECK(error.contains(QStringLiteral("line 2")));
}

void testGanttChart() {
    const QString plan = QStringLiteral(
        "gantt\n  dateFormat YYYY-MM-DD\n  title Plan\n  excludes weekends, 2014-01-15\n  includes 2014-01-18\n"
        "  section A\n  Done task :done, des1, 2014-01-06, 2014-01-08\n  Active :active, des2, 2014-01-09, 3d\n"
        "  Next :des3, after des2 des1, 5d\n  section Critical\n  Crit :crit, done, 2014-01-06, 24h\n"
        "  Tests :crit, active, 3d\n  Until :until ms\n  Added :milestone, ms, 2014-01-25, 0d\n"
        "  Meeting :vert, 2014-01-10, 0d\n  click des1 href \"https://example.org\"\n  accTitle: A plan\n");
    CHECK(drawable(plan));
    const QImage image = draw(plan);
    CHECK(!image.isNull() && image.width() > image.height());
    // Times of day in another format, tick steps, an axis at the top and end dates that count.
    CHECK(drawable(QStringLiteral("gantt\n  dateFormat HH:mm\n  axisFormat %H:%M\n  topAxis\n  todayMarker off\n"
                                  "  A : a, 08:00, 2h\n  B : after a, 90m\n")));
    CHECK(drawable(QStringLiteral("gantt\n  dateFormat DD/MM/YYYY\n  axisFormat %e %b\n  tickInterval 1week\n"
                                  "  inclusiveEndDates\n  weekend friday\n  excludes weekends\n"
                                  "  A : 01/12/2026, 05/12/2026\n  B : 1w\n  C : 1M\n")));
    CHECK(drawable(QStringLiteral("gantt\n  dateFormat X\n  A : 1700000000, 3600s\n")));
    CHECK(drawable(QStringLiteral("gantt\n  First without a start : 3d\n  Then : 2d\n")));
    QString error;
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  title Nothing to do"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  A : after nobody, 3d"), &error));
    CHECK(error.contains(QStringLiteral("nobody")));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  A : a, after b, 1d\n  B : b, after a, 1d"), &error));
    CHECK(error.contains(QStringLiteral("circle")));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  A : 2014-13-45, 1d"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  A : 2014-01-01, soon"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  A :"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  excludes someday"), &error));
    CHECK(!QtPrivate::mermaidCheck(QStringLiteral("gantt\n  what is this"), &error));
    CHECK(error.contains(QStringLiteral("line 2")));
}

bool formula(const QString &source) {
    QString error;
    const bool ok = QtPrivate::mathCheck(source, &error);
    if (!ok)
        std::printf("  %s: %s\n", qPrintable(source), qPrintable(error));
    return ok;
}

QImage typeset(const QString &source, bool display = true) {
    return QtPrivate::mathImage(source, QFont(), Qt::black, 1.0, display);
}

void testMath() {
    const char *const formulas[] = {
        "x^2 + y^2 = r^2",
        "\\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}",
        "\\sum_{i=1}^{n} i = \\frac{n(n+1)}{2}",
        "\\int_0^\\infty e^{-x^2}\\,dx",
        "\\lim_{x \\to 0} \\frac{\\sin x}{x} = 1",
        "\\left( \\frac{a}{b} \\right) \\left\\{ x \\middle| x > 0 \\right\\}",
        "\\begin{pmatrix} a & b \\\\ c & d \\end{pmatrix}",
        "f(x) = \\begin{cases} x & x \\ge 0 \\\\ -x & \\text{otherwise} \\end{cases}",
        "\\begin{aligned} a &= b \\\\ c &= d \\end{aligned}",
        "\\begin{array}{c|c} 1 & 2 \\\\ \\hline 3 & 4 \\end{array}",
        "\\hat{x} \\vec{v} \\overline{AB} \\widehat{xyz} \\mathbb{R} \\mathcal{L} \\mathbf{F}",
        "\\sqrt[3]{x} \\binom{n}{k} \\overbrace{a+b}^{n} \\underbrace{c}_{m} \\xrightarrow{f} \\not= \\neq",
        "\\color{red}{x} \\textcolor{blue}{y} \\boxed{E = mc^2} \\operatorname{tr} A \\tag{1}",
        "a \\over b",
        "f'(x) \\quad x_i^2 \\quad {}^{14}C",
    };
    // Letters and symbols are drawn as glyph outlines, which there are only with an installed font: without one
    // (a build without FreeType, or a system with no fonts, as in the container of check.sh) a formula made only of
    // letters draws nothing, and only its rules, radicals and delimiters are inked.
    const bool haveFonts = QFontMetrics(QFont()).inFont(QChar('x'));
    if (!haveFonts)
        std::puts("SKIP: no fonts for the letters of the formulas");
    for (const char *f : formulas) {
        CHECK(formula(QString::fromUtf8(f)));
        const QImage image = typeset(QString::fromUtf8(f));
        CHECK(!image.isNull() && image.width() > 0 && image.height() > 0);
        if (haveFonts)
            CHECK(inked(image) > 20);
    }
    // A fraction in a display is larger than in a line of text.
    const QImage display = typeset(QStringLiteral("\\frac{a}{b}"), true);
    const QImage inLine = typeset(QStringLiteral("\\frac{a}{b}"), false);
    CHECK(display.height() > inLine.height());
    // In a line, the image reaches as far over the middle of the x-height as under it: AlignMiddle puts the
    // baseline where the text's is.
    QString error;
    CHECK(!QtPrivate::mathCheck(QStringLiteral("\\frac{a}"), &error));
    CHECK(!QtPrivate::mathCheck(QStringLiteral("\\nosuchcommand"), &error));
    CHECK(error.contains(QStringLiteral("nosuchcommand")));
    CHECK(!QtPrivate::mathCheck(QStringLiteral("x^2^3"), &error));
    CHECK(!QtPrivate::mathCheck(QStringLiteral("\\left( x"), &error));
    CHECK(!QtPrivate::mathCheck(QStringLiteral("\\begin{pmatrix} a \\end{bmatrix}"), &error));
    CHECK(!QtPrivate::mathCheck(QStringLiteral("{x"), &error));
    CHECK(!QtPrivate::mathCheck(QStringLiteral(""), &error));
    CHECK(QtPrivate::mathImage(QStringLiteral("\\frac{"), QFont(), Qt::black, 1.0, true, &error).isNull());

    // In Markdown: $...$ in text, $$...$$ and ```math as blocks, and $ that is not math.
    const QString inlineOut = html(QStringLiteral("Area $\\pi r^2$ of it.\n"));
    CHECK(inlineOut.contains(QStringLiteral("<img src=\"math-inline:")));
    CHECK(inlineOut.contains(QStringLiteral("vertical-align: middle")));
    CHECK(html(QStringLiteral("$`a < b`$\n")).contains(QStringLiteral("math-inline:")));
    CHECK(!html(QStringLiteral("It costs $5 and $10.\n")).contains(QStringLiteral("<img")));
    CHECK(!html(QStringLiteral("A $ x$ and $x $.\n")).contains(QStringLiteral("<img")));
    CHECK(!html(QStringLiteral("Escaped \\$x$.\n")).contains(QStringLiteral("<img")));
    CHECK(!html(QStringLiteral("In code `$x$`.\n")).contains(QStringLiteral("<img")));
    const QString block = html(QStringLiteral("$$\nE = mc^2\n$$\n"));
    CHECK(block.contains(QStringLiteral("<img src=\"") +
                         QtPrivate::diagramUrl(QtPrivate::DiagramLanguage::Math, QStringLiteral("E = mc^2"))));
    CHECK(html(QStringLiteral("$$E = mc^2$$\n")).contains(QStringLiteral("src=\"math:")));
    CHECK(html(QStringLiteral("```math\n\\sqrt{2}\n```\n")).contains(QStringLiteral("src=\"math:")));
    // A formula that cannot be read stays as it was written, with the reason.
    const QString broken = html(QStringLiteral("```math\n\\frac{a}\n```\n"));
    CHECK(broken.contains(QStringLiteral("language-math")));
    CHECK(broken.contains(QStringLiteral("Math:")));
    CHECK(html(QStringLiteral("Not $\\frac{a}$ math.\n")).contains(QStringLiteral("$\\frac{a}$")));
}

void testGraphviz() {
    QString error;
    const QString graph = QStringLiteral(
        "// a comment\ndigraph \"G\" {\n  rankdir=LR; label=\"Pipeline\"\n  node [shape=box, style=\"rounded,filled\", "
        "fillcolor=lightblue]\n  subgraph cluster_a { label=\"Build\"; color=gray; a; b }\n  a -> b -> c [label=go]\n"
        "  c -> {d e} [color=\"#ff0000\", style=dashed]\n  d:port:n -> f [dir=both, arrowtail=diamond]\n"
        "  e [shape=record, label=\"{x|<p>y}|z\"]\n  f [shape=doublecircle, label=<<b>F</b>>]\n"
        "  g [shape=cylinder, style=invis]\n  /* more */ a -> g\n}\n");
    CHECK(QtPrivate::dotCheck(graph, &error));
    const QImage image = QtPrivate::dotImage(graph, QFont(), QtPrivate::mermaidTheme(false), 1.0, &error);
    CHECK(!image.isNull() && image.width() > image.height());
    CHECK(inked(image) > 500);
    CHECK(!QtPrivate::dotImage(graph, QFont(), QtPrivate::mermaidTheme(true), 1.0).isNull());
    CHECK(QtPrivate::dotCheck(QStringLiteral("strict graph { a -- b; b -- a; a -- c }"), &error));
    CHECK(QtPrivate::dotCheck(QStringLiteral("graph{a}"), &error));
    CHECK(!QtPrivate::dotCheck(QStringLiteral("digraph { a -- b }"), &error));
    CHECK(error.contains(QStringLiteral("->")));
    CHECK(!QtPrivate::dotCheck(QStringLiteral("graph { a -> b }"), &error));
    CHECK(!QtPrivate::dotCheck(QStringLiteral("digraph { a -> b"), &error));
    CHECK(!QtPrivate::dotCheck(QStringLiteral("digraph { a [label=\"x] }"), &error));
    CHECK(!QtPrivate::dotCheck(QStringLiteral("flowchart { a }"), &error));
    CHECK(!QtPrivate::dotCheck(QStringLiteral("digraph { }"), &error));
    CHECK(!QtPrivate::dotCheck(QStringLiteral("digraph {\n  a -> ;\n}"), &error));
    CHECK(error.contains(QStringLiteral("line 2")));
    // In Markdown, ```dot and ```graphviz.
    const QString source = QStringLiteral("digraph { a -> b }");
    const QString url = QtPrivate::diagramUrl(QtPrivate::DiagramLanguage::Dot, source);
    CHECK(html(QStringLiteral("```dot\n") + source + QStringLiteral("\n```\n")).contains(url));
    CHECK(html(QStringLiteral("```graphviz\n") + source + QStringLiteral("\n```\n")).contains(url));
    CHECK(html(QStringLiteral("```dot\ndigraph { a -> \n```\n")).contains(QStringLiteral("Graphviz:")));
}

void testSvgbob() {
    const QString drawing = QStringLiteral("  .---.     +-----+\n  | A |---->|  B  |\n  '---'     +--+--+\n"
                                           "                |\n   o---*       v\n              e-mail\n");
    QString error;
    CHECK(QtPrivate::svgbobCheck(drawing, &error));
    const QImage image = QtPrivate::svgbobImage(drawing, QFont(), QtPrivate::mermaidTheme(false), 1.0, &error);
    CHECK(!image.isNull() && inked(image) > 300);
    CHECK(!QtPrivate::svgbobCheck(QStringLiteral("  \n \n"), &error));
    CHECK(!QtPrivate::svgbobCheck(QString(1200, QChar('-')), &error));
    const QString url = QtPrivate::diagramUrl(QtPrivate::DiagramLanguage::Svgbob, QStringLiteral("+--+"));
    CHECK(html(QStringLiteral("```bob\n+--+\n```\n")).contains(url));
    CHECK(html(QStringLiteral("```svgbob\n+--+\n```\n")).contains(url));
}

void testDocumentPictures() {
    const QString markdown = QStringLiteral(
        "Text $x^2$ here.\n\n$$\n\\sqrt{2}\n$$\n\n```dot\ndigraph { a -> b }\n```\n\n```bob\n+--+\n```\n");
    QTextDocument document;
    document.setMarkdown(markdown);
    const QList<std::pair<QtPrivate::DiagramLanguage, QString>> pictures{
        {QtPrivate::DiagramLanguage::InlineMath, QStringLiteral("x^2")},
        {QtPrivate::DiagramLanguage::Math, QStringLiteral("\\sqrt{2}")},
        {QtPrivate::DiagramLanguage::Dot, QStringLiteral("digraph { a -> b }")},
        {QtPrivate::DiagramLanguage::Svgbob, QStringLiteral("+--+")}};
    for (const auto &picture : pictures) {
        const QVariant image =
            document.resource(QTextDocument::ImageResource, QUrl(QtPrivate::diagramUrl(picture.first, picture.second)));
        CHECK(image.metaType() == QMetaType::fromType<QImage>() && !image.value<QImage>().isNull());
    }
    // The formula in the line is centred on the middle of the x-height, so it does not push the line apart much.
    QTextDocument plain;
    plain.setMarkdown(QStringLiteral("Text x here.\n"));
    QTextDocument withMath;
    withMath.setMarkdown(QStringLiteral("Text $x$ here.\n"));
    plain.setTextWidth(600);
    withMath.setTextWidth(600);
    CHECK(withMath.size().height() < plain.size().height() * 1.5);
    // toMarkdown() writes them back as they were.
    const QString back = document.toMarkdown();
    CHECK(back.contains(QStringLiteral("$x^2$")));
    CHECK(back.contains(QStringLiteral("```math\n\\sqrt{2}\n```")));
    CHECK(back.contains(QStringLiteral("```dot\ndigraph { a -> b }\n```")));
    CHECK(back.contains(QStringLiteral("```bob\n+--+\n```")));
    // An image's vertical alignment survives HTML.
    QTextDocument again;
    again.setHtml(document.toHtml());
    CHECK(again.toHtml().contains(QStringLiteral("vertical-align: middle")));
}

void testDocument() {
    const QString markdown = QStringLiteral("# Flow\n\n```mermaid\ngraph LR\n  A --> B --> C\n```\n\nAfter.\n");
    QTextDocument document;
    document.setMarkdown(markdown);
    const QString url = QtPrivate::mermaidUrl(QStringLiteral("graph LR\n  A --> B --> C"));
    const QVariant image = document.resource(QTextDocument::ImageResource, QUrl(url));
    CHECK(image.metaType() == QMetaType::fromType<QImage>());
    CHECK(!image.value<QImage>().isNull());
    // The diagram is laid out as an image: the document is as tall as it.
    document.setTextWidth(800);
    CHECK(document.size().height() > image.value<QImage>().height() / image.value<QImage>().devicePixelRatio());
    QImage page(800, static_cast<int>(document.size().height()), QImage::Format_ARGB32_Premultiplied);
    page.fill(Qt::white);
    QPainter painter(&page);
    document.drawContents(&painter);
    painter.end();
    int coloured = 0;
    for (int y = 0; y < page.height(); y += 2) {
        for (int x = 0; x < page.width(); x += 2) {
            const QRgb p = page.pixel(x, y);
            if (qRed(p) != qGreen(p) || qGreen(p) != qBlue(p))
                ++coloured;
        }
    }
    CHECK(coloured > 50); // the nodes' fill
    // A larger font draws the diagram again, larger.
    QFont big = document.defaultFont();
    big.setPointSizeF(big.pointSizeF() * 2);
    document.setDefaultFont(big);
    const QImage larger = document.resource(QTextDocument::ImageResource, QUrl(url)).value<QImage>();
    CHECK(larger.width() > image.value<QImage>().width());
    // toMarkdown() writes the code block again.
    CHECK(document.toMarkdown().contains(QStringLiteral("```mermaid\ngraph LR\n  A --> B --> C\n```")));
}

void testTasksAndTables() {
    QTextDocument document;
    document.setMarkdown(QStringLiteral("- [ ] todo\n- [x] done\n- plain\n"));
    QTextBlock block = document.firstBlock();
    CHECK(block.blockFormat().marker() == QTextBlockFormat::MarkerType::Unchecked);
    CHECK(block.text() == QStringLiteral("todo"));
    block = block.next();
    CHECK(block.blockFormat().marker() == QTextBlockFormat::MarkerType::Checked);
    CHECK(block.next().blockFormat().marker() == QTextBlockFormat::MarkerType::NoMarker);
    // Written again as Qt writes them.
    CHECK(document.toMarkdown().contains(QStringLiteral("- [ ] todo\n- [x] done\n- plain")));
    const QString written = document.toHtml();
    CHECK(written.contains(QStringLiteral("<li class=\"unchecked\"")) &&
          written.contains(QStringLiteral("<li class=\"checked\"")));
    QTextDocument again;
    again.setHtml(written);
    CHECK(again.firstBlock().next().blockFormat().marker() == QTextBlockFormat::MarkerType::Checked);
    // The checkbox is drawn where the bullet would be: the checked one in the accent colour.
    document.setTextWidth(300);
    QImage page(300, static_cast<int>(document.size().height()) + 4, QImage::Format_ARGB32_Premultiplied);
    page.fill(Qt::white);
    QPainter painter(&page);
    painter.setPen(Qt::black);
    document.drawContents(&painter);
    painter.end();
    int coloured = 0;
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 0; x < 40; ++x) {
            const QRgb p = page.pixel(x, y);
            if (qRed(p) != qGreen(p) || qGreen(p) != qBlue(p))
                ++coloured;
        }
    }
    CHECK(coloured > 20);

    // A table of Markdown is drawn faintly in the colour of the text, with its header row shaded.
    QTextDocument table;
    table.setMarkdown(QStringLiteral("| A | B |\n|---|---|\n| 1 | 2 |\n| 3 | 4 |\n"));
    table.setTextWidth(300);
    QImage grid(300, static_cast<int>(table.size().height()) + 4, QImage::Format_ARGB32_Premultiplied);
    grid.fill(Qt::white);
    QPainter tablePainter(&grid);
    tablePainter.setPen(Qt::black);
    table.drawContents(&tablePainter);
    tablePainter.end();
    int darkest = 255;
    for (int y = 0; y < grid.height(); ++y) {
        for (int x = 0; x < 9; ++x) { // the left edge of the table, before the padding of its cells
            const QRgb p = grid.pixel(x, y);
            if (qRed(p) < 250)
                darkest = std::min(darkest, qRed(p));
        }
    }
    CHECK(darkest > 150); // no black lines
    CHECK(darkest < 250);
}

void testLabel() {
    QLabel plain;
    plain.setText(QStringLiteral("# Big *and* small"));
    QLabel markdown;
    markdown.setTextFormat(Qt::MarkdownText);
    markdown.setText(QStringLiteral("# Big *and* small"));
    CHECK(markdown.sizeHint().height() > plain.sizeHint().height());
    CHECK(markdown.sizeHint().width() < plain.sizeHint().width() * 2);
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testCodeLanguages();
    testReferences();
    testMermaidMarkdown();
    testFlowchartSyntax();
    testFlowchartLayout();
    testSequenceAndPie();
    testClassDiagram();
    testStateDiagram();
    testErDiagram();
    testGanttChart();
    testMath();
    testGraphviz();
    testSvgbob();
    testDocument();
    testDocumentPictures();
    testTasksAndTables();
    testLabel();
    if (g_failures == 0)
        std::printf("all markdown tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
