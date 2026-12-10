# Nt Linguist

A clean-room, MIT counterpart of Qt Linguist (doc.qt.io/qt-6/qtlinguist-index.html): the tools that take the
translatable strings out of the sources into `.ts` files (`lupdate`), turn those into the `.qm` files that `QTranslator`
loads (`lrelease`), convert between formats (`lconvert`), the program translators work in (Qt Linguist), and the CMake
functions that tie them into a build (`qt_add_translations` and its family).

Written 2026-12-10. Milestones 1 and 2 are written (see "Status" at the end); the rest is not started.

## What "compatible" means here

Qt Linguist is GPL-3.0 (with the Qt exception for the tools) or commercial, so nothing is taken from its source, its
phrase books or its artwork. The reference is the public documentation (the Qt Linguist Manual, "Internationalization
with Qt", "Writing Source Code for Translation", "Translation Rules for Plurals", the TS file format page, the CMake
command reference of Qt6::LinguistTools) and what the tools do when they are run. All four are installed here
(`/usr/bin/lupdate`, `lrelease`, `lconvert`, `linguist`), so every output can be compared with Qt's.

| Surface | Follows Qt |
| --- | --- |
| `.ts` (TS 2.1; TS 1.1 read) | yes, both ways: a file written by either `lupdate` opens in either Linguist; running `ntlupdate` over sources that `lupdate` already scanned gives no diff |
| `.qm` | yes: Qt's `QTranslator` loads what `ntlrelease` writes, Nt's loads what `lrelease` writes; the goal is byte-identical output for the same `.ts` |
| `.qph` phrase books, XLIFF 1.2, gettext `.po` | yes, as `lconvert` reads and writes them |
| What the C++ extractor finds: `tr()`, `QCoreApplication::translate()`, `QT_TR_NOOP` family, `qtTrId()`/`QT_TRID_NOOP`, the `//:`, `//=`, `//~` and `/* TRANSLATOR */` comments, contexts from classes, namespaces and `Q_DECLARE_TR_FUNCTIONS` | yes; settled by running `lupdate` on test sources |
| What the `.ui` and QML/JavaScript extractors find (`qsTr`, `qsTranslate`, `qsTrId`, `QT_TR_NOOP` in JS) | yes |
| Command lines of the three tools (`-ts`, `-recursive`, `-extensions`, `-locations`, `-no-obsolete`, `-target-language`, `-source-language`, `-pluralonly`, `-project`, `@listfile`; `-idbased`, `-compress`, `-nounfinished`, `-removeidentical`, `-markuntranslated`; `-i`, `-o`, `-if`, `-of`, `-drop-tags`, `-sort-contexts`, ...) | yes; the tools are called `ntlupdate`, `ntlrelease`, `ntlconvert` (memory note `nt-tool-prefix`), with `lupdate` and friends as names CMake also finds |
| CMake: `qt_add_translations`, `qt_add_lupdate`, `qt_add_lrelease`, the `update_translations` / `release_translations` targets, `qt_create_translation` | yes, as `nt_add_translations` etc. with the `qt_` names defined when absent, as `NtUic.cmake` does for `qt_wrap_ui` |
| The Linguist program: windows, docks (Context, Strings, Sources and Forms, Phrases and Guesses, Warnings), validation, phrase books, batch translation, form preview, keyboard shortcuts | yes: a translator who knows Qt Linguist finds everything in the same place |
| Icons, settings | Nt's own (Nt Icons; settings under `open-nt/ntlinguist`) |

Left out for good: `lprodump` and the qmake `.pro` input (Nt has no qmake; `-project` takes the JSON that CMake writes),
the clang-based `lupdate` (`lupdate-pro`, `-clang-parser`): Nt's extractor is its own, as Qt's default one is.

The `.qm` format is not documented by Qt. Nt's `QTranslator` already reads it (`src/qtranslator.cpp`); writing it is
done from what `lrelease` writes and Qt's `QTranslator` reads, checked byte for byte, as the reader was.

## What Nt already has, and what is missing

Has: `QTranslator` reading `.qm` (contexts, ELF hash table, messages, numerus rules, language), `installTranslator()`
posting `QEvent::LanguageChange`, `tr()` through `Q_OBJECT` and `Q_DECLARE_TR_FUNCTIONS`, `QT_TR_NOOP` and
`QT_TRANSLATE_NOOP`, `ntuic` writing `retranslateUi()` with `-tr`, `QUiLoader` (needed by the form preview), `QLocale`,
`QXmlStreamReader`/`Writer`, `QJSEngine` and its parser, `ntmoc`'s C++ tokenizer, Qt Widgets, the `qt_` CMake aliases.

