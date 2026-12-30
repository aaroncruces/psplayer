"""Compare xHE-AAC diagnostic output against the original encoder input.

Run from the project root with one or more full-playback trace.tsv files.
Rows 118–121 of Format Battery need the local THE BOOK 4 MP3s. The logs
contain only counts, peaks and sums of squares. A desktop decoder with
the same loudness policy could reproduce a large volume error perfectly,
so make the input again directly from the user's recordings.
"""
import array
import csv
import math
from pathlib import Path
import subprocess
import sys

if len(sys.argv) < 2:
    raise SystemExit("Usage: python3 tests/check-xhe-levels.py trace.tsv [trace.tsv ...]")

with Path("tests/fixtures/mixed.tsv").open() as source:
    rows = list(csv.DictReader(source, delimiter="\t"))

# A full run has one line per row, even for songs outside the test.
# Feed the same four input measurements to each emulator or PSP log.
logs = {path: Path(path).read_text().splitlines() for path in sys.argv[1:]}
for number in range(118, 122):
    row = rows[number - 1]
    assert row["codec"] == "xhe"
    channels = int(row["channels"])
    rate = int(row["hz"])
    # Recreate the two fades and headroom used by prepare-mixed.py.
    # Decode the source MP3 directly so FDK cannot normalize the reference.
    raw = subprocess.check_output([
        "ffmpeg", "-nostdin", "-v", "error", "-xerror", "-ss", "12", "-i",
        Path("tests/fixtures/formats") / row["source"], "-t", "20", "-map", "0:a:0",
        "-ar", str(rate), "-ac", str(channels),
        "-af", "afade=t=in:d=0.1,afade=t=out:st=19.8:d=0.2,volume=-3dB", "-f", "s16le", "-"
    ])
    samples = array.array("h", raw)
    if sys.byteorder == "big":
        samples.byteswap()
    assert len(samples) == 20 * channels * rate
    # Squaring keeps opposite signs from cancelling. Both speakers get
    # the same reference when there is only one channel in the file.
    energy = [sum(x * x for x in samples[c::channels]) for c in range(channels)]
    for path, report in logs.items():
        index, opens, hz, pairs, elapsed, gap, late, left, right, lp, rp, different = map(
            int, report[number - 1].split())
        assert (index, opens, hz, late) == (number, 1, rate, 0)
        assert abs(pairs - 20 * hz) <= 1024 and (different == 0) == (channels == 1)
        assert max(lp, rp) < 32767
        # Include all output samples, even the last padded block. The
        # fixed clips should differ by less than 0.1 dB in either ear.
        delta = [10 * math.log10(value / energy[c % channels])
                 for c, value in enumerate((left, right))]
        print(path, number, "dB relative to input", *(round(d, 3) for d in delta))
        assert max(map(abs, delta)) < 0.1
