"""Check the PSP filename bytes, clipping and unavailable symbols on a PC.

Run from the repository root. No PSP SDK, songs or personal paths are needed.
"""

import ctypes as c
import os
import shutil
from pathlib import Path
import subprocess
import tempfile

# Run each failure case in a separate copy of the player library. Its
# one-shot lookup must remain independent of the previous launch.
with tempfile.TemporaryDirectory() as folder:
    library = Path(folder) / 'letters.so'
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fPIC',
                    '-shared', 'src/lib/music_text.c', '-o', library], check=True)
    source = Path("src/fonts/shinonome14.bin").read_bytes()
    root = Path.cwd()
    os.chdir(folder)
    font = Path("language/fonts/shinonome14.bin")
    font.parent.mkdir(parents=True)
    for case, damaged in [('missing', None), ('short', source[:-1]), ('extra', source + b'!'),
                          ('corrupt', bytes([source[0] ^ 1]) + source[1:])]:
        if damaged is not None:
            font.write_bytes(damaged)
        other = shutil.copyfile(library, library.with_name(case + '.so'))
        unavailable = c.CDLL(str(other))
        unavailable.music_bitmap.restype = c.c_void_p
        assert unavailable.music_font_prepare('音楽'.encode()) == 1
        unavailable.music_font_publish()
        assert not unavailable.music_bitmap(ord('勇'))
    # Give each malformed table a matching checksum. A reader checking
    # only length and checksum would accept all four of these files.
    audit = c.CDLL(str(library))
    Path("cache").mkdir()
    for offset, replacement in [(4, source[:2]), (6, source[2:4]),
                                (6879 * 4, b'\x01\x00'), (6879 * 4 + 2, b'\x03\x00')]:
        damaged = bytearray(source[:-4])
        damaged[offset:offset + 2] = replacement
        checksum = 2166136261
        for byte in damaged:
            checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
        font.write_bytes(damaged + checksum.to_bytes(4, 'little'))
        assert not audit.music_font_check(1)
    font.write_bytes(source)
    assert audit.music_font_check(0)
    key = Path('cache/font.key')
    os.utime(key, (1000000000, 1000000000))
    assert audit.music_font_check(0) and key.stat().st_mtime == 1000000000
    # Keep the modification time and trailer. A forced check must
    # still read the body and invalidate the old successful stamp.
    stamp = font.stat().st_mtime_ns
    font.write_bytes(bytes([source[0] ^ 1]) + source[1:])
    os.utime(font, ns=(stamp, stamp))
    assert not audit.music_font_check(1) and not key.exists()
    print('PASS sorted mappings, matching pictures, padding and forced font verification')
    font.unlink()
    text = c.CDLL(str(library))
    text.music_filename.argtypes = [c.c_char_p, c.c_size_t, c.c_char_p, c.c_size_t]
    text.music_filename.restype = None
    text.music_prefix.argtypes = [c.c_char_p, c.c_int]
    text.music_prefix.restype = c.c_size_t
    text.music_bitmap.argtypes = [c.c_uint]
    text.music_bitmap.restype = c.c_void_p
    text.music_next.argtypes = [c.c_char_p, c.c_size_t, c.POINTER(c.c_size_t)]
    text.music_next.restype = c.c_int

    # A Latin-only name must not even attempt an open. Supply the pack
    # later, then remove it to prove the prepared table survives redraws.
    assert text.music_font_prepare('Café – Piano'.encode()) == 0
    text.music_font_publish()
    assert not text.music_bitmap(ord('勇'))
    font.write_bytes(source)
    assert text.music_font_prepare('07 - アイドル.mp3'.encode('shift_jis')) == 1
    assert not text.music_bitmap(ord('勇'))
    font.unlink()
    text.music_font_publish()
    assert text.music_bitmap(ord('勇'))
    os.chdir(root)
    print('PASS lazy load, worker handoff, cache reuse, missing, short, long and damaged packs')

    # These are the actual two-byte spellings of the PSP's full-width names.
    for title in ('01 - 勇者', '03 - 祝福', '04 - 海のまにまに', '05 - ミスター',
                  '07 - アイドル', '08 - セブンティーン', '09 - アドベンチャー', '10 - 好きだ'):
        for encoding in ('shift_jis', 'utf8'):
            name = title.encode(encoding) + b'.mp3'
            display = c.create_string_buffer(96)
            text.music_filename(display, 96, name, len(name) - 4)
            assert display.value.decode() == title
            assert all(text.music_bitmap(ord(ch)) for ch in title if ord(ch) >= 128)
    # One Latin letter, a two-cell kanji and another Latin letter.
    mixed = 'A勇B'.encode()
    assert [text.music_prefix(mixed, i) for i in range(5)] == [0, 1, 1, 4, 5]
    text.music_filename(display, 4, mixed, len(mixed))
    assert display.value == b'A'
    assert not text.music_bitmap(0x1f3b5)
    for broken in (b'\xe5\x8b', b'\xc0\xaf', b'\xed\xa0\x80', b'\xf4\x90\x80\x80'):
        pos = c.c_size_t()
        assert text.music_next(broken, len(broken), c.byref(pos)) == -1 and pos.value == 1
    print('PASS Shift JIS and UTF-8 filenames, clipping, missing glyph and malformed sequences')