Missing, in Core, Qml and Widgets, before any tool is useful:

1. **Widgets never see `LanguageChange`.** It is posted to the application object only. Qt's `QApplication` sends it on
   to every widget (`changeEvent()`), which is how `retranslateUi()` gets called. Fix in Nt Widgets.
2. **`qsTr()`, `qsTranslate()` and `qsTrId()` in `QJSEngine` return their argument** (`src/qml/qjsengine.cpp`). They must
   call `QCoreApplication::translate()` with the file's base name as context, and `QJSEngine::uiLanguage` must retranslate.
3. **Id-based translation**: `qtTrId()`, `QT_TRID_NOOP`, `QT_TRID_N_NOOP` are absent.
4. **The rest of the no-op macros**: `QT_TR_N_NOOP`, `QT_TRANSLATE_N_NOOP`, `QT_TRANSLATE_NOOP3`, `QT_TR_NOOP_UTF8`,
   `QT_TRANSLATE_NOOP_UTF8`.
5. **`QTranslator` does not load the dependencies** listed in a `.qm` file (its `\differences` say so); `lrelease`
   writes them for `-ts` files that include others, and `lconvert` can produce them.
6. **Plural rules per language.** `lrelease` writes the numerus rules of the target language into the `.qm`, and
   `lupdate` writes as many `<numerusform>`s as the language has. Nt needs the table: languages, number of forms and the
   rule byte code. Its source is the public "Translation Rules for Plurals" page plus what `lrelease` writes for every
   `QLocale::Language` (one run, recorded as a test fixture). CLDR's `plurals.xml` would be an alternative, but it is
   third-party data and needs approval; the observed table does not.

## Shape

**Internal library `NtLinguistPrivate`** (`tools/linguist/shared/`, static, not installed, no public headers: Qt's
equivalent is private too). The translator model (`Translator`, `TranslatorMessage` with context, source, comment,
extra comment, id, translator comment, locations, type finished/unfinished/vanished/obsolete, numerus forms, extra
`<extra-*>` elements), and one reader and writer per format: TS, QM, XLIFF, PO, QPH. The plural table. The merge of a
fresh extraction into an existing `.ts` (exact match, same text in another context, similar text heuristic marked
unfinished, vanished and obsolete messages, `-no-obsolete`), and the validation checks (accelerators, ending punctuation,
phrase matches, place markers `%1`, surrounding whitespace) that `lrelease` and Linguist share.

**Extractors** (in the same library): C++ (on `ntmoc`'s tokenizer, moved where both can use it if it is not already
shareable), `.ui` (on `src/uitools/ui_dom`), JavaScript and QML (on the `QJSEngine` lexer, with a QML-aware front end that
skips imports and object syntax and hands expressions to it).

**Tools** (`tools/`): `ntlupdate`, `ntlrelease`, `ntlconvert`, `ntlinguist` (Widgets, the GUI). The first three link Core
and Xml only, so a cross build builds them for the host as `cmake/NtHostTools.cmake` does `ntmoc` and `ntrcc`.

**CMake** (`cmake/NtLinguist.cmake`, installed and loaded by `Nt6Config.cmake`): `nt_add_translations(<target> TS_FILES
... [RESOURCE_PREFIX] [QM_FILES_OUTPUT_VARIABLE] [LUPDATE_OPTIONS] [LRELEASE_OPTIONS] [SOURCE_TARGETS] [PLURALS_TS_FILE]
[TS_FILE_BASE] [TS_FILE_DIR])` (Qt 6.7 signature, including `qt_standard_project_setup(I18N_TRANSLATED_LANGUAGES ...)`),
`nt_add_lupdate`, `nt_add_lrelease`, the `update_translations` and `release_translations` targets, and the `qt_` names.
The project file passed to `-project` is JSON with the target's sources, include paths and `.ui` files, as Qt's.

## Milestones

Each ends with `./check.sh` passing, ndoc comments with `\differences` on new public API, and tests. Cross checks against
the installed Qt tools run in a script under `tests/linguist/` that is skipped when the tools are absent (CI has no Qt).

