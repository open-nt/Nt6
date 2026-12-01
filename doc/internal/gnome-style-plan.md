# The NtAdwaita style for GNOME

Status: steps 1 (desktop settings), 2 (tokens), a smaller 3 and 4a to 4d built 2026-12-01. Companion to
`glass-style-plan.md` and `fluent-style-plan.md`.
Design: the canvas "Nt 7 Style — Fusion Successor Proposal" (https://claude.ai/artifact/67iipcQiMTmcDTFPqT9ERx),
three boards: an app window, the controls in light and dark, and the tokens with the GNOME integration.

## Goal

A flat, rounded style with calm motion that sits well on GNOME and takes its colours, font and settings from the
desktop. It ships in Nt 6.x and becomes the default style on GNOME, so a Qt Widgets application gets it there without
changes. Elsewhere an application asks for it:

```cpp
QApplication::setStyle("NtAdwaita");
```

## Decided (2026-12-01)

- **Calm motion** is the default.
- It **ships in Nt 6.x**; it does not wait for Nt 7.
- It **replaces Fusion as the default on GNOME**.
- Its name is **`NtAdwaita`**.

## Decisions

- **A new style, not a new Fusion.** Fusion does not change: it must still look like Qt 6's (`AGENTS.md`), it stays
  the default on every other desktop, and on GNOME an application or user can still choose it. See "The default on
  GNOME".
- **Name.** Key `"NtAdwaita"`, private class `QNtAdwaitaStyle` (`src/widgets/qntadwaitastyle*.cpp`), made by
  `QStyleFactory`. Public API only if an application needs it. The public documentation calls it Nt's style for
  GNOME, based on Adwaita's design language, not an official Adwaita theme. Before release, check the naming rules
  (trademark) and whether the key collides with another Qt style (`adwaita-qt` is believed to use `adwaita`).
- **Clean room, MIT.** Numbers come from the canvas, then from public documentation (the GNOME HIG, the portal
  specification) and from measuring running applications. No code, CSS or assets from libadwaita or GTK, which are
  LGPL. It is Nt's own style and does not claim to look exactly like Adwaita.
- **Nothing third party is shipped.** Fonts and icons are the desktop's, read at run time.
- **The desktop's font.** The canvas names Adwaita Sans and Inter. The style uses `font-name` as Nt does now (Ubuntu
  Sans 11 on the development machine, which has no Adwaita Sans), and sizes the type ramp relative to it.
- **Shared vocabulary.** The style honours the `material*` properties by their role, as the Glass and Fluent plans
  do, so one application works in every style. `ntRole` can wait.
- **Shared code.** This is the first planned style that needs no new platform port, so it does the refactoring the
  other two plans describe: the widgets ask for `QMaterialStyle` in about 20 source files today. Those hooks become
  virtuals on a private base found through `QProxyStyle` (`qtouchstyle_p.h`), together with the spring solver of
  `qmaterialmotion_p.h` and `paintIcon()`.

## Tokens

Colours from the canvas (`Main` and `Controls` boards):

| Token              | Light                  | Dark                       |
|--------------------|------------------------|----------------------------|
| window             | `#FAFAFB`              | `#232327`                  |
| sidebar            | `#F1F1F3`              | `#1C1C1F`                  |
| card               | `#FFFFFF`              | `#2C2C31`                  |
| popover            | `#FFFFFF`              | `#323238`                  |
| selected segment   | `#FFFFFF`              | `#3A3A40`                  |
| text               | `#1F1F23`              | `#F2F2F4`                  |
| secondary text     | `#5C5C66`              | `#A8A8B2`                  |
| hairline           | black 9 %              | white 8 %                  |
| control / hover    | black 6 % / 10 %       | white 8 % / 14 %           |
| field              | black 5 %              | white 7 %                  |
| destructive        | `#C01C28`              | `#FF7B74`                  |
| tooltip, its text  | `#2A2A2E`, `#F2F2F4`   | `#F2F2F4`, `#1F1F23`       |
| selection          | accent 12 %            | accent 24 % (see below)    |

