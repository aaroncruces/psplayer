# Format Battery

Look up the [decoder, measured bitrate and playback result for each row](decoder-compatibility.md#format-battery-by-track).

Open **Format Battery** and play 05 Avant. Highlight 06 Bouto and press ×.
The title on the bottom should still be Avant. When its 20 seconds run out,
the next song should be 09 Avant. Compare the badges. The first WAV uses
32-bit floats and gets the FFmpeg zigzag. The second uses 24-bit integers
and plays directly.

## Compare the recordings

[Recipe rows](../tests/fixtures/mixed.tsv) 1–103 use seconds 30 to 50. Rows 104–107 use seconds 60 to 80. Rows 108–113 use seconds 90 to 110. Rows 114–117 use seconds 120 to 140. Rows 118–121 use seconds 12 to 32. Rows 122–124 use seconds 150 to 170.
Numbered sources refer to local Eve WAVs originally converted from MP3.
A folder and filename select a track from another album directly.
The short fades prevent clicks at the cuts.
Converting to 24 bits tests a reader's ability to unpack a file. It cannot
recover detail lost during the original MP3 encoding.

| Try these rows | What to compare |
| --- | --- |
| 01, 15, 25, 35 | Yoku as 128 kbps stereo MP3, 64 kbps mono MP3, HE-AAC and HE-AAC v2. The last uses the dedicated stereo module. |
| 02, 06, 16, 36 | Bouto in FLAC at 16 and 24 bits. Only the 96 kHz version is outside the player’s supported layouts. |
| 03, 17, 27 | Opus in .opus, .ogg and WebM. Row 17 reports the original 44.1 kHz even though the output runs at 48 kHz. |
| 11, 21, 31, 41 | Gunjo Sanka in ATRAC3, ATRAC3plus, ATRAC1 and ATRAC3plus again in OMA. |
| 14, 24, 34, 48 | Kotonoha in MP3 with constant 320 kbps and variable quality V2 or V4 at both common rates. |
| 05, 45 | FFmpeg converts stereo float and mono unsigned WAV. |
| 06–08, 44, 46–47 | Unsupported 96 kHz FLAC, AIFF, CAF, MPEG-2 Layer III, 96 kHz WAV and 32 kHz FLAC. |

Rows 49–52 add [mono HE-AAC v1](aac-playback.md#mono-he-aac-v1). They
pair the same passage in M4A and MP4 at each rate. Rows 53–56 add
[stereo HE-AAC v2](he-aac-stereo.md). Compare 53 with 55 at 44.1 kHz
and 54 with 56 at 48 kHz. Rows 57–60 use [AAC Main prediction](aac-main.md) in stereo then mono at 44.1 and 48 kHz. Rows 61–64 repeat those four layouts with [AAC-LTP](aac-ltp.md).
Rows 65–68 use the same two rates and channel counts with [AAC-SSR](aac-ssr.md).
A private encoder splits each excerpt into four bands and varies gain
in the second band. Compare the same passage at a comfortable volume.
For a level comparison, listen to Ao No Waltz on rows 69 and 70
(stereo SSR then stereo WAV). Rows 67 and 71 repeat that passage in
mono. Keep the PSP at the same volume between clips.
Rows 72–75 compare [AAC Scalable base layers](aac-scalable.md) in stereo and mono at both rates. They use the hardware AAC decoder after the adapter moves packet fields.
Rows 76–79 compare [ER AAC-LC](er-aac-lc.md) with ordinary sections
(77 and 78) and limited magnitudes (76 and 79). Both use Sony AAC.
Rows 80–83 exercise [ER AAC-LTP](er-aac-ltp.md) in both containers.
Look for ER-LTP and the CPU chip on each, plus MONO on 82 and 83.
Rows 84–87 use the same ER-LTP decoder with five-bit section numbers.
Rows 86 and 87 also show MONO. See the [comparison](er-aac-ltp.md#verification).
Rows 88–91 test [AAC-LD](aac-ld.md). Listen for a change from stereo
to centered mono on row 90. All four show AAC-LD and the CPU chip.
Rows 92–95 compare [enhanced low delay](aac-eld.md) at the same rates
and channel counts as 88–91. Check the extra E in the AAC-ELD badge.
Rows 96–99 use YOASOBI's THE BOOK 4. [Short packets](aac-eld.md#short-packets)
carry 480 samples per channel. Listen for mono on 97 and 98 and stereo on 96 and 99.
Rows 100–103 compare [ELD with treble reconstruction](aac-eld.md#eld-with-sbr).
BABY and HEART BEAT play first in stereo and then in mono. The file
prefix A100 puts row 100 after row 99 in alphabetical order. Older
bookmarks and playlists keep their paths.
Rows 104–107 compare [standalone ADTS](ffmpeg-aac.md) with the CPU badge.
PLAYERS and Biri-Biri are stereo. New me and UNDEAD should show MONO.
The profiles alternate between Main and LTP. The normal player uses FAAD2
for all four, including automatic track changes.
Rows 108–113 test [implicit HE](implicit-he.md). HEART BEAT and BABY
are stereo v1. New me and Biri-Biri use stereo reconstruction and should
show the CPU chip. PLAYERS and UNDEAD should be marked MONO.
Rows 114–117 test [ER Scalable](aac-scalable.md#er-scalable). The first
two are stereo and the last two are mono. The test encoder lowers all
four inputs by 3 dB to leave space for peaks in the loud passages.

Rows 118–121 use [xHE-AAC](xhe-aac.md) with exhale preset 5. New me and
Biri-Biri are stereo. PLAYERS and UNDEAD are mono. The decoder is FDK
inside he2.prx. The CPU symbol should appear on each row.

Rows 122–123 play [ATRAC3 LP4](atrac-playback.md#lp4-in-format-battery).
BABY is in OMA and HEART BEAT is in RIFF (.at3). Both should show
[AT3-LP4](atrac-playback.md#profile-badges) and 44.1k. Both use Sony's
decoder through the existing at3.prx.

For a direct comparison let 123 advance to 124. The same 20 seconds
of HEART BEAT play again with AT3-LP2 at 132.3 kb/s in the same RIFF container.
Listen for detail in the high notes. See the [treble measurements](atrac-playback.md#heart-beat-comparison).

The album now contains 118 expected playable
tracks and six marked Unsupported. The original results below cover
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
| [audio_wave](playback-review.md#audio_wave) | Row 05 has two 32-bit floats per instant. Its eight-byte stride gives 882,000 pairs. |
| [audio_probe](playback-review.md#audio_probe) | A FLAC rejected by the existing limits or an MPEG-2/2.5 Layer III header can carry the same result. A failed read alone cannot. |
| [file_browser_screen_render](002-folder-playback.md#file_browser_screen_render) | Leave the extension in the displayed name on a rejected row. Long names can still be clipped. Playlist song lists share this renderer. |
| [song_badges](003-now-playing.md#song_badges) | Draw the translated warning in the selected or ordinary color and return before indexing the codec images. |
| [prepare_info](song-information.md#prepare_info) | Open START → Song information on 05. The codec is PCM and the decoder is FFmpeg. |
| [file_browser_screen_update](002-folder-playback.md#file_browser_screen_update) | Confirm on a marked row returns before replacing the running queue. |
| [folder_queue_select](002-folder-playback.md#folder_queue_select) | Validate the index before looking up its format. A rejected row leaves the previous queue intact. |
| [folder_queue_skip](002-folder-playback.md#folder_queue_skip) | From 05, skip 06, 07 and 08 without renumbering the list. A complete pass bounds the search even on repeat. |
| [decoder_open](playback-review.md#decoder_open) | A bookmark with an unsupported suffix can arrive before Browse opens. Reject it before starting MP3 hardware. |

The warning covers recognized extensions and specific layouts in the readers
above. It cannot predict every unsupported profile, damaged file or runtime
decoder failure. Queue navigation uses the results available in that queue
when it moves. A selection made before the header check finishes can still
reach the decoder and fail. Input and rendering never wait for a file read.

## Verification

The [new WAV results](ffmpeg-08.md#wav-fallback) supersede the original
blocked results for 05 and 45. The 124-row recipe now expects 118 playable
files and six warnings. The two new routes reuse the original recordings.

### Original 48-row run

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

### [`pcm_codec`](../scripts/prepare-mixed.py#L23)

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

### [`encode`](../scripts/prepare-mixed.py#L37)

On row 122, the LP4 setting selects atrac3_lp4 and the .oma suffix
chooses the wrapper. On 123 the same preset goes into a .at3 file.
Row 124 uses the plain atrac3 preset like row 11, but keeps the same
WAV input as 123. All three new test recordings have 3 dB of headroom
during conversion. That leaves the player's volume unchanged.

The -implicit suffix asks FDK to announce treble inside the music packets.
The last six HE test cases start at 01:30 to avoid repeating earlier passages.

For Bouto the PC encoder writes a temporary ADTS stream with four frequency bands per channel. The muxer copies each packet into the M4A file without applying another round of compression.

For row 61 FAAC writes one prediction description for each channel. Its old shared-window mode could make our right-hand test tone nearly disappear. Remuxing copies the verified packets into M4A without another lossy conversion.

Compare 53 with 55. The suffix -sync moves the stereo signal after
the core description. Both should still give stereo.

Compare 14 with 34. Both use the same passage at 48 kHz. One asks for a fixed bitrate while V4 asks the encoder to vary the bitrate with the sound.

```python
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
```

### [`prediction_count`](../scripts/prepare-mixed.py#L195)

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

### [`inspect`](../scripts/prepare-mixed.py#L244)

Try passing the 132.3 kb/s file on row 11 as LP4. Its codec, sample rate
and channel count all match, but its bitrate fails the check. The generator
stops before publishing a misleading test album. The two LP4 wrappers
round their rates differently, as shown in the [LP4 comparison](atrac-playback.md#lp4-in-format-battery).

Check PLAYERS on 112. The file has one core channel and a 22,050 Hz
header. Some desktop tools guess v2 here. Compare the complete left and
right recordings to verify they are identical before accepting the MONO row.

An SSR stream can have the expected duration while playing the wrong waveform. The generator labels that case header checked. Verify the sound with the separate [SSR comparison](aac-ssr.md#verification).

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
```
