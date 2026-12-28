"""Generate silent-test packets or inspect a report from he_aac.c.

Run without arguments to prepare six synthetic recordings. Pass a report
path to compare its blocks with the full decoder on the PC. The source
contains three simultaneous steady tones. No speaker output is needed.
"""
import cmath
import json
import math
from pathlib import Path
import struct
import subprocess
import sys

root = Path("tmp/he")
root.mkdir(parents=True, exist_ok=True)
profiles = [("aac_low", "128k", "LC"), ("aac_he", "64k", "HE-AAC"),
            ("aac_he_v2", "40k", "HE-AACv2")]
if len(sys.argv) == 1:
    # Encode locally. A full HE frame lasts 2,048 instants. Choose
    # exactly 20 left cycles, 44 right cycles and 576 treble cycles
    # per frame. LC has half those counts in 1,024 instants.
    cases = bytearray()
    for rate in (44100, 48000):
        high = "0.10*sin(2*PI*576*n/2048)"
        tones = f"0.20*sin(2*PI*20*n/2048)+{high}|0.20*sin(2*PI*44*n/2048)+{high}"
        for profile, bitrate, label in profiles:
            path = root / f"{rate}-{profile}.aac"
            subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-f", "lavfi",
                            "-i", f"aevalsrc={tones}:s={rate}:d=1", "-c:a", "libfdk_aac",
                            "-profile:a", profile, "-b:a", bitrate, "-f", "adts", str(path)], check=True)
            info = json.loads(subprocess.check_output([
                "ffprobe", "-v", "error", "-show_entries", "stream=profile,sample_rate,channels",
                "-of", "json", str(path)]))["streams"][0]
            if (info["profile"], int(info["sample_rate"]), info["channels"]) != (label, rate, 2):
                raise ValueError((path, info))
            # Keep ADTS intact. The PSP can remove the header for raw trials.
            data = path.read_bytes()
            pos = 0
            for packet in range(16):
                h = data[pos:pos + 7]
                size = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5)
                if not 7 < size <= 1543 or pos + size > len(data) or not h[1] & 1:
                    raise ValueError((path, packet, size))
                cases.extend(data[pos:pos + size].ljust(1600, b"\0"))
                pos += size
    (root / "cases.bin").write_bytes(cases)
    print("Six confirmed AAC recordings, 16 packets each")
    sys.exit(0)

report = Path(sys.argv[1]).read_bytes()
record = 20 + 8192
if len(report) != 34 * record:
    raise ValueError(f"Expected 34 observations, found {len(report)} bytes")
offset = 0
print("rate profile  decoder Hz/options   pairs    left tone L/R   right tone L/R   treble peak L/R")
for rate in (44100, 48000):
    for profile, _, label in profiles:
        path = root / f"{rate}-{profile}.aac"
        full = 1024 if label == "LC" else 2048
        # Compare the sixteenth decoded PC block with the sixteenth
        # input on the PSP. Initial delays change phase, not tone level.
        ref = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(path), "-f", "s16le", "-"])
        for trial in range(-1, 1 if label == "LC" else 8):
            if trial == -1:
                name = "PC reference"
                bank = ref[15 * full * 4:16 * full * 4]
            else:
                hz, flags, stage, status, count = struct.unpack_from("<IIIiI", report, offset)
                bank = report[offset + 20:offset + record]
                offset += record
                name = f"{hz:5} / {flags}"
                if hz != (rate // 2 if full == 2048 and trial < 4 else rate) or flags != trial % 4:
                    raise ValueError("Wrong trial order or damaged report")
                if status < 0 or not count:
                    print(rate, label, name, f"stage {stage}, result {status & 0xffffffff:08x}, size {count}")
                    continue
                # Count overwritten halves independently of byte versus
                # sample units. A half left at 0x55 cannot contain tones.
                if bank[4096:] == b"\x55" * 4096:
                    bank = bank[:4096]
                if bank == b"\x55" * len(bank):
                    raise ValueError("No samples written")
                name += f" ({count})"
            frames = len(bank) // 4
            pcm = struct.unpack(f"<{frames * 2}h", bank)
            levels = []
            # The same core tone spans 20 cycles in 1,024 or 2,048
            # samples. A short result cannot represent the high tone.
            # SBR can reconstruct one high tone as several neighboring
            # tones. Look for the strongest bin in that band. Even the
            # lowest bin is above the half-rate core's upper limit.
            tones = (10, 22) if full == 1024 else (20, 44)
            bands = [(tones[0],), (tones[1],), (288,) if full == 1024 else range(536, 617)]
            for band in bands:
                if band[0] >= frames // 2:
                    levels.append("out of band")
                    continue
                peaks = [0, 0]
                for cycles in band:
                    wave = [cmath.exp(-2j * math.pi * cycles * i / frames) for i in range(frames)]
                    for channel in (0, 1):
                        strength = abs(sum(x * w for x, w in zip(pcm[channel::2], wave)))
                        peaks[channel] = max(peaks[channel], round(2 * strength / frames))
                levels.extend(map(str, peaks))
            print(rate, label, name, frames, *levels)