- **Radii:** 4 tooltip, 8 control, 12 card and popover, 14 window, pill for switches and tags. An inner radius is
  the outer one less the padding.
- **Density:** control height 28 (compact), 34 (default), 44 (touch), on a 4 pixel grid. A row is the control height
  plus 20. Chosen by the application (a property on `QApplication`) or by `NT_STYLE_DENSITY`.
- **Type:** title 26 bold, heading 18 semibold, body and controls 14 medium, caption 12 with tabular figures, all in
  pixels at the default font size.
- **Depth:** tone first, then a hairline. Only popovers and windows cast a shadow.

To settle in the canvas before step 2 (the boards disagree with each other): tooltips have radius 6 on the app board
and 4 on the token board; menu items are 32 high on one board and 30 on the other; menu items have radius 7 where
12 less 6 padding gives 6. The sizes of the switch (44 x 26), check mark (18) and slider thumb (20) are shown for
the default density only.

**Step 2 done (2026-12-01):** `src/widgets/qntadwaitatheme.cpp` (private), tested by `tests/test_ntadwaita.cpp`.
It has the colours, the three accent colours (shaded in HCT, with the code of `QMaterialStyle`), the palette, the
densities, the radii, the control and row heights and the type ramp. Not in it: motion (step 4), shadows, and the
sizes of the switch, check mark and slider thumb. Chosen where the canvas says nothing, to be looked at once drawn:

- **High contrast:** 7:1 for text on and in the accent (4.5:1 for marks), borders of 2 in the text colour, secondary
  text as dark as text, hairlines solid in the secondary text colour, no translucent colours.
- **Disabled** text is the text colour at 45 %, as the canvas draws a disabled button.
- **Selection** is a tint of the shaded accent (the first of the three), not of the raw one.
- **Density:** the `ntDensity` property wins over `NT_STYLE_DENSITY`. Touch controls have radius 10, from the token
  board.
- **Type:** sizes are relative to the desktop's font, which body text keeps (its 14 pixels of the canvas).
- **No accent** from the desktop: `#2F6FD0`, the canvas's.

## Motion

Motion is part of the modern look, so the style is built with it from the first control.

### What GNOME has

From libadwaita's public documentation and release notes (checked 2026-12-01; no source or style sheets read):

- Two kinds of animation: timed ones with easing curves, and spring ones with a damping ratio, mass and stiffness,
  which can take a gesture's velocity (`AdwSpringAnimation`).
- Release notes name hover and press transitions on switches, check boxes, radio buttons and sliders, a crossfade
  between the pages of a view stack, and toast animations. Navigation views, bottom sheets, dialogs and the tab
  overview move, and crossfade instead for reduced motion.
- Animations are skipped when the desktop has them off.

So GNOME has the spring engine but no counterpart of Material 3 Expressive: the pages read describe no motion scheme,
shape morphing or ripples, and I know of none. They give no default spring values or durations either, and say
nothing about whether the toggle group's selection or the spinner moves. Measure those on a running application.

### What the style does

Calm motion of its own, on the engine that Nt already has for Material (`qmaterialmotion_p.h`: `Spring` in
closed form, which keeps its speed when the target changes, `Animator` and `Transition`). As the canvas asks, things
that move do so on critically damped springs of about 220 ms; the set of elements that move is wider than GNOME's.

Two schemes, chosen by the application (a property on `QApplication`):

- **calm** (default): everything critically damped, stiffness about 900 (at rest within 1 % after about 220 ms).
  Nothing overshoots.
- **expressive** (opt in): things that move overshoot a little, with Material's values below.

Colour and opacity never overshoot in either. Calm starts with one spatial spring (1.0, 900) in place of the three
below, and Material's effects springs; slow, large movements (sheets, pages) may want a softer one. Tune by eye.

