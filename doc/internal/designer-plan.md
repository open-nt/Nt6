# Nt Designer

A clean-room, MIT counterpart of Qt Widgets Designer: the program that draws a form by dragging widgets, and the pieces
under it that every `.ui` file needs, with or without the program: `QUiLoader` (Nt UI Tools) and `ntuic`.

Written 2026-12-10. Nothing is started.

## What "compatible" means here

Qt Widgets Designer is GPL-3.0 or commercial, so nothing is taken from its source, its templates or its artwork. The
reference is the public documentation (doc.qt.io: "Qt Widgets Designer Manual", "Qt Widgets Designer's UI File Format",
which publishes the XML schema, "Using a Designer UI File in Your Application", `QUiLoader`, the Qt Designer C++ classes)
and what `designer` and `uic` do when they are run. Both are installed here (`/usr/bin/designer`, `/usr/bin/uic`).

| Surface | Follows Qt |
| --- | --- |
| The `.ui` file (version 4.0) | yes, both ways: a file saved by either program opens in the other and compiles with either `uic` |
| What a saved file looks like (element order, which properties are written, indentation) | yes, as far as it can be observed: opening a Qt-written file and saving it unchanged should give no diff |
| `ui_<name>.h`: `Ui::<Class>`, `Ui_<Class>`, `setupUi()`, `retranslateUi()`, member names | yes; the text of the file is Nt's own |
| `uic` command line (`-o`, `-tr`, `--include`, `--postfix`, `--no-autoconnection`, `-g cpp`) | yes; no Python generator |
| `QUiLoader` | the whole documented class |
| Windows, docks, menus, modes, shortcuts and dialogs of the program | yes: someone who knows Qt Widgets Designer finds everything in the same place |
| Custom widget plugins: `QDesignerCustomWidgetInterface`, `QDesignerCustomWidgetCollectionInterface`, `Q_PLUGIN_METADATA` | source compatible; a plugin must be built against Nt, a Qt-built plugin does not load |
| The rest of the Qt Designer C++ API (`QDesignerFormEditorInterface`, extensions, `QDesignerFormWindowInterface`, ...) | the subset that custom widget plugins use (task menu, container, property sheet and member sheet extensions); not the API for embedding Designer in an IDE |
| Icons, form templates, the settings file | Nt's own (the icons from Nt Icons, the settings under `open-nt/ntdesigner`) |

Left out for good: device profiles ("Embedded Design": the device list is empty in Qt 6 too; the screen size list stays),
the Python generator of `uic`, `.jui` and Qt 3 forms, the D-Bus and ActiveX plugins, embedding in another program.

## What Nt already has, and what is missing

Has: every widget of Qt's widget box (checked against the headers in `include/QtWidgets/`), the layouts and spacers,
`QMainWindow` with docks and tool bars, `QMdiArea`, `QTreeView`/`QTreeWidget` with delegates and `QItemEditorFactory`,
`QUndoStack`/`QUndoGroup`/`QUndoView`, `QDrag` and the drop events, `QRubberBand`, `QClipboard`, `QAction`/`QActionGroup`,
`QShortcut`, `QSettings`, `QXmlStreamReader`/`Writer`, `QPluginLoader`, `QResource` and `ntrcc`, the color, font and file
dialogs, style sheets, `QWidget::grab()`. The meta-object system has what a property editor needs: `QMetaProperty`
(`isDesignable()`, `isStored()`, `isResettable()`, `reset()`, `isFlagType()`), `QMetaEnum::keysToValue()`/`valueToKeys()`,
`QMetaObject::newInstance()`, class infos, dynamic properties.

Missing:

1. **Properties.** Designer shows exactly what the meta-object declares. 43 headers of `include/QtWidgets/` declare no
   `Q_PROPERTY` at all (the layouts among them: `QBoxLayout`, `QGridLayout` and `QFormLayout` have none, `QLayout` two),
   and `QWidget` declares 34 where Qt documents about 60. A widget whose property is missing loses that value when a
   `.ui` file is loaded. Milestone 0 closes this.
2. **`QUiLoader`** (`NtUiTools`). Also what milestone 4 of `installer-framework-plan.md` waits for.
3. **`ntuic`** and its CMake side. `cmake/NtRcc.cmake` already marks its outputs `SKIP_AUTOUIC`; there is no `uic` step.
4. **The program**, `tools/ntdesigner`, and the library `NtDesigner` with the plugin interfaces.

## Shape

Three layers, each usable without the one above it.

