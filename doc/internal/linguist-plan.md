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

## Status (2026-12-11)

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
`subProjects`; nothing else of them was checked against Qt. `ntlrelease` is installed since milestone 8.

Milestone 3 is written: `ntlupdate` (`tools/ntlupdate/`) with the C++ extractor (`tools/linguist/shared/cpp.cpp`), the
`.ui` extractor (`ui.cpp`), the TS writer and the merge. Its test, `nt_lupdate_tests`, runs the cases of
`tests/linguist/lupdate/cases.txt` (a source tree in two rounds: every form of "Writing Source Code for Translation",
templates, lambdas, nested classes, `using namespace`, a macro around a string, raw strings, `//%`, `//=`, a form and a
`.qrc`; then edits, merged into a translated TS file with each option) and compares with `expected/`, which Qt's
`lupdate` 6.10 wrote (`make_expected.sh`), and with `lupdate` itself when it is installed. Random comparisons (in
`~/.cache/nt-linguist/lupdate`, not in the repository): 3,600 generated C++ sources scanned by both tools differ only
where `lupdate` reads freed memory (an `X::tr()` in a function of unknown qualification), and 2,000 two-round merges
differ in about 1%, all in the two heuristics below. What `lupdate` does, as observed:

* The C++ parser keeps a pending qualifier between `X::` and the next `tr()`, looks a qualified name up scope by scope
  (each with what it imports, without a second try in the same scope), walks out of every enclosing class and namespace
  for an implicit `tr()` but not for an explicit `X::tr()`, and restores only the brace, parenthesis and bracket depths
  at `#else`. A `using namespace` in a block or a function body belongs to the class or namespace it is written in,
  also where that namespace is opened again. A later part of a qualified name (`A::B::C`) is looked up among the
  members of what the part before named, then through the using directives of that and of each namespace around it,
  on to what those import; of a namespace around it, only the directives written before what it encloses was
  declared count. The directives of each scope are consulted once per name, and a namespace a part was found in
  through a directive is not entered again. Warnings come at the line of the call's closing parenthesis.
* Messages are grouped per source file, context by context. Forms are read before C++ files; the files a `.qrc` lists
  after all others (its C++ files are not read); a form with an XML error gives nothing.
* A form's context is its first `<class>`, even that of a custom widget; strings before it are left out, as are
  `notr="true"` and white space only. The line is the one the start tag ends on, that of the `<stringlist>` for its
  items.
* The merge keeps the old messages in their order: a message found again takes the new locations, comments and extras
  and keeps the translation, translator comment and user data (and `<oldsource>`). An id-based message whose text or
  context changed becomes unfinished, with `<oldsource>`. A gone message becomes vanished if it was finished, obsolete
  otherwise, and is dropped if its first form is empty. Plural forms are cut or padded to the language.
* The similar-text heuristic starts from each gone message: the first message now at its file and line, in its context
  and with its disambiguation, with a similar text, takes its place (even one that matched as it was: it is then in
  the file twice). The same-text heuristic gives every unfinished message without a translation the translation of
  the messages of the same text, in any context and of any type, if they agree. A gone message whose location goes up
  from the TS file's directory (`../main.cpp`) finds nothing: `lupdate` compares that name joined to the directory,
  `..` and all, with the sources' own names.
* A new message goes into a run of messages of its file with rising lines; without one, to the end of the file.
* The language of a new TS file comes from its name: the first locale name after a `_` or `.`, as `QLocale::name()`
  gives it (`app_de.ts` gets `de_DE`); `tools/linguist/gen_locales.py` recorded `lupdate`'s answer for every locale
  name of Qt 6.10 in `tools/linguist/shared/locales.inc`.
* `-project` reads the JSON of `lprodump`: its file names as written, relative to the working directory; each project
  (its subprojects first) is extracted and updated on its own; `-ts` takes the place of the projects' TS files, with
  `lupdate`'s warnings.

Known differences, each rare: `lupdate`'s similarity measure for the similar-text heuristic is not published (Nt's,
over bigrams and lengths, agrees on about 97.5% of pairs of short texts); when moved messages make the old order
unsorted, `lupdate` chooses between runs in a way not yet understood (Nt takes the run that encloses the line, or the
longest); the column of an XML error in a form is that of Nt's `QXmlStreamReader` (the start of the bad tag, where Qt
gives its end). JavaScript and QML files are milestone 6, below.

Milestone 4 is written: `cmake/NtLinguist.cmake` has `nt_add_translations`, `nt_add_lupdate`, `nt_add_lrelease`,
`nt_collect_translation_source_targets` and Qt 5's `nt_add_translation` and `nt_create_translation`, with the `qt_` and
`qt6_` names, and `qt_standard_project_setup()` takes `I18N_TRANSLATED_LANGUAGES` and `I18N_SOURCE_LANGUAGE`.
`ntlupdate`, `ntlrelease` and `ntlconvert` are installed and exported (`Nt6::lupdate`, and `Qt6::lupdate` where Nt
answers for Qt), `find_package(Nt6 COMPONENTS LinguistTools)` finds them, and a cross build takes them from
`NT_HOST_TOOLS_DIR`. Its test, `nt_linguist_cmake_tests` (`tests/linguist/cmake/run.sh`), installs Nt into a
temporary prefix, builds a project that uses every command, fills in a translation, runs the program and updates
again after an edit; with Qt's LinguistTools installed it does the same with Qt, and every TS file, `.qm` file, output
variable and line the program prints must agree. What Qt's commands do, as observed (Qt 6.10), not from its CMake
files:

