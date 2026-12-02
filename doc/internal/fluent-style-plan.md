# A Fluent style for Nt Widgets on Windows

Status: first stage built (2026-12-02): tokens (`qfluenttheme*`), `QFluentStyle` (`qfluentstyle*`) under the keys
`windows11` and `Fluent`, default on the `windows` platform, `tests/test_fluent.cpp`, `doc/fluent.h` with pictures, and
the Windows platform of step 0 (see `doc/windows.h`; run under Wine only). Steps 3-5 (Mica/Acrylic, navigation, motion),
the item view selections (they need hooks as NtAdwaita has) and high contrast are not done: see "Closing the gaps" at the end for the plan. Not part of 6.0.x. Companion to `glass-style-plan.md` and
`material3-expressive-design.md`.

## Goal

The Windows 11 look (Microsoft's Fluent Design System, Fluent 2 as in WinUI 3) for Qt Widgets applications on
Windows, without changes to the application. Qt 6.7 and later ship this as the style `"windows11"`, so the key is
the same and a Qt application that asks for it gets it from Nt:

```cpp
QApplication::setStyle("windows11");   // the default on Windows 11; "Fluent" is accepted as well
```

With Material 3 (Android) and Glass (iOS) this gives each target its native look from one source, and Fusion stays
the neutral fallback on Linux.

## Decisions

- **Name.** The style key is `"windows11"`, Qt's. Qt's `QWindows11Style` is a plugin class, not public API, so Nt's
  class is the private `QFluentStyle` (`src/widgets/qfluentstyle*.cpp`), created by `QStyleFactory`. "Fluent" is a
  second key. No Microsoft logos or branding in the docs or the style.
- **Desktop first, not touch first.** Fluent's standard density: controls 32 high (24 in compact density), mouse and
  keyboard, hover states everywhere, a visible focus rectangle. Touch works through larger hit areas only where
  WinUI has them (sliders, toggles).
- **Design values.** Numbers come from the public Fluent 2 and WinUI documentation and from Microsoft's
  `microsoft/fluentui` and `microsoft/microsoft-ui-xaml` repositories, which are MIT. Only numbers are taken (radii,
  sizes, opacities, colour ramps, durations, easing curves), each with its source in a comment, as the Material
  tokens do; no code or resource files are copied. Copying MIT files would still be third-party material with its
  own notice, so it would need approval and `third_party/`.
- **Fonts and glyphs.** Segoe UI Variable and Segoe Fluent Icons come with Windows and may not be shipped. On
  Windows the style uses them from the system (as Qt's windows11 style does for chevrons, check marks and caption
  buttons); off Windows, for tests and for an application that forces the style on Linux, it falls back to the
  default sans-serif and draws its glyphs as paths. The Fluent System Icons (MIT) would make a good optional package
  like `nt6-material-symbols`, only with approval and never in Nt Widgets.
- **Shared code.** `QFluentStyle` derives from `QCommonStyle` and uses the style-neutral helpers planned in
  `glass-style-plan.md` (`qtouchstyle_p.h`: the spring solver, `paintIcon()`, the widget hooks as virtuals on a
  private base). Its in-app Acrylic uses the blur of `qglass_p.h` without the lens.
- **Shared vocabulary.** The `material*` properties map to their Fluent role where one exists (table below), so the
  same application gets a sensible desktop look; Fluent-only choices are `fluent*` properties.

### Role mapping (Material property → Fluent drawing)

| Material                                   | Fluent (WinUI control)                                       |
|--------------------------------------------|--------------------------------------------------------------|
| `materialButton` filled / tonal, outlined / text | accent button / standard button / subtle button        |
| `materialButtonGroup` = connected          | segmented control                                             |
| `materialSwitch`                           | toggle switch                                                 |
| `materialToolBar` = appBar                 | command bar under a title bar of Mica                         |
| `materialTabBar` = navigationRail / navigationBar | `NavigationView` left pane (compact or expanded) / top   |
| `materialTabBar` = secondary               | `TabView` (browser-like tabs on the title bar)                |
| `materialSheet` = drawer / bottom          | navigation pane overlay / content dialog                      |
| `materialStatusBar` = snackbar             | `InfoBar`                                                     |
| `materialTextField` = search               | `AutoSuggestBox` with a magnifier                             |
| `materialCard`                             | card (Layer fill, 1 stroke, corners 8)                        |
| `materialChip`                             | subtle toggle button                                          |
| `materialProgress` loading / circular / wavy | `ProgressRing` / `ProgressRing` / `ProgressBar`             |
| `materialBadge`                            | `InfoBadge`                                                   |

## Look

- **Materials.** Mica for the window background (tinted by the desktop wallpaper), Mica Alt behind tabbed title
  bars, Acrylic for flyouts, menus and tooltips. On Windows 11 22H2 and later the platform asks DWM for them
  (`DWMWA_SYSTEMBACKDROP_TYPE`: main window, tabbed, transient) and the style leaves those areas transparent; DWM
  does the blur, so it costs Nt nothing. Older Windows, Linux and inactive windows get Fluent's solid fallback
  colours. Reduce Transparency (Windows' "Transparency effects" off) gives the same fallback.
- **Colour.** Light and dark themes from the system (`AppsUseLightTheme`), the accent colour and its light and dark
  ramps (three steps each way) from the system, High Contrast themes honoured by using the system colours as they are.
- **Shape.** Corners of 4 on controls, 8 on cards, flyouts, dialogs and windows (DWM rounds top-level windows
  itself; `DWMWA_WINDOW_CORNER_PREFERENCE` for popups). Strokes of 1 with the elevation gradient (a darker bottom
  edge on controls, lighter on accent buttons), and shadows by elevation for flyouts (16) and dialogs (64).
- **Type.** The Fluent ramp: caption 12, body 14, body strong 14 semibold, subtitle 20, title 28, title large 40,
  display 68, scaled by the system text size setting.
- **Controls.** Buttons 32 high with 11 × 5 padding; check boxes and radio buttons of 20 whose glyph grows on hover
  and shrinks on press; toggle switch 40 × 20 with a knob that stretches while pressed; slider with a thumb of 20 and
  an inner dot that grows on hover; text boxes with an accent line of 2 at the bottom when focused; combo boxes that
  open their list over the current item; menus and context menus in Acrylic with 4 inset rows; tooltips; scroll bars
  that are thin lines until hovered; lists and trees with a pill of 3 × 16 at the left of the selected row; tab views;
  `QCalendarWidget` as the calendar view; focus rectangles of 2 (outer) and 1 (inner) for keyboard focus only.
- **Motion.** WinUI's durations (83, 167, 250, 333 ms) and its easing curves (fast out slow in, and the soft spring
  of the toggle and the navigation indicator); the selection pill slides between rows and navigation items. Windows'
  "Animation effects" off turns motion off.

## Steps

0. **Windows port.** Nt Core already has `_WIN32` paths in places; Nt has no Windows GUI platform yet.
   - Build: MSVC and clang-cl in CI (`windows` runner), `check.sh` gains a Windows job or a PowerShell twin for the
     build and tests; MinGW cross builds from Linux as a quick check where they cost little.
   - QPA platform `src/gui/platforms/windows`: Win32 windows with per-monitor DPI awareness v2, the raster backing
     store flushed with `UpdateLayeredWindow` or a DIB section (DirectComposition later for transparency with Mica),
     mouse, pointer (pen, touch), wheel, keyboard and IME (TSF or IMM32 first), clipboard, cursors, screens, dark mode
     and accent from the registry / `UISettings`, WGL and Vulkan surfaces (`VK_KHR_win32_surface`).
   - Title bar: Mica extended into a custom title bar (`DwmExtendFrameIntoClientArea`), with `WM_NCHITTEST` answering
     `HTMAXBUTTON` over the maximise button so Snap Layouts appear.
   - Packaging: `qt_add_executable` makes a `WIN32` executable with a manifest (DPI awareness, Common Controls 6, UTF-8
     code page); MSIX packaging later.
1. **Theme.** Colour tokens light, dark and high contrast with the accent ramps, type ramp, radii, strokes,
   elevations; system hints read through the platform (stubbed off Windows).
2. **Style: the common controls** (above), with Mica and Acrylic as fallbacks first so the whole style is testable on
   Linux offscreen.
3. **Materials through DWM.** Backdrop types per window, transparent areas in the backing store, popups with Acrylic,
   window corners, the custom title bar with Snap Layouts.
4. **Navigation and bars.** `NavigationView` (left, left compact, top) from the tab bar mapping with the moving
   selection indicator, command bar, `InfoBar`, `TabView`, content dialogs with WinUI's button order (primary,
   secondary, close; `SH_DialogButtonLayout` = `WinLayout`).