1. **Runtime.** Items 1 to 5 above. Test: a widget with `retranslateUi()` in `changeEvent()` changes its text when a
   translator is installed; `qsTr` in a script follows `uiLanguage`; `qtTrId` finds an id-based message; a `.qm` with a
   dependency loads both.
2. **`ntlrelease`.** TS reader, QM writer, the plural table, `-idbased`, `-compress`, `-nounfinished`,
   `-removeidentical`, `-markuntranslated`, the summary line `lrelease` prints. Test: fixtures of `.ts` files (plurals in
   Arabic, Polish, Japanese; comments; id-based; obsolete) released by both tools are byte-identical, and Nt's
   `QTranslator` reads both.
3. **`ntlupdate`.** The C++ and `.ui` extractors, the TS writer, the merge, `-project`, `@listfile`, `-recursive`,
   `-locations`. Test: a source tree that exercises every construct of "Writing Source Code for Translation" (and the
   tricky ones: `tr()` in templates, lambdas, nested classes, `using namespace`, macros around strings, raw strings,
   `//%` source text for ids), scanned by both tools, gives the same `.ts`; then edit the sources and update again: the
   merges agree too.
4. **CMake.** `nt_add_translations` and family, the host tool for cross builds, embedding the `.qm` files with
   `ntrcc` under `RESOURCE_PREFIX` (default `/i18n`). Test: a CMake project in `tests/linguist/` configured against the
   build tree, `update_translations` then build, the program prints a translated string.
5. **`ntlconvert`.** XLIFF 1.2, PO and QPH readers and writers, merge of several inputs, `-drop-tags`,
   `-sort-contexts`, `-target-language`, `-no-obsolete`, `-no-finished`, `-no-untranslated`. Test: round trips, and the
   same output as `lconvert` for the fixtures.
6. **JavaScript and QML extraction.** `qsTr`, `qsTranslate`, `qsTrId`, `QT_TR_NOOP` and friends in `.js` and `.qml`
   files, context from the file name, `//:` comments. Ready before Nt Quick exists, since Qt projects have `.qml` files
   and Nt Qml runs `.js` today.
7. **`ntlinguist`.** The main window with the Context, Strings, Sources and Forms, Phrases and Guesses and Warnings
   docks, the translation area with one editor per open language, numerus forms, done/next navigation, find and
   replace, batch translation, translation guesses from phrase books and other contexts, the validation markers,
   phrase book editing, release from the menu, the form preview through `QUiLoader` and the source view with the
   location highlighted. Test: a driven session on the offscreen platform (open, translate, mark done, save, diff the
   `.ts`); pictures of each window beside `linguist`'s, Fusion in both, as AGENTS.md asks.
8. **Packaging and docs.** The tools in `nt6-tools` (and their own component in the IFW installer), `NtLinguist.cmake`
   in `libnt6-dev`, the page `doc/linguist.h` (workflow, tools, CMake, differences), the `i18n` example in
   nt6-examples, `ntlinguist.desktop` with the `.ts` MIME type.

## Later, each its own decision