| Spring (damping, stiffness) | Expressive | Overshoot | Used for                                            |
|-----------------------------|------------|-----------|-----------------------------------------------------|
| fast spatial                | 0.6, 800   | about 9 % | switch thumb, check mark, press response, thumb     |
| default spatial             | 0.8, 380   | about 2 % | view switcher and tab selection, popovers, rows     |
| slow spatial                | 0.8, 200   | about 2 % | sheets, sidebar, dialogs, pages                     |
| effects (fast to slow)      | 1.0, 3800 to 800 | none | colour, opacity, focus ring                        |

| Element                    | Motion                                                                                    |
|----------------------------|-------------------------------------------------------------------------------------------|
| button                     | hover and press colours fade; in expressive, corners also morph on press and when checked |
| connected group, view switcher | the selection slides to the new segment; in expressive, the pressed segment widens    |
| switch                     | the thumb springs across and stretches while pressed                                      |
| check box, radio button    | the mark draws in; the dot grows                                                          |
| slider                     | the thumb grows on hover and press; a click on the groove springs to the value            |
| progress, busy             | the value springs; wavy bar and shape-morphing loading indicator on request, as Material  |
| menu, popover, tooltip     | scale from 95 % and fade, from the edge by what opened them; faster out than in           |
| sidebar selection, rows    | the highlight slides between rows; rows ripple only on touch density                      |
| focus ring                 | closes in on the control                                                                  |
| scroll bar                 | widens under the pointer, fades when idle                                                 |
| dialog, sheet, toast       | slide or scale in over a fading scrim, and out again                                      |
| stacked pages              | slide with a fade, opt in (a Qt application expects a page change to be instant)           |

Most of this exists in `QMaterialStyle` (button shape morphing, ripples, wavy progress, the loading indicator,
sliding sheets, the snackbar fade); step 3 moves what is shared out of it. State and signals change at once, as in Qt:
only the drawing lags behind.

**Animations off** (`enable-animations` false): every change is instant. The portal's reduced motion preference
replaces movement and scaling with crossfades and drops overshoot.

**To check first:**

- **Popups** (checked 2026-12-01): Nt shows menus and tool tips as widgets inside the application's window, so scaling
  and fading them needs no translucent X window. The Material code's animated pictures are the model.
- **Frame timing.** `Animator` and `Transition` repaint from a 16 ms timer that is not tied to the display. Check for
  judder at 60 Hz and above, and pace frames by the display if it shows.
- **Cost.** Everything is drawn on the CPU. Measure at 200 per cent in a full screen window; an animation repaints
  only what moves, and a frame should take under 8 ms.

## Contrast

The canvas promises 4.5:1 for accent text. Its four accent choices pass with white text (4.9 to 5.5), but GNOME's
own accents mostly do not (ratio of white on each):

| blue | teal | green | yellow | orange | red  | pink | purple | slate |
|------|------|-------|--------|--------|------|------|--------|-------|
| 3.77 | 3.76 | 3.81  | 3.01   | 3.44   | 4.36 | 3.50 | 5.91   | 3.92  |

So the style derives three colours from the accent, by lightness, keeping the hue:

1. **accent**: as the desktop gives it; for marks without text (slider, progress, focus ring). At least 3:1 against
   the window, adjusted if not.
2. **accent fill**: darkened until white text reaches 4.5:1; for suggested buttons and anything else with text on it.
   `QPalette::Highlight` takes this one.
3. **accent text**: darkened (light) or lightened (dark) until it reaches 4.5:1 on the window, card and selection
   colours. The canvas uses the raw accent here in light mode, which fails for the same accents.

