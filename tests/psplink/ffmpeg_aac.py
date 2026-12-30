"""Prepare the same AAC comparison for PPSSPP and a PSP using local music.

Run from the project root after building ffmpeg_aac.mk. Only the isolated
reader gets these input lists. Run again with --check after both decodes.
The reports hold measurements, so checking never needs to record the PSP.
"""
from pathlib import Path
import array
import math
import shutil
import subprocess
import sys

root = Path("tmp/ffaac")
module = root / "trial/codecs/ffmpeg.prx"
album = Path("tests/fixtures/formats/Format Battery")
host = root / "probe"
emulator = root / "emu/.ppsspp"
checking = sys.argv[1:] == ["--check"]
if not checking and sys.argv[1:]:
    raise SystemExit("Use no arguments to prepare inputs or --check to compare both reports")

# The last two tests belong together. LOAS must fail without losing the
# next ordinary AAC-LC song. Keep the order identical on both machines.
cases = []
for number in (104, 105, 106, 107, 57, 61, 65, 72, 76, 80, 88, 92, 100, 25, 53):
    prefix = ("A" if number >= 100 else "") + str(number)
    recording, = album.glob(prefix + " *")
    cases.append((str(number) + recording.suffix, recording))

# An implicit HE recording stores extension information inside packets.
# Use different pitches in each ear and a quiet high tone in both.
signal = "0.1*sin(2*PI*440*t)+0.05*sin(2*PI*13500*t)|0.1*sin(2*PI*880*t)+0.05*sin(2*PI*14000*t)"
for profile, kbps in (("aac_he", 64), ("aac_he_v2", 40), ("aac_low", 128)):
    for suffix in (("latm", "aac") if profile == "aac_low" else ("aac", "m4a")):
        name = profile + "." + suffix
        cases.append((name, host / name))
        if not checking:
            host.mkdir(parents=True, exist_ok=True)
            subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "lavfi", "-i",
                            "aevalsrc=" + signal + ":s=44100:d=3", "-c:a", "libfdk_aac",
                            "-profile:a", profile, "-signaling", "0", "-b:a", f"{kbps}k",
                            host / name], check=True)

if not checking:
    for folder, base in ((host, "host0:/ffaac/probe/"), (emulator, "ms0:/")):
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(module, folder / "ffmpeg.prx")
        with (folder / "cases.txt").open("w") as out:
            for name, recording in cases:
                if recording != folder / name:
                    shutil.copyfile(recording, folder / name)
                out.write(base + name + "\n")
    raise SystemExit(0)

# Compare every result except elapsed time, which depends on the device.
# In particular, a crash truncates the list and fails the strict zip.
blocked = {"65.m4a", "72.m4a", "76.m4a", "80.m4a", "88.m4a", "92.m4a", "100.m4a", "aac_low.latm"}
reports = [(folder / "report.tsv").read_text().splitlines() for folder in (emulator, host)]
for (name, recording), emu, psp in zip(cases, *reports, strict=True):
    records = []
    for line in (emu, psp):
        filename, *numbers = line.split("\t")
        assert Path(filename).name == name
        values = list(map(int, numbers))
        records.append(values[:3] + values[4:])
    assert records[0] == records[1], name
    hz, pairs, last, left, right, peak_l, peak_r, different = records[0]
    if name in blocked:
        assert hz < 0 and not pairs and last < 0, name
        continue
    # Decode the complete input on the desktop. Compare each ear separately
    # so a stereo file decoded as dual mono cannot pass a combined level test.
    rate, channels = map(int, subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
        "stream=sample_rate,channels", "-of", "csv=p=0", recording]).split(b","))
    assert hz == rate and last == 0 and (different == 0) == (channels == 1), name
    pcm = array.array("h", subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", recording, "-f", "s16le", "-"]))
    if sys.byteorder != "little":
        pcm.byteswap()
    # Older MOV readers can emit encoder padding trimmed by modern FFmpeg.
    # Allow the measured delay only for these HE test cases.
    allowance = 8192 if name in ("25.m4a", "53.m4a", "aac_he.m4a", "aac_he_v2.m4a") else 1024
    delta = pairs - len(pcm) // channels
    assert abs(delta) <= allowance, (name, delta)
    for ear, (energy, peak) in enumerate(((left, peak_l), (right, peak_r))):
        side = pcm[ear % channels::channels]
        assert abs(peak - max(map(abs, side))) <= 1, name
        assert abs(10 * math.log10(energy / sum(x*x for x in side))) < 0.01, name
    print(name, pairs, "pairs, difference from desktop", delta)
print("PASS", len(cases) - len(blocked), "decodes and", len(blocked), "clean rejections")
