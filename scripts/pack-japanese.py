#!/usr/bin/env python3
"""Rebuild the read-only Japanese music font from the upstream Shinonome archive.

Run with the .orig.tar.gz path from src/fonts/README.md. The normal build
uses the checked-in result and never needs the network or a desktop font.
"""

from hashlib import sha256
from pathlib import Path
import struct
import sys
import tarfile

# Read a single known file, leaving the rest of the archive untouched.
archive = Path(sys.argv[1])
if sha256(archive.read_bytes()).hexdigest() != 'b5527bbd77a4d8df66c938015c3c85f75da488cfd4d3d9366f6563b090b32895':
    sys.exit("Expected the original Shinonome 0.9.11 archive from Debian")
with tarfile.open(archive) as source:
    font = source.extractfile('xfonts-shinonome-0.9.11/bdf/shnmk14.bdf').read().decode('ascii')

# JIS X 0208 assigns a row and a column. Setting both high bits turns
# those coordinates into a pair Python's EUC-JP reader understands.
pictures = {}
names = {}
for block in font.split('STARTCHAR ')[1:]:
    jis = int(block.splitlines()[0], 16)
    letter = (jis | 0x8080).to_bytes(2, 'big').decode('euc_jp')
    rows = block.split('BITMAP\n')[1].split('ENDCHAR')[0].splitlines()
    if len(rows) != 14 or 'BBX 14 14 0 -2\n' not in block:
        sys.exit(f"Unexpected cell size at {letter}")
    pictures[ord(letter)] = [int(row, 16) for row in rows]
    names[int.from_bytes(letter.encode('shift_jis'), 'big')] = ord(letter)

# Two sorted tables allow binary searches. Names use Shift JIS on the PSP,
# while the same picture can occur in a Unicode tag or an emulator filename.
if len(names) != 6879 or len(pictures) != 6879:
    sys.exit('Incomplete JIS X 0208 font')
output = bytearray()
for pair, code in sorted(names.items()):
    output += struct.pack('<HH', pair, code)
for code, rows in sorted(pictures.items()):
    output += struct.pack('<15H', code, *rows)
# A torn copy or accidental change must not turn into misleading titles.
# Match the player's unsigned 32-bit multiplication, including wraparound.
checksum = 2166136261
for byte in output:
    checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
output += struct.pack('<I', checksum)
Path('src/fonts/shinonome14.bin').write_bytes(output)
