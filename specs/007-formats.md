# Comparing MP3, FLAC and WAV

Open **Kaizin Formats** in Browse. Pick a folder, then choose the same
track number in each folder. The highlighted row should show the speed
and format before you play. Press R to check the credits, duration and
cover. Only FLAC shows a chip with an exclamation point as a warning
about possible extra battery use. It identifies CPU decoding even while
paused. The player does not measure battery drain or processor load.

## What the numbers mean

At 48 kHz the speakers need 48,000 pairs of left and right samples every
second. A pair of 16-bit values takes four bytes. At this rate one second
of WAV audio occupies 192,000 bytes before headers. A 320 kbps MP3 uses
about 40,000 bytes per second. FLAC storage depends on the material.

| Input for this comparison | How the player gets pairs | Pairs in a regular submission |
| --- | --- | ---: |
| Stereo MP3 at 320 kbps | Native PSP MP3 decoder | 1,152 |
| Stereo signed 16-bit PCM in RIFF/WAVE | Direct file read | 1,024 |
| Native stereo FLAC with 16 bits per channel | CPU through libFLAC | 1,024 |

The comparison runs at 44,100 and 48,000 Hz. The PCM reader accepts FLAC frames
up to 4,608 pairs. Other channel layouts, depths, rates, compressed WAV
and extensible WAV are outside this comparison. The MP3 decoder still
accepts its existing formats. The new path adds two 4 KiB output banks.
Only FLAC allocates a temporary 18 KiB frame plus libFLAC's own workspace.
These figures exclude library code, internal allocations and file buffers.

## Trace a song through the code

1. [scan_folder](005-file-worker.md#scan_folder) reads each candidate
   on the file worker. The [header probe](playback-review.md#audio_probe)
   checks the speed before drawing. A readable extension can still have a
   broken header. The player keeps its format badge and omits the speed.
   Two 16-bit fields replace the old 32-bit directory flag. Each row still
   takes 260 bytes on the PSP.
2. [song_badges](003-now-playing.md#song_badges) uses the rate and file type
   to choose [Classic pictures](theme-design.md#song-rows-in-browse). The desktop
   [packer](functions/asset-tools.md#prepare) creates the sheet. The PSP
   [uploads it](functions/framebuffer.md#load_theme) once at startup. Scrolling
   changes the choice of drawing without another read.
3. Selecting a track starts [two independent reads](003-now-playing.md#track_info_load).
   The file worker reads MP3 ID3, FLAC Vorbis comments or WAV LIST/INFO
   and the folder cover. A missing title falls back to the filename.
   [decoder_open](playback-review.md#decoder_open) runs on the audio worker
   and directs WAV and FLAC to [pcm_open](playback-review.md#pcm_open).
4. Try a five-second bookmark at 48 kHz. The first wanted pair is number
   240,000 counting from zero. A WAV seek starts 960,000 bytes into the
   data section. A FLAC seek can return part of a frame immediately.
   [pcm_read](playback-review.md#pcm_read) consumes those pairs before
   asking for another frame. Skipping them would cut off music on resume.
5. [Output](playback-review.md#audio_output_write) keeps full player gain
   and lets the system volume buttons control loudness. Stop and end of
   track both drain the channel before [cleanup](playback-review.md#pcm_close).
   A WAV that ends before its declared length fails instead of playing
   bytes left over from a previous read.

## Technical checks

The local [conversion recipe](../tests/fixtures/README.md#private-format-comparison)
produced 84 files from the 14 MP3s on the owner's Memory Stick. Each
folder uses the same cover. Re-encoding an MP3 cannot restore details
lost in compression. These versions test the player and its readers.

- FFmpeg decoded each complete file. The host build of the player's
  tag reader agreed with FFprobe on all 84 titles, artists, albums and
  sample rates and on the 56 WAV and FLAC whole-second durations.
- A host harness compared the stereo output of the actual C readers
  for all 28 WAV and FLAC pairs. The samples matched from the beginning
  and from a five-second seek. Both rejected invalid headers.
  Additional host checks covered an odd-sized WAV section, final blocks of
  1, 16, 17 and 18 pairs, truncated sound and rejection of mono, 24-bit
  and 32 kHz FLAC inputs.
- [The PPSSPP test](003-playback-tests.md#checkformats) inspected channel
  reservations, submitted samples, full gain and the new texture after
  changing tabs. It ran with 440 Hz tones and with track 2, Kaikai Kitan.

| PPSSPP output | 44.1 kHz | 48 kHz |
| --- | --- | --- |
| MP3 | Audio | Emulator rejected sceMp3Init with SCE_MP3_ERROR_BAD_SAMPLE_RATE |
| FLAC | Audio | Audio |
| WAV | Audio | Audio |

The emulator recognized 320 kbps and 48 kHz before rejecting MP3.
The [earlier real PSP check](003-playback-tests.md#decoder-retest-on-psp-3000)
used different test material. Keep a separate verdict for this album.

## PSP-3000 listening check

All six folders reached `ms0:/PSP/MUSIC/Kaizin Formats/`. File sizes
matched all 84 songs and six covers. The 14 original 44.1 kHz MP3s were
already 320 kbps and the test copies matched byte for byte.

The first listening run exposed intermittent MP3 failures and rapid skips.
See [the investigation and follow-up](003-playback-tests.md#early-mp3-ends).
The listener reported that playback worked after the fix. They found the
original labels too large and asked to pause the current song from Browse.

## Compact labels and Browse playback

The [Classic layout](theme-design.md#song-rows-in-browse) now uses 56 × 10
pixels for all three symbols together, down from 88 × 16. The saved 32
columns let Browse show four more filename bytes. The chip alone carries
the warning. Normal and selected drawings are still independent.

Try [Cross on the playing song](002-folder-playback.md#can_toggle_selected).
The hint should change to Resume and the clock should stay still. Cross
again should continue the song. A file with the same name in another
folder should start that version. The host test checks both filenames
and folder paths. PPSSPP checks the hint, output and channel lifetime.

**Personal check on the PSP-3000.** The listener approved the build with
compact labels and Browse pause/resume. PSPLink confirmed the player had
unloaded after the test. The listener gave an overall verdict without
reporting individual seek times or a separate rating for each format.