* `update_translations` writes a JSON project of the source targets (their sources and include directories,
  `<target>_autogen/include` first) and runs `lupdate -project` on it from the binary directory. The TS file of the
  plural forms is updated as a copy in `.lupdate/` and its plural messages copied back with `lconvert -pluralonly`, so
  its locations are relative to `.lupdate/`.
* A TS file that is not there yet is written at configure time without messages: a comment that says to run
  `update_translations`, the language (from `QT_I18N_TRANSLATED_LANGUAGES`, or from a name ending in `_xx` or
  `_xx_YY`), and `sourcelanguage` when `QT_I18N_SOURCE_LANGUAGE` is set, as `qt_standard_project_setup()` does (`en`
  by default).
* The `.qm` files are embedded as `<target>_translations` under the prefix, each by its path relative to the binary
  directory (`ja/app_ja.qm` with `QM_OUTPUT_DIRECTORY ja`). The targets are `<project>_lupdate`, `<project>_lupdate1`,
  ..., and the same for `_lrelease`. `TS_FILES_OUTPUT_VARIABLE` puts the plural forms' file first.

`ntlconvert` is begun for this: TS to TS, one input, `-pluralonly`, `-locations` and `-verbose`, with `lconvert`'s
handling of duplicates, plural forms and location style (the same output and messages on every TS fixture); the rest
is refused with a message until milestone 5. `MERGE_QT_TRANSLATIONS` merges nothing, since Nt has no translations of
Qt's catalogs, and says so once. Packaging (`nt6-linguist`, the installer) came with milestone 8.

Milestone 5 is begun: `ntlconvert` has every filter of `lconvert` and merges several inputs, for TS files. The other
formats (`-if`, `-of`: PO, POT, XLIFF, QPH, QM) are still refused. `tests/linguist/lconvert` runs 27 cases against
what `lconvert` wrote (`make_expected.sh`), and against `lconvert` itself when it is installed. What `lconvert` was
seen to do:

* Several inputs: the header (languages, extras, location style) comes from the first file. A later message that is
  already there (the same id, or the same text when one of the two has no id) replaces it where it is, translation,
  locations and comments alike, without a warning; the others are added at the end. Duplicates are dropped from each
  file as it is read, with the warning naming that file.
* The filters run after `-target-language` and `-source-language` are applied and before the plural forms are fitted:
  a plural message that `-no-finished` or `-no-untranslated` drops is not reported as cut, and `-drop-translations`
  (which also drops obsolete and vanished messages, and makes the rest unfinished) leaves empty forms that are padded.
  `-no-untranslated` drops a message only when every form is empty.
* `-drop-tags` takes regular expressions that must match the whole name (without `extra-`) of a message's extras and of
  the file's; it may be given several times. A pattern that does not compile matches nothing; `ntlconvert` says so
  once instead of at every match.
* `-no-ui-lines` takes the line from locations in `.ui` and `.jui` files (case sensitive), which drops them from a TS
  file, since a location without a line is not written.
* `-sort-contexts` and `-sort-messages` compare names and source texts by UTF-16 code unit and keep the order of the
  file for equal ones.
* No language is guessed from a file name for a TS file, whatever the help says.

PO and POT are read and written (`tools/linguist/shared/po.cpp`); `tests/linguist/lconvert` has 52 cases. What
`lconvert` was seen to do with them:

