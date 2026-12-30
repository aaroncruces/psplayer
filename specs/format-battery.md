# Format Battery

Open **Format Battery** and play 04 Aisai. Highlight 05 Avant and press ×.
The title on the bottom should still be Aisai. When its 20 seconds run out,
the next song should be 09 Avant. Both Avant files are valid WAVs. The first
uses floating point samples and the second uses 24-bit integers. YAPMP
currently plays the second one.

## Compare the recordings

Each [recipe row](../tests/fixtures/mixed.tsv) uses seconds 30 to 50 of one of
thirteen local Eve recordings. The same source number always uses the same passage.
The short fades prevent clicks at the cuts. The source WAVs came from MP3s.
Converting to 24 bits tests a reader's ability to unpack a file. It cannot
recover detail lost during the original MP3 encoding.

| Try these rows | What to compare |
| --- | --- |
| 01, 15, 25, 35 | Yoku as 128 kbps stereo MP3, 64 kbps mono MP3, HE-AAC and HE-AAC v2. The last uses the dedicated stereo module. |
| 02, 06, 16, 36 | Bouto in FLAC at 16 and 24 bits. Only the 96 kHz version is outside the player’s supported layouts. |
| 03, 17, 27 | Opus in .opus, .ogg and WebM. Row 17 reports the original 44.1 kHz even though the output runs at 48 kHz. |
| 11, 21, 31, 41 | Gunjo Sanka in ATRAC3, ATRAC3plus, ATRAC1 and ATRAC3plus again in OMA. |
| 14, 24, 34, 48 | Kotonoha in MP3 with constant 320 kbps and variable quality V2 or V4 at both common rates. |
| 05–08, 44–47 | Unsupported float WAV, 96 kHz FLAC, AIFF, CAF, MPEG-2 Layer III, 8-bit WAV, 96 kHz WAV and 32 kHz FLAC. |