- **Translations of Nt itself.** Nt's widgets have strings of their own (dialog buttons, `QFileDialog`, `QColorDialog`,
  context menus). Wrapping them in `tr()` with Qt's class names as contexts means a user's own `qtbase_<lang>.qm` from Qt
  would translate an Nt program too; whether that is wanted, and whether Nt ships its own `ntbase_<lang>.ts` files (written
  by translators for Nt, not taken from Qt's), is for later.
- **Machine translation in `ntlinguist`** (Qt 6.9 added an Ollama-backed "AI translation"): possible later through a
  local model; not part of the compatibility target.

## Risks

- **Byte-identical `.qm`.** The order of the hash table, when the context section is written, and how
  duplicate hashes are laid out are undocumented; each is settled by comparing with `lrelease`'s output. If byte identity proves out of reach, the bar falls back to "each
  `QTranslator` reads the other's file with the same results for every message", checked by a dump of both.
- **The C++ extractor** has to cope with real code without a compiler front end; corner cases are settled by what
  `lupdate`'s default parser does, recorded in the tests, not by doing better than it.
- **Merge heuristics** (similar text, vanished versus obsolete, line numbers in `<location>`) decide whether a project
  can switch tools without churn in its `.ts` files; milestone 3 tests two rounds of updates against `lupdate`.
- **The plural table** must match Qt's per language, or a `.ts` with the wrong number of forms is written; the table is
  generated from `lrelease`'s output once and checked in as data with a test that re-runs the comparison when Qt is
  installed.

## Status (2026-12-10)

Milestone 1 is written, each behaviour checked against Qt 6 with small programs built against both:

* `QCoreApplication::installTranslator()` and `removeTranslator()` send `LanguageChange` to the application at once
  (posted from another thread). `QApplication::event()` posts it on to every window, once however many arrive first;
  `QWidget::event()` calls `changeEvent()`, then sends it to each child, so a child's event filter can stop it there, as
  in Qt. An empty translator is installed (Qt returns `true` too) and sends nothing.
* `qsTr()`, `qsTranslate()` and `qsTrId()` translate. The context of `qsTr()` is the script's file name without
  directory and last extension (`Form.ui` for `Form.ui.qml`, `Main` for `qrc:/ui/Main.qml?v=2`), that of the file the
  function was written in. The argument checks and their messages are Qt's. In QML, a binding that translated a text
  depends on the translation, and `QQmlEngine::retranslate()` evaluates those bindings again.
* `qtTrId()`, `QT_TRID_NOOP`, `QT_TRID_N_NOOP`, `QT_TR_N_NOOP`, `QT_TR_NOOP_UTF8`, `QT_TRANSLATE_N_NOOP`,
  `QT_TRANSLATE_NOOP3`, `QT_TRANSLATE_N_NOOP3`, `QT_TRANSLATE_NOOP_UTF8`. `lrelease` stores id-based messages with the id
  as source text and no context.
* `QTranslator` loads the dependencies of a `.qm` file (relative to its directory, or to the directory given to
  `load(data, len, directory)`), searches its own messages first and then each dependency in order; a missing dependency
  fails the load. A dependency loop fails the load too, where Qt crashes. A `.qm` file without messages loads and is
  empty, as in Qt.

The test fixtures are `.qm` files made by Qt's `lrelease` (`tests/test_text.cpp`).

Found on the way, not done: `QUiLoader::setLanguageChangeEnabled()` still does not retranslate a loaded form;
`QQmlApplicationEngine` does not load translations for `uiLanguage`.

Milestone 2 is written: `NtLinguistPrivate` (`tools/linguist/shared/`: the message model, the TS reader, the `.qm` writer,
the plural table) and `ntlrelease` (`tools/ntlrelease/`), with `tests/test_linguist.cpp` and the cases of
`tests/linguist/cases.txt`, whose expected `.qm` files Qt's `lrelease` 6.10 wrote (`make_expected.sh`). The test
`nt_lrelease_compare_tests` runs both tools on every case when `lrelease` is installed and compares the files and what
they print. A random comparison over 10,000 generated TS files (in `~/.cache/nt-linguist/fuzz`, not in the repository)
found no difference left, with every option. What `lrelease` does, as observed (the comment at the top of
`tools/linguist/shared/qm.cpp` has the layout):

* Duplicates are dropped before anything else, whatever their type: a message repeats an earlier one with its id, or
  with its context, source text and disambiguation when one of the two has no id. The first one stays; if it has no
  translation it takes the repetition's (and its id, if it has none), keeping its own type. The report goes to
  standard error in hash order in Qt; Nt prints it in the order of the file.
* `-removeidentical` then removes every message with one form equal to its source text, of any type.
* Every message is cut to the forms of the language (one if it is not plural), with a warning; plural ones are padded
  with empty forms. The number of forms comes from the plural rules: `tools/linguist/gen_plurals.py` recorded what
  `lrelease` writes for each of Qt's 1007 locale names; only Portuguese differs by territory (Brazil against the rest).
* Vanished and obsolete messages are not written. An unfinished message whose first form is empty is "untranslated" and
  left out, unless `-markuntranslated` fills its empty forms; an id-based one (an id and no context) shows its source
  text instead. A finished empty translation is written as an empty form.
* The first written message of a named context that shares context and source text with others loses its
  disambiguation, unless any message of the group, written or not, has none.
* Two written messages that are the same for `QTranslator` are both counted and only the first is written.
* With `-compress` messages leave out what their neighbours do not need, and a table of contexts is added, also when
  there are no messages.

Left of milestone 2: the `-project` files that `lprodump` writes are read as far as their `translations` and
`subProjects`; nothing else of them was checked against Qt. `ntlrelease` is not installed yet (milestone 8).