* Writing: lines of at most 79 characters, prefix and quotes included. A string goes on one line if it fits and has no
  line break but at its end; otherwise `msgid ""` and lines broken after each `\n` and, to fit, after a space (the
  header's fields are never broken). Escapes `\a \b \t \n \v \f \r \" \\`, other control characters `\xN`, with `""`
  after it when a hexadecimal digit follows. References `#: file:line` (`file:-1` without a line, the file's
  references without a line after them), wrapped at 79; `#.` and `#` lines are not wrapped.
* msgctxt is `Context|disambiguation`, `~` and `|` escaped with `~`, the disambiguation alone for an empty context,
  when some message has a context (and the header says `X-Qt-Contexts: true`); otherwise the disambiguation.
* `#, fuzzy` for an unfinished or obsolete message with a translation; `qt-format` when the source text has `%1` or
  `%n` (not `%L1`) and the file's `po-flags` name no format. Obsolete and vanished messages are written with `#~`,
  even empty ones. A template has empty translations and one form for a plural message. Length variants are joined
  with U+2762.
* The header: the fields of the file read (`po-headers`), then `MIME-Version`, `Content-Type`,
  `Content-Transfer-Encoding`, `Plural-Forms` (from the language's rules: 16 expressions, `nplurals=1; plural=0;` for a
  known language without rules, none for an unknown one or a variant such as `sr@latin`), `X-Language`,
  `X-Source-Language`, `X-Qt-Contexts`. `-locations` is ignored; a relative mode gives a warning.
* Reading: the language comes from `X-Language` only, or else from the file name, the whole name first (`in.po` gives
  `id_ID`, `fr.po` `fr_FR`). `#~` is vanished, with `#, fuzzy` obsolete; `qt-format` is dropped; the `#.` lines are
  joined without a separator, and trimmed; `#. ts-id` gives the id; a reference without a line goes to
  `po-references`. Every entry with an empty msgid is a header, even with a context. Errors are collected and end
  with exit code 2: "PO parsing error: premature end of line N.", "... extra characters on line N.", "... invalid
  escape '\x' (line N).", "PO-format error in line N: '...'", "Unexpected PO header format '...'".
* Known difference: when an entry with an empty msgid and a context comes after the header (a message with an empty
  source text, such as lupdate's TRANSLATOR comments), `lconvert` keeps a slice of the file's lines as the header
  comment; `ntlconvert` keeps only that entry's comments.

XLIFF 1.2 is read and written (`tools/linguist/shared/xliff.cpp`). What `lconvert` was seen to do:

* A `<file>` for each file name of the messages' first locations, in the order they first come (`original=""` for
  messages without a location, `Obsolete_PO_entries` for obsolete ones without one), `datatype` `cpp` (cpp, cxx, hpp,
  hxx, c++), `c` (c, h, cc, hh, ch), `x-trolltech-designer-ui` (ui) or `plaintext`; languages with `-`, the source
  language `en` when there is none (and `en` read back as none). In each, a `<group>` per context (none for the empty
  context), then the units. Indentation two spaces a level.
* A unit's id is the message's id, or `_msgN` counting the messages without one in the order written (read back as
  none). `translate="no"` for obsolete and vanished messages, `approved="yes"` for finished and vanished ones,
  `state="needs-review-translation"` on a non-empty target of an unfinished one. A previous source text goes into an
  `<alt-trans>` with the target, and the unit then has no target of its own (the previous plural text likewise, with
  `trolltech:plural="yes"`). Then the locations (the file and line, the file left out when it is the unit's; none at
  all when the first location has no line), `x-gettext-msgctxt` and `x-gettext-previous-msgctxt` context groups, the
  extras as `trolltech:` elements, and the developer's and translator's notes.
* A plural message is a `<group restype="x-gettext-plurals">` holding those details and a unit per form, `ID[i]`, with
  the source text in the first and `po-msgid_plural` (or the source text) in the others.
* `& < > " '` are escaped; `\a \b \v \f` become `<ph id="phN" ctype="x-ch-bel">\a</ph>` (N counting through the
  file); other control characters but tab, line feed and carriage return `&#xN;`, which `lconvert` (and Nt's XML
  reader) then refuses to read back. Length variants are joined with U+2762.
* Reading: a unit without a location gets its file's name, line -1, when the file has one.
* Known differences: `lconvert` writes the extras of an element in a random order (a hash's); `ntlconvert` sorts them
  by name. The column of an XML error comes from Nt's `QXmlStreamReader` and can differ from Qt's.

QPH and QM are read and written too (`tools/linguist/shared/qph.cpp`, and a reader in `qm.cpp`), which completes
`ntlconvert`'s formats; `tests/linguist/lconvert` has 75 cases.

* QPH: no XML declaration, `<!DOCTYPE QPH>`, `<QPH language=.. sourcelanguage=..>` (each only when set), a `<phrase>`
  per message with `<source>`, `<target>` (plural forms joined with `@`, length variants with U+2762) and
  `<definition>` for the disambiguation; `& < > " '` escaped, control characters but tab, line feed and carriage
  return as decimal `&#N;`. Read back, every phrase is an unfinished message without a context. An XML error ends the
  phrase book silently, with the phrases before it.
* QM output is what `lrelease` writes without options, and nothing is printed about it. Reading: the messages in the
  order of the hash table (by hash), a field the file leaves out (as a compressed one does) taken from the message
  before, every message finished, plural when it has more than one form, or when the language has one form and the
  source text has `%n`. A file without the magic number gives "QM-Format error: magic marker missing" (exit code 2);
  one cut short inside a section exits with 2 and prints nothing.

Left of milestone 5: nothing known. The plan's `-sort-contexts`, `-no-ui-lines` and the other filters apply to every
format as `lconvert` applies them (sorting only to TS output).

Milestone 6 is written: `ntlupdate` reads `.js`, `.mjs`, `.qs` and `.qml` files (`tools/linguist/shared/js.cpp`: a
lexer and a recursive-descent parser of the JavaScript and QML that Qt's parser accepts, then the meta comments in
order of position). Its test, `nt_lupdate_qml_tests`, runs `tests/linguist/lupdate-qml/cases.txt`: an application
(QML, a `.ui.qml` form, a script, a module, a form and C++, read by name, through a `.qrc` and as a directory, then
edited and merged into a translated TS file) and about 175 probes, each on one point. 961 `.qml` and `.js` files of
Qt's own modules give the same TS file and output as `lupdate` 6.10; of 400 files from npm packages, none gives a
different TS file (156 print different errors, below). What `lupdate` does with scripts, as observed:

* The whole file is parsed first: a file with a syntax error gives no message, and its error (file, line, column, the
  source line, a caret) is printed after the warnings of every file and the merge's conflicts, as is that of a form.
  The parser is that of ES2016 with `?.`, `??`, `**`, numeric separators, generators, classes with methods, arrow
  functions, destructuring and tagged templates; `async`/`await` are plain names, and object spread, class fields,
  BigInt, optional catch bindings, logical assignment and `import()` are errors. `import` and `export` only in `.mjs`.
  A raw line break in a string is allowed in `.qml` only.
* A call counts when it ends (an inner call first) and takes the meta comments before its name. The end of a statement
  (not of a function or class declaration in JavaScript; of every member in QML, the root object too) discards the
  comments before it with "Discarding unconsumed meta data". The context is the file name without its last suffix.
* `qsTr`/`QT_TR_NOOP` (a second argument that is a string is the disambiguation; three arguments make it plural),
  `qsTranslate`/`QT_TRANSLATE_NOOP` (four), `qsTrId`/`QT_TRID_NOOP` (two). A text is a string, a template (its head
  when it has substitutions; a template with substitutions as the whole text of `qsTr` is refused with a warning) or
  `+` between them; anything else skips the call silently. `obj.qsTr()` is not a call to `qsTr`.
* `//%` takes double-quoted strings only, `//=` warns that it is deprecated and makes `qsTrId` drop the call.
  TRANSLATOR comments give a message each, never merged: the same comment read twice is in the TS file twice.
* File order: forms and scripts in the order given, C++ after them; a directory is scanned in case-insensitive order.

Known differences: on a file both tools refuse, `lupdate`'s parser recovers and may print several errors, and its
message names the token it would have needed; `ntlupdate` stops at the first error and chooses the message by a few
rules that agree on Qt's own error probes. When messages with an empty id or text meet a message with the same id in
another context (three files of the probes), `lupdate`'s merge depends on the order of the files in a way
`ntlupdate` does not follow.

`-tr-function-alias` is there too, for C++ and scripts alike, and `findMessage()`, which `lupdate` reads as
`translate()` and `ntlupdate` did not read; the cases `alias-*` and `encoding` of `tests/linguist/lupdate-qml` check
them. What `lupdate` does, as observed:

* The option takes `function+=alias` (one more spelling) or `function=alias` (the only one), separated by commas (empty
  ones skipped), and may be given several times; each applies in turn, and `-help` lists the spellings as they stand
  where it is given. The function's name ends at the first `=` (`tr-=a` names `tr-`). An unknown function, a mapping
  without `=` and an empty alias end the run with exit code 1 and lupdate's message (after an unknown function, the
  list of functions, without a line break at the end).
* One table maps each spelling to one function: a spelling of two functions belongs to the later one in the list of
  the help (`tr+=translate` changes nothing; `translate+=tr` makes `tr()` a `translate()`, also in C++, and
  `qsTr+=tr` makes C++ lose `tr()`). C++ reads only its functions and scripts only `qsTr`, `qsTranslate`, `qsTrId` and
  the three `NOOP`s. C++ warnings name the function (`tr()`), script warnings the spelling (`myTr()`).
* Qt 4's encoding argument of `translate()` and `QT_TRANSLATE_NOOP3()`: a fourth argument that starts with
  `UnicodeUTF8` (alone or after `QCoreApplication::` or `QApplication::`) does not make the message plural; one that
  starts with `Latin1`, `DefaultCodec` or `CodecForTr` warns "Unsupported encoding Latin1/DefaultCodec/CodecForTr" at
  its line, with four arguments or more. `ntlupdate` made every fourth argument a count and said nothing.

Milestone 7 is begun, in four steps, each tested and checked on its own. The reference is `linguist` 6.10 itself,
observed through Qt's public API: a generic plugin of Nt's own (loaded into it with `QT_QPA_GENERIC_PLUGINS`, on the
offscreen platform, in `~/.cache/nt-linguist/ui-probe`, not in the repository) dumps its menus, actions, shortcuts,
tool bars, docks and widgets, drives it (select, keys, dialogs) and grabs pictures with `QWidget::grab()`.

* 7a. The window and the editing: `tools/ntlinguist/` with the menus, actions, shortcuts, tool bars and docks of
  `linguist` (same texts, object names and places); several TS files open at once, one column of states and one
  editor per language (`app_{de,pl}.ts` in the title); the Context and Strings views with their state icons, tints,
  counts and sorting; the message editor (source text and its plural, developer comments, per language the
  translation or its plural forms and the translator comment); navigation (next, previous, unfinished), Done, Done and
  Next, Copy from source text; open, open read-only, recent files, save, save as, save all, close; the counter in the
  status bar. Test: a driven session on the offscreen platform (open, translate, mark done, save, diff the TS file
  against what `linguist` saves after the same steps).
  Status (7a done, not yet packaged): `tools/ntlinguist/` builds `ntlinguist`; `nt_linguist_app_tests` opens the
  German file of the `~/.cache/nt-linguist/gui/f1` session, finishes "Save changes?" with Done and Next, types and
  finishes "Copy %1 to %2", saves, and compares with what `linguist` saved after the same steps (two lines change; the
  test builds the expected file from its input rather than keep `linguist`'s). The pictures match `linguist`'s
  layout after three fixes in Nt Widgets that it showed: `QMainWindow::setCorner()` now changes the layout (the
  Context dock runs down the left side), `QTreeView` headers are left aligned (Qt's tree headers are, its table
  headers are centered) and leave a section with no text blank, and `QHeaderView` draws the `Qt::DecorationRole`
  icon of the model's header data (the state columns) and shows its tool tip.
* 7b. Checking and helping: the five validations with the Warnings dock and the state icons that show them; Phrases
  and guesses (guesses from the other contexts, `Ctrl+1`...); phrase books (new, open, close, edit, print, add to);
  batch translation; search and translate; find; translation file settings; statistics; release, release as,
  release all; print.
  Status (validations and guesses done): `tools/ntlinguist/validator.cpp` makes the four checks of the Validation menu
  as `linguist` 6.10 makes them, recorded from 56 cases (`~/.cache/nt-linguist/gui/v3`, `v4`): an accelerator is a
  `&` before anything but `&`, and only whether there is one counts; the ending punctuation is `.`, `:`, `!` or `?`
  (one class, with their full-width forms) or an ellipsis (`...`, `…`), after trailing whitespace; the leading and
  trailing whitespace must be equal (a tab is not a space, NBSP counts); place markers `%1` to `%99` are compared with
  their counts, `%01` is `%1`, `%L1` is not; each non-empty plural form needs `%n` or `%Ln`, unless a single count
  takes it (the German singular). Unfinished translations are checked, empty, obsolete and vanished ones are not.
  The warnings show in the Warnings dock (prefixed with the language's name when several files are open), the status
  bar and the state icons (an orange check, a red `!`), and in the context's icon. Guesses: every translation of the file that is not unfinished (the message's own, vanished ones too), whose
  source text has a bigram Dice coefficient of at least 0.3 with the message's (case and whitespace ignored), the
  likest first, five by default (Show more, Show fewer); `linguist`'s measure is not public, and this one gives its
  lists for 17 of 26 recorded messages. Writing it showed that the range operator of the numerus rules skipped its
  upper bound when the count was below the range, in `QTranslator` too (Arabic 100 took form 4); fixed in both.
  Status (phrase books and translation file settings done): `tools/ntlinguist/phrasebook.cpp`, `phrasebookbox.cpp`
  and `translationsettingsdialog.cpp`, recorded from `linguist` 6.10 (`~/.cache/nt-linguist/gui/p1` to `p6`, driven
  through Open Phrase Book, since a `.qph` on the command line is read as a TS file). Phrases match by words: lower
  case, `&` dropped, split at anything but letters, marks and digits ("Open-file" and "Open File..." match "Open
  file", "openfile" and "Profile" do not); for each word of the source text in turn, the phrases that start with it
  and whose words come one after the other anywhere in the text, the phrase added last first, so a phrase comes again
  for each word it starts with. They are listed above the guesses; `Ctrl+1`... still count the guesses only. The
  Phrase matches warning, "A phrase book suggestion for '<first word>' was ignored.", comes only when a phrase is the
  whole source text by its words and the translation contains (same words rule) the target of no such phrase; it is
  the last warning. Phrase books: New (a file, then the settings; written at once), Open, Close (asks "Do you want to
  save phrase book '<name>'?"), Edit (the Edit Phrase Book box, sorted by source phrase, New Entry adds "(New Entry)",
  edits go into the book at once), Add to Phrase Book (`Ctrl+T`: one book, "Adding entry to phrasebook <name>", OK
  or Cancel; more, "Select phrase book to add to", the last opened first) with the message's source and translation.
  Written as `linguist` writes them: `sourcelanguage` before `language`, locale names as lupdate makes them ("en"
  gives "en_US"), unlike `lconvert`. The settings dialog (also Translation File Settings) lists POSIX and Nt's
  QLocale languages ("German (Deutsch)", English without its own name), and the territories Nt has for the
  language, "Any Territory" first.
  Status (find and search and translate done): `tools/ntlinguist/finddialog.cpp`, recorded from `linguist` 6.10
  (`~/.cache/nt-linguist/gui/f2`). Find (not modal) looks in the source texts, comments (the disambiguation, the
  developer's and the translator's) and translations of every file, case ignored unless Match case, the `&` of
  accelerators ignored by default, a regular expression if asked, obsolete messages too unless Skip obsolete, and
  only finished or unfinished messages if the status filter says so. Find Next goes from the message after the
  current one in the order of the views, once per message, wrapping around with "Search wrapped." in the status bar
  (also when the only match is the current message); a found message closes the dialog; none gives "Cannot find the
  string '<text>'." and the dialog stays. F3 and Shift+F3 repeat it, once something was looked for. Search And
  Translate ("Search And Translate in '<file>'") matches whole source texts of the current file, case ignored unless
  asked, from the top each time it is opened or the text changes; Translate puts the translation in (unfinished unless
  "Mark new translation as finished") and finds the next; at the end "No more occurrences of '<text>'. Start over?";
  Translate All says "Translated <n> entry(s)".
  Status (batch translation done): `tools/ntlinguist/batchtranslationdialog.cpp`, recorded from `linguist` 6.10
  (`~/.cache/nt-linguist/gui/b1`). Batch Translation of the current file ("Batch Translation of '<file>'", not modal,
  stays open after Run) gives each message whose source text is exactly a phrase's (case and all) the translation of
  the first such phrase of the first book that is on, in the list's order (Move up, Move down); untranslated
  unfinished messages only, unless "Retranslate entries with existing translation" (translated ones too) and
  "Translate also finished entries" (finished ones too); finished unless "Set translated entries to finished" is off;
  "Batch translated <n> entries" in "Linguist batch translator". Plural messages are left alone (not recorded).
  Status (statistics done): `tools/ntlinguist/statisticsdialog.cpp`, recorded from `linguist` 6.10
  (`~/.cache/nt-linguist/gui/s3`). View > Statistics (not modal, refreshed while open) counts the open files:
  characters are the non-white-space characters ('&' included), characters with spaces the whole length, words the
  runs of letters, digits, marks and '_'; the source column counts messages that are not obsolete, the translation
  columns the finished and unfinished translations; then the translatable messages, finished and unfinished, each
  with and without warnings, and the total with the obsolete ones.
  Status (print done): `tools/ntlinguist/printout.cpp`, recorded from the PDF `linguist` 6.10 prints on A4
  (`~/.cache/nt-linguist/gui/pr2`, `pr3` for page breaks, `pr4` for phrase books; the probe's `printpdf:` step, run
  with no CUPS server so that no job can reach a real printer). File > Print (on when a file is open) prints the
  current file, Phrases > Print Phrase Book the chosen book; "Printing completed" or "Printing aborted". Units are
  1/96 inch inside the printer's margins plus 18 on each side; fonts 10 and 8 points (13 and 11 units). Each page:
  the name (the TS file's without its folder, the phrase book's full path) and the page number right aligned at the
  top, the date (`QDateTime::toString()`) under them, a black rule at 34, rows from 48. Messages: per context its
  name in bold ("Context: <name>"), rules above (not at the top of a page) and below; the source text at 0, wrapped at
  40 % of the width, its disambiguation in italics under it, 4 % in and 4 units lower; the translation (each plural
  form on its line, empty ones too) at 44 %; the state ("finished", "unfinished", "obsolete" also for vanished) right
  aligned 2 units from the edge; a dotted light grey rule 4 under each row, the next row 2 under it; 16 from the end
  of a context to the next one's rule; a row goes to the next page unless it ends 53 above the bottom; the context's
  name stays with its first row (not recorded). Extra and translator comments are not printed. Phrase books: source,
  translation and definition (italics) at 0, 240/731 and 480/731 of the width, wrapped at 31 %, no rules. Linguist's
  offscreen printout was in Liberation Sans; ntlinguist uses the interface font.
* 7c. Sources and Forms: the source file with the message's line highlighted; the form preview of `.ui` files
  through `QUiLoader`, with the widget of the text highlighted; the QML preview as far as Nt Qml goes. The editors'
  highlighting (place markers, accelerators, tags; visualized whitespace, NCR mode, length variants, zoom), which needs
  `QSyntaxHighlighter` in Nt Gui.
  Status (source view and form preview done): `tools/ntlinguist/sourcecodeview.cpp` and `formpreviewview.cpp`,
  recorded from `linguist` 6.10 (`~/.cache/nt-linguist/gui/sv1`, `fp1`-`fp3`). The dock shows the file of the
  message's first location (the current file's message, else the first file's that has it), relative to the TS
  file's folder; its tool tip is the absolute path. Source files: read only, in the interface font, the line across
  the view in the highlight colour at a quarter (203,226,241 with Fusion) and centred; a line past the end highlights
  the first; "File <path> not available" or "Source code not available" in italics. `.ui` files: the form in a window
  of an MDI area, at the form's minimum size; each text shows its translation (whatever its state, obsolete too) or
  "#" and its source; the widgets that show a text of the current message (context, source and disambiguation, not
  the line: two buttons "OK" are both highlighted though the message names one line) get the palette's Dark colour
  as background and Light as text; the window title highlights the whole form. A changed translation shows at once
  (the form is loaded again). Known differences: the window is wider than Linguist's, since Nt's widgets have larger
  minimum sizes (Qt lets "Remember me" be cut), and `QMdiSubWindow` draws its title bar without Qt's icon and
  buttons; `QMdiSubWindow::minimumSizeHint()` leaves out its widget's minimum size (Qt's includes it).
  Status (QML preview): `linguist` (`~/.cache/nt-linguist/gui/qp1`) draws a `.qml` location's document with Qt Quick,
  without a highlight (offscreen, without its texts either); with View > QML preview off it shows the document in the
  source view, its line highlighted. Nt has no Qt Quick, so `ntlinguist` does the latter: QML preview is unchecked and
  off until Nt Quick (see the roadmap) can draw the document.
  Status (highlighting): `linguist` (`~/.cache/nt-linguist/gui/hl1`) underlines the character after an accelerator
  `&` ("&&" is an ampersand), draws place markers dark green (`%1`, `%n`; of `%L1` only the `%`), tags dark magenta with
  attribute names in italics and values dark green, and entities (`&amp;`, `&nbsp;`) red; View > Visualize whitespace
  (on at first) shows `·` for spaces, `→` centred in a tab's space and `¶` at the end of a line followed by another.
  Colours from the picture with the white of the antialiasing taken out. `ntlinguist` does the same in every field
  (`MessageHighlighter` in `messageeditor.cpp`; pictures in `~/.cache/nt-linguist/gui/hl2`, made by the app test with
  `NT_LINGUIST_TEST_GRABS`), with the new `QSyntaxHighlighter`, `QTextBlockUserData`, `QTextOption::Flags` and
  `QTextDocument::contentsChange()` in Nt Gui; `QPlainTextEdit` (and `QTextEdit` with plain text) measures and draws a
  highlighter's formats.
  Status (length variants): `linguist` (`~/.cache/nt-linguist/gui/ncr1`, fixtures `app_de.ts` and `lv.ts`) shows a field
  for each variant of a translation (joined with U+009C in the model), also with View > Length Variants off; the
  source keeps U+009C in its one field (drawn as a missing glyph). With it on, the fields are indented by 30 pixels on
  each side, a 24-pixel "+" sits centred 3 pixels above each field and after the last (12 pixels more above the first
  field, 18 below the last), and a "-" beside each field. "+" inserts an empty variant there and focuses it, "-" removes
  its variant and empties the only one; the "-" of the focused field has Alt+Delete (its tool tip says so). Saving
  writes `variants="yes"` with a `<lengthvariant>` per field, empty ones too. `ntlinguist` does the same
  (`FormMultiWidget` in `messageeditor.cpp`, `testLengthVariants`, picture `gui/hl2/length-variants.png`). Nt Widgets
  fix on the way: `QLayout::invalidate()` now invalidates the layouts up to the window (it stopped at the widget, so a
  field that grew inside nested boxes did not grow the box), and `updateGeometry()` does nothing in a widget being
  destroyed (test `testNestedLayoutGrowth`).
  Observed for the next steps: NCR mode applies to the translation fields only; it shows each UTF-16 unit that is not
  printable (`QChar::isPrint()`), other than tab and line feed, as `&#x<lowercase hex>;` (surrogate halves each);
  the stored translation is always the editor's text with `&#x..;`/`&#..;` decoded (named entities stay), and with NCR
  mode off the field shows the stored text decoded; changing message unchecks it. `linguist` crashes when NCR mode is
  checked on a message with length variants, and hangs on `<byte value="x1"/>`. Zoom (View > Zoom) sets the text fields
  (not the labels) to int(9 x 1.2^n) points, refusing a step outside 7 to 32 points; Reset to default goes back to 9.
  Status (NCR mode, zoom): `ntlinguist` does both as observed above (`MessageEditor::toNcr()`/`fromNcr()`, `zoomIn()`,
  `zoomOut()`, `resetZoom()`; `testNcrAndZoom`), and encodes each length variant in NCR mode where `linguist` crashes.
  The zoom is kept in the settings since 7d. Nt Core fix on the way: `QChar::isPrint()` is false for every category
  Other_* as in Qt (format characters, surrogates and private use were printable); the widgets that take typed text
  test its first code point, so a character outside the BMP is still typed (`testTypedEmoji`). 7c is done.
* 7d. Help (the manual opens Nt's page), About, What's This, the settings (`open-nt/ntlinguist`), the pictures beside
  `linguist`'s with Fusion in both, and `ntlinguist` in the `nt6-linguist` package and the installer (done early, as an
  option of its own beside Nt Linguist, on request), a `.desktop` file and the TS MIME type.
  Observed (Linguist 6.10, `close` step of the probe, which closes the window so that it saves): every setting is in a
  group named after Qt's major and minor version (`[6.10]`): `Geometry/WindowGeometry`, `MainWindowState`,
  `PhraseViewHeader`, `Options/EditorFontsize` (the unrounded float, 12.96 after two zoom steps; the zoom multiplies
  it by 1.2 while its integer part stays at most 32 and divides it while it stays at least 7), `Options/LengthVariants`,
  `Options/VisualizeWhitespace`, `Options/NumberOfGuesses` (Show more and Show fewer step by 5, never below 5, no top),
  `Validators/{Accelerator,EndingPunctuation,PhraseMatch,PlaceMarkers,SurroundingWhitespace}`, `OpenedPhraseBooks`
  (an array of `FileName`, reopened at start) and `RecentlyOpenedFiles`, a list of string lists: the files opened
  together are one entry, shown as their common prefix and suffix around the parts that differ (`app_{de,fr}.ts`) with
  a submenu of All and each file, relative to the current directory when inside it. Display guesses and QML preview
  are not kept. What's This and tool tip texts on about 40 actions and the panels and the Find and Search And
  Translate dialogs; Help > Manual opens Qt Assistant. With one file open nothing is tinted (state columns, editor
  box); the language box reaches 5 pixels further out than the source fields.
  Status: `ntlinguist` keeps the same keys in a group named after Nt's version (`[6.2]`, `readSettings()`,
  `writeSettings()`; `testSettings`), the recent file groups, the What's This and tool tip texts (`testHelp`), and
  Help > Manual opens https://open-nt.github.io/Nt6/ntlinguist.html. It installs `org.open_nt.ntlinguist.desktop`
  (`MimeType=text/vnd.trolltech.linguist`, the TS type that shared-mime-info already has) and an icon of its own,
  `assets/tool-icons/ntlinguist.svg` (drawn like the Nt logo by `make_tool_icons.py`, hicolor scalable), also the
  window icon. The
  tints and the box margin follow `linguist`. Nt Widgets fixes on the way: the buttons of a tool bar and of a dock
  title take no focus (the first tool button had the focus frame), a tool button takes its action's What's This text,
  and in What's This mode a click on a menu item shows the item's text instead of triggering it.
  Pictures (`linguist -style Fusion` against `ntlinguist -style Fusion`, offscreen, 1100x800): the tool bar icons are
  `ntlinguist`'s own (assets/linguist-icons). Left for Nt Widgets, not `ntlinguist`: the dock title bar (Fusion: 19
  pixels high with 10x10 framed float and close glyphs in 18x14 buttons; Nt: taller, with "+" and "x"), the tool bar
  (Fusion: a vertical gradient from #f8f8f8 to #f0f0f0 and a grip of six centred 2x2 dots with a light edge; Nt: flat,
  single-pixel dots the whole height) and the size grip (not drawn by Fusion offscreen). 7d is done.