Rows 49–52 add [mono HE-AAC v1](aac-playback.md#mono-he-aac-v1). They
pair the same passage in M4A and MP4 at each rate. Rows 53–56 add
[stereo HE-AAC v2](he-aac-stereo.md). Compare 53 with 55 at 44.1 kHz
and 54 with 56 at 48 kHz. Rows 57–60 use [AAC Main prediction](aac-main.md) in stereo then mono at 44.1 and 48 kHz. Rows 61–64 repeat those four layouts with [AAC-LTP](aac-ltp.md).
The album now contains 56 expected playable
tracks and eight marked Unsupported. The original results below cover
the first 48 files, including the earlier native v2 result on row 35.

S and M in filenames describe stereo and mono **files**. The list number
comes from the player. A second number in the filename keeps the comparison
stable when copying individual clips. The [local build instructions](../tests/fixtures/README.md#format-battery)
produce a private manifest alongside the music. Its file_kbps includes headers
and tags. Use setting to see the encoder request. Only audio and cover.jpg go
to the PSP. The recipe and generator can be shared without the recordings.

## Follow a row through the player

```mermaid
flowchart TD
    F[Read filename] -->|Known suffix without reader| U[Show Unsupported]
    F -->|Candidate| H[Worker reads the header]
    F -->|Unrelated file| X[Leave it out]
    H -->|Known incompatible layout| U
    H -->|Usable header| B[Show usual song badges]
    H -->|Read failed| Q[Leave the result undecided]
    U --> C[Confirm keeps current queue]
    U --> N[Next and Previous keep looking]
```

Full functions are linked individually below. The normal and selected song
pictures still come from each theme. The warning uses the same theme colors
as other text badges. At seven pixels per letter, Spanish **No compatible**
needs 91 pixels. Its first pixel is at 470 − 91 = 379. The displayed filename
ends by x = 375. English **Unsupported** fits in the same space. Neither needs
another texture or a second queue.

| Function | What to trace |
| --- | --- |
| [audio_format](playback-review.md#audio_format) | An AIFF is music without a reader. A JPEG is skipped entirely. |
| [audio_wave](playback-review.md#audio_wave) | Float32 on 05 has a recognizable format section. Returning a zero rate prevents playback while the codec field explains why. |
| [audio_probe](playback-review.md#audio_probe) | A FLAC rejected by the existing limits or an MPEG-2/2.5 Layer III header can carry the same result. A failed read alone cannot. |
| [file_browser_screen_render](002-folder-playback.md#file_browser_screen_render) | Leave the extension in the displayed name on a rejected row. Long names can still be clipped. Playlist song lists share this renderer. |
| [song_badges](003-now-playing.md#song_badges) | Draw the translated warning in the selected or ordinary color and return before indexing the codec images. |
| [prepare_info](song-information.md#prepare_info) | Open START → Song information on 05. The filename still ends in .wav. Codec reads PCM and Decoder reads Unsupported. |
| [file_browser_screen_update](002-folder-playback.md#file_browser_screen_update) | Confirm on a marked row returns before replacing the running queue. |
| [folder_queue_select](002-folder-playback.md#folder_queue_select) | Validate the index before looking up its format. A rejected row leaves the previous queue intact. |
| [folder_queue_skip](002-folder-playback.md#folder_queue_skip) | From 04, skip 05, 06, 07 and 08 without renumbering the list. A complete pass bounds the search even on repeat. |
| [decoder_open](playback-review.md#decoder_open) | A bookmark with an unsupported suffix can arrive before Browse opens. Reject it before starting MP3 hardware. |

The warning covers recognized extensions and specific layouts in the readers
above. It cannot predict every unsupported profile, damaged file or runtime
decoder failure. Queue navigation uses the results available in that queue
when it moves. A selection made before the header check finishes can still
reach the decoder and fail. Input and rendering never wait for a file read.

## Verification

- **PC** — FFprobe checked all 48 streams. FFmpeg decoded each one to the end
  and verified duration and nonzero samples. All 49 files including the cover
  matched byte for byte after transfer to the PSP.
- **PPSSPP** — 36 separate selections produced output. Rows 13 and 23
  (WMA Standard) and 14 and 34 (48 kHz MP3) produced none in the emulator.
  All eight intended rejections produced no audio. The queue test counted
  960,000 frames on 04 and 882,000 on 09, with zero opens on 05–08.
  English and Spanish checks covered selected and ordinary badges and Song
  information. The WAV and FLAC checks compared the actual stereo samples.
- **PSPLink** — A muted build counted frames accepted by the real audio
  driver. The first session stalled opening the initial MP3. After a reset,
  01–04 and 09 produced output. The player submitted all 960,000 frames of 04
  before advancing to 09. Pressing × on each marked file in between never
  opened a decoder. Screenshots show the two groups of warnings on rows 05–08
  and 44–47. Row 10 entered decoder startup but did not return before exit.
  Later button receipts in that session do not establish playback. The
  debugger stopped responding after reset. These runs included screenshots
  and do not establish the cause of either stall.
- **PSPLink retry** — The listener saw the last Exit confirmation frozen and
  restarted PSPLink. Without screenshots during the next run, rows 10–48
  produced output at the expected rate on every intended playable row except
  38. That MP2 had opened but sent no frames before Stop. A separate full run
  sent all 882,432 frames and advanced to 39 DTS. Across the runs, 40 files
  submitted audio at the expected rates and the eight marked files never
  opened a decoder. The four emulator exceptions all worked on hardware.
  These were short, muted checks except for specific transitions. They do
  not verify the sound quality or uninterrupted playback of the entire album.
- **PSP controls and language** — With playback stopped, Right moved from
  04 to 09 and Left returned to 04, both at 00:00. Spanish showed No compatible
  in both row states and on the Decoder line for 05. Both builds carry the
  same four theme folders and the same dictionaries.
- **Listening** — The listener confirmed on their PSP that music plays
  and unsupported files are skipped. The temporary listening copy used English,
  Cross to confirm and no automatic return from Browse. Saved preferences in
  the installed player were untouched.
- **Standalone** — The installed v0.3 predates the badges. The
  development player and standalone EBOOT share the new code. A standalone
  launch of this build on the PSP remains untested.

## Desktop functions

### [`pcm_codec`](../scripts/prepare-mixed.py#L22)

Row 07 has two bytes per sample. AIFF puts the high byte first, so the encoder ends in be. A WAV with the same depth uses le instead.

```python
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
```

### [`encode`](../scripts/prepare-mixed.py#L36)

For row 61 FAAC writes one prediction description for each channel. Its old shared-window mode could make our right-hand test tone nearly disappear. Remuxing copies the verified packets into M4A without another lossy conversion.

Compare 53 with 55. The suffix -sync moves the stereo signal after
the core description. Both should still give stereo.

Compare 14 with 34. Both use the same passage at 48 kHz. One asks for a fixed bitrate while V4 asks the encoder to vary the bitrate with the sound.

```python
def encode(source, target, row, work):
    """Convert seconds 30 through 50 directly from the matching source WAV.

    A short fade at both cuts avoids clicks when comparing transitions.
    Only the external encoders need an intermediate WAV. Give Opus
    the real input rate so its header can distinguish 44.1 from 48 kHz.
    """
    kind, setting = row["codec"], row["setting"]
    base = FFMPEG + ["-ss", "30", "-i", source, "-t", "20", "-map", "0:a:0",
                     "-map_metadata", "-1", "-ar", row["hz"], "-ac", row["channels"],
                     "-af", "afade=t=in:d=0.1,afade=t=out:st=19.8:d=0.2"]
    if kind.startswith("atrac") or kind in ("opus", "aac_ltp"):
        # Keep each tool's input separate until the whole album passes.
        wav = work / (target.stem + ".wav")
        subprocess.run(base + ["-c:a", "pcm_s16le", wav], check=True)
        if kind == "aac_ltp":
            # FAAC 1.28 with MPEG-4 LTP enabled writes ADTS packets.
            # A shared stereo window repeats the left prediction data on
            # the right in this encoder. Give each ear independent settings.
            # Copy packets to MP4 without re-encoding or losing prediction.
            raw = work / (target.stem + ".aac")
            subprocess.run([os.getenv("FAAC_LTP", "faac-ltp"), "--no-midside", "-b", setting[:-1],
                            "-o", raw, wav], check=True)
            subprocess.run(FFMPEG + ["-i", raw, "-c:a", "copy", "-bsf:a", "aac_adtstoasc",
                           "-metadata", "title=" + target.stem, "-metadata", "artist=Eve",
                           "-metadata", "album=" + ALBUM.name, target], check=True)
        elif kind == "opus":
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
        signaling = "1" if sync else "2"
        setting = setting.removesuffix("-sync")
        options = ["-c:a", "libfdk_aac", "-profile:a", profile, "-signaling", signaling, "-b:a", setting]
    elif kind == "dts":
        options = ["-c:a", "dca", "-strict", "-2", "-b:a", setting]
    subprocess.run(base + options + ["-metadata", "title=" + target.stem,
                   "-metadata", "artist=Eve", "-metadata", "album=" + ALBUM.name, target], check=True)
```

### [`prediction_count`](../scripts/prepare-mixed.py#L107)

LTP adds eleven delay bits and three gain bits after its presence flag. Skip those fourteen bits before counting used bands. For a stereo packet with separate windows the first channel also carries its own eight-bit gain. Counting the wrong bits could mistake a delay for a predicted band.

A Main or LTP label alone can describe a song that never uses prediction. Wrap the same audio packets in short headers for inspection. Count windows that actually request a predicted band. A zero count would let an LC-only decoder pass the wrong test.

```python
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
```

### [`inspect`](../scripts/prepare-mixed.py#L156)

A file labeled LTP must also contain a packet with a predicted band. Failure stops the generator before it publishes an album, so an LC-like test file cannot pass just by changing the profile name.

An HE-AAC decoder can report two output channels for a mono file.
Check its encoded description and compare both decoded channels before
accepting the result. Different left and right samples fail this test.

Row 04 contains about 20 × 48,000 mono samples. At two bytes each the decoded stream occupies 1,920,000 bytes. A short or completely silent result stops publication.

```python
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
                "aac_main": "aac", "aac_ltp": "aac",
                "atrac3plus": "atrac3p"}.get(kind, kind)
    # FFmpeg may expand one HE channel to two identical outputs.
    # Verify the actual configuration and count the decoded slots below.
    output_channels = info["channels"]
    mono_he = kind == "heaac" and channels == 1
    if mono_he:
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
    if expected == "aac" and info.get("profile") != {"aac": "LC", "aac_main": "Main", "aac_ltp": "LTP", "heaac": "HE-AAC", "heaac2": "HE-AACv2"}[kind]:
        raise ValueError((target, info.get("profile")))
    if kind in ("aac_main", "aac_ltp") and not prediction_count(target, kind == "aac_ltp"):
        raise ValueError(f"No predicted bands found in {target}")
    if row["setting"].endswith("bit"):
        depth = int(info.get("bits_per_raw_sample", 0)) or info["bits_per_sample"]
        if depth != int(row["setting"][:-3]):
            raise ValueError((target, depth))
    # Count samples in decode order. Some RIFF ATRAC packets share a
    # timestamp. Generate consecutive timestamps only for this PCM pipe.
    pcm = subprocess.check_output(FFMPEG + ["-i", target, "-map", "0:a:0",
                                           "-af", "asetpts=N/SR/TB", "-f", "s16le", "-"])
    if mono_he and output_channels == 2:
        samples = memoryview(pcm).cast("h")
        if samples[::2] != samples[1::2]:
            raise ValueError(f"Different channels in mono file {target}")
    seconds = len(pcm) / (2 * output_channels * rate)
    if not 19.7 < seconds < 20.3 or not any(pcm):
        raise ValueError(f"Short, long or silent clip {target} ({seconds}s)")
    return [rate, round(seconds, 3), round(target.stat().st_size * 8 / seconds / 1000, 1)]
```
