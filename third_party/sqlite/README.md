# SQLite

The SQLite amalgamation (`sqlite3.c`, `sqlite3.h`), exactly as published. SQLite is in the **public domain**: the
authors have dedicated it to the public, see <https://sqlite.org/copyright.html>. It is not part of what is MIT
licensed in this repository, and the blessing in the header of `sqlite3.c` is its licence.

- Source: <https://sqlite.org/2026/sqlite-amalgamation-3540100.zip> (version 3.54.1)
- SHA3-256 of the zip, as listed on <https://sqlite.org/download.html>:
  `92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30`
- Changes: none.

## What uses it

Nt SQL (`NtSql`) compiles `sqlite3.c` into itself, as the SQLite behind the `QSQLITE` driver, when

- Nt is cross compiled for Android, whose NDK has no SQLite, or
- the CMake option `NT_BUNDLED_SQLITE` is `ON` (it is `AUTO` by default), or
- it is `AUTO` and no SQLite 3 is found on the system.

`-DNT_BUNDLED_SQLITE=OFF` never uses it. The build defines `SQLITE_ENABLE_COLUMN_METADATA` (the driver reports
the table of a column), `SQLITE_THREADSAFE=2` (a connection is used by one thread at a time, as the driver
opens it) and `SQLITE_OMIT_LOAD_EXTENSION`; the source files of Nt are not changed.

## Updating

Download the new amalgamation zip, check its SHA3-256 against the download page, replace the two files and
the version, URL and hash above.