* 7e. The Fusion look of the tool bars and dock widgets in Nt Widgets, left from 7d. Observed (a small program built
  against Qt 6.10 and Nt, offscreen and on xcb at scale 2, light and dark, with other window colours to see where
  each colour comes from): every colour follows the palette's Window and nothing else. A tool bar is a gradient across
  it from `Window.lighter(104)` to Window, with lines of a one-pixel pen: on a horizontal bar a light first row, a dark
  next to last and a light last row; on the right a dark first and a light second column; on the left a dark last
  column (dark is black at alpha 60, light white at 90). Its grip is two lines of six dots, 3 pixels apart, at 5 and
  8 from the start, across from `(extent - 1) / 2 - 8` (horizontal) or `- 6` (vertical); a dot is a pixel of grey 136
  at alpha 130 with a light pixel to the right, below and diagonally. Items sit 4 pixels from the edges, 9 more after
  the grip, a pixel apart; the last bar of a line takes the rest of it unless one asks to expand. Tool buttons are 8
  by 7 pixels larger than their contents, 8 more across with a text; an arrow, or a button with neither icon nor
  text, has the icon's size as its contents. A docked dock widget has no frame; its title bar is
  `max(font height, 14) + 2` high, the title at 4 pixels on Window, and the buttons are 18 by 14, a pixel apart and
  from the right, `(height - 15) / 2` from the top, with Fusion's `SP_TitleBarNormalButton` and
  `SP_DockWidgetCloseButton`: a framed 10x10 (and 20x20) glyph in #6c6a67 at fixed opacities, whatever the palette;
  hovered and pressed they get the tool button panel.
  Status: `QFusionStyle` draws `CE_ToolBar`, `PE_IndicatorToolBarHandle` and `CE_DockWidgetTitle`, has those icons in
  `standardIcon()` and Qt's `CT_ToolButton`; `QToolBar`, `QDockWidget` and `QMainWindow` use them when the style is
  Fusion itself (`QtPrivate::fusionStyle()`, not NtAdwaita or windows11, which derive from it), and
  `testFusionToolBarAndDock` checks the sizes and colours. Offscreen every pixel is within 2 of Qt's. 7e is done.
  The differences it left were fixed afterwards (2026-12-14): aliased pens follow Qt's pixel rule at every scale, QIcon
  never scales a pixmap up, an inactive window paints with the palette's inactive group (the dark dock title is
  #b5b5b5), the default font is 9 points, point sizes become whole pixels, text is kerned, and the module headers
  include the modules they need. On the harness at scale 2 the differing pixels went from 10881 to 2828. Still
  different: Qt draws xcb text with subpixel antialiasing, and on GNOME it takes its palette from the GTK theme
  (Yaru's selection colour #e95420 where Nt uses the portal's accent, and Yaru's or Adwaita's light colours).

