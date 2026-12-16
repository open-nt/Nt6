# Markdown Viewer

The Markdown Viewer shows Markdown documents, each in a tab of its own. The documents that are open when it closes
are opened again the next time it starts. A document is shown again when its file changes, so it can sit beside an
editor.

| To                         | Do                                          |
|----------------------------|---------------------------------------------|
| Open documents             | **File > Open** (Ctrl+O), or drop them here |
| Follow a link to a document| Click it: it opens in the same tab          |
| Go back                    | **Go > Back** (Alt+Left)                    |
| Jump to a heading          | Click it in the **Outline**                 |
| Make the text larger       | **View > Zoom In** (Ctrl++)                 |
| Edit the Markdown          | **View > Edit Source** (Ctrl+E)             |
| Save the edits             | **File > Save** (Ctrl+S)                    |
| Switch to light or dark    | **View > Appearance**                       |
| Change the look            | **View > Theme**                            |

## Markdown

It reads [CommonMark] with GitHub's additions: tables, ~~strikethrough~~, links such as https://open-nt.org, and
task lists.

- [x] Headings, lists, block quotes and code
- [x] Tables and task lists
- [x] Mermaid diagrams
- [x] Mathematics, Graphviz graphs and Svgbob drawings

> A block quote, for a note to the reader.

```cpp
QTextBrowser browser;
browser.setSource(QUrl::fromLocalFile("README.md"));
```

## Mermaid diagrams

A code block in the language `mermaid` is drawn as a diagram, as GitHub draws it. Flowcharts, sequence diagrams,
class diagrams, state diagrams, ER diagrams, Gantt charts and pie charts are drawn; any other kind stays as code, with the reason under it.

### A flowchart

```mermaid
flowchart TD
    open([Open a file]) --> read[Read the Markdown]
    read --> fence{Code block?}
    fence -- mermaid --> parse[[Read the diagram]]
    fence -- other --> code[Show it as code]
    parse --> ok{Can it be drawn?}
    ok -- yes --> layout[Lay it out] --> draw[(Image)]
    ok -- no --> code
    subgraph renderer [Nt GUI]
        parse
        ok
        layout
    end
    classDef done fill:#d4f0e4,stroke:#13977f,stroke-width:2px
    class draw done
```

### Left to right, with shapes

```mermaid
graph LR
    A[Sensor] -->|video| B(Encoder)
    B --> C{{Router}}
    C -.->|RTP| D[/Display/]
    C ==>|archive| E[(Recorder)]
    D --> F((Crew))
```

### A sequence diagram

```mermaid
sequenceDiagram
    autonumber
    actor User
    participant Viewer
    participant Document as QTextDocument
    User->>+Viewer: Open README.md
    Viewer->>+Document: setMarkdown(text)
    Note right of Document: Mermaid blocks become images
    loop Each diagram
        Document->>Document: Lay out and draw
    end
    alt It can be read
        Document-->>Viewer: Image
    else It cannot
        Document-->>Viewer: Code and the reason
    end
    Document-->>-Viewer: Laid out
    Viewer-->>-User: Shows the page
```

### A pie chart

```mermaid
pie showData title Diagram kinds in the examples
    "Flowcharts" : 42
    "Sequence diagrams" : 27
    "Pie charts" : 9
    "Other kinds" : 22
```

### A class diagram

```mermaid
classDiagram
    direction BT
    class QPlainTextEdit {
        +setPlainText(text)
        +toPlainText() QString
    }
    class QTextEdit {
        +setMarkdown(text)
        +document() QTextDocument
    }
    class QTextBrowser {
        +setSource(url)
        +backward()
        +forward()
    }
    class QTextDocument {
        <<model>>
        +setMarkdown(text)
        +toMarkdown() QString
        +resource(type, url)$ QVariant
    }
    QTextEdit --|> QPlainTextEdit
    QTextBrowser --|> QTextEdit
    QTextEdit "1" o-- "1" QTextDocument : shows
    note for QTextBrowser "Each tab of the viewer is one"
```

### A state diagram

```mermaid
stateDiagram-v2
    [*] --> Closed
    Closed --> Open : File > Open
    state Open {
        [*] --> Shown
        Shown --> Reloading : file changed
        Reloading --> Shown
        --
        [*] --> Light
        Light --> Dark : View > Appearance
        Dark --> Light : View > Appearance
    }
    Open --> Closed : Close Tab
    Closed --> [*]
```

### An ER diagram

```mermaid
erDiagram
    WINDOW ||--|{ TAB : shows
    TAB ||--|| DOCUMENT : "is open on"
    DOCUMENT ||--o{ DIAGRAM : contains
    DOCUMENT {
        string path PK
        bool modified
        int zoom
    }
    DIAGRAM {
        string kind
        string source "the fenced code"
    }
```

### A Gantt chart

```mermaid
gantt
    title The diagrams of the viewer
    dateFormat YYYY-MM-DD
    axisFormat %e %b
    excludes weekends
    section Mermaid
    Flowcharts and sequences : done, f1, 2026-12-01, 6d
    Class and state          : done, c1, after f1, 4d
    ER and Gantt             : active, e1, after c1, 3d
    The other kinds          : o1, after e1, 10d
    section Beyond Mermaid
    Math                     : done, m1, after e1, 5d
    Graphviz and Svgbob      : done, g1, after m1, 8d
    Ready                    : milestone, after o1, 0d
```

### A kind that is not drawn yet

```mermaid
journey
    title Reading a document
    section Open it
      Find the file: 4: Me
```

## Mathematics

Formulas are written in LaTeX's notation, as on GitHub: between dollar signs in a line, like $e^{i\pi} + 1 = 0$ or
$\sum_{k=1}^{n} k = \frac{n(n+1)}{2}$, and between double dollar signs, or in a `math` code block, on lines of their
own. A dollar sign before a number, as in $5 or $10, is text.

$$
\int_{-\infty}^{\infty} e^{-x^2}\,dx = \sqrt{\pi}
$$

```math
\begin{aligned}
\nabla \cdot \mathbf{E} &= \frac{\rho}{\varepsilon_0} \\
\nabla \times \mathbf{B} &= \mu_0 \mathbf{J} + \mu_0 \varepsilon_0 \frac{\partial \mathbf{E}}{\partial t}
\end{aligned}
```

$$
A = \begin{pmatrix} a & b \\ c & d \end{pmatrix}, \qquad
|x| = \begin{cases} x & \text{if } x \ge 0 \\ -x & \text{otherwise} \end{cases}
$$

## Graphviz graphs

A code block in the language `dot` (or `graphviz`) is a graph in Graphviz's DOT language.

```dot
digraph build {
    rankdir=LR;
    node [shape=box, style=rounded];
    subgraph cluster_compile {
        label="Compile"; style=dashed;
        source -> object [label="cc"];
    }
    object -> binary [label="ld"];
    binary -> tests;
    tests [shape=diamond];
    tests -> release [style=bold];
    release [shape=doublecircle];
}
```

```dot
graph {
    node [shape=record];
    row [label="{name|{x|y}|value}"];
    a [shape=ellipse, style=filled, fillcolor=lightblue];
    a -- row;
    a -- b [style=dashed];
}
```

## Svgbob drawings

A code block in the language `bob` (or `svgbob`) is ASCII art, drawn with lines, rounded corners and arrows.

```bob
   .--------.      +---------+      .---------.
   | Source |----->| Process |----->|  Store  |
   '--------'      +----+----+      '---------'
                        |
                        v
                   o----*----o
```

[CommonMark]: https://commonmark.org
