# Song information

While listening to track 1, highlight track 2 in Browse, an album, a saved
mix or the Now Playing list. Choose **START → Song information**. Use Up and
Down to scroll. Circle or Left returns to the same command. START closes
both levels. The queue, selected row and playback position stay independent.
Playback can advance naturally while the panel is open.

The command follows Add and, where available, Remove. A folder has no
single recording to inspect. Open it and choose a song first.

| Section | What to look for |
| --- | --- |
| Music | Title, artist, album, album artist, track, disc, date, genre, composer, comment and duration when available |
| Audio details | Codec including AAC profile, container, source sample rate, stored bit depth, channels, bitrate and intended decoder |
| File | Size in bytes, filename and actual parent directory, including for a song in a mix |

For an ordinary MP3 the Codec row is sufficient. The panel skips the
Container row when there is no separate wrapper to name. For example,
Vorbis can sit inside Ogg or Matroska, so its wrapper gets a separate row.

An absent title falls back to the filename, an absent album to the folder.
The usual artist fallback applies. Other unavailable fields are omitted.
MP3 Info and Xing/VBRI summaries distinguish constant and variable rates.
A tilde marks a first-packet or whole-file estimate. Tags and embedded
pictures can inflate the latter. A decoder label describes the route YAPMP
would use. Reading a label does not establish that decoding will succeed.

For example, a 24-bit stereo WAV has six bytes for each instant of sound.
Six bytes times eight bits divided by two channels gives 24 bits. The PSP
can later play a 16-bit conversion. The recording still reads 24 bits.
An Opus file can report 44,100 Hz even when its decoder runs at 48,000 Hz.
HE-AAC v2 carries a mono core and stereo instructions. Song information
shows two channels and CPU decoding for this profile.

## How one read reaches the screen

```mermaid
sequenceDiagram
    participant M as START menu
    participant W as File worker
    participant F as Highlighted file
    M->>W: Copy full name and queue inspection
    M->>M: Show Loading and keep reading buttons
    W->>F: Open a separate handle and read tags and headers
    F-->>W: Credits and properties or open failure
    W->>W: Close handle, leave playback artwork alone
    W-->>M: DONE
    alt A newer request is waiting
        M->>M: Ignore this reply
    else The same panel is open
        M->>M: Prepare rows once or show the read error
    end
```

