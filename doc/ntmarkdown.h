// MIT License - see LICENSE
//
// Page about the ntmarkdown tool for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page ntmarkdown.html
    \title Using Nt Markdown Viewer
    \ingroup tools
    \brief The Markdown Viewer: Markdown documents in tabs, with diagrams and mathematics drawn in place.

    \image tools/ntmarkdown.svg The Markdown Viewer icon: ".md" in the letters of the Nt logo, on its teal hexagon

    \c ntmarkdown shows Markdown documents, each in a tab of its own. It reads CommonMark with GitHub's additions
    (tables, task lists, strikethrough and bare links), draws the Mermaid diagrams in \c mermaid code blocks and
    typesets the mathematics in \c{$...$} and \c{$$...$$}, as GitHub does, and draws Graphviz graphs and Svgbob
    drawings as well. The documents that are open when it closes are opened again the next time it starts, with the one
    that was in front. It is built with Nt Widgets and is in \c nt6-tools; on Linux its desktop entry opens Markdown
    files and puts it in the desktop's menu as Nt Markdown Viewer.

    \badcode
    ntmarkdown README.md docs/design.md
    \endcode

    \section1 The window

    \list
    \li \b{Tabs}: one for each document. File > Open (Ctrl+O) opens more, and so does dropping files on the window;
        a file that is open already is brought to the front. A link to another Markdown file opens it in the same
        tab, and Go > Back and Forward (Alt+Left, Alt+Right) go through the tab's history. Links to web pages open
        in the browser.
    \li \b{Outline}: the headings of the current document, nested by level. Click one to scroll to it. View >
        Outline hides it.
    \li \b{Zoom}: View > Zoom In and Zoom Out (Ctrl++, Ctrl+-) make the text of every tab larger or smaller; the
        diagrams are drawn again at the new size.
    \li \b{Theme}: View > Theme picks the style of the window (Adwaita, Fluent, Fusion or Material 3), and View >
        Appearance shows it light, dark, or as the desktop does (System). Tables, task lists and diagrams take the
        colours of the choice. Both are remembered for the next start.
    \li \b{Edit}: View > Edit Source (Ctrl+E) shows the Markdown of the document to edit, and again shows the
        document drawn, with the edits. File > Save (Ctrl+S) writes them; the tab's name has a * while there are
        edits that are not saved, and closing the tab or the window asks what to do with them. A file that another
        program changes is shown again unless it has such edits. The guide can be read as source but not saved.
    \li \b{Reload}: a document is shown again when its file changes, so the viewer can sit beside an editor; File >
        Reload (F5) does it by hand.
    \endlist

    Help > Markdown Guide opens a page that shows what it draws.

    \section1 Mermaid diagrams

    The diagrams are read and laid out by Nt GUI itself (QTextDocument::setMarkdown()), with no browser or
    JavaScript: flowcharts (\c graph and \c flowchart, in each direction, with their node shapes, links and link
    texts, subgraphs, and \c classDef, \c class and \c style), sequence diagrams (participants and actors, the kinds
    of message, activations, notes, \c loop, \c alt, \c opt, \c par, \c critical and \c break blocks, and
    \c autonumber), class diagrams (classes with their members, generics, static and abstract members and
    annotations such as \c{<<interface>>}, every kind of relation with its multiplicities and label, notes,
    namespaces and styles), state diagrams (start and end, descriptions, composite states with concurrent regions,
    choices, forks and joins, notes and styles), entity relationship diagrams (entities with their attributes,
    keys and comments, every cardinality, in symbols or in words, and identifying and non-identifying
    relationships), Gantt charts (sections, tasks that are done, active, critical or milestones, starts \c after
    other tasks and ends \c until them, lengths, \c dateFormat, \c axisFormat, \c tickInterval, \c excludes and
    \c includes, and markers) and pie charts. The layout follows the same method as Mermaid's, but the boxes are placed
    with Nt's fonts, so a diagram looks alike but not the same as on GitHub. A diagram of another kind (a user
    journey, for example), or one that cannot be read, is shown as its code with the reason under it.

    \section1 Mathematics

    Formulas in LaTeX's notation are typeset as GitHub's do: \c{$...$} and \c{$`...`$} in a line of text, and
    \c{$$...$$} or a \c math code block on lines of their own. The notation is that of LaTeX's math mode with the
    \c amsmath additions: fractions, roots, sub- and superscripts, big operators with limits, \c{\\left} and
    \c{\\right}, accents, Greek letters and the symbols, arrows and relations, math alphabets (\c{\\mathbb},
    \c{\\mathcal}, \c{\\mathfrak}, \c{\\mathbf} and others), text, colour, boxes, braces, extensible arrows and
    the environments for matrices, cases, arrays and aligned and gathered equations. The formula is drawn with an
    OpenType math font if one is installed, and with the serif font otherwise. A dollar sign followed by a space or
    a digit, such as the one in "$5", is text; \c{\\$} is a dollar sign. A formula that cannot be read is shown as
    it was typed.

    \section1 Graphviz and Svgbob

    A \c dot or \c graphviz code block is a graph in Graphviz's DOT language: \c graph and \c digraph, \c strict,
    nodes and edges with their attributes, default attributes, subgraphs and \c cluster subgraphs, and \c rankdir.
    It is laid out in ranks, as \c dot lays it out, and drawn with Graphviz's node shapes (ellipses, boxes,
    diamonds, records and about thirty more), colours, \c style (\c filled, \c rounded, \c dashed, \c dotted,
    \c bold and \c invis), arrowheads and \c dir. Ports are read but not used, and HTML labels are shown as their
    text.

    A \c bob or \c svgbob code block is a drawing in ASCII art, drawn as Svgbob draws it: \c{- _ = | : / \\}
    are lines, \c{. , ' `} rounded corners, \c{+ * o} junctions and \c{> < ^ v} arrowheads, where they meet other
    lines. Everything else, and a line character inside a word, is text in a fixed-width font.

    \section1 Options

    \table
    \header \li Option \li What it does
    \row \li \c{--no-session} \li Neither opens the files of the last session nor remembers the ones opened now.
    \row \li \c{--grab <file>} \li Saves a picture of the window to \c file and exits (with
        \c{QT_QPA_PLATFORM=offscreen}, without a display).
    \endtable

    The session is kept with QSettings, under \c open-nt / \c ntmarkdown.
*/
