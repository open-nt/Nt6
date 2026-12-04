# SQLite3 Multiple Ciphers

[SQLite3 Multiple Ciphers](https://github.com/utelle/SQLite3MultipleCiphers) (SQLite3MC) by Ulrich Telle: SQLite
with encryption of the database file. **MIT licence**, see `LICENSE`. The crypto is in the source (no OpenSSL), so
it builds for Android and every desktop alike.

- Version: SQLite3 Multiple Ciphers 2.7.1, on SQLite 3.54.1 (the same SQLite as `third_party/sqlite`).
- Source: <https://github.com/utelle/SQLite3MultipleCiphers/releases/download/v2.7.1/sqlite3mc-2.7.1-sqlite-3.54.1-amalgamation.zip>
- SHA-256 of the zip, as in the release's `sqlite3mc-2.7.1-SHA256SUMS`:
  `d6bc59678e015c5ac6d3ec5d7b657c351230b36c8052b185e446c9d52ba01af0`
- Files: `sqlite3mc_amalgamation.c`, `sqlite3mc_amalgamation.h`, `sqlite3.h` from the zip, exactly as published
  (the shell, `sqlite3ext.h` and the archive's README are not used). `LICENSE` is the one of the `v2.7.1` tag.
- Changes: none.

## What uses it

With the CMake option `NT_SQLITE_CIPHER` (ON by default) Nt SQL compiles this amalgamation instead of the plain
`third_party/sqlite`, also when the system has an SQLite. `-DNT_SQLITE_CIPHER=OFF` (or `NT_BUNDLED_SQLITE=OFF`)
uses the plain SQLite again, and then a passphrase makes `open()` fail.

The build defines `CODEC_TYPE=CODEC_TYPE_SQLCIPHER`, so the default cipher is the SQLCipher 4 compatible scheme
(AES-256-CBC, HMAC-SHA512, PBKDF2-HMAC-SHA512 with 256000 rounds, 4096 byte pages): the files open with the
standard `sqlcipher` tools and with the same passphrase. Other schemes are chosen per connection with
`PRAGMA cipher=...` as SQLite3MC documents. Temporary files are not encrypted; the amalgamation keeps temporary
data in memory by default (`SQLITE_TEMP_STORE=2`).

## Updating

Download the new amalgamation zip from the releases page, check it against the release's SHA256SUMS, replace the
three files, `LICENSE`, and the version, URL and hash above.