**`NtUiTools`** (`include/QtUiTools/`, `src/uitools/`; depends on Widgets; the XML is read with Core's `QXmlStreamReader`, not Nt Xml).
Public: `QUiLoader`. Private, shared with `ntuic` and Designer:

- `ui_dom_p.h`: a plain tree for the `.ui` file (`DomUI`, `DomWidget`, `DomLayout`, `DomLayoutItem`, `DomProperty`,
  `DomAction`, `DomConnection`, `DomCustomWidget`, `DomResource`, `DomTabStops`, `DomButtonGroup`, ...) with one reader and
  one writer. Written from the published schema. The writer is the only place that decides what a saved file looks like.
  The DOM uses Core only, so that `ntuic` does not link Widgets.
- `formbuilder_p.h`: DOM to live widgets and back. `createWidget()`, `createLayout()` and `createAction()` are virtual:
  `QUiLoader` forwards them to its own virtuals, Designer overrides them to make editable stand-ins.
- `properties_p.h`: `DomProperty` to `QVariant` and back for every property type of the format (`string` with
  `notr`/`comment`/`extracomment`, `enum`, `set`, `rect`, `size`, `sizepolicy`, `font`, `palette`, `iconset` with modes,
  states and themes, `pixmap`, `cursorShape`, `color`, `brush`, `locale`, `date`, `time`, `datetime`, `url`,
  `stringlist`, `keysequence`, `char`, the numbers) and the fake properties that are calls, not properties: layout
  margins, spacing and stretch, `currentIndex`, tab titles and icons, tool box page labels, dock areas, tool bar areas
  and breaks, item view header settings, `buddy`.

**`ntuic`** (`tools/ntuic`; Core and the DOM only, host tool like `ntmoc` and `ntrcc`, also built by
`cmake/NtHostTools.cmake`). `nt_wrap_ui(<outvar> <ui>...)` and `nt_enable_autouic(<target>)` in `cmake/NtUic.cmake`,
named and behaving like their `NtRcc.cmake` counterparts; `AUTOUIC_SEARCH_PATHS` is honoured.

**`NtDesigner`** (`include/QtDesigner/` and `include/QtUiPlugin/`, `src/designer/`; component and package `nt6-designer`)
and **`ntdesigner`** (`tools/ntdesigner`, a thin `main()` over the library, with a `.desktop` file, the `.ui` MIME
association and an icon in the Nt icon style).

### The form window

The form is made of real widgets, so that it is drawn by the real style, with the real layouts and size hints. They
must not react: a button on a form is selected, not pressed.

Decision: each form window has one transparent overlay widget on top of the form, the size of the form. The overlay
takes every mouse, wheel, key, context menu and drop event, finds the widget under the point with `childAt()` on the
form below, and paints everything that is not the form: selection handles, the rubber band, the layout drop indicator
(the red insertion line or cell), the grid dots, the arrows of the signal and slot mode, the buddy lines, the numbered
circles of the tab order mode. The alternative, an event filter on every widget of the form, has to be reinstalled on
each child a widget makes for itself and still lets a widget repaint in its pressed state. The overlay is inert by
construction and gives each edit mode one place to draw.

Consequences to handle: widgets that open on their own (completers, tool tips, combo popups) never get the event that
would open them; in-place text editing (double click on a label or a button) is a `QLineEdit` that the overlay places
over the widget; containers switch pages through the overlay's hit test on the tab bar, not by a click reaching it.

Every change goes through a `QUndoCommand` on the form's `QUndoStack` (the stacks are in one `QUndoGroup` that feeds
Edit > Undo/Redo): insert, delete, move, resize, reparent, raise and lower, set and reset property (commands on the
same property of the same selection merge), lay out, break layout, promote, morph, the page commands of the containers,
the action, connection, buddy and tab order commands. Nothing edits the form any other way; "modified" is
`!undoStack->isClean()`.

Properties are read and written through a property sheet per object (the `QDesignerPropertySheetExtension` of the
public API), not through `QObject::setProperty()` directly. The sheet adds the fake properties, records which
properties were changed (only those are saved), groups them by class as the editor shows them, and holds the value
the form designer sees where it differs from the live widget (`visible`, `enabled` of the form, `windowTitle`,
`geometry` of a laid out widget, `objectName`).

### The main window

As in the screenshot of Qt Widgets Designer that started this plan (docked mode; the mode with free top-level windows is
not written):

- a `QMdiArea` of form windows in the middle;
- docks: Widget Box (categories from an XML description, filter, drag out; "Scratchpad"), Object Inspector (tree of
  object and class, filter, selection in step with the form), Property Editor (two-column tree, filter, grouped by
  class with the alternating group colors, bold for changed values, the reset button, add and remove dynamic property,
  the sorting and view options), and, tabbed at the bottom right, Signal/Slot Editor, Action Editor and Resource Browser;
- menus File, Edit, Form, View, Settings, Window, Help, and the tool bars File, Edit, Tools (the four modes) and Form
  (the layout actions), with Qt's shortcuts (`Ctrl+1` ... `Ctrl+6`, `Ctrl+0`, `Ctrl+J`, `Ctrl+R`, `F3` ... `F6`);
- the New Form dialog at startup: the template tree (Nt's own templates: the three dialogs, Main Window, Widget; then
  one entry per widget class), a live preview, the screen size list, "Show this Dialog on Startup", Open, Recent,
  Close, Create.