5. **Motion** with the shared solver and the WinUI curves.
6. **Example.** The same application as the glass plan's `touch/` example, built on Windows, showing that one source
   gives Material on Android, Glass on iOS and Fluent on Windows. `doc/fluent.h` describes the style and its
   differences from Qt's windows11 style.

## Testing

- `tests/test_fluent.cpp`: every control in light, dark and high contrast, hover, press and focus states by pixel
  numbers, the property mapping, and the solid fallbacks; runs on Linux offscreen (guard text pixels where CI lacks
  FreeType).
- On the `windows` runner: the platform smoke test, DPI changes between monitors (simulated), Mica requested on
  Windows 11 (checked through `DwmGetWindowAttribute`), and a comparison of control sizes with Qt's windows11 style
  where Qt is at hand.

## Open points

- A Windows machine or runner for the port (CI only is enough to start).
- Whether Windows 10 should get Fluent with solid fallbacks or the older Windows look (Qt gives it `windowsvista`).
- Fluent System Icons as an optional package (MIT, needs approval).
- Compact density as a property or as Qt's `QStyle::PM_*` answers only.

## Closing the gaps (plan of 2026-12-02)

The first stage (`doc/fluent.h`, "What Is Missing") leaves six gaps. This section says how to close each, in what order,
what it depends on, and where it can be verified. Sizes are S (a day or two), M (a week), L (more); they are guesses.

