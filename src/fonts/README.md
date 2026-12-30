# Japanese music labels

Thanks to the Electronic Font Open Laboratory (/efont/), Yasuyuki Furukawa,
H. Kagotani, Toshihiro Takada and the Shinonome contributors for the
14-dot Gothic drawings. The [upstream license](LICENSE.txt) permits
conversion, embedding and redistribution. The license and [credits](AUTHORS.txt)
are copied from the archive and converted from EUC-JP to UTF-8.

Rebuild from the [Debian mirror of the original Shinonome 0.9.11 archive](https://deb.debian.org/debian/pool/main/x/xfonts-shinonome/xfonts-shinonome_0.9.11.orig.tar.gz)
with `python3 -B scripts/pack-japanese.py path/to/xfonts-shinonome_0.9.11.orig.tar.gz`.
The script checks the archive digest and reads only `bdf/shnmk14.bdf`.

The build copies the pack to `language/fonts/shinonome14.bin` beside
each player. The worker [checks the pack](../../specs/integrity.md#music_font_check)
in small batches on first launch and on a cache rebuild. Only the first
matching music label needs the tables to stay in memory. Each little-endian
16-bit number in the first table is part of a Shift JIS to Unicode pair.
The second table stores one Unicode number and fourteen rows per character.
Each row uses the fourteen high bits for pixels, left to right.
The last four bytes contain the little-endian FNV-1a checksum for the
preceding 233,886 bytes. A failed check leaves the original text font
usable. See the [loading example](../../specs/japanese.md#memory-and-limits).
