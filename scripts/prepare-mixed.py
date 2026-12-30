"""Build one private, numbered PSP test album from the local Kaizin WAVs.

Run at the project root. Row 1 and row 15 use the same 20 seconds.
The recipe is tracked. Music, the cover and measured results stay local.
Work in a temporary directory so a failed encode never looks like a
finished album and never changes an earlier test.
"""
import csv
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path("tests/fixtures/formats")
SOURCE = ROOT / "WAV 44100"
ALBUM = ROOT / "Format Battery"
FFMPEG = ["ffmpeg", "-nostdin", "-v", "error", "-xerror", "-n"]


def pcm_codec(row):
    """Choose the stored sample layout. AIFF puts the high byte first.

    Eight-bit WAV uses unsigned bytes. A float and an integer with similar
    widths still need different readers, so verify the exact encoder name.
    """
    if row["setting"] == "float32":
        return "pcm_f32le"
    if row["setting"] == "8bit":
        return "pcm_u8"
    order = "be" if row["ext"] == "aiff" else "le"
    return "pcm_s" + row["setting"][:-3] + order


def encode(source, target, row, work):
    """Convert seconds 30 through 50 directly from the matching source WAV.

    A short fade at both cuts avoids clicks when comparing transitions.
    Only the two external encoders need an intermediate WAV. Give Opus
    the real input rate so its header can distinguish 44.1 from 48 kHz.
    """
    kind, setting = row["codec"], row["setting"]
    base = FFMPEG + ["-ss", "30", "-i", source, "-t", "20", "-map", "0:a:0",
                     "-map_metadata", "-1", "-ar", row["hz"], "-ac", row["channels"],
                     "-af", "afade=t=in:d=0.1,afade=t=out:st=19.8:d=0.2"]
    if kind.startswith("atrac") or kind == "opus":
        # Keep each tool's input separate until the whole album passes.
        wav = work / (target.stem + ".wav")
        subprocess.run(base + ["-c:a", "pcm_s16le", wav], check=True)
        if kind == "opus":
            subprocess.run(["opusenc", "--quiet", "--bitrate", setting[:-1],
                            "--title", target.stem, "--album", ALBUM.name,
                            "--artist", "Eve", wav, target], check=True)
        else:
            # atracdenc chooses OMA, RIFF or AEA from the output suffix.
            subprocess.run([os.getenv("ATRACDENC", "atracdenc"), "-e", kind,
                            "-i", wav, "-o", target], check=True, stdout=subprocess.DEVNULL)
        return
    # FLAC accepts 24 significant bits in a 32-bit input word. WAV stores
    # the three bytes directly. Lossy codecs use a rate or quality instead.
    options = ["-c:a", kind, "-b:a", setting]
    if kind == "pcm":
        options = ["-c:a", pcm_codec(row)]
    elif kind == "flac":
        options = ["-c:a", "flac", "-frame_size", "4096", "-sample_fmt",
                   "s16" if setting == "16bit" else "s32"]
    elif kind == "alac":
        options = ["-c:a", "alac", "-sample_fmt", "s16p"]
    elif kind == "mp3":
        rate = ["-q:a", setting[1:]] if setting.startswith("V") else ["-b:a", setting]
        options = ["-c:a", "libmp3lame", "-id3v2_version", "3"] + rate
    elif kind == "vorbis":
        options = ["-c:a", "libvorbis", "-q:a", setting[1:]]
    elif kind in ("heaac", "heaac2"):
        profile = "aac_he" if kind == "heaac" else "aac_he_v2"
        options = ["-c:a", "libfdk_aac", "-profile:a", profile, "-signaling", "2", "-b:a", setting]
    elif kind == "dts":
        options = ["-c:a", "dca", "-strict", "-2", "-b:a", setting]
    subprocess.run(base + options + ["-metadata", "title=" + target.stem,
                   "-metadata", "artist=Eve", "-metadata", "album=" + ALBUM.name, target], check=True)