### What can be done on Linux, and what needs Windows

Nearly everything is drawing and widget behaviour, which the offscreen platform tests by pixels, as `tests/test_fluent.cpp`
does, and the offscreen platform already has the desktop hooks (`desktop.accent`, `highContrast`, `reducedMotion`,
`animations`) to simulate Windows' settings. Only two things need a Windows 11 machine
(`windows-machine-setup.md`): the **DWM backdrop** (Mica, and Acrylic of top-level windows) and the **custom title bar**,
because Wine implements neither. Segoe UI Variable needs the font file, which only Windows has, but the code for variable
fonts can be written and tested with any variable font.

So the order is: Phase A first, all on Linux; Phase B when the machine is there.

### Phase A: on Linux

**A1. Selections of item views (M). Done 2026-12-02** (`qitemviewstyle_p.h`: `QItemViewStyleHooks` and `itemViewStyle()`, used
by NtAdwaita and Fluent; pill, subtle fill, rows of 40 for `navigationDrawer`; `testSelections()`). The leftover (the current row of a list was outlined by the list itself in the highlight color) was done with the calendar, below: `focusFromStyle()`. The views, the delegate and the list widgets ask `QNtAdwaitaStyle` through
`QtPrivate::ntAdwaitaStyle(style())` at 23 places (`qstyleditemdelegate.cpp`, `qlistview.cpp`, `qlistwidget.cpp`,
`qtreeview.cpp`, `qtableview.cpp`, `qtablewidget.cpp`, `qframe.cpp`). Make those a small private interface,
`QtPrivate::ItemViewStyle`, with `drawSelectedRow()`, `sidebarRowHeight()`, `sidebarPadding()`, `sidebarBackground()` and
`drawFrame()`, implemented by NtAdwaita and Fluent, and one function `itemViewStyle(const QStyle *)` that sees through
`QProxyStyle`, as `ntAdwaitaStyle()` does. The sites change mechanically; NtAdwaita keeps its behaviour (its tests, which
cover them, must not change). Fluent then draws what WinUI has: a subtle fill (`subtleHover`, `ControlFillColorSecondary`)
behind the row with the text unchanged, and a pill of the accent, 3 by 16, at the left edge of the selected row; the
selected row of a table has the fill without the pill; text selection in fields stays the accent. The palette highlight then
stays the accent for text selection only. *Do this when no other session is editing the view files.* Tests: pixels of a
selected row in a list, tree and table, light and dark; NtAdwaita's tests unchanged.