The other pairs checked pass: secondary text 6.3 (light) and 6.6 (dark), destructive text on a control 5.1 and 4.9,
the outline of an unchecked box 3.3 and 3.7. Control and field fills are only 1.14 (light) and 1.28 (dark) against
what is behind them, so a text field is hard to find for some users: the high contrast tokens (2 pixel solid borders,
no translucent fills) fix it, and a hairline on fields by default is worth trying.

## GNOME settings

All come from the settings portal and apply while the application runs (`QDesktopPortalSettings`,
`src/gui/qdesktopportal.cpp`). **Step 1 done (2026-12-01)** for all but the last two rows:

| Setting                                            | State                                                          |
|----------------------------------------------------|----------------------------------------------------------------|
| `org.freedesktop.appearance` `color-scheme`        | followed (before step 1)                                       |
| `org.freedesktop.appearance` `accent-color`        | followed                                                       |
| `org.freedesktop.appearance` `contrast`            | followed; `QtPrivate::platformHighContrast()`                  |
| `org.freedesktop.appearance` `reduced-motion`      | followed; `QtPrivate::platformReducedMotion()`                 |
| `org.gnome.desktop.interface` `font-name`          | followed                                                       |
| `... interface` `enable-animations`                | followed; `QtPrivate::platformAnimationsEnabled()`             |
| `... interface` `icon-theme`                       | followed by `QIcon::fromTheme()` unless the program chose one; icons made before keep their picture |
| `... interface` `text-scaling-factor`              | not read: Nt scales by `Xft.dpi`, which may include it already. To check by changing the setting. A change of `Xft.dpi` is not followed either |
| `org.gnome.desktop.wm.preferences` `button-layout` | with the header bar (step 5)                                   |

The canvas names `gtk-enable-animations`; through the portal the key is `enable-animations`. The development
desktop has it **off**, so motion must be switched on there to be seen. A font or palette that the application set
itself stays. Nothing uses contrast or motion yet; `QMaterialStyle` still animates whatever the desktop says.

**Icons:** the symbolic icons of the desktop's theme, recoloured to the text colour, with Adwaita as the fallback
theme. Where there is none (offscreen tests, a bare system) the style draws its own glyphs (chevrons, check, close,
search, menu) as paths. Check that Nt renders the system's symbolic SVG icons.

## What the canvas assumes and Nt does not have

- **Wayland.** Nt's desktop Linux platform is `xcb`, so on GNOME an application runs through XWayland. The style
  works there, with GNOME's own title bar. A Wayland client platform is a separate project, not part of this plan.
- **Blur (tier T2).** Dropped from this plan. There is no way to ask for it from `xcb` under GNOME's compositor, and
  the canvas says nothing may depend on it. Revisit with a Wayland platform, after checking what Mutter offers.
- **Zephyr (tier T0).** Zephyr has Nt Core and Nt Network only (`AGENTS.md`), so no widgets. Nt also has no Linux
  framebuffer platform. T0 means what it says for the raster engine (the whole look on the CPU), but both targets
  are changes of platform scope that need their own decision.
- **Header bar.** The app board merges the title bar and the tool bar, with the window buttons in it and a sidebar
  to the full height. That needs client-side decorations: a frameless window, move and resize handed to the window
  manager (Nt has no `QWindow::startSystemMove()` or `startSystemResize()`), a translucent window for the round
  corners and the shadow, and `_GTK_FRAME_EXTENTS`. It changes how a Qt application's window behaves, so it is
  opt in.

## Widgets and properties