The property editor is a `QTreeView` on an item model with one delegate that makes the editor for the type; no
separate property browser library. The editors: line edit with the `...` dialog for multi-line and rich text and the
translation sub-properties, spin boxes, check box, enum combo, flag sub-tree, `QRect`/`QSize`/`QPoint`/`QSizePolicy`/
`QFont` sub-trees, color with the dialog, palette dialog, icon and pixmap chooser (resource, file, theme), cursor
combo, key sequence, locale, date and time, URL, string list dialog, style sheet dialog with the checker.

The program runs with the style of the desktop (NtAdwaita on GNOME, Fusion elsewhere). Forms are drawn with that
style too; Form > Preview in offers the other styles, and the preview is the form built again by `QUiLoader`, never the
editing copy.

## Milestones

Each ends with `./check.sh` green, ndoc comments for new public API and tests in the same change.

0. **Property audit.** A small program dumps, for every widget and layout class, its properties with type, flags and
   default value; built against Qt and against Nt, the two lists are diffed (what a meta-object reports at run time is
   public behaviour). Add the missing `Q_PROPERTY` declarations, `DESIGNABLE`/`STORED`/`RESET` and `Q_ENUM`/`Q_FLAG` so
   that enum values are written with the names Qt writes (`Qt::AlignmentFlag::AlignCenter` since 6.7, the short form
   accepted on reading). Useful on its own for style sheets and QML.
1. **Nt UI Tools.** The DOM, the form builder, `QUiLoader` (`load()`, `createWidget()`, `createLayout()`,
   `createAction()`, `createActionGroup()`, `availableWidgets()`, `availableLayouts()`, `addPluginPath()`,
   `setWorkingDirectory()`, `setLanguageChangeEnabled()`, `setTranslationEnabled()`, `errorString()`), connections by
   name and `connectSlotsByName()`, resources, buddies, tab order, button groups, promoted classes falling back to their
   base. Tests: a set of `.ui` files written for Nt, one per feature, loaded and inspected; the writer round trip
   (read, write, compare). Unblocks the installer's dynamic pages.
2. **`ntuic`** and `NtUic.cmake`. Tests compile the same `.ui` set and compare the widget tree that `setupUi()` builds
   with the one `QUiLoader` builds: object names, classes, parents, every property. Port one real consumer (the
   gva-widgets forms, `ldm`) off its Qt-generated headers.
3. **The editor, absolute positioning.** `NtDesigner` and `ntdesigner`: main window, docks, New Form dialog, open,
   save, save as, recent files, form windows with the overlay; select, rubber band, move, resize, keyboard nudging, the
   grid and snapping; drag from the widget box and between forms; cut, copy, paste, delete, select all, raise, lower;
   Object Inspector; Property Editor with the plain types (strings, numbers, booleans, enums, flags, geometry, size
   policy); undo and redo; preview (`Ctrl+R`). From here on the program is dogfooded: its own dialogs become `.ui` files.
4. **Layouts.** Lay out horizontally, vertically, in a grid, in a form layout, in a splitter; break layout; adjust size;
   dropping into a layout with the insertion indicator; spacers; the layout properties (margins, spacing, stretch, row
   and column spans and minimum sizes); simplify grid; the red frame of a layout widget; the "no layout" marker in the
   Object Inspector.
5. **The remaining property editors**: font, palette, icon and pixmap, style sheet, rich text, string list, key
   sequence, cursor, locale, the translation sub-properties, dynamic properties, in-place text editing on the form.
6. **Containers and task menus.** Pages of `QTabWidget`, `QStackedWidget`, `QToolBox`, `QMdiArea`, `QWizard`; dock
   widgets; `QMainWindow` with the menu bar edited in place ("Type Here"), tool bars and the status bar; the item
   editors of `QComboBox`, `QListWidget`, `QTreeWidget` and `QTableWidget`; "Change objectName", "Morph into", "Promote
   to" with the promoted widgets dialog; "Go to slot" is left out (it belongs to an IDE).
7. **The other three modes and the bottom docks.** Signals and slots (drag an arrow, the connection dialog with
   "Show signals and slots inherited from QWidget", user-declared signals and slots of the form), the Signal/Slot
   Editor; buddies; tab order (click the numbers, the tab order list dialog); the Action Editor (actions, icons,
   shortcuts, drag an action to a menu or a tool bar); the Resource Browser and the `.qrc` editor.
8. **Plugins.** `QDesignerCustomWidgetInterface`, the collection interface, the extension manager with the four
   extensions named above, `QDesignerFormWindowInterface` and `QDesignerFormEditorInterface` as far as those need; the
   plugin path (`designer/` under the plugin directory and `QT_PLUGIN_PATH`), Help > About Plugins; `QUiLoader` loads the
   same plugins. Nt's own non-widget-box classes (`QChartView`, `QVideoWidget`, `QSvgWidget`, `QOpenGLWidget`, the
   location widgets) arrive as plugins of this kind, so `NtDesigner` does not link their modules.