Milestone 8 (2026-12-14). Most of it came early, with the milestones it served: the four tools are their own
components (`Tool_ntlupdate`, `Tool_ntlrelease`, `Tool_ntlconvert`, `Tool_ntlinguist`), grouped into the
`nt6-linguist` package of Debian, RPM and pacman (not `nt6-tools`: Linguist got a package of its own, like
Designer), and two options of the installer (Nt Linguist, selected by default, and the window beside it);
`NtLinguist.cmake` and `NtLinguistProject.cmake` go with the CMake package (`Base`, in `libnt6-dev`), and
`find_package(Nt6 COMPONENTS LinguistTools)` finds the exported tools; `doc/linguist.h` ("Using Nt Linguist":
marking texts, CMake, loading, the command lines, translators, differences) and `doc/ntlinguist.h` (the window);
the `linguist/` example of nt6-examples (`notes`, German and French, switching language as it runs, `notes --check`
as its test); `org.open_nt.ntlinguist.desktop` with `text/vnd.trolltech.linguist` and the icon (7d). Checked at the
end: the components installed from the build tree into a prefix of their own build the example, its
`update_translations` leaves the TS files as committed (but for the path of the build directory in the plurals
file, which Qt writes the same way: `PLURALS_TS_FILE` is updated in `.lupdate/` of the build, and its locations are
relative to that, `../../src/main.cpp`, where the other TS files have `main.cpp`), and its test passes. The
differences in "Using Nt Linguist" now describe the finished window. Milestone 8 is done, and with it the plan;
what is left is in "Later, each its own decision".