| Canvas element                   | Nt                                                                           |
|----------------------------------|------------------------------------------------------------------------------|
| button: default, flat            | `QPushButton`; flat as `isFlat()` or `materialButton` "text"                 |
| button: suggested                | the default button of a dialog, or `materialButton` "filled"                 |
| button: destructive              | `QDialogButtonBox::DestructiveRole`, or a new `ntDestructive` property       |
| split button, round add button   | `QToolButton` with `MenuButtonPopup`; `materialButton` "fab"                 |
| switch                           | `QCheckBox` with `materialSwitch`                                            |
| view switcher                    | `materialButtonGroup` "connected"; `materialTabBar` "secondary" on a tab bar |
| sidebar with search              | `materialList` "navigationDrawer", `materialTextField` "search"              |
| card of rows                     | `materialCard` with a `QFormLayout` or list; the style draws the separators  |
| section caption                  | `QGroupBox`: caption above the card                                          |
| tags (Online, Fault, Idle)       | `materialChip`, with a new `ntStatus` property: neutral, success, error      |
| popover menu, tooltip            | `QMenu`, `QToolTip`, with the shortcut in secondary text                     |
| field: rest, focus, error        | `QLineEdit`; 2 pixel ring on focus; `materialError`                          |
| spin box with - and + buttons    | `QSpinBox`                                                                   |
| thin scroll bar that grows       | `QScrollBar`, overlay as the Material one is                                 |
| header bar                       | `QToolBar` with `materialToolBar` "appBar"; window buttons in step 5         |

Tables, trees, headers, dock widgets, the MDI area, wizards, the calendar and the file and colour dialogs are not on
the canvas. They need boards, or rules derived from the tokens, before the style can replace Fusion for a whole
application.

## The default on GNOME

- **When.** The default changes only once the style covers whole applications (steps 1 to 4d). Until then it is opt
  in and Fusion stays the default, so no release shows half-styled item views.
- **Where.** On the `xcb` platform when `XDG_CURRENT_DESKTOP`, a colon-separated list (`ubuntu:GNOME`), contains
  `GNOME`. Offscreen and the other platforms do not change, so tests give the same results on any machine.
- **Everywhere a default is made.** `QApplication::style()` and `setStyle(nullptr)` create `QFusionStyle` directly,
  and a `QProxyStyle` without a base asks for Fusion by name. All three go through one function.
- **Way back.** `setStyle("Fusion")` works today. Nt reads neither `-style` nor `QT_STYLE_OVERRIDE`; add both, as
  Qt has them, no later than the change of default, so a user can go back without rebuilding. An application's own
  `setStyle()` still wins.
- **Compatibility.** This is a visible change within 6.x. Controls are 34 high instead of Fusion's, so fixed window
  sizes and hand-placed widgets may clip, and style sheets written over Fusion may look different. The release notes
  say so and name the way back. Try real applications (the examples, ntcast, ntsim, ndoc's tools where they have a
  GUI) before the change.
- **Header bar.** Not required for the change: the default style keeps GNOME's title bar, and step 5 stays opt in.

## Steps

1. **Desktop settings.** The "Needed" column above (all but the button layout), with the portal faked in tests. No
   visible change to Fusion beyond following the accent and font as Qt does; compare with Qt to confirm.
2. **Tokens and theme.** Light, dark and high contrast, the three accent colours, density, radii, the type ramp.
3. **Shared base.** `qtouchstyle_p.h`, moved out of the Material code with no change in behaviour (the Material
   tests are the check).
**Built 2026-12-01, differing from the above:**

- **Step 3 is smaller.** Only the animation code is shared so far (`qstylemotion_p.h`, renamed from
  `qmaterialmotion_p.h`, with the calm spring added). The widgets' hooks into `QMaterialStyle` are mostly for
  features that only Material has, so a shared base waits until `QNtAdwaitaStyle` needs a hook.
- **The style is built on `QFusionStyle`, not `QCommonStyle`,** which draws very little in Nt: what is not restyled
  yet works and looks as in Fusion. Fusion itself is unchanged.
- **4a is done:** buttons, check boxes, radio buttons, switches, text fields, combo boxes and spin boxes, listed by
  `QStyleFactory` as `NtAdwaita`. Left of what the canvas shows for them: centred spin box values, the split and
  round buttons, and a repaint when `materialButton` or `materialError` changes while shown.