9. **Finish.** Form settings dialog (layout defaults, include hints, `pixmapfunction`, the translation and
   `connectSlotsByName` switches), Preferences (grid, fonts, template paths), saved window state, the "file changed on
   disk" and "save changes?" prompts, backups after a crash, the guide page `doc/designer.h`, the README rows (Nt UI
   Tools, Nt Designer, `ntuic`), packages, the Windows build under Wine.

Milestones 0 to 2 are worth shipping without the rest. 3 and 4 together are the first version of the program that can
replace `designer` for a simple dialog; 5 to 7 are needed for real forms; 8 and 9 make it complete.

## Checking against Qt

- **Files.** Every test `.ui` is opened and saved by `ntdesigner --resave` (a test-only switch) and diffed with the
  input; the same files are saved by Qt's `designer` once, by hand, and kept as the expected text. A local script, not
  in `check.sh`, runs every `.ui` file found under the user's projects and `/usr/share` through `QUiLoader` and `ntuic`
  and through Qt's, and compares the dumped widget trees. Those files are not copied into the repository.
- **Pictures.** As AGENTS.md says for Fusion: one `.ui`, built with Qt's `uic` against Qt and with `ntuic` against Nt,
  both on `xcb` with Fusion, `QWidget::grab()`, compared. The same for the program itself: `designer -style Fusion`
  beside `ntdesigner -style Fusion`, dark and light, for the main window, the New Form dialog and each editor dialog.
- **Behaviour.** `tests/test_designer.cpp` drives the library on the offscreen platform with `QTest` mouse and key
  events on the overlay: drop a widget, move it, lay out, undo to clean, save, compare the text.

## Risks

- **The property audit is larger than it looks.** Some missing properties will turn out to be missing features, not
  missing declarations. Each one is either implemented or listed in the class's `\differences`, and Designer hides what
  the meta-object does not have, so the program is never ahead of the library.
- **Round-trip fidelity is observed, not specified.** The schema says what is valid, not which of several valid forms
  Qt writes. Expect a long tail of small differences (property order, which defaults are written, attribute order);
  the resave test is what finds them.
- **Drag and drop inside one program** carries milestones 3, 4, 6 and 7. `QDrag` exists; drag between two windows of
  the same process, drag pixmaps and drop on an overlay need a check on `xcb` before milestone 3 starts.
- **The widget box needs about 60 icons** and the tool bars about 30. They are drawn in the Nt icon style and go in
  `assets/icons`; no third-party material, so no approval is needed.
- **Size.** Qt's Designer is one of its largest programs. The order above is chosen so that stopping after any
  milestone leaves something that works.

## Status

Milestone 0 (2026-12-10), in the working tree, not committed:

* The audit program is `~/.cache/nt-check/propaudit` (`main.cpp` dumps properties, flags, defaults and enumerations,
  `build-nt.sh` builds it against a Nt build tree, `compare.py` diffs it with the Qt dump). Property differences went from
  99 missing, 61 type and 22 flag differences to 14, 1 and 3.
* `Qt` is now a meta-object namespace (`Q_NAMESPACE`, `Q_ENUM_NS`/`Q_FLAG_NS` for 101 enums and flags,
  `include/QtCore/qtmetamacros.h`), so `QMetaProperty::enumerator()` finds `Qt::Alignment` and the others;
  `QMetaProperty::typeName()` is the meta-type name (`QFlags<Qt::AlignmentFlag>`), `QMetaEnum::valueToKeys()` spells
  flags as Qt does (`AlignCenter`).
* About 95 `Q_PROPERTY` lines added in Qt's order, `RESET`/`FINAL`/`DESIGNABLE` corrected, `QAction::priority`,
  `QDockWidget::dockLocation`, `QTextBrowser::sourceType`, the `QFormLayout` resets, `QFrame::WinPanel`;
  enum values of `QLayout::SizeConstraint`, `QCalendarWidget::HorizontalHeaderFormat`, `QHeaderView::ResizeMode`,
  `Qt::AlignmentFlag` and the area masks follow Qt; `QVariant(80.0).toString()` is "80".
* Test: `tests/test_widgets_properties.cpp`.

Left from the audit, to decide as the form code needs them: `QTextEdit` is a `QPlainTextEdit` in Nt, so Qt's
`QTextEdit::*` properties resolve through the base class (and `QTextEdit::LineWrapMode` is the plain one);
`QDateTimeEdit::timeSpec`; `PasswordEchoOnEdit`; the default values that differ (about 30: `QLayout::spacing` 6 against
-1, `QGroupBox::checked`, `QToolBar::floating`, the item view scroll modes, `QDateTimeEdit::displayFormat`,
`QCalendarWidget::firstDayOfWeek`; they change what a saved form writes, not what it means); the `Qt::` subset enums
(`Key`, `WidgetAttribute`, `WindowType`, `BrushStyle`, ...).