def inspect(target, row):
    """Check the file headers and decode to the end before publishing a row.

    The PSP badge follows the original Opus rate. The desktop decoder
    always reports 48000. Keep the measured rate and the recipe separate.
    Count bytes of decoded 16-bit audio to include files without a duration tag.
    """
    info = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-select_streams",
                      "a:0", "-show_streams", "-of", "json", target]))["streams"][0]
    kind = row["codec"]
    rate = int(info["sample_rate"])
    channels = int(row["channels"])
    expected = {"pcm": pcm_codec(row) if kind == "pcm" else None, "heaac": "aac", "heaac2": "aac",
                "atrac3plus": "atrac3p"}.get(kind, kind)
    if (info["codec_name"], rate, info["channels"]) != (
            expected, 48000 if kind == "opus" else int(row["hz"]), channels):
        raise ValueError((target, info))
    if kind == "opus":
        # OpusHead stores the input rate as four little-endian bytes at offset 12.
        with target.open("rb") as stream:
            header = stream.read(4096)
        start = header.index(b"OpusHead") + 12
        if int.from_bytes(header[start:start + 4], "little") != int(row["hz"]):
            raise ValueError(f"Wrong Opus source rate in {target}")
    if expected == "aac" and info.get("profile") != {"aac": "LC", "heaac": "HE-AAC", "heaac2": "HE-AACv2"}[kind]:
        raise ValueError((target, info.get("profile")))
    if row["setting"].endswith("bit"):
        depth = int(info.get("bits_per_raw_sample", 0)) or info["bits_per_sample"]
        if depth != int(row["setting"][:-3]):
            raise ValueError((target, depth))
    # Count samples in decode order. Some RIFF ATRAC packets share a
    # timestamp. Generate consecutive timestamps only for this PCM pipe.
    pcm = subprocess.check_output(FFMPEG + ["-i", target, "-map", "0:a:0",
                                           "-af", "asetpts=N/SR/TB", "-f", "s16le", "-"])
    seconds = len(pcm) / (2 * channels * rate)
    if not 19.7 < seconds < 20.3 or not any(pcm):
        raise ValueError(f"Short, long or silent clip {target} ({seconds}s)")
    return [rate, round(seconds, 3), round(target.stat().st_size * 8 / seconds / 1000, 1)]


if __name__ == "__main__":
    if ALBUM.exists():
        raise SystemExit(f"Already exists: {ALBUM}")
    with tempfile.TemporaryDirectory(dir=ROOT) as directory:
        work = Path(directory)
        staged = work / ALBUM.name
        staged.mkdir()
        shutil.copyfile(SOURCE / "cover.jpg", staged / "cover.jpg")
        with open("tests/fixtures/mixed.tsv") as recipe, (staged / "manifest.tsv").open("w") as results:
            rows = csv.DictReader(recipe, delimiter="\t")
            report = csv.writer(results, delimiter="\t", lineterminator="\n")
            report.writerow(["file", *rows.fieldnames, "decoded_hz", "seconds", "file_kbps", "pc", "ppsspp", "psp"])
            for number, row in enumerate(rows, 1):
                # A repeated source number always uses the same passage.
                index = int(row["source"])
                source, = SOURCE.glob(f"{index:02} - *.wav")
                tag = row["setting"] if row["setting"] != "fixed" else row["codec"]
                channel = "M" if row["channels"] == "1" else "S"
                # The rate badge only has drawings for 44.1 and 48 kHz.
                # Keep unusual values legible even on older installations.
                if row["hz"] not in ("44100", "48000"):
                    tag += " " + row["hz"] + "Hz"
                name = f"{number:02} {source.stem[5:]} {tag} {channel}.{row['ext']}"
                target = staged / name
                print(name, flush=True)
                encode(source, target, row, work)
                report.writerow([name, *row.values(), *inspect(target, row), "decoded", "pending", "pending"])
        # Publishing an empty album would make a broken recipe look valid.
        if not list(staged.glob("*.mp3")):
            raise ValueError("Missing the MP3 reference tracks")
        staged.rename(ALBUM)