- **4b is done:** sliders, progress bars, scroll bars (no buttons, wider under the pointer), menus, the menu bar, tool
  tips and tabs. Menus and tool tips are widgets inside the application's window, so they have round corners; the
  popup check above does not apply to them. They cannot reach outside that window, cast no shadow and appear without
  motion. Every tab bar draws the selected tab as a segment, which does not slide (it needs a widget hook, as
  `materialButtonGroup` does). A progress bar shows its text beside a thin track. Frame timing is not checked yet.
- **4c is done in part:** group boxes (title above a card), cards (`QFrame` with `materialCard`), lines, view frames,
  the selected rows of lists and sidebars (`materialList`), dock titles and the status bar. Two widget hooks, found
  with `QtPrivate::ntAdwaitaStyle()`: `QFrame` asks for cards and lines, and `QListWidget` and
  `QStyledItemDelegate` ask for selected list rows (trees and tables keep Fusion's until 4d). Frames of scroll areas
  are square, as their viewport would cover round corners. The resting busy bar is dashes from end to end, which
  settles the question above. Sidebars
  (2026-12-01) have their own surface, no box, rows as high as a control (the touch density included) and their text
  12 in from the tinted row. In Nt a `QListWidget` is not a `QListView`, so both are asked for. **Left of 4c:**
  heavier group titles, tags (`materialChip`, `ntStatus`), the app bar. Two are left out on purpose: **hovered
  rows** need the views to track the mouse, which makes them send `entered()` to programs that did not ask for it,
  and the **separators between the rows of a card** are `QFrame` lines, which already draw as hairlines. Dialogs and tool bars needed nothing yet.
- **4d, item views, is done:** selections in lists, trees, tables and `QTableWidget` are a tint of the accent with the
  ordinary text (the delegate, `QTreeView`'s branches and `QTableWidget` ask the style), headers are flat, every arrow
  is a chevron, the grid of a table is a hairline (`SH_Table_GridLineColor`, which Nt's tables ask only this style)
  and alternate rows are half way to a control. Rows and cells keep Fusion's heights, and hover is not shown.
  **Still Fusion's shapes,** in the new colours: dials, the title bars of MDI windows, the calendar, wizards. Check them
  and the leftovers of 4c before step 6 changes the default.
- **Way back (part of step 6) is done:** `-style` and `QT_STYLE_OVERRIDE`, in that order of precedence, over a
  `setStyle()` made before the application and under one made after it. Every default goes through
  `QtPrivate::createDefaultStyle()` (the application, `setStyle(nullptr)`, `QProxyStyle`), where the GNOME default
  belongs. The default is still Fusion everywhere; `style()->name()` of it is now "Fusion" rather than empty.
- **Trial on example applications** (2026-12-01, `QT_STYLE_OVERRIDE=NtAdwaita`): `gallery`, `svg_viewer` and the
  charts dashboard fit; `hello_widgets` clips a tab widget that it fixes at 70 pixels, which the taller controls do
  not fit. Fixed from the trial: scroll bars asked for room for buttons that they do not have, and the edges of raised
  and sunken frames could not be seen on a light desktop (now one hairline all round).
- **Default on GNOME (step 6) is done (2026-12-02):** `QtPrivate::createDefaultStyle()` gives NtAdwaita when the
  platform is `xcb` and `XDG_CURRENT_DESKTOP` lists `GNOME` (`desktopIsGnome()`), after `-style` and
  `QT_STYLE_OVERRIDE`. Not on the offscreen platform, and Fusion everywhere else. `tests/test_widgets_xcb.cpp` sets
  Fusion itself: it looks for its colors, and ran with NtAdwaita on a GNOME machine. Costs seen in the trials: spin
  boxes are wider (the - and + buttons: the color dialog grows from 490 to 624), and fixed sizes chosen for Fusion's
  smaller controls clip. Which release carries it is for the maintainer to say: 6.1.0 is tagged, and a new default is
  a visible change, so 6.2.0 is proposed.
- **More trials (2026-12-02):** the standard dialogs (message box, input, color, font, file, progress, wizard), the dial,
  calendar, tool box, splitter and MDI area look right, and `ntdisplayemu` fits. `ldmx` (in the large ldm project)
  and ToolX (which uses Qt itself) were not tried: building them against this Nt is not cheap.
- **Documentation pages (2026-12-02):** `doc/ntadwaita.h` ("NtAdwaita") and `doc/fusion.h` ("Fusion") show each widget group in
  the light and dark scheme, with the code that makes it, like `doc/material3.h`. The 56 pictures in
  `doc/images/ntadwaita` and `doc/images/fusion` come from `render_styles` in the examples repository
  (`render_styles doc/images NtAdwaita`, and `Fusion`): offscreen, restricted fonts, no desktop accent, so the style's
  own blue. Run it again after changing how a style draws. The pages say what is not done yet (see above).
- **Search field (2026-12-02):** a `QLineEdit` with `materialTextField` "search" has a magnifier in front of its text
  (the style only: `SE_LineEditContents` and `CT_LineEdit` make room for it). The clear button and the text margins
  work as before.
- **Cost.** `QStyle::standardPalette()` is called for every `QWidget::palette()`, so it must be cheap. Working out the
  accent each time (about 20 ms) locked up applications on desktops whose accent needs shading; the colours are now
  cached. Test styles with such an accent (orange), not only the default blue.

4. **Style.** `QNtAdwaitaStyle` on `QCommonStyle`, with the server's title bar. Each group is done with its motion; the
   popup and frame timing checks come before 4b.
   a. buttons, check boxes, radio buttons, switch, fields, combo and spin boxes;
   b. sliders, progress, scroll bars, menus, tooltips, tabs and the view switcher;
   c. cards, group boxes, lists, sidebar, tool bar, status bar, dialogs;
   d. the item views and the rest that the canvas lacks.
5. **Header bar.** Client-side decorations on `xcb`, `startSystemMove()` and `startSystemResize()` (Qt API),
   `button-layout`.
6. **Default on GNOME.** After 4d: `-style` and `QT_STYLE_OVERRIDE`, the selection above, the pass over real
   applications, `QStyleFactory`'s and Qt-compatibility documentation, release notes.
7. **Documentation and example.** `doc/ntadwaita.h` with pictures rendered offscreen, as `doc/material3.h` has, and
   the canvas's device console in nt6-examples. ndoc comments for the new properties.

Steps 1 and 2 stand alone. A 6.x release may carry the style as opt in from 4c; the default changes at step 6. Step 5
can come before or after it.

## Testing

- `tests/test_ntadwaita.cpp`, offscreen: each control in light, dark and high contrast, in the three densities, with
  hover, press, focus and disabled states, checked by pixel and metric numbers (guard text pixels where CI lacks
  FreeType).
- Contrast as a test: for all nine GNOME accents, light and dark, every text pair is at least 4.5:1.
- Settings changes at run time through the faked portal.
- Motion: each spring settles on its target, both schemes, instant with animations off; pictures part of the way use
  `motionSlowdown`, as the Material tests do (they have been timing sensitive on a loaded machine).
- By eye on GNOME under XWayland, light and dark, at 100 and 200 per cent, beside the canvas boards.
- Fusion's renders do not change.
- The default: each value of `XDG_CURRENT_DESKTOP`, the platform, and the order of the application's `setStyle()`,
  `-style` and `QT_STYLE_OVERRIDE`.

## Open points

- ~~The release number for the default on GNOME~~: 6.2.0, accepted by the maintainer on 2026-12-02 (VERSION is 6.2.0; the
  tag is not made yet).
- The accent rule above changes the look for most GNOME accents: suggested buttons are darker than the desktop's
  accent.
- Off GNOME (KDE and others) the portal gives scheme, accent and contrast only; the rest takes defaults.