Milestone 1, `QUiLoader` (2026-12-10), committed after milestone 0:

* `NtUiTools` (`include/QtUiTools/`, `src/uitools/`). The document tree is a generic one (`ui_dom_p.h`: tag,
  attributes, text, children) with a reader and a writer that gives back the bytes of a Designer file; the typed
  parts are read where they are used. This is simpler than the typed DOM of "Shape" above and loses nothing, since
  the writer keeps every element it does not know. `UiBuilder` (`uibuilder_p.h`) turns the tree into widgets with
  virtual `createWidget()`, `createLayout()`, `createAction()` and `createActionGroup()`; `QUiLoader` forwards to
  its own virtuals.
* Done: all widgets of the widget box that Nt has, the five layouts with margins, spacing, stretch, spans and
  alignment, spacers, properties of every type but `locale`, translations, containers (tab widget, tool box,
  stacked widget, scroll area, splitter, dock widget, MDI area, main window with menu bar, tool bars and status
  bar), actions and groups, items of combo boxes and list, tree and table widgets, header attributes, button
  groups, buddies, tab order, connections, promoted widgets.
* Checked against Qt: `~/.cache/nt-check/uidump` loads `.ui` files with Qt's `QUiLoader` and Nt's, dumps the widget
  trees and diffs them (`run.sh`). The 13 real forms on this machine (wpa_gui, ldmx, ToolX, bit monitor) load in
  both and agree on classes, names, items, layouts and set properties; what is left are library defaults (below).
* Test: `tests/test_uitools.cpp` with the forms in `tests/ui/`.
* Library differences the comparison shows, none of them in the loader: `QSpinBox` and a few other widgets have
  another default size policy (Preferred, Qt: Minimum), `QGroupBox` puts the title into its layout's margins,
  `QListWidget` makes row 0 current, the default `dragDropMode`/`selectionRectVisible` of list widgets, the view
  scroll modes (per pixel against per item), `QMainWindow` and `QToolBar` have layouts of their own class.

Milestone 2 (`ntuic`, `cmake/NtUic.cmake`, test `tests/test_uic.cpp`): done. `nt_wrap_ui()`, `nt_enable_autouic()` and the
`qt_wrap_ui()` shims work; the generated `setupUi()` builds the same tree as QUiLoader for the test forms. Not done: a
cross build has no host `ntuic` (`cmake/NtHostTools.cmake` knows only ntmoc, ntrcc and ntprotobufgen).

Milestone 3, the editor (2026-12-10): `NtDesigner` (`src/designer/`, public `QDesignerFormWindowInterface` only) and
`ntdesigner` (`tools/ntdesigner/`), tests `nt_designer_tests` and `nt_designer_app_tests`. The form is the `.ui` tree
itself: every edit changes the tree and the widgets that the builder made from it, so what the editor does not know is
written back as it was read. Done: form window with the overlay (select, rubber band, handles, move, resize, keys, drop
from the widget box, context menu), commands for insert, delete, geometry, property, rename and order, clipboard in
Designer's format, widget box, object inspector, property editor for plain types, main window with MDI, docks, New Form
dialog, recent files, preview. `--grab FILE` and `--select NAME` of `ntdesigner` make a picture of the window.
Left for later: dragging a widget into another container (reparent), dragging between forms, icons for the widget
box, a window frame around the form, and the dialogs of `ntdesigner` as `.ui` files (they are code; `ntuic` is only
built for the build machine, which is why they are not made with it yet).

Milestone 4, layouts (2026-12-10): `src/designer/formlayout.cpp`. Lay out horizontally, vertically, in a grid (edge
clustering), in a form layout and in a splitter, for selected widgets (a `layoutWidget` or `splitter` wrapper is made) or
for a container; break layout; adjust size; simplify grid; widget box categories Layouts and Spacers; the drop
indicator and drops into box, grid and form layouts; moving widgets into, out of and between layouts and containers;
layout margins, spacing and stretch in the property editor (resettable); the red frame of layouts; layouts, spacers and
the "no layout" marker in the object inspector; actions with Qt's shortcuts. A layout edit is one command that swaps the
whole tree. Left for later: selecting spacers (the selection is widgets only), minimum sizes of rows and columns in the
editor, and a layout edit that keeps the other widgets instead of rebuilding the form.

Milestone 5, part 1 (2026-12-10): dialog editors in the property editor for font, color, cursor, key sequence, string
list, pixmap and icon (double click the value or press Enter), written as Designer writes them (`font`, `color`,
`cursorShape`, `string`, `stringlist`, `pixmap`, `iconset`); in-place editing of the text of a widget (double click or
F2, Enter commits, Escape cancels). Left in milestone 5: palette, style sheet and rich text editors, locale (the form
builder does not read `locale` yet), dynamic properties, the translation sub-properties (`notr`, `comment`, `id`).