Only the highlighted file is read. [Main checks each reply](005-file-worker.md#file_worker_poll)
and [the menu](playlist-menu.md#playlist_menu_update) takes finished results
even on a frame with no button press. [The tag reader](003-now-playing.md#track_info_load)
uses a separate handle from playback. It skips the folder cover for these requests.
[The renderer](playlist-menu.md#playlist_menu_render) reuses Classic's header,
detail, normal and footer strips, tab colors and direction icons. The two
[dictionaries](functions/language.md) include the headings, units and format names.

Seven rows fit in 224 pixels including header and footer. On the PSP the
128 prepared rows use 10.5 KiB in total. Each contains one four-byte address
and 79 bytes of text rounded up to 84 for alignment. A field can store
up to 95 bytes of tag text. A [Japanese character](japanese.md) takes
two display cells, so thirteen fit in a value row.
The reader recognizes common fields in supported tag families. Unrecognized
private frames, very long values, extra Ogg comment pages and fields absent
from the lightweight header readers can be missing or shortened.

## Checks

Run `bash scripts/ppsspp-test.sh --details`. Inspect a mono MP3 with separate
guest and album artists, switch to a FLAC while a different song plays, and
check the response when the generated MP3 disappears. The Spanish launch
uses a constant-rate MP3. The removal affects only the generated test file.

### Verification log

- The host reader opened generated stereo tones in MP3, WAV, FLAC, M4A,
  WMA, Ogg Vorbis and Matroska. Each showed Song, 44,100 Hz and two
  channels. Retested the alternative comment, track, date and album artist
  spellings found in the encoded samples.
- PPSSPP passed `--details` in English and Spanish, including the missing
  file error, long title, 48 kHz mono VBR MP3, 44.1 kHz stereo CBR MP3,
  24-bit FLAC and continuous output. The existing `--playlists` test
  passed with the reviewed Song options image.
- On PSP-3000 the automated checks opened album, queue, saved mix and
  Browse rows. Kaikai Kitan showed track 2, 03:41, 44,100 Hz, stereo,
  320 kb/s CBR. Inspecting Under Blue left Kaizin's cover and queue in place.
  The playback clock stopped after the first PSPLink screen capture on
  two runs at different times. The cause remains unconfirmed. Separate
  runs without captures saved the original playing song after scrolling
  through another song's details, at 00:18 and 00:23 respectively.
- Missing-file simulation used the private emulator folder only. The PSP
  check used the listener's MP3 albums. No files were removed from the
  Memory Stick. The v0.1 installation was left in place.
- The listener liked the panel and found Raw stream redundant for MP3.
  The follow-up hides that line. PPSSPP repeated both languages and
  showed the expected separate Ogg and Matroska labels for Vorbis.
  On the PSP, the Browse and Playlist MP3 panels each showed 21 lines,
  down from 22. Codec led directly to sample rate. Wrapped recordings
  were checked in the emulator only. The listener approved the shorter
  panel on their PSP-3000.

## Function walkthrough

### [`mp3_properties`](../src/audio/track_info.c#L636)

At 48,000 Hz a packet lasts 1,152 / 48,000 seconds. Multiply by the packet count before rounding. With no frame count the reader keeps the length from the tag if present and makes no claim about the total from the first packet.

<details>
<summary>Read the full function</summary>

```c
static void mp3_properties(FILE *file, TrackInfo *info, SongProperties *extra) {
    /* One small window covers every offset below, even with a checksum.
     * [0,4) header | optional 2 bytes | 17 or 32 bytes | Xing + counts */
    unsigned char h[64];
    /* A short read leaves just the title and whatever ID3 told us. */
    if (fseek(file, 0, SEEK_SET) || fread(h, 1, 10, file) != 10) return;
    unsigned int start = 0;
    /* Skip the same tag and optional ten-byte footer as audio_probe. */
    if (!memcmp(h, "ID3", 3))
        start = 10 + read_size(h + 6, 7) + (h[3] == 4 && (h[5] & 16) ? 10 : 0);
    /* Require the first packet in full enough to inspect its counters. */
    if (fseek(file, start, SEEK_SET) || fread(h, 1, sizeof(h), file) != sizeof(h)) return;
    /* MPEG-1 Layer III uses the upper four bits of byte two as an index.
     * Zero and fifteen have no fixed rate in this table. */
    static const unsigned short rates[] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
    unsigned int rate = rates[h[2] >> 4];
    unsigned int offset = 4 + (info->mono ? 17 : 32);
    /* Some writers count the checksum in their offset, others do not. */
    if (!(h[1] & 1) && memcmp(h + offset, "Xing", 4) && memcmp(h + offset, "Info", 4)) offset += 2;
    const unsigned char *summary = h + offset;
    unsigned int frames = 0, bytes = 0; /* Encoded packets and audio bytes, excluding ID3. */
    /* Info identifies constant rate. Xing allows packets of different sizes. */
    if (!memcmp(summary, "Info", 4) || !memcmp(summary, "Xing", 4)) {
        unsigned int flags = read_size(summary + 4, 8);
        /* Playback needs the count but has no bitrate field to fill. */
        if (extra) extra->mode = summary[0] == 'I' ? RATE_CONSTANT : RATE_VARIABLE;
        /* Bit zero puts a count at offset eight. Bit one adds total bytes. */
        if (flags & 1) frames = read_size(summary + 8, 8);
        /* Without the first count, bytes occupy its slot instead. */
        if (flags & 2) bytes = read_size(summary + ((flags & 1) ? 12 : 8), 8);
    } else if (!memcmp(h + 36, "VBRI", 4)) {
        /* This alternate summary uses fixed positions and reversed order. */
        if (extra) extra->mode = RATE_VARIABLE;
        bytes = read_size(h + 46, 8);
        frames = read_size(h + 50, 8);
    }
    /* The details panel already measured the file. For the clock alone,
     * check its size only when there is a count worth validating.
     * Seeking to the end reads no audio and this stream closes next. */
    unsigned int size = extra ? extra->bytes : 0;
    /* A seek failure leaves size zero and disqualifies the count below. */
    if (!extra && frames && !fseek(file, 0, SEEK_END)) {
        long end = ftell(file);
        /* Never turn a negative error into a huge unsigned file size. */
        if (end > 0) size = end;
    }
    /* Each packet yields 1,152 instants in both mono and stereo.
     * Reject totals that couldn't fit even at 32 kb/s (96 bytes per
     * frame at 48 kHz). Exclude any large ID3 artwork. Check the size
     * before subtracting so a failed size lookup cannot wrap around. */
    if (frames && size > start && frames <= (size - start) / 96) {
        uint64_t samples = (uint64_t)frames * 1152;
        /* Prefer an explicit duration over one that includes encoder padding. */
        if (!info->duration) info->duration = (samples + info->rate / 2) / info->rate;
        /* A valid byte count gives the average across different packet sizes.
         * 125 bytes per second equal one kilobit per second. */
        if (extra && extra->mode == RATE_VARIABLE && bytes && bytes <= size)
            extra->kbps = ((uint64_t)bytes * info->rate + samples * 62) / (samples * 125);
    }
    /* A missing or impossible count keeps the clock unknown. Leave
     * bitrate guesses to Song information, which has space for them. */
    if (!extra) return;
    /* Without an index, label the first packet's rate as an estimate.
     * A variable file without counts gives no dependable average. */
    if (extra->mode != RATE_VARIABLE) {
        extra->kbps = rate;
        /* For an unindexed file, neither constant nor variable is proven. */
        if (extra->mode == RATE_UNKNOWN) extra->mode = RATE_ESTIMATE;
    }
}
```

</details>

### [`read_properties`](../src/audio/track_info.c#L721)

Try a 304-byte ATRAC3 packet. The split gives 104 and 7375, allowing the panel to show 104.7375 kb/s without floating point.

Look at a 24-bit FLAC. Its encoded depth is 23. The low bit of byte 20 gives 16 and the upper half of byte 21 gives 7. Adding one restores 24. A short read leaves the field absent.

<details>
<summary>Read the full function</summary>

```c
static void read_properties(FILE *file, TrackInfo *info, SongProperties *extra,
                            AudioHeader header, unsigned int width, const AtracLayout *atrac) {
    /* Seeking to the end obtains the size without reading the payload. */
    long size = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    /* Preserve the size even for an unsupported or damaged sound header. */
    if (size > 0) extra->bytes = size;
    /* Without a verified header we cannot even distinguish mono from stereo. */
    if (!header.rate) return;
    /* Report the audible channels. Mono v1 stays mono while v2
     * reconstructs two channels from one core and stereo instructions. */
    if (header.mono) extra->channels = 1;
    /* The native and dedicated readers accept only mono or stereo.
     * The M4A reader and WMA probes enforce this for their fallbacks too. */
    else if (!audio_uses_ffmpeg(info->format) ||
             info->format == AUDIO_ALAC || info->format == AUDIO_WMA1 ||
             info->format == AUDIO_WMAPRO || info->format == AUDIO_WMAVOICE ||
             info->format == AUDIO_MP2 || info->format == AUDIO_WAV_FFMPEG) extra->channels = 2;
    /* MP3 has its own counters that exclude attached artwork. */
    if (info->format == AUDIO_MP3) {
        mp3_properties(file, info, extra);
        /* A file-wide average would overwrite the packet measurement. */
        return;
    }
    /* Only ATRAC3 has 1,024 pairs per packet in this family. Multiply
     * bytes by eight for bits and by ten to retain tenths of a bit/s.
     * Even 384 × 80 × 44,100 fits in an unsigned 32-bit integer. */
    if (atrac && atrac->pairs == 1024) {
        unsigned int tenths = atrac->bytes * 80 * header.rate / atrac->pairs;
        /* LP4 gives 661,500 tenths. Split into 66 whole kb/s and
         * 1500 ten-thousandths. The details panel owns both numbers. */
        extra->kbps = tenths / 10000;
        extra->kbps_fraction = tenths % 10000;
        extra->mode = RATE_CONSTANT;
        /* The estimate below would count tags and round the duration. */
        return;
    }
    /* Only PCM packets have a fixed byte count for every instant. */
    if (width) {
        extra->bits = width * 8 / extra->channels;
        extra->mode = RATE_CONSTANT;
        extra->kbps = (width * header.rate + 62) / 125;
        /* Container headers would distort this exact rate. */
        return;
    }
    /* STREAMINFO stores one less than the depth across two bytes.
     * [20] .......1 [21] 0111.... gives 16 + 7 + 1 = 24 bits. */
    if (info->format == AUDIO_FLAC) {
        unsigned char depth[2];
        /* A failed reread leaves depth unknown, without losing the tags. */
        if (!fseek(file, 20, SEEK_SET) && fread(depth, 1, 2, file) == 2)
            extra->bits = 1 + ((depth[0] & 1) << 4) + (depth[1] >> 4);
    }
    /* Estimate only for audio files. A movie can contain a much larger
     * video stream. The M4A reader already rejected multiple tracks. */
    if (info->duration && !extra->matroska && info->format != AUDIO_VORBIS &&
        info->format != AUDIO_OPUS) {
        extra->mode = RATE_ESTIMATE;
        extra->kbps = extra->bytes / 125 / info->duration;
    }
}
```

</details>

### [`file_worker_inspect`](../src/files/file_worker.c#L820)

A request for B can arrive while A is still being read. Only the waiting name changes. When A finishes, the waiting name keeps its answer hidden. A path missing its last slash cannot be safely split and is rejected.

<details>
<summary>Read the full function</summary>

```c
int file_worker_inspect(const char *path) {
    const char *slash = strrchr(path, '/'); /* Last slash ends the folder part. */
    /* Both the whole name and the shorter folder copy need a final zero.
     * Reject a missing separator before subtracting the addresses. */
    if (thread < 0 || !slash || slash - path >= (int)MUSIC_PATH_SIZE ||
        strlen(path) >= sizeof(details_path)) return 0;
    strcpy(details_path, path);
    details_ready = 0;
    /* From here on, the menu can release its copy without stranding the job. */
    return 1;
}
```

</details>

### [`file_worker_information`](../src/files/file_worker.c#L840)

A null pointer here means wait. A non-null answer with opened equal to zero means stop waiting and show a read error. A missing file can never borrow the previous answer.

<details>
<summary>Read the full function</summary>

```c
const SongDetails *file_worker_information(void) {
    /* Even a failed open is a finished answer with opened set to zero. */
    return details_ready ? &details : NULL;
}
```

</details>

### [`add_line`](../src/screens/playlist_menu.c#L404)

The title “A title that wraps past twenty six letters” breaks after “past”. Without a space near the edge it uses the full 26 cells. The next line leaves the label column blank.

<details>
<summary>Read the full function</summary>

```c
static void add_line(const char *label, const char *value) {
    /* Leave missing credits out so the next useful field moves up. */
    if (value && !*value) return;
    size_t left = value ? strlen(value) : 0;
    /* Write a heading once, or advance by the cells we just copied.
     * Stop after the last piece or before an unexpected excess field. */
    while (line_count < (int)(sizeof(lines) / sizeof(lines[0]))) {
        /* Thirteen Japanese characters fill 26 cells but take 39 bytes.
         * Start the continuation at the next character, never in its middle. */
        size_t take = value ? music_prefix(value, INFO_WIDTH) : 0;
        /* Prefer the familiar word wrap for lines of single-byte text. */
        if (left > take && take == INFO_WIDTH) {
            /* Search backwards through the final seven cells only.
             * A long, unbroken filename still uses the full width. */
            for (size_t i = INFO_WIDTH; i >= 20; --i) {
                /* Keep spaces inside a line and omit only the separator. */
                if (value[i] == ' ') {
                    take = i;
                    break;
                }
            }
        }
        lines[line_count].label = label;
        snprintf(lines[line_count].value, sizeof(lines[0].value), "%.*s", (int)take, value ? value : "");
        ++line_count;
        /* A heading or a complete final piece needs no continuation. */
        if (left == take) break;
        label = NULL;
        size_t used = take + (value[take] == ' ');
        value += used;
        left -= used;
    }
}
```

</details>

### [`prepare_info`](../src/screens/playlist_menu.c#L447)

For LP4, 1500 fills four places after the decimal point. Dropping the two final zeros leaves 66.15 in English and 66,15 in Spanish.

Open Song information on Kotonoha at row 68. Type 3 selects the dictionary entry for AAC-SSR. Its M4A file still uses the same container as an AAC-LC song.

Highlight row 63 while row 61 plays. The highlighted song reports AAC-LTP inside MP4 and a mono channel. No decoder is needed to get the label. A rejected layout falls through to the existing unsupported-file description.

Each measurement reuses a short number buffer. add_line copies its contents, so formatting the size cannot overwrite a sample rate that the listener has yet to scroll to.

<details>
<summary>Read the full function</summary>

```c
static void prepare_info(const SongDetails *details) {
    const TrackInfo *track = &details->track;
    const SongProperties *data = &details->properties;
    const SongCredits *tags = &data->credits;
    char number[40]; /* The longest value combines ten digits, a unit and a rate mode. */
    line_count = 0;
    add_line(ui.music, NULL);
    add_line(ui.info_title, track->title);
    add_line(ui.info_artist, track->artist[0] ? track->artist : ui.unknown_artist);
    add_line(ui.info_album, track->album);
    add_line(ui.info_band, tags->album_artist);
    add_line(ui.info_track, tags->track);
    add_line(ui.info_disc, tags->disc);
    add_line(ui.info_date, tags->date);
    add_line(ui.info_genre, tags->genre);
    add_line(ui.info_composer, tags->composer);
    add_line(ui.info_comment, tags->comment);
    /* A missing length does not mean a zero-second song. */
    if (track->duration) {
        snprintf(number, sizeof(number), "%02u:%02u", track->duration / 60, track->duration % 60);
        add_line(ui.info_duration, number);
    }
    add_line(ui.info_audio, NULL);
    /* An index names the actual codec, including profiles sharing a
     * suffix. For example both AAC-LC and HE-AAC can be stored in M4A. */
    static const char *const names[] = {
        [AUDIO_UNKNOWN] = ui.info_unknown, [AUDIO_CONTAINER] = ui.info_unknown,
        [AUDIO_MP3] = ui.info_mp3, [AUDIO_FLAC] = ui.info_flac, [AUDIO_WAV] = ui.info_wave,
        [AUDIO_WMA] = ui.info_wma, [AUDIO_AAC] = ui.info_aac, [AUDIO_ADTS] = ui.info_aac,
        [AUDIO_AAC_MAIN] = ui.info_main,
        [AUDIO_AAC_LTP] = ui.info_ltp, [AUDIO_AAC_LD] = ui.info_ld,
        [AUDIO_AAC_ELD] = ui.info_eld, [AUDIO_XHE] = ui.info_xhe,
        /* A shorter packet changes timing within the same profile. */
        [AUDIO_AAC_LD_480] = ui.info_ld, [AUDIO_AAC_ELD_480] = ui.info_eld,
        /* Song information has space to spell out the treble tool. */
        [AUDIO_AAC_ELD_SBR] = ui.info_eld_sbr, [AUDIO_AAC_ELD_SBR_480] = ui.info_eld_sbr,
        [AUDIO_AAC_ER_LTP] = ui.info_er_ltp, [AUDIO_AAC_ER_LTP_VCB] = ui.info_er_ltp,
        [AUDIO_AAC_SSR] = ui.info_ssr,
        [AUDIO_AAC_SCL] = ui.info_scl, [AUDIO_AAC_ER_SCL] = ui.info_er_scl,
        [AUDIO_AAC_ER_LC] = ui.info_er, [AUDIO_AAC_ER_VCB] = ui.info_er,
        [AUDIO_HE1] = ui.info_he1, [AUDIO_HE2] = ui.info_he2, [AUDIO_AT1] = ui.info_at1,
        [AUDIO_AT3] = ui.info_at3, [AUDIO_AT3PLUS] = ui.info_plus, [AUDIO_OPUS] = ui.info_opus,
        [AUDIO_AT3_LP4] = ui.info_lp4, [AUDIO_AT3_105] = ui.info_at3_105,
        [AUDIO_AT3_LP2] = ui.info_lp2,
        [AUDIO_VORBIS] = ui.info_vorbis, [AUDIO_AC3] = ui.info_ac3, [AUDIO_EAC3] = ui.info_eac3,
        [AUDIO_DTS] = ui.codec_dts, [AUDIO_ALAC] = ui.codec_alac, [AUDIO_TTA] = ui.codec_tta,
        [AUDIO_WV] = ui.info_wv, [AUDIO_MPC] = ui.info_mpc, [AUDIO_APE] = ui.codec_ape,
        [AUDIO_WMAPRO] = ui.info_wmap, [AUDIO_WMAVOICE] = ui.info_wmav, [AUDIO_WMA1] = ui.info_wma1,
        [AUDIO_MP1] = ui.codec_mp1, [AUDIO_MP2] = ui.codec_mp2, [AUDIO_MLP] = ui.codec_mlp,
        [AUDIO_TRUEHD] = ui.info_thd,
        /* Precision and decoder appear separately below the PCM label. */
        [AUDIO_WAV_FFMPEG] = ui.info_wave,
        /* Song information also works on a row we cannot play. */
        [AUDIO_UNSUPPORTED] = ui.unsupported
    };
    AudioFormat codec = track->format;
    /* A rejected 96 kHz FLAC is still a FLAC. Recover that name from
     * the path without opening the file again. For AIFF, which has no
     * reader at all, show its extension and leave the filename below. */
    if (codec == AUDIO_UNSUPPORTED) {
        AudioFormat type = audio_format(song);
        const char *dot = strrchr(song, '.'); /* Borrowed through add_line. */
        add_line(ui.info_codec, type == AUDIO_UNSUPPORTED && dot ? dot + 1 : names[type]);
        add_line(ui.info_decoder, ui.unsupported);
    } else {
        /* Supported AAC variants share extensions. Preserve the actual profile. */
        add_line(ui.info_codec, names[codec]);
    }
    /* A codec can have several wrappers. Prefer the parsed file marker
     * over the filename where the reader can distinguish them. */
    const char *container = NULL;
    /* Use one wrapper per codec family, with no default guess. */
    switch (codec) {
        case AUDIO_VORBIS: case AUDIO_OPUS: container = data->matroska ? ui.info_mkv : ui.info_ogg; break;
        /* The same Main, LTP and HE profiles can travel inside a standalone
         * ADTS file or an MP4. The profile alone cannot name the wrapper. */
        case AUDIO_AAC_MAIN: case AUDIO_AAC_LTP: case AUDIO_HE1: case AUDIO_HE2:
            container = audio_format(song) == AUDIO_ADTS ? ui.info_adts : ui.info_mp4;
            break;
        case AUDIO_AAC: case AUDIO_AAC_SSR:
        case AUDIO_AAC_ER_LC: case AUDIO_AAC_ER_VCB:
        case AUDIO_AAC_ER_LTP: case AUDIO_AAC_ER_LTP_VCB:
        case AUDIO_AAC_LD: case AUDIO_AAC_ELD: case AUDIO_XHE:
        /* FDK also handles the short packets in the same module. */
        case AUDIO_AAC_LD_480: case AUDIO_AAC_ELD_480:
        /* The extra instructions still live inside MPEG-4 audio. */
        case AUDIO_AAC_ELD_SBR: case AUDIO_AAC_ELD_SBR_480:
        case AUDIO_AAC_SCL: case AUDIO_AAC_ER_SCL: case AUDIO_ALAC: container = ui.info_mp4; break;
        case AUDIO_WMA: case AUDIO_WMAPRO: case AUDIO_WMAVOICE: case AUDIO_WMA1: container = ui.info_asf; break;
        case AUDIO_AT3: case AUDIO_AT3PLUS:
        case AUDIO_AT3_LP4: case AUDIO_AT3_105: case AUDIO_AT3_LP2:
            /* The file keeps its original extension in a playlist. */
            container = !strcasecmp(strrchr(song, '.'), ".at3") ? ui.info_riff : ui.info_oma;
            break;
        case AUDIO_AT1: container = ui.info_aea; break;
        case AUDIO_WAV: case AUDIO_WAV_FFMPEG: container = ui.info_riff; break;
        case AUDIO_ADTS: container = ui.info_adts; break;
        /* MP3 packets can live directly in a file. The codec already
         * names that stream. Unrecognized wrappers also stay blank. */
        default: break;
    }
    /* Spend a line only when the wrapper tells us something extra.
     * A Vorbis recording, for example, can use Ogg or Matroska. */
    if (container) add_line(ui.info_container, container);
    /* Opus stores its input rate separately from the playback clock. */
    if (track->rate) {
        snprintf(number, sizeof(number), "%u %s", track->rate, ui.info_hz);
        add_line(ui.info_rate, number);
    }
    /* Lossy audio has no stored PCM depth to display. */
    if (data->bits) {
        snprintf(number, sizeof(number), "%u %s", data->bits, ui.info_depth);
        add_line(ui.info_bits, number);
    }
    /* A mono output alone cannot prove the source has only one channel. */
    if (data->channels) {
        snprintf(number, sizeof(number), "%u", data->channels);
        add_line(ui.info_channels, number);
    }
    /* A tilde distinguishes a file-size or packet estimate from
     * an encoder's explicit constant or variable rate declaration. */
    if (data->kbps) {
        const char *mode = data->mode == RATE_CONSTANT ? ui.info_constant :
                           data->mode == RATE_VARIABLE ? ui.info_variable : "";
        /* LP4 has 66.15 kb/s. Keep the full 104.7375 for a 304-byte
         * packet too. The dictionary supplies the decimal separator. */
        if (data->kbps_fraction) {
            char fraction[5]; /* Four digits and the string terminator. */
            snprintf(fraction, sizeof(fraction), "%04u", data->kbps_fraction % 10000);
            /* Walk left over trailing zeroes only. Stop at the first
             * significant digit, so 1500 becomes 15 and 0001 stays 0001. */
            for (int i = 3; i > 0 && fraction[i] == '0'; --i) fraction[i] = '\0';
            snprintf(number, sizeof(number), "%u%s%s %s %s", data->kbps, ui.info_decimal,
                     fraction, ui.info_speed, mode);
        } else {
            /* Keep the original whole-number display and estimate mark
             * for files whose finer precision is unknown. */
            snprintf(number, sizeof(number), "%s%u %s %s", data->mode == RATE_ESTIMATE ? "~" : "",
                     data->kbps, ui.info_speed, mode);
        }
        add_line(ui.info_bitrate, number);
    }
    /* Use the same dispatch as the CPU and FFmpeg badges. PCM needs no decoder. */
    if (codec != AUDIO_UNKNOWN && codec != AUDIO_CONTAINER && codec != AUDIO_UNSUPPORTED)
        add_line(ui.info_decoder, codec == AUDIO_WAV ? ui.info_pcm :
                 audio_uses_ffmpeg(codec) ? ui.info_ffmpeg :
                 song_uses_cpu(codec) ? ui.info_software : ui.info_native);
    add_line(ui.info_file, NULL);
    /* An unsupported file size leaves the name and directory available. */
    if (data->bytes) {
        snprintf(number, sizeof(number), "%u %s", data->bytes, ui.info_bytes);
        add_line(ui.info_size, number);
    }
    /* The worker checked for a slash. Split the name from the path here. */
    char *slash = strrchr(song, '/');
    /* The longest two-byte filename may grow to three bytes per
     * character. Make a temporary display copy and leave song untouched. */
    char display[sizeof(song) * 2];
    music_filename(display, sizeof(display), slash + 1, strlen(slash + 1));
    add_line(ui.info_name, display);
    music_filename(display, sizeof(display), song, slash - song);
    add_line(ui.info_path, display);
}
```

</details>

### [`checkDetails`](../tests/ppsspp-navigation.mjs#L2289)

The highlighted recording changes twice. Output from the long tone must grow without a channel release. Removing the disposable file checks that its previous title does not reappear on an unsuccessful read.

<details>
<summary>Read the full function</summary>

```js
async function checkDetails() {
    await request('input.buttons.send', {buttons: {select: false}});
    // On a fresh Spanish launch inspect the long CBR song from its album.
    // The private MP3 from the first run has already been removed.
    if (process.argv[3] === 'details-es') {
        for (const key of ['ltrigger', 'down', 'cross', 'down', 'down', 'start', 'down', 'cross']) await press(key);
        await capture('datos', '9e6a373eb279e7eb3bb53a27e8d4d5ecd9ee1a6947ba0a01ed656d11de371b11');
        for (let row = 0; row < 6; ++row) await press('down', true);
        await capture('sonido', '3aae475c19b6844985b8d7115d19aa248cefd66ad307db662af7f031703a3dcf');
        assert.equal(outputs().length, 0);
        return;
    }
    for (const key of ['right', 'down', 'start', 'down', 'cross']) await press(key);
    const credits = await capture('credits', '8779ed297190c3bf777036b12feed38bbfe997aa28ef9ea1f321f0c29c49f6cb');
    for (let row = 0; row < 11; ++row) await press('down', true);
    await capture('technical', '2b7a7dad934afce904efcd7ad3ad1b9e6fcd2972b8cddddeab4ec9b82697ddd1');
    for (let row = 0; row < 8; ++row) await press('down', true);
    await capture('filename', null);
    for (const key of ['circle', 'cross']) await press(key);
    await capture('sameCredits', credits);
    assert.equal(outputs().length, 0);
    // The fourth row is the long tone. The first mix contains only the
    // two inspected files. The playing queue adds a shortcut above it.
    for (const key of ['start', 'down', 'down', 'cross']) await press(key);
    const before = outputs().length;
    assert.ok(before > 0);
    for (const key of ['ltrigger', 'down', 'cross', 'start', 'down', 'down', 'cross']) await press(key);
    await capture('mixCredits', '6f446e02085e16ada2340bcb67a6c6b45cd3309d049c52568d4ef926ea8467f4', true);
    for (let row = 0; row < 6; ++row) await press('down', true);
    await capture('mixAudio', '6f14421e1c6a221132460342aa99e3730ce88645b5d38e5799a1610f641d06b8', true);
    // Close and request the next entry promptly. A previous read must
    // never provide its labels to a later selection.
    for (const key of ['start', 'start', 'down', 'down', 'cross', 'start',
                       'down', 'start', 'down', 'down', 'cross']) await press(key, true);
    await capture('nextCredits', '646925d9667d4ba82f03d53f122382833cdd1532bf98199f6269184b13a4a1ef', true);
    await press('circle');
    unlinkSync(process.argv[2] + '/.ppsspp/MUSIC/Album/Info.mp3');
    await press('cross');
    await capture('missingInfo', 'e49a5cfc10379b2267eff2b0fa5e96ae1ededaf68fc737eea87e4611f9990a9c', true);
    assert.ok(outputs().length > before);
    assert.equal(releases(), 0);
}
```

</details>
