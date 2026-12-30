"""Build one private, numbered PSP test album from private WAVs and named tracks.

Run at the project root. Row 1 and row 15 use the same 20 seconds.
The recipe is tracked. Music, the cover and measured results stay local.
Work in a temporary directory so a failed encode never looks like a
finished album and never changes an earlier test.
"""
import csv
import json
import os
from pathlib import Path
import runpy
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
    """Convert a faded twenty-second passage from the matching source track.

    A short fade at both cuts avoids clicks when comparing transitions.
    Only the external encoders need an intermediate WAV. Give Opus
    the real input rate so its header can distinguish 44.1 from 48 kHz.
    """
    kind, setting = row["codec"], row["setting"]
    # Standalone Main and LTP use a later verse so the comparison
    # with earlier MP4 checks need not repeat the same passage.
    standalone = kind in ("aac_main", "aac_ltp") and row["ext"] == "aac"
    # Use a fresh passage for profiles identified inside the music packets.
    start = "90" if setting.endswith("-implicit") else "60" if standalone else "30"
    # Choose a different passage when testing the new stereo packet order.
    if kind == "aac_er_scl":
        start = "120"
    # xHE uses an earlier passage of these tracks. Give the encoder
    # a fresh WAV in the private working directory, never a source song.
    if kind == "xhe":
        start = "12"
    # Rows 123 and 124 must begin on the same note and at the same
    # level. Row 11 keeps its original passage and encoding settings.
    atrac_comparison = kind == "atrac3" and setting in ("LP4", "132k")
    if atrac_comparison:
        start = "150"
    base = FFMPEG + ["-ss", start, "-i", source, "-t", "20", "-map", "0:a:0",
                     "-map_metadata", "-1", "-ar", row["hz"], "-ac", row["channels"],
                     "-af", "afade=t=in:d=0.1,afade=t=out:st=19.8:d=0.2"]
    # Lossy encoding can push peaks above the original recording's
    # loudest sample. Leave the same headroom in each comparison pair.
    if kind == "aac_er_scl" or atrac_comparison:
        base[-1] += ",volume=-3dB"
    if kind == "xhe":
        # Christian Helmrich's exhale 1.2.2 writes a music-only MP4.
        # Preset 5 produces the 1,024-sample layout used by this test.
        wav = work / (target.stem + ".wav")
        base[-1] += ",volume=-3dB"
        subprocess.run(base + [wav], check=True)
        subprocess.run([os.environ.get("EXHALE", "exhale"), setting.removeprefix("xHE"),
                        wav, target], check=True)
        return
    if kind in ("aac_scalable", "aac_er_lc", "aac_er_scl"):
        # Types 6, 17 and 20 have no ADTS profile code. Write the MP4 boxes directly.
        pcm = subprocess.check_output(base + ["-f", "s16le", "-"])
        runpy.run_path("tests/fixtures/scalable_encoder.py")["encode_scalable"](
            pcm, int(row["hz"]), int(row["channels"]), target, setting)
        return
    if kind == "aac_ssr":
        # This encoder needs NumPy only when making the SSR rows.
        # FFmpeg supplies the source samples and copies packets unchanged.
        raw = work / (target.stem + ".aac")
        pcm = subprocess.check_output(base + ["-f", "s16le", "-"])
        runpy.run_path("tests/fixtures/ssr_encoder.py")["encode_ssr"](
            pcm, int(row["hz"]), int(row["channels"]), raw)
        subprocess.run(FFMPEG + ["-f", "aac", "-i", raw, "-c:a", "copy",
                                 "-bsf:a", "aac_adtstoasc", target], check=True)
        return
    if kind.startswith("atrac") or kind in ("opus", "aac_ltp", "aac_er_ltp", "aac_er_ltp_vcb"):
        # Keep each tool's input separate until the whole album passes.
        wav = work / (target.stem + ".wav")
        subprocess.run(base + ["-c:a", "pcm_s16le", wav], check=True)
        if kind in ("aac_ltp", "aac_er_ltp", "aac_er_ltp_vcb"):
            # FAAC 1.28 with MPEG-4 LTP enabled writes ADTS packets.
            # A shared stereo window repeats the left prediction data on
            # the right in this encoder. Give each ear independent settings.
            # Copy packets to MP4 without re-encoding or losing prediction.
            raw = work / (target.stem + ".aac")
            virtual = kind == "aac_er_ltp_vcb"
            tool = os.getenv("FAAC_LTP_MAP", "faac-map") if virtual else os.getenv("FAAC_LTP", "faac-ltp")
            result = subprocess.run([tool, "--no-midside", "-b", setting[:-1], "-o", raw, wav],
                                    check=True, text=True, stdout=subprocess.PIPE if virtual else None)
            # FAAC already framed this stream as ADTS. Keep those
            # seven-byte headers when the player will open a .aac file.
            if standalone:
                shutil.copyfile(raw, target)
                return
            if kind != "aac_ltp":
                # The ADTS profile field has no room for type 19.
                encoder = runpy.run_path("tests/fixtures/scalable_encoder.py")
                rate, channels = int(row["hz"]), int(row["channels"])
                # The map encoder emits the original compressed recording
                # and the section boundaries observed while writing each ear.
                rows = None
                if virtual:
                    rows = [tuple(map(int, line.split()[1:])) for line in result.stdout.splitlines()
                            if line.startswith("BOOK ")]
                packets = encoder["er_ltp_packets"](raw, rate, channels, rows)
                mode = "LTP-VCB" if virtual else "ER-LTP"
                encoder["write_packet_movie"](packets, rate, channels, target, mode)
                return
            subprocess.run(FFMPEG + ["-i", raw, "-c:a", "copy", "-bsf:a", "aac_adtstoasc",
                           "-metadata", "title=" + target.stem, "-metadata", "artist=Eve",
                           "-metadata", "album=" + ALBUM.name, target], check=True)
        elif kind == "opus":
            subprocess.run(["opusenc", "--quiet", "--bitrate", setting[:-1],
                            "--title", target.stem, "--album", ALBUM.name,
                            "--artist", "Eve", wav, target], check=True)
        else:
            # The suffix selects the container. Only LP4 needs a special
            # preset. Plain atrac3 gives 384 bytes per packet on row 124.
            preset = "atrac3_lp4" if kind == "atrac3" and setting == "LP4" else kind
            subprocess.run([os.getenv("ATRACDENC", "atracdenc"), "-e", preset,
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
    elif kind in ("aac_ld", "aac_eld"):
        # Low delay changes the packet duration. Keep the encoder's MP4
        # timing table and check the profile and packet count below.
        # The suffix selects samples per channel. Strip it before
        # passing the remaining bitrate (for example 128k) to FDK.
        length = "480" if setting.endswith("-480") else "512"
        # Keep the ELD profile. SBR adds treble instructions to the
        # same profile and needs its own encoder switch.
        sbr = setting.endswith("-sbr") or setting.endswith("-sbr-480")
        options = ["-c:a", "libfdk_aac", "-profile:a", kind, "-frame_length", length,
                   "-b:a", setting.removesuffix("-480").removesuffix("-sbr")]
        if sbr:
            options += ["-eld_sbr", "1"]
    elif kind == "aac_main":
        # A Main profile tag alone does not exercise prediction. Ask
        # for that tool explicitly and verify its use after encoding.
        # Only this encoder needs an older binary with -aac_pred.
        base[0] = os.getenv("AAC_MAIN_FFMPEG", "ffmpeg")
        options = ["-c:a", "aac", "-profile:a", "aac_main", "-aac_pred", "1", "-b:a", setting]
    elif kind in ("heaac", "heaac2"):
        profile = "aac_he" if kind == "heaac" else "aac_he_v2"
        # For the mono v1 comparison encode each passage twice. M4A
        # declares HE first and MP4 adds a marker after the core settings.
        # A -sync suffix requests that second layout for v2 as well.
        sync = setting.endswith("-sync") or (row["channels"] == "1" and row["ext"] == "mp4")
        # Zero leaves only the LC core in the description. The player
        # must inspect the first music packet to identify treble and stereo.
        signaling = "0" if setting.endswith("-implicit") else "1" if sync else "2"
        setting = setting.removesuffix("-sync").removesuffix("-implicit")
        options = ["-c:a", "libfdk_aac", "-profile:a", profile, "-signaling", signaling, "-b:a", setting]
    elif kind == "dts":
        options = ["-c:a", "dca", "-strict", "-2", "-b:a", setting]
    # Numbered WAVs are Eve. A named source carries its artist in
    # the folder name, so switching albums also changes the credit.
    artist = "Eve" if source.parent == SOURCE else source.parent.name.split(" - ", 1)[0]
    subprocess.run(base + options + ["-metadata", "title=" + target.stem,
                   "-metadata", "artist=" + artist, "-metadata", "album=" + ALBUM.name, target], check=True)


def prediction_count(target, ltp=False):
    """Count packets that ask the decoder to predict at least one band.

    Wrap the original packets in ADTS without changing their contents.
    A seven-byte header gives each size. This small fixture check reads
    only the first channel element of the mono or stereo clips we encode.
    Skip an unfamiliar element instead of guessing where its flags start.
    """
    data = subprocess.check_output(FFMPEG + ["-i", target, "-map", "0:a:0", "-c:a", "copy",
                                            "-f", "adts", "-"])
    profile = 3 if ltp else 0  # ADTS stores the object type minus one.
    count = pos = 0
    while pos < len(data):
        # The length includes this header. Reject a truncated or empty
        # packet so pos always advances to the next complete header.
        h = data[pos:pos + 7]
        length = (int.from_bytes(h[3:6], "big") >> 5) & 8191
        if h[:2] != b"\xff\xf1" or h[2] >> 6 != profile or length <= 7 or pos + length > len(data):
            raise ValueError(f"Expected profile {profile} ADTS packet at {pos} in {target}")
        payload = data[pos + 7:pos + length]
        pos += length
        # Bits 0–2 name the element, then four bits name the instance.
        # Mono has an eight-bit gain. Stereo can share one window.
        bits = "".join(f"{b:08b}" for b in payload[:12])
        if bits[:3] == "000":
            start = 15
        elif bits[:3] == "001":
            start = 8 if bits[7] == "1" else 16  # A separate window follows the gain.
        else:
            continue
        # Short windows have no prediction. A long window gives six
        # bits for the band count, then two profile-specific flags.
        if len(bits) < start + 12 or bits[start+1:start+3] == "10" or bits[start+10] == "0":
            continue
        bands = min(40, int(bits[start+4:start+10], 2))
        if ltp:
            # The first channel must actually use LTP. Its 11-bit delay
            # and three-bit gain index precede the individual band flags.
            if bits[start+11] == "0":
                continue
            first = start + 26
        else:
            # Main resets add a five-bit group number before the flags.
            first = start + 12 + 5 * int(bits[start+11])
        if len(bits) >= first + bands and "1" in bits[first:first+bands]:
            count += 1
    return count


def inspect(target, row):
    """Check the file headers and decode to the end before publishing a row.

    The PSP badge follows the original Opus rate. The desktop decoder
    always reports 48000. Keep the measured rate and the recipe separate.
    Count bytes of decoded 16-bit audio to include files without a duration tag.
    SSR uses the packet clock instead because desktop FFmpeg can skip its gain.
    """
    if row["codec"] in ("aac_scalable", "aac_er_lc", "aac_er_scl", "aac_er_ltp", "aac_er_ltp_vcb"):
        mode = {"aac_er_ltp": "ER-LTP", "aac_er_ltp_vcb": "LTP-VCB"}.get(row["codec"], row["setting"])
        return runpy.run_path("tests/fixtures/scalable_encoder.py")["inspect_scalable"](
            target, int(row["hz"]), int(row["channels"]), mode)
    # The default desktop AAC decoder rejects low-delay SBR. Use
    # FDK for both the header probe and the decoded length in this case.
    eld_sbr = row["codec"] == "aac_eld" and "-sbr" in row["setting"]
    decoder = ["-codec:a", "libfdk_aac"] if eld_sbr else []
    info = json.loads(subprocess.check_output(["ffprobe", "-v", "error", *decoder, "-select_streams",
                      "a:0", "-show_streams", "-of", "json", target]))["streams"][0]
    kind = row["codec"]
    if kind == "atrac3" and row["setting"] in ("LP4", "132k"):
        # Both sides report ATRAC3 stereo. Check the rate so that a
        # mistaken preset cannot give us the same recording twice.
        packet_bytes = 192 if row["setting"] == "LP4" else 384
        # There are 1024 stereo pairs in each packet. RIFF stores whole
        # bytes/s, so 8268.75 becomes 8268 (66144 bits/s). OMA keeps
        # the packet size and the probe can report all 66150 bits/s.
        expected_rate = packet_bytes * int(row["hz"]) * 8 // 1024
        if row["ext"] == "at3":
            expected_rate = expected_rate // 8 * 8
        if int(info.get("bit_rate", 0)) != expected_rate:
            raise ValueError(f"Expected {row['setting']} at {expected_rate} bits/s in {target}")
    rate = int(info["sample_rate"])
    channels = int(row["channels"])
    expected = {"pcm": pcm_codec(row) if kind == "pcm" else None, "heaac": "aac", "heaac2": "aac",
                "xhe": "aac", "aac_eld": "aac", "aac_ld": "aac", "aac_main": "aac", "aac_ltp": "aac", "aac_ssr": "aac",
                "atrac3plus": "atrac3p"}.get(kind, kind)
    # FFmpeg may expand one HE channel to two identical outputs.
    # Verify the actual configuration and count the decoded slots below.
    output_channels = info["channels"]
    mono_he = kind == "heaac" and channels == 1
    if row["setting"].endswith("-implicit"):
        # Verify the half-rate core, including the mono core of stereo v2.
        # A fully signaled HE file would exercise an older decoder path.
        core = 7 if rate == 44100 else 6
        layout = 1 if mono_he or kind == "heaac2" else 2
        if row["ext"] == "aac":
            with target.open("rb") as stream:
                h = stream.read(7)
            if h[2] != 0x40 | (core << 2) or h[3] >> 6 != layout:
                raise ValueError(f"Wrong ADTS core in {target}")
        else:
            config = subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "a:0",
                     "-show_entries", "stream=extradata", "-show_data", "-of", "default=nw=1", target])
            data = bytes.fromhex(config.split(b"00000000: ")[1].split(b"  ")[0].decode())
            if data != (0x1000 | (core << 7) | (layout << 3)).to_bytes(2, "big"):
                raise ValueError(f"Expected a bare LC description in {target}")
    elif mono_he:
        config = subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "a:0",
                    "-show_entries", "stream=extradata", "-show_data", "-of", "default=nw=1", target])
        expected_config = {("44100", "m4a"): "2b8a0800", ("48000", "m4a"): "2b098800",
                           ("44100", "mp4"): "138856e5a0", ("48000", "mp4"): "130856e598"}
        data = config.split(b"00000000: ")[1].split(b"  ")[0].replace(b" ", b"")
        if data.decode() != expected_config[row["hz"], row["ext"]] or output_channels not in (1, 2):
            raise ValueError((target, config))
    if (info["codec_name"], rate, channels if mono_he else output_channels) != (
            expected, 48000 if kind == "opus" else int(row["hz"]), channels):
        raise ValueError((target, info))
    if kind == "opus":
        # OpusHead stores the input rate as four little-endian bytes at offset 12.
        with target.open("rb") as stream:
            header = stream.read(4096)
        start = header.index(b"OpusHead") + 12
        if int.from_bytes(header[start:start + 4], "little") != int(row["hz"]):
            raise ValueError(f"Wrong Opus source rate in {target}")
    # FFprobe can assume parametric stereo for a bare mono HE core.
    # Require identical samples in both ears below before accepting mono.
    guessed_stereo = mono_he and row["setting"].endswith("-implicit") and info.get("profile") == "HE-AACv2"
    if expected == "aac" and not guessed_stereo and info.get("profile") != {"xhe": "xHE-AAC", "aac": "LC", "aac_eld": "ELD", "aac_ld": "LD", "aac_main": "Main", "aac_ltp": "LTP", "aac_ssr": "SSR", "heaac": "HE-AAC", "heaac2": "HE-AACv2"}[kind]:
        raise ValueError((target, info.get("profile")))
    if kind == "xhe":
        # FFprobe reads the profile. Decode with the same FDK family
        # as the PSP so a successful header alone cannot pass this row.
        decoder = ["-codec:a", "libfdk_aac"]
    if kind in ("aac_ld", "aac_eld"):
        # ELD by itself does not establish the presence of treble
        # instructions. The last bit of byte 2 switches them on.
        if kind == "aac_eld":
            config = subprocess.check_output(["ffprobe", "-v", "error", *decoder,
                         "-select_streams", "a:0", "-show_entries", "stream=extradata",
                         "-show_data", "-of", "default=nw=1", target])
            data = bytes.fromhex(config.split(b"00000000: ")[1].split(b"  ")[0].decode())
            if bool(data[2] & 1) != eld_sbr:
                raise ValueError(f"Wrong ELD treble mode in {target}")
        # At 48 kHz, 20 seconds needs about 2,000 short packets or
        # 1,875 ordinary ones. Allow a few extra packets for encoder delay.
        pairs = 480 if row["setting"].endswith("-480") else 512
        if abs(int(info["nb_frames"]) * pairs - 20 * rate) > 2048:
            raise ValueError(f"Unexpected low-delay packet duration in {target}")
    if kind in ("aac_main", "aac_ltp") and not prediction_count(target, kind == "aac_ltp"):
        raise ValueError(f"No predicted bands found in {target}")
    if kind == "aac_ssr":
        # A desktop AAC decoder can ignore the gain and play the wrong
        # waveform. Check the container clock here and test PCM separately.
        seconds = int(info["nb_frames"]) * 1024 / rate
        if not 19.7 < seconds < 20.3:
            raise ValueError(f"Wrong SSR packet count in {target}")
        return [rate, round(seconds, 3), round(target.stat().st_size * 8 / seconds / 1000, 1)]
    if row["setting"].endswith("bit"):
        depth = int(info.get("bits_per_raw_sample", 0)) or info["bits_per_sample"]
        if depth != int(row["setting"][:-3]):
            raise ValueError((target, depth))
    # Count samples in decode order. Some RIFF ATRAC packets share a
    # timestamp. Generate consecutive timestamps only for this PCM pipe.
    pcm = subprocess.check_output(FFMPEG + decoder + ["-i", target, "-map", "0:a:0",
                                           "-af", "asetpts=N/SR/TB", "-f", "s16le", "-"])
    if mono_he and output_channels == 2:
        samples = memoryview(pcm).cast("h")
        if samples[::2] != samples[1::2]:
            raise ValueError(f"Different channels in mono file {target}")
    seconds = len(pcm) / (2 * output_channels * rate)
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
                # The encoder chooses the passage for each comparison.
                if row["source"].isdigit():
                    source, = SOURCE.glob(f"{int(row['source']):02} - *.wav")
                else:
                    # A second album can also have a track 03. Resolve
                    # its explicit folder and filename inside the fixture tree.
                    source = ROOT / row["source"]
                tag = row["setting"] if row["setting"] != "fixed" else row["codec"]
                channel = "M" if row["channels"] == "1" else "S"
                # The rate badge only has drawings for 44.1 and 48 kHz.
                # Keep unusual values legible even on older installations.
                if row["hz"] not in ("44100", "48000"):
                    tag += " " + row["hz"] + "Hz"
                # Browse sorts filenames alphabetically. A100 follows
                # 99 without renaming earlier files or breaking bookmarks.
                prefix = f"{number:02}" if number < 100 else f"A{number}"
                name = f"{prefix} {source.stem[5:]} {tag} {channel}.{row['ext']}"
                target = staged / name
                print(name, flush=True)
                encode(source, target, row, work)
                # Both custom encoders have separate waveform checks in tests/
                pc = "header checked" if row["codec"] in ("aac_ssr", "aac_scalable", "aac_er_lc", "aac_er_scl", "aac_er_ltp", "aac_er_ltp_vcb") else "decoded"
                report.writerow([name, *row.values(), *inspect(target, row), pc, "pending", "pending"])
        # Publishing an empty album would make a broken recipe look valid.
        if not list(staged.glob("*.mp3")):
            raise ValueError("Missing the MP3 reference tracks")
        staged.rename(ALBUM)