Milestone 5, part 2 (2026-12-10): palette editor (a table of the roles in the three groups, written whole), the
translation settings of strings (`notr`, `comment`: context menu of the property editor), multi-line editing of style
sheets and tool tips, dynamic properties (`stdset="0"`: add and remove in the context menu, edit in the editor).
Left from milestone 5: locale (the form builder does not read `locale` yet), the translation `id`, rich text with
formatting tools (the dialog edits the HTML as text), a palette editor with "detect from widget".

Milestone 6, part 1 (2026-12-10), in `formlayout.cpp`: pages of `QTabWidget`, `QStackedWidget` and `QToolBox` (insert
before and after, delete, move; the context menu of the container or of a page), "Edit Items..." for `QComboBox` and
`QListWidget`, "Morph into" for buttons, line and text edits, spin boxes and sliders, combo boxes, item views and
containers, "Promote to..." and "Demote" with the custom widgets of the form, "Change objectName...". Left in
milestone 6: pages of `QMdiArea` and `QWizard`, dock widgets, the "Type Here" editing of the menu bar of a
`QMainWindow`, tool bars and the status bar, the item editors of `QTreeWidget` and `QTableWidget` and icons in items,
the promoted widgets dialog (a list of promoted classes to choose from).

Milestone 6, part 2 (2026-12-10): the parts of a `QMainWindow` (create and remove the menu bar and the status bar,
add tool bars, add menus and actions to a menu: context menu of the window) as model edits. Left in milestone 6: the
"Type Here" editing in place on the menu bar (the menus are added by a dialog for now), the action editor (milestone
7), dock widgets, `QMdiArea` and `QWizard` pages, the item editors of `QTreeWidget` and `QTableWidget`, and the
promoted widgets dialog.

Milestone 6, part 3 (2026-12-10): dock widgets of a main window, the column and row headers of `QTreeWidget` and
`QTableWidget` ("Edit Columns..." and "Edit Rows..."). Left in milestone 6: the "Type Here" editing in place on the
menu bar, `QMdiArea` and `QWizard` pages (the form builder has no wizard pages yet), the items of tree and table
widgets and icons in items, the promoted widgets dialog.

Milestone 7, part 1 (2026-12-10), `formedit.cpp` and `signalsloteditor.cpp`: the model of the other modes as edits of
the tree: connections (add, delete, the signals and slots of a widget with the "inherited from QWidget" switch),
buddies (`buddy` as `cstring`), the tab order (`tabstops`). The Signal/Slot Editor dock (a table with Add, Change and
Delete and the connection dialog), "Set Buddy" in the context menu of a label, "Edit Tab Order..." as a list dialog.
Milestone 7, part 2 (2026-12-11): the modes on the form (`EditMode`: widgets, signals/slots, buddies, tab order; F3 to
F6, in the Edit menu and the Edit tool bar). In the connection mode a drag from a widget to another opens the
connection dialog and the existing connections are drawn as arrows; in the buddy mode a drag from a label to a widget
sets the buddy and the buddies are drawn as green arrows; in the tab order mode the widgets carry numbered circles and
a click puts a widget at the next place (one undo step each). Escape leaves a mode. Left in milestone 7: user-declared
signals and slots of the form (`<slots>`), the Action Editor, the Resource Browser and the `.qrc` editor.

Milestone 7, part 3 (2026-12-11): the signals and slots that the form declares (`<slots>`: "Slots..." in the Signal/Slot
Editor, offered by the connection dialog for the main widget) and the Action Editor (`actioneditor.cpp`, a dock: New,
Edit with name, text, tool tip, shortcut, icon and checkable, Delete, Add to a menu or tool bar; renaming follows into
the menus). Left in milestone 7: the Resource Browser and the `.qrc` editor, dragging an action onto a menu on the form.

Milestone 7, part 4 (2026-12-11): resources. `qrcfile.cpp` reads and writes .qrc files (prefixes, files, aliases);
the form lists collections in `resources` (add, remove, `resolveResource()` finds the file of a resource name); the
Resource Browser dock shows them as a tree with New, Add, Edit (a table of prefix, file and alias) and Remove, and the
image dialogs of the property editor offer the resources of the form next to "Choose File...". Not done: the form
builder does not register the collections, so a resource name in a pixmap property shows an image only if the program
has compiled the collection in (as `QUiLoader` itself). Left in milestone 7: dragging an action onto a menu on the form.

