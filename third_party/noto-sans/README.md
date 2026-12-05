# Noto Sans

The fonts here are **Noto Sans** (Regular and Bold) and **Noto Sans Mono** (Regular) by the Noto Project Authors.
They are **not** part of what is MIT licensed in this repository. They are under the **SIL Open Font License 1.1**;
[LICENSE](LICENSE) has it in full.

- Source: <https://github.com/notofonts/notofonts.github.io>, `fonts/NotoSans/hinted/ttf/` and
  `fonts/NotoSansMono/hinted/ttf/` (the releases of <https://github.com/notofonts/latin-greek-cyrillic>)
- Files: `NotoSans-Regular.ttf`, `NotoSans-Bold.ttf` and `NotoSansMono-Regular.ttf`
- Changes: none. The files are byte for byte as published.

## Where they are used

The WebAssembly build of Nt GUI embeds these fonts into every program, because a browser gives a WebAssembly program no
font files of its own. They are the fonts of the `wasm` platform, which `doc/wasm.h` describes. No other build of Nt
uses them. A program that ships them keeps this notice and the license with it, as the SIL Open Font License asks.
