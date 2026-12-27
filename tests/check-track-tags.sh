#!/usr/bin/env bash
# Compare the same Ready screen with the demo's original ID3v2.4 tag
# and a replacement ID3v2.3 tag. All changes stay in a temporary copy.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p tmp/ppsspp-tests
work=$(mktemp -d "$PWD/tmp/ppsspp-tests/tags.XXXXXXXX")
cp release/EBOOT.PBP "$work/"
mkdir -p "$work/themes" "$work/codecs"
cp release/codecs/artwork.prx "$work/codecs/"
cp -R release/themes/classic "$work/themes/"
cp -R tests/fixtures/demo "$work/demo"

# Change only the tag. A large, unused picture frame puts the artist well
# beyond the old 4096-byte limit. The title and artist use opposite byte
# orders. An album artist must never replace a more specific performer.
python3 - "$work/demo/track.mp3" <<'PY'
from pathlib import Path
import sys

path = Path(sys.argv[1])
song = path.read_bytes()
assert song[:4] == b"ID3\x04"
length = 0
for byte in song[6:10]:
    length = length * 128 + byte
end = 10 + length
pos = 10
frames = [(b"APIC", bytes(220467)), (b"TPE2", b"\x00Wrong artist")]
while pos + 10 <= end and song[pos]:
    name = song[pos:pos + 4]
    size = 0
    for byte in song[pos + 4:pos + 8]:
        size = size * 128 + byte
    pos += 10
    if name in (b"TIT2", b"TPE1", b"TALB", b"TLEN"):
        text = song[pos + 1:pos + size].rstrip(b"\x00").decode("ascii")
        if name == b"TPE1":
            data = b"\x01\xfe\xff" + text.encode("utf-16-be")
        else:
            data = b"\x01\xff\xfe" + text.encode("utf-16-le")
        frames.append((name, data))
    pos += size

# Version 3 uses ordinary big-endian frame lengths. The tag length still
# stores only seven bits per byte. Keep all MP3 audio bytes unchanged.
tag = b"".join(name + len(data).to_bytes(4, "big") + b"\0\0" + data for name, data in frames)
size = bytes((len(tag) >> shift) & 127 for shift in (21, 14, 7, 0))
path.write_bytes(b"ID3\x03\0\0" + size + tag + song[end:])
PY

# Compare with the reviewed original Ready screen, including the clock.
# The exit test also confirms that decoding starts after the large tag.
bash scripts/ppsspp-test.sh --exit "$work/EBOOT.PBP" | tee "$work/run.log"
grep -qx 'ready eee56ad13d7644378e059312ead3fefb4df073dd4978ac0d568ae476c8d1c5fb' "$work/run.log"
echo "PASS UTF-16 labels, artist precedence, large picture skip and playback"