Milestone 8, part 1 (2026-12-11): custom widget plugins. `include/QtUiPlugin/customwidget.h` has
`QDesignerCustomWidgetInterface` and `QDesignerCustomWidgetCollectionInterface` (installed with Nt UI Tools); NtDesigner
has `QDesignerFormEditorInterface` (only `topLevel()`). `UiPluginScanner` (`uiplugins.cpp`, NtUiTools) loads the
libraries of a folder with `QPluginLoader`; `QUiLoader::addPluginPath()` uses it, so `createWidget()`, `availableWidgets()`
and `load()` know the plugin widgets. In Designer, `PluginManager` looks in `designer/` of every library path and of
`QT_PLUGIN_PATH`, calls `initialize()`, registers the classes with `UiBuilder::registerWidgetClass()` (so forms build,
save and reload with them, and their `Q_PROPERTY`s show in the property editor), lists them in the widget box by group,
and makes containers (`isContainer()`) accept drops. Help > About Plugins lists them and the load errors. The test
plugin is built as a module (`tests/plugins/designerplugin.h`). Left in milestone 8: `domXml()` (default properties and
size of a dropped widget), the extension manager (task menu, container, property sheet and member sheet extensions),
the non-widget-box classes of Nt (`QChartView`, `QVideoWidget`, `QSvgWidget`, ...) as plugins, `Qt6::UiPlugin` as a
CMake target.

Milestone 8, part 2 (2026-12-11): `domXml()` gives a dropped plugin widget its properties and the size of its geometry
(`applyPluginDefaults`). The extension manager: `include/QtDesigner/extension.h` has `QExtensionManager`,
`QExtensionFactory`, `QAbstractExtension*` and `QDesignerTaskMenuExtension` with `qt_extension<T>()`; the editor core
owns the manager and the form's context menu adds the task actions of the current widget. Left: the container,
property sheet and member sheet extensions, Nt's own classes as plugins, `Qt6::UiPlugin` as a CMake target.

Milestone 9, part 1 (2026-12-11): the main window saves its geometry, dock and tool bar state, and the grid settings
on close and restores them at start; Settings > Preferences has the grid size, its visibility and snapping. Form > Form Settings (part 2) edits the
author, comment, export macro, pixmap function, layout default and function, and include hints, in the file's order, as
one undo step (`FormWindow::formSettings()`). Left in 9: the translation and `connectSlotsByName` switches, `doc/designer.h`, README rows, packages.

Milestone 7, part 5 (2026-12-11): a row of the Action Editor is dragged onto a tool bar, a menu, or a title in the menu bar
of the form (`ActionMimeType`; the target is framed while the mouse is over it) and the action is added there.

Milestone 9, part 3 (2026-12-11): a form whose file another program changed is offered a reload (a
`QFileSystemWatcher` in the main window; nothing is asked when the file holds what the form holds, as after its own save;
`DesignerMainWindow::reloadIfChanged()`, with a prompt that tests replace).

Milestone 9, part 4 (2026-12-11): backups after a crash. Every half minute the forms with unsaved changes are written to
`<cache>/ntdesigner-backups/<pid>-<n>.ui` with a `.txt` naming the file they came from; a saved or closed form loses its
backup. At start `restoreBackups()` opens what a dead process left as forms with unsaved changes, under their old file
name (backups of a running process are skipped; /proc tells on Linux).

Milestone 6, part 4 (2026-12-11): the promoted widgets dialog (Form > Promoted Widgets): the classes the form promotes with
their base, header (global ones in angle brackets) and how many widgets use each, adding a class for a base and a header,
removing an unused one (`promotedClassList()`, `addPromotedClass()`, `removePromotedClass()`).

Milestone 6, part 5 (2026-12-11): the item editors of `QTreeWidget` (columns from Edit Columns; items in place, new item, new
child, delete) and `QTableWidget` (the cells in a grid the size of its rows and columns): context menu Edit Items, in the
model `treeItems()/setTreeItems()` and `tableCells()/setTableCells()`; the other properties of items that stay in place
are kept.

Milestone 6, part 6 (2026-12-11): `QWizard` and `QWizardPage` in the form builder (pages are added in order, `currentId` is set
after them) and in the editor: pages are inserted, deleted and moved like those of a tab widget, a wizard page takes
widgets and layouts, and the New Form dialog lists Wizard and Wizard Page (a wizard starts with two pages).

Milestone 5, part 4 (2026-12-11): the locale property (`<locale language= country=/>`, read by the form builder and written and
edited by the property editor with a language and a territory list; names come from the readable names of the
enumerations, `uilocale_p.h`), and the translation attributes `extracomment` (comment for the translator) and `id` in
the context menu of a text property, with the old comment now called Disambiguation, as in Qt.

Next: the rest of milestones 8 and 9.

Fixes after milestone 8 part 1: the About box shows the Nt logo and the version; a form layout is built with its
items in row order (a drop into a gap left a row out of range); `QDrag::exec` ends the drag when a mouse move
arrives with no button held (a lost release would otherwise wait for ever); `testDragOut` drags a widget out of a
layout with window-level mouse events.

Speed (2026-12-11): dragging in a big form was slow because the overlay drew the grid one point at a time through a
clip region (100 ms to 1.7 s a paint on a scaled screen); the dots are now copied from a cached image, a drag
repaints only the old and new highlight, and the moved widgets are no longer hidden on each move.
`NT_DESIGNER_PROFILE=1` prints the number and time of overlay paints and drop tracking once a second.