**A2. Motion (M). Done in part 2026-12-02**: the fills of buttons, the check mark, radio dot, switch, slider dot, scroll bar,
progress value and busy bar (`animated()` in `qfluentstyle.cpp`, `testMotion()`). Not as written below: the durations of WinUI
(83, 167, 333 ms) are *springs* of stiffness 6400, 1600 and 400, which are at rest after about 6.6 / sqrt(k) seconds, so
the `Animator` needed no timed channel and a turn on the way keeps its speed. Then menus and tool tips (a fade of 167 ms, an opacity effect that is
removed) and the line of the top navigation (one line that slides from tab to tab: the tab is drawn in its own coordinates, so the
bar position is `painter->transform().dx()`; the option has neither the tab's text nor its index here). Not done, and why: the
selection pill sliding between the rows of a list (a list paints row by row, each inside its own rectangle), a slide for the
opening menu, and the focus line of fields.
Original text: `qstylemotion_p.h` has the `Animator` with springs, which NtAdwaita uses. WinUI uses durations and
easing curves, so add a timed channel to the `Animator` (a duration, a cubic Bézier) beside the spring one, and give Fluent
the constants of WinUI: durations 83, 167, 250 and 333 ms, the curves "fast out, slow in" (0, 0, 0, 1) and "soft dismiss";
and the spring of the switch knob and the navigation indicator. What moves: the fade of hover and press fills (83 ms), the
knob of a switch and its stretch, the dot of a radio button and of the slider thumb, the check mark drawn as a stroke, the
busy progress bar (two pieces that chase each other, instead of dashes), the selection pill of A1 sliding between rows,
and menus that open (167 ms). It all honours `platformAnimationsEnabled()` (Windows' "Animation effects") and goes off for
`platformReducedMotion()`; `motionSlowdown` lets sanitizer builds test it. Tests: a value part of the way at a time, and none
of it with animations off. Update `fluent.h` ("nothing is animated").

**A3. High contrast (M). Done 2026-12-02** (`QHighContrastColors`, `QPlatformIntegration::highContrastColors()`, the
`FluentColors::highContrast` set in `qfluenttheme*`, `WM_SYSCOLORCHANGE` and `SPI_SETHIGHCONTRAST` in the Windows
platform; `testHighContrastTokens()` and `testHighContrastDrawing()`). Still needed: a look at the four real themes of
Windows 11 (Aquatic, Desert, Dusk, Night sky) on the machine; the tests use the classic black and white ones and two made
up. The palette must be the system's colors, as Windows' high contrast themes define them, not
Fluent's. Add `QPlatformIntegration::highContrastColors()` returning the eight roles of Windows (`COLOR_WINDOW`,
`COLOR_WINDOWTEXT`, `COLOR_GRAYTEXT`, `COLOR_HOTLIGHT`, `COLOR_HIGHLIGHT`, `COLOR_HIGHLIGHTTEXT`, `COLOR_BTNFACE`,
`COLOR_BTNTEXT`), implemented for Windows with `GetSysColor()` (and `WM_SYSCOLORCHANGE` and
`SPI_SETHIGHCONTRAST` reported through `handleDesktopSettingsChange()`), and for the offscreen platform from `desktop`. In
`QFluentStyle`, when `platformHighContrast()`: no translucent colors, edges of 2 pixels in `BTNTEXT` (`GRAYTEXT` when
disabled), the accent buttons in `HIGHLIGHT` with `HIGHLIGHTTEXT`, focus in `HOTLIGHT`, no shadows. Tests: every pair of text
and background at 7:1 for four invented high contrast themes (black, white, and the two colored ones of Windows), and no
alpha in what is drawn. Real Windows is needed once, to look at the four themes (Settings, Accessibility, Contrast themes).

**A4. The type ramp (S). Done 2026-12-02** (`fluentFont()`, `FluentTextRole`, `QPlatformIntegration::textScaleFactor()`, the
property `fluentText` of a `QLabel` read when it is polished; `testTypeRamp()`; the picture `type`). The sizes are in
proportion to the body font of the application, which resolves the plan's question in favor of the desktop font for the
ramp; whether *controls* follow WinUI's 14 pixels is still open (decision 1 below). WinUI's ramp: caption 12, body 14, body strong 14 semibold, subtitle 20 semibold, title 28
semibold, title large 40 semibold, display 68 semibold, in pixels, scaled by the user's text size (`SPI_GETTEXTSCALEFACTOR`,
a platform hook `textScaleFactor()`). `QtPrivate::fluentFont(const QFont &base, FluentTextRole)` as `ntAdwaitaFont()`;
a `QLabel` with the property `fluentText` (`"title"`, `"subtitle"`, ...) takes it when polished. The body of the
application stays the font of the desktop (Segoe UI 9 points is 12 pixels, WinUI's 14 is for its own controls), unless the
program asks for density: decide in A5 whether controls follow WinUI's 14 pixels. Tests: sizes and weights per role,
scaling.

**A5. The bars and dialogs, as styles of widgets that Qt Widgets has (L, in pieces). Done 2026-12-02: the left pane (with A1), the
top navigation, the command bar (flat tool buttons, text beside the icon, no handle) and the InfoBar (`fluentInfoBar`, severity
colors, icons, room in the margin); `testBars()`, the picture `bars`; and the content dialog (`QItemViewStyleHooks::drawDialog()`,
which `QDialog::paintEvent()` asks: a lighter body and a footer behind the `QDialogButtonBox`; `testDialog()`). Then the calendar (`drawCalendarDay()`
hook; discs; `testCalendar()`) and the focus outline of list widgets, tables and the calendar from the style
(`focusFromStyle()`), which closes the A1 leftover. The names of the days are regular (`calendarDayNamesBold()`). Footer buttons now have a width of 110 at least. Not done, and not for a style to do: the dimming behind a modal dialog (decision 2: the
platform would have to put a layer over the window below), the compact and header forms of the pane, a close button and action for
the InfoBar, and TabView's tab drag and overflow button, which are behavior that Qt's classes do not have.** Qt Widgets has no
NavigationView, CommandBar or InfoBar, and Nt keeps its API to Qt's, so these are looks of existing classes, selected by the
dynamic properties that the Material and NtAdwaita styles read, so one program gets the right look on each platform:

| WinUI | Widget | Selected by | Look |
|---|---|---|---|
| `NavigationView`, left pane | `QListWidget` or `QListView` | `materialList` = `navigationDrawer` (as NtAdwaita's sidebar) | rows of 40, icon and text, the pill of A1 sliding (A2), a header row; compact: icons only, 48 wide, when narrower than 120 |
| `NavigationView`, top | `QTabBar` | `materialTabBar` = `navigationBar` | text tabs with the accent line of 3 under the selected one |
| `TabView` | `QTabBar` | default, `materialTabBar` = `secondary` | exists (the tabs of the first stage); add the close glyph on hover and drag to reorder (`setMovable`) |
| `CommandBar` | `QToolBar` | `materialToolBar` = `appBar` | flat subtle buttons, labels beside the icon, a vertical divider, the overflow `...` button |
| `InfoBar` | `QFrame` (or `QStatusBar`) | `fluentInfoBar` = `informational`, `success`, `warning`, `error` | a card tinted by severity, an icon, a close button; `drawFrame()` of A1 |
| `ContentDialog` | `QDialog`, `QMessageBox` | all dialogs, `SH_DialogButtonLayout` (done) | a card of 8, the title 20 semibold, a footer of a darker fill with equal buttons, the primary one accent; see the decision below |
| `CalendarView` | `QCalendarWidget` | `QCalendarWidget` | month header with chevrons, day cells as circles: today ringed in the accent, the selection filled; needs a few style hints (`SH_CalendarCellRadius` and the like) that `qcalendarwidget.cpp` reads |

Order inside A5: navigation (needs A1), command bar, info bar (needs A1's `drawFrame()`), content dialog, calendar.
Each gets a scene in `render_styles` (the pictures of `fluent.h`) and pixel tests.

**A6. In-app Acrylic (M, not S: see the end of this item). Done 2026-12-02** (`fluentAcrylic()` in `qfluenttheme.cpp`,
`captureBackdrop()` and `paintPopover()` in `qfluentstyle.cpp`, `QPlatformIntegration::transparencyEnabled()`, the Windows
registry value `EnableTransparency`; `testAcrylic()`). As the note below says, the backdrop comes from `render()` of the host with
the popup excluded, not from `QWidget::backingStore()`, which is a stub that returns null; `render()` leaves out a child with
`hiddenExplicitly`, and ignores `updatesDisabled`, which the first try used and which made the menu blur its own solid self. Menus, tool tips and flyouts are child widgets inside the application window in Nt, so DWM
cannot give them Acrylic: a CPU version does. Snapshot the window's backing store behind the popover, blur it (a box blur
approximating a Gaussian of 30), tint it with `AcrylicBackgroundFill` and add 2% noise, as the Acrylic recipe says. A shared
helper with the planned `qglass_p.h` of the glass plan if that exists by then. Off for `platformTransparencyEnabled()`
(Windows' "Transparency effects") and for high contrast, where the solid `popover` color stays. Tests: the pixels differ from
the solid color and stay inside the rectangle; the cost of a menu opening (it must be a few milliseconds).

*What makes it more than a day or two (found 2026-12-02):* the picture to blur is what is *behind* the popover, and it has to be
taken before the popover's first paint, or the popover would blur its own pixels. `QWidget::backingStore()` gives the window's
pixels, so the style takes the snapshot when the menu or tool tip is shown (an event filter on `QEvent::Show` in
`QFluentStyle`, keyed by widget and dropped on hide), blurs and tints that copy once, and `PE_PanelMenu` / `PE_PanelTipLabel`
paint the cached copy, clipped to the rounded rectangle. Open questions: the window may change behind a popover that stays open
(a progress bar moves: the copy goes stale, which WinUI's own in-app Acrylic accepts), the snapshot's device pixel ratio, and
that `grab()` on the window must not be used for this, as it would paint the popover and recurse.

### Phase B: needs a Windows 11 machine

**B1. Mica and Acrylic of top-level windows (L; start with a spike).** `DwmSetWindowAttribute(DWMWA_SYSTEMBACKDROP_TYPE)`
with `DWMSBT_MAINWINDOW` (Mica), `DWMSBT_TABBEDWINDOW` (Mica Alt, for windows with tabs in the title bar) and
`DWMSBT_TRANSIENTWINDOW` (Acrylic, for separate popup windows such as an undocked menu). The window must be able to show
what is behind it where the style paints nothing, which a GDI backing store without alpha cannot. Candidates, to be tried
in this order on the machine: (1) `DwmExtendFrameIntoClientArea` with margins of -1 and a backing store that is painted black
where the backdrop should show (cheapest, text antialiasing on it is wrong); (2) an ARGB32 premultiplied DIB section copied
with `UpdateLayeredWindow()` (what Qt does for translucent windows; per-pixel alpha, slower, no per-monitor flicker
problems to be tested); (3) DirectComposition with a swap chain (fastest, a new dependency on D3D11). The result decides the
`QWindowsBackingStore` format. Public surface: `Qt::WA_TranslucentBackground` on the top-level widget as Qt has it, a
property `fluentBackdrop` (`"mica"`, `"micaAlt"`, `"acrylic"`, `"none"`) read by the style, which then leaves
`Window` unpainted in that window, and the fallback to the solid color for an inactive window (WinUI's Mica turns
solid when the window loses focus), Windows 10, `platformTransparencyEnabled()` false, and high contrast. A new platform
hook `QPlatformWindow::setBackdrop(type)`.

**B2. The title bar (L).** A title bar of the application's own, in the manner of Windows 11 apps with Mica: the
frame extended into the client area (`DwmExtendFrameIntoClientArea`), `WM_NCCALCSIZE` to remove the frame without losing the
resize borders or the shadow, `WM_NCHITTEST` that answers `HTCAPTION` over the draggable part and `HTMAXBUTTON` over the
maximise button so that Snap Layouts appear, and caption buttons drawn by the style (the glyphs of Segoe Fluent Icons from
the system font, drawn as paths where it is missing, as on Linux). Nt-only API: a property `fluentTitleBar` on a top-level
`QWidget`/`QMainWindow`; the widget `QFluentTitleBar` is private and lives at the top of the window; the area to its right
that the program may fill (tabs of a `TabView`) is declared with a property of the child widget. Dark mode of the frame (done
by `DWMWA_USE_IMMERSIVE_DARK_MODE`) and the corners (DWM rounds top-level windows) already work.

**B3. Segoe UI Variable (M).** Windows 11 ships Segoe UI Variable (Display, Text and Small) as variable fonts whose
`opsz` axis is the optical size. Nt reads fonts with FreeType; add `FT_Set_Var_Design_Coordinates()` for the weight and
optical size axes to `QFontEngine` for any variable font (testable on Linux with a variable font from the system), choose
Segoe UI Variable Text for body and Display from 36 pixels up, and fall back to Segoe UI as now. Fonts stay system fonts: none
is shipped (the plan's "Fonts and glyphs").

### Dependencies

```
A1 --> A5 (navigation pill, info bar)         A2 --> A1's sliding pill, A5 motion
A3 independent                                A4 --> A5 (dialog titles)
A6 independent                                B1 --> B2 (Mica Alt behind a tabbed title bar)
B3 independent of B1/B2
```

### Milestones

1. **A1, A3, A4, A6**: the look is complete for ordinary applications; fluent.h loses three bullets. Linux only.
2. **A2, A5**: motion and the bars. Linux only; pictures for the page.
3. **B1, B2, B3** on the Windows machine, with a first real run before that (the kit) to find what Wine hid.

### Decisions needed

- Do the controls follow WinUI's 14 pixel body text, or the desktop's font size as now? WinUI's size is why its controls are
  32 high with room to spare; Segoe UI 9 in a 32 pixel control looks airy.
- Content dialogs: WinUI dims the window behind (a smoke layer). Nt's dialogs on the desktop are windows of their own;
  dimming the parent window is a platform feature (`WS_EX_LAYERED` overlay) to build, or a dialog in the style without it.
- Whether `InfoBar` and friends should ever be public Nt-only classes (as `QtMaterialSymbols` is a module) or stay
  looks of Qt's classes. This plan stays with the looks.
- Windows 10: Fluent without Mica (solid colors) or the older look. Planned: Fluent with solid colors.

### The pictures and the page

Each piece adds scenes to `render_styles` (`navigation`, `command-bar`, `info-bar`, `content-dialog`, `calendar`,
`high-contrast`) and a section to `doc/fluent.h`; the list "What Is Missing" there shrinks with each, and
`doc/windows.h` follows. B1 and B2 cannot be pictured on Linux: those pages get photographs taken on the machine.