Milestone 6, "Type Here": the menu bar on the form shows a gray "Type Here" after the last menu. A double-click there
edits a new menu title in place (`FormWindow::editMenuTitle`, adds the menu through `addMenu`); a double-click on a
menu title renames it. Left in milestone 6: the pages of `QMdiArea`.

Milestone 6, `QMdiArea`: the sub-windows are pages (`PageKind::Mdi`): the context menu inserts, deletes and reorders
them, and a new one is a 200x120 `QWidget`. Milestone 6 is done.

Milestone 9, Form Settings: the dialog has the translation switch (`idbasedtr`) and the `connectSlotsByName` switch
(`connectslotsbyname="false"`), both attributes of `<ui>`; they are written only when they differ from the default.

Milestone 8, task menu extension: a double click on a widget runs `preferredEditAction()` of its
`QDesignerTaskMenuExtension` before the in-place text editor. The container, property sheet and member sheet
extensions are still not declared.

Milestone 5, rich text: the property editor edits `toolTip`, `whatsThis` and `statusTip` in a rich text dialog (bold,
italic, underline, colour and alignment tools over a `QTextEdit`, and a Source tab with the HTML). Not covered by a
test: the dialog is modal and the editor has no hook for it. Left from milestone 5: "detect from widget" in the palette
editor.

Milestone 8, Nt's own classes: `tools/ntdesigner/ntwidgets.cpp` gives the widget box `QSvgWidget`, `QChartView`,
`QVideoWidget`, `QGeoMapWidget` and `QOpenGLWidget` (group "Nt Widgets") as built-in custom widgets, for the modules
that this build has (`PluginManager::addBuiltIn`). They are linked into the program, not into `NtDesigner`, which
keeps its dependencies. Left in milestone 8: the container, property sheet and member sheet extensions and the
`Qt6::UiPlugin` CMake target.

Milestone 8, `Qt6::UiPlugin`: an interface target (`NtUiPlugin`, aliases `Nt::UiPlugin` and `Qt6::UiPlugin`) with the
include directory of `QtUiPlugin` and a link to `NtWidgets`; it is exported with the `UiTools` component
(`cmake --install --component NtUiTools` writes `Nt6::UiPlugin` into `Nt6UiToolsTargets.cmake`). Left in milestone 8:
the container, property sheet and member sheet extensions.

Milestone 8, container extension: `QDesignerContainerExtension` (`count`, `widget`, `currentIndex`, `addWidget`,
`insertWidget`, `remove`). A widget with one is a page owner (`PageKind::Plugin`): the context menu inserts, deletes and
reorders pages, which are plain child widgets of the form model, and `UiBuilder::setChildAdder` makes the builder add
them with `addWidget()` when the form is built. `QDesignerFormEditorInterface` unsets the manager when it is destroyed.
Left in milestone 8: the property sheet and member sheet extensions.

Milestone 9, Windows: `ntdesigner.exe` cross builds with `cmake/nt-mingw-w64.toolchain.cmake` (as a target of
`tests/windows`; the build needed `-DNT_FREETYPE_SOURCE_DIR=` while savannah was down) and runs under Wine: it loads
`dialog.ui` and draws the whole window (`--grab x.bmp`; PNG needs zlib, which that cross build does not have, and text
needs fonts in the Wine prefix). Two changes came from it: the location and multimedia widgets are not linked on Windows
(no Nt Network), and `QFileSystemWatcher` now exists there as a polling engine (`QT_NO_FILESYSTEMWATCHER` is no longer
defined; `tests/windows/core.cpp` tests it under Wine). Milestone 9 has nothing left but packages for Windows (the
installer) and the `--grab` check against real Windows.

Milestone 8, property sheet extension: `QDesignerPropertySheetExtension` with Qt's members. `propertiesOf()` asks it: the
properties with `isVisible()` false are left out of the editor (`objectName` stays) and `propertyGroup()` gives the
group. Properties that only the extension has are not listed (the editor and the model work on meta-object
properties). Left in milestone 8: the member sheet extension, which only the code view of Qt's Designer used.

Icons (2026-12-12): the widget box has an icon drawn for every class (`assets/designer-icons/`, written by
`make_icons.py` in the Nt palette: teal bodies, neon highlights, white marks; 48 classes, including the widgets of
Nt's own modules and `QWizard`), compiled into `NtDesigner` as resources and drawn with Nt SVG. The actions of the
program have icons of the Nt icon font tinted by role (File, Edit, Layout, Mode, Primary, Danger; each in a dark and a
light colour; a checked mode sits on a teal tile; the colours are in `roleColor()` in `mainwindow.cpp`). The three
bottom editors are tabs of one dock, as in Qt's Designer (the window state has version 2), and the buttons of the
resource browser, the action editor and the signal/slot editor have margins and spacing. Left: Qt's box also lists
horizontal and vertical variants of the scroll bar, slider and line, and a Qt-style icon for the form's own widgets.
