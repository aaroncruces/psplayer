/**
 * @file track_info.c
 * @brief Find the words and picture to show beside the selected song.
 *
 * For MUSIC/Piano/01.mp3 we can immediately show 01.mp3 as the title and
 * Piano as the album. Later the file thread may find a better title, the
 * artist and the length stored inside the file. That information is called a
 * tag. Read text a frame at a time so labels after large embedded pictures
 * are reachable. UTF-16 names are converted for the current font.
 * The picture comes from cover.c, which checks the song's folder.
 *
 * For M4A, WAV, WMA, Opus, Vorbis and FLAC, read the speed, duration and list of credits.
 * The worker opens each song separately from the sound decoder. Each open file
 * keeps its own place. Reading the title at the beginning here cannot send
 * the music back to the start.
 */
#include "track_info.h"
#include "m4a.h"
#include "matroska.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>

/**
 * @brief Read four bytes of a tag as one length.
 *
 * Some tag versions use seven bits of each byte for a number and others use
 * all eight. Take the four bytes 0, 0, 1, 0. With seven bits per step they
 * mean 128. With eight bits they mean 256. Choosing the wrong rule would
 * land us in the middle of the next piece of text.
 *
 * @param bytes Pointer to four readable bytes.
 * @param bits Use 7 for tag sizes and v2.4 frames, 8 for v2.3 frames.
 * @return Byte count, or zero for an invalid high bit in a seven-bit group.
 */
static unsigned int read_size(const unsigned char *bytes, int bits) {
    /* Start at zero. We know the length occupies exactly four bytes, so i
     * takes the values 0 through 3. Each turn makes space for one more
     * group of bits on the right of the answer. */
    unsigned int value = 0;
    for (int i = 0; i < 4; ++i) {
        /* This validation applies only to seven-bit groups. An eight-bit
         * frame length can legitimately contain 0x80. */
        if (bits == 7 && bytes[i] > 127) return 0;
        /* The shift multiplies value by 128 or 256. The vertical bar puts
         * the new byte into the space the shift just cleared. */
        value = (value << bits) | bytes[i];
    }
    /* The complete value is a byte count. The frame reader treats zero as
     * the end of usable data. */
    return value;
}

/**
 * @brief Turn one ID3 text field into letters the current font can draw.
 *
 * An Eve artist field can start with 01 FF FE 45 00 76 00 65 00. The
 * first byte selects UTF-16. FF FE means the low byte comes first. Read
 * 45 00 together to get E. Treating that zero as the end of the name
 * would lose the v and e. A pair of zeros really does end the name.
 *
 * @param text Destination for one screen label, used immediately by the caller.
 * @param capacity Bytes available including the final zero. At least one.
 * @param data Frame payload including the first byte that names the encoding.
 * @param size Available payload bytes, at least one.
 */
static void decode_label(char *text, size_t capacity, const unsigned char *data, size_t size) {
    /* Start empty so a broken field cannot erase the filename or folder
     * fallback. IDs 0 and 3 mean Latin-1 and UTF-8, 1 and 2 mean UTF-16. */
    text[0] = 0;
    unsigned int encoding = data[0];
    /* A new encoding needs its own rules. Never guess at the byte order. */
    if (encoding > 3) return;

    size_t pos = 1;
    int little = 0;
    /* Encoding 1 stores a two-byte order mark. Encoding 2 always puts
     * the high byte first and starts the letters right after the ID. */
    if (encoding == 1) {
        /* Without both bytes the mark cannot tell us how to read a pair. */
        if (size < 3) return;
        little = data[1] == 0xff && data[2] == 0xfe;
        /* FE FF is the only other valid order mark. */
        if (!little && !(data[1] == 0xfe && data[2] == 0xff)) return;
        pos += 2;
    }

    /* Encodings 1 and 2 use two bytes at a time. Start with zero letters. */
    size_t step = encoding == 1 || encoding == 2 ? 2 : 1;
    size_t n = 0;
    /* Move pos forward by step even when skipping part of a character.
     * Stop before an incomplete pair or when only the terminator fits. */
    for (; pos + step <= size && n + 1 < capacity; pos += step) {
        unsigned int ch = data[pos];
        /* Multiply the high byte by 256 to move it above the low byte.
         * Combining them by hand also works at odd addresses on the PSP. */
        if (step == 2) {
            ch = little ? ch | (data[pos + 1] << 8) : (ch << 8) | data[pos + 1];
            /* A second UTF-16 surrogate belongs to the same symbol as
             * the first. One question mark is enough for the pair. */
            if (ch >= 0xdc00 && ch <= 0xdfff) continue;
        } else if (encoding == 3 && (ch & 0xc0) == 0x80) {
            /* UTF-8 continuation bytes start with binary 10. The first
             * byte already produced a placeholder for this character. */
            continue;
        }
        /* Some tags contain multiple names. Display the first one only. */
        if (!ch) break;
        /* The current font supports printable ASCII. Keep one visible
         * placeholder for other characters until a wider font is ready. */
        text[n++] = ch >= 32 && ch <= 126 ? (char)ch : '?';
    }
    /* All paths that produce text leave room for this final zero. */
    text[n] = 0;
}

/**
 * @brief Read ID3 credits and duration on MP3, OMA and standalone AAC.
 *
 * Each ID3 frame has a ten-byte header giving its name and length. Read
 * those headers in order. An embedded picture can take hundreds of KiB.
 * Seek straight past it so artist text after the picture is still reachable
 * without holding an entire tag in memory. The audio decoder uses its own
 * file handle and never sees these changes of position.
 *
 * @param[in,out] info Selected track with fallback labels already in place.
 * @param file Stream at byte zero, opened and closed by track_info_load().
 * @param cancelled File worker flag set when another track takes priority.
 */
static void read_tags(TrackInfo *info, FILE *file, const atomic_uint *cancelled) {
    /* The tag and its frame headers are both ten bytes. Keep the version
     * and remaining byte count before reusing this space for a frame. */
    unsigned char header[10];
    /* Missing tags and unsupported versions leave the initial labels alone.
     * The two high flag bits signal altered bytes or an extended header
     * that this reader does not interpret. */
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        (memcmp(header, "ID3", 3) && memcmp(header, "ea3", 3)) || (header[3] != 3 && header[3] != 4) ||
        (header[5] & 0xc0)) return;
    int bits = header[3] == 4 ? 7 : 8;
    unsigned int left = read_size(header + 6, 7);

    /* Only inspect complete headers. Limit the number of reads even if a
     * corrupt tag claims millions of tiny frames. Each turn consumes one
     * header and its payload, or ends the scan on a short read. */
    for (int i = 0; i < 128 && left >= sizeof(header); ++i) {
        /* A new selection makes any more file work for this song useless. */
        if (atomic_load_explicit(cancelled, memory_order_relaxed)) break;
        /* Stop on a read failure or the zero padding after the last frame. */
        if (fread(header, 1, sizeof(header), file) != sizeof(header) || !header[0]) break;
        left -= sizeof(header);
        unsigned int size = read_size(header + 4, bits);
        /* Check before subtracting. A malformed length must never wrap
         * the unsigned counter around or carry us past the tag. */
        if (!size || size > left) break;
        left -= size;

        /* Frame names occupy exactly four bytes with no terminating zero.
         * Skip pictures and special formats such as compressed text. */
        char text[sizeof(info->title)];
        unsigned char data[4 * sizeof(text)];
        size_t take = 0;
        /* Four bytes per character cover the longest UTF-8 spelling.
         * Read only what could contribute to a label on the LCD. */
        if (header[0] == 'T' && !header[9]) {
            take = size < sizeof(data) ? size : sizeof(data);
            /* Never display text from a partial file read. */
            if (fread(data, 1, take, file) != take) break;
        }
        /* Move beyond the unread tail, including the whole picture if we
         * took zero bytes. A failed seek leaves no reliable next header. */
        if (size > take && fseek(file, (long)(size - take), SEEK_CUR)) break;
        /* Non-text frames are now behind us. Read the next header. */
        if (!take) continue;
        decode_label(text, sizeof(text), data, take);
        /* An empty field should not erase a useful fallback. */
        if (!text[0]) continue;

        /* All three labels have the same capacity as text. A zero result
         * from memcmp means that all four frame-name bytes matched. */
        if (!memcmp(header, "TIT2", 4)) strcpy(info->title, text);
        /* Prefer the track artist even when the album artist came first. */
        else if (!memcmp(header, "TPE1", 4)) strcpy(info->artist, text);
        /* Some albums only name the band or album artist in TPE2. */
        else if (!memcmp(header, "TPE2", 4) && !info->artist[0]) strcpy(info->artist, text);
        /* An album name replaces the folder name on Now Playing. */
        else if (!memcmp(header, "TALB", 4)) strcpy(info->album, text);
        /* TLEN uses decimal milliseconds. 94200 means 94 whole seconds. */
        else if (!memcmp(header, "TLEN", 4)) info->duration = strtoul(text, NULL, 10) / 1000;
    }
}

/**
 * @brief Read credits from a Vorbis or FLAC comment or a WAV list of labels.
 *
 * Vorbis and FLAC store a four-byte length then text such as ARTIST=Eve. WAV
 * puts the name IART before the length and stores Eve after it. In both
 * cases the size arrives low byte first. Keep only the bytes needed to
 * draw the text, giving decode_label its usual UTF-8 marker.
 *
 * @param info Selected track, with fallback labels already installed.
 * @param file Borrowed stream at the first text payload after the section header.
 * @param left Bytes remaining inside that section, excluding outside padding.
 */
static void read_credits(TrackInfo *info, FILE *file, unsigned int left) {
    int wav = info->format == AUDIO_WAV;
    unsigned char field[8];
    unsigned int count = 128; /* Bound work on damaged files with many tiny labels. */
    /* WAV needs a four-byte INFO signature. FLAC starts with the length
     * of the encoder's name, which is not a credit for the artist. */
    if (left < 4 || fread(field, 1, 4, file) != 4) return;
    left -= 4;
    if (wav) {
        /* LIST can describe other things, including timing cues. */
        if (memcmp(field, "INFO", 4)) return;
    } else {
        /* FLAC records the byte count before the encoder name. */
        unsigned int vendor = audio_little_word(field);
        /* Skip the vendor name and read the number of comments. Check
         * the space before subtracting to avoid an unsigned wrap. */
        if (left < 4 || vendor > left - 4 || fseek(file, vendor, SEEK_CUR) ||
            fread(field, 1, 4, file) != 4) return;
        left -= vendor + 4;
        /* Respect a short list without increasing the work limit. */
        if (audio_little_word(field) < count) count = audio_little_word(field);
    }
    /* A WAV item begins with four letters and its size. A FLAC item
     * has just the size. Consume both header and payload every turn. */
    unsigned int prefix = wav ? 8 : 4;
    for (unsigned int i = 0; i < count && left >= prefix; ++i) {
        /* No complete size means no reliable address for the next item. */
        if (fread(field, 1, prefix, file) != prefix) return;
        left -= prefix;
        unsigned int bytes = audio_little_word(field + prefix - 4);
        /* WAV rounds odd payloads up to an even number of bytes. */
        if (bytes > left || (wav && bytes == left && (bytes & 1))) return;
        unsigned int span = bytes + (wav && (bytes & 1));
        left -= span;
        /* Leave the first byte available for the encoding marker and
         * the last for a zero, even if the tag is unusually long. */
        unsigned char data[4 * sizeof(info->title) + 2];
        unsigned int take = bytes < sizeof(data) - 2 ? bytes : sizeof(data) - 2;
        /* A partial label or a failed skip makes the next size unreliable.
         * Keep the credits we have already read and stop here. */
        if (fread(data + 1, 1, take, file) != take ||
            (span > take && fseek(file, span - take, SEEK_CUR))) return;
        data[1 + take] = 0;
        /* Pair the three names for each format. All destination arrays
         * have the same capacity. Unknown keys leave every label intact. */
        static const char *const keys[][2] = {
            {"title=", "INAM"}, {"artist=", "IART"}, {"album=", "IPRD"}
        };
        char *labels[] = {info->title, info->artist, info->album};
        /* Try each of the three keys once, stopping on a match. */
        for (int k = 0; k < 3; ++k) {
            const char *key = keys[k][wav];
            unsigned int offset = wav ? 0 : strlen(key);
            /* FLAC keys ignore case. WAV stores the four letters separately. */
            if (wav ? memcmp(field, key, 4) : strncasecmp((char *)data + 1, key, offset)) continue;
            /* Skip empty text so it cannot hide the fallback filename. */
            if (take > offset && data[offset + 1]) {
                /* Replace the equals sign or the spare byte with ID3's
                 * UTF-8 marker. The first actual letter stays in place. */
                data[offset] = 3;
                decode_label(labels[k], sizeof(info->title), data + offset, take - offset + 1);
            }
            /* One item can fill only one destination. */
            break;
        }
    }
}

/**
 * @brief Find the selected recording's length near the end of an Ogg file.
 *
 * Ogg stores a sample position on the last music page. At 48 kHz a count of
 * 144,000 means three seconds. Look backwards by 4 KiB at a time so
 * even a large final page fits on the file worker's stack. Browse
 * never needs this search for unselected songs.
 *
 * @param file Private file worker stream, repositioned during the search.
 * @param serial Stream number from the music identification page.
 * @return Total pairs, or zero if the last page cannot be identified.
 */
static uint64_t ogg_length(FILE *file, unsigned int serial) {
    /* The fixed header is 27 bytes. At most 255 entries describe up
     * to 255 bytes apiece, so a page cannot exceed 65,307 bytes.
     *
     * [start, end) candidates   [end, end + 26) overlap
     *  |<----- up to 4096 ---->|<-- rest of a split header -->|
     * A header beginning at end - 1 still fits in this window. */
    unsigned char window[4096 + 26];
    /* No reliable end means no safe place to start the search. */
    if (fseek(file, 0, SEEK_END)) return 0;
    long size = ftell(file);
    /* Reject a failed tell and files shorter than one page header. */
    if (size < 27) return 0;
    /* A video page may follow the music. Search up to four maximum
     * pages from the end, reading just one window at a time. A longer
     * video tail leaves the duration unknown instead of scanning it all. */
    long tail = 4 * 65307;
    long first = size > tail ? size - tail : 0;
    long end = size - 26; /* First excluded header position. */
    /* Each pass moves end to the start of the preceding window.
     * Stop once every possible final header position has been tried. */
    while (end > first) {
        long start = end - first > 4096 ? end - 4096 : first;
        size_t bytes = end - start + 26;
        /* Card removal must never turn leftover bytes into a length. */
        if (fseek(file, start, SEEK_SET) || fread(window, 1, bytes, file) != bytes) return 0;
        /* Walk candidate starts from right to left. Index zero is the
         * last check before fetching the previous window. */
        for (int i = end - start - 1; i >= 0; --i) {
            const unsigned char *h = window + i;
            /* Require an Ogg page of version zero, the end flag (4)
             * and the same recording. Skip unrelated compressed bytes. */
            if (memcmp(h, "OggS", 4) || h[4] || !(h[5] & 4) ||
                audio_little_word(h + 14) != serial) continue;
            /* Bytes 6..13 hold a low word followed by a high word.
             * The top bit marks a negative or unknown position. */
            if (h[13] & 128) return 0;
            return audio_little_word(h + 6) | ((uint64_t)audio_little_word(h + 10) << 32);
        }
        end = start;
    }
    /* A truncated recording may lack a final page. Keep the clock blank. */
    return 0;
}

/**
 * @brief Read the selected Ogg song's credits and length without a decoder.
 *
 * A video and its music have separate clocks. Use the stream number
 * from the music header for the end search, even when there are no
 * usable comments. Limit credits to complete fields in the first page
 * of the packet so a following video page cannot become part of a title.
 *
 * @param info Pending details owned by the file worker until DONE.
 * @param file Borrowed stream at the comment packet if bytes is nonzero.
 * @param comments Music stream number and bytes available on this page.
 * @return Total pairs for the clock, or zero for an unavailable duration.
 */
static uint64_t ogg_details(TrackInfo *info, FILE *file, OggComments comments) {
    /* OpusTags takes eight bytes. Vorbis uses type 3 plus six letters.
     * After either signature the FLAC comment reader can use the same
     * length-prefixed fields. Never read into a following video page. */
    unsigned char signature[8];
    int opus = info->format == AUDIO_OPUS;
    size_t prefix = opus ? 8 : 7;
    /* A missing or damaged comment leaves the filename visible. The
     * final audio page can still tell us how long the recording lasts. */
    if (comments.bytes >= prefix && fread(signature, 1, prefix, file) == prefix &&
        !memcmp(signature, opus ? "OpusTags" : "\3vorbis", prefix)) {
        read_credits(info, file, comments.bytes - prefix);
    }
    /* For Opus, position 48,312 with a lead-in of 312 means exactly
     * one audible second. Guard against a missing or shorter end. */
    uint64_t end = ogg_length(file, comments.serial);
    return end > comments.skip ? end - comments.skip : 0;
}

/**
 * @brief Locate the credit list near the start of a selected WAV or FLAC.
 *
 * A picture can be much larger than a song title. Skip entire sections by
 * their declared size, reading at most 32 headers to find a comment list.
 * This runs only on selection, leaving album browsing cheap.
 *
 * @param info File worker's private result with the detected format.
 * @param file Borrowed stream at byte zero, closed by track_info_load.
 */
static void find_credits(TrackInfo *info, FILE *file) {
    int wav = info->format == AUDIO_WAV;
    unsigned char header[8];
    unsigned int width = wav ? 8 : 4;
    /* audio_probe already checked RIFF/WAVE or fLaC. Step over it. */
    if (fseek(file, wav ? 12 : 4, SEEK_SET)) return;
    /* Read one section at a time until sound starts, credits are found,
     * or the work limit prevents a long scan through malformed metadata. */
    for (int i = 0; i < 32; ++i) {
        /* Missing header bytes make the section length unknowable. */
        if (fread(header, 1, width, file) != width) return;
        /* FLAC writes a 24-bit size high byte first. In its first byte
         * the low seven bits name the section and bit seven means last. */
        unsigned int bytes = wav ? audio_little_word(header + 4) :
            (unsigned int)(header[1] << 16 | header[2] << 8 | header[3]);
        /* Leave room for padding in a signed PSP seek. */
        if (bytes >= INT32_MAX) return;
        /* FLAC type four and WAV LIST can carry our text. */
        if (wav ? !memcmp(header, "LIST", 4) : (header[0] & 127) == 4) {
            read_credits(info, file, bytes);
            return;
        }
        /* Never search through the sound itself for text. */
        if (wav ? !memcmp(header, "data", 4) : (header[0] & 128)) return;
        /* Include any WAV pad byte before the next section header. */
        if (fseek(file, bytes + (wav && (bytes & 1)), SEEK_CUR)) return;
    }
}

/**
 * @brief Show a useful name immediately, even before opening the song.
 *
 * Erase the previous song's details first. Otherwise a song without an
 * artist could appear to be by the previous singer. Looking for the last
 * slash gives us both a short title and a folder name without reading the
 * Memory Stick.
 *
 * @param[out] info Track to clear before filling in the two labels.
 * @param folder Directory supplying the default album name.
 * @param path Full path supplying the default title.
 */
void track_info_defaults(TrackInfo *info, const char *folder, const char *path) {
    /* Install fallback strings before opening the file. A failed read
     * must never leave the old song's artist, duration or cover visible. */
    memset(info, 0, sizeof(*info));
    /* strrchr finds the last slash. For Piano/01.mp3, name points at the
     * slash and name + 1 points at the digit 0 at the start of 01.mp3. If
     * there is no slash, the question mark selects the original path
     * instead. */
    const char *name = strrchr(path, '/');
    snprintf(info->title, sizeof(info->title), "%s", name ? name + 1 : path);
    const char *album = strrchr(folder, '/');
    snprintf(info->album, sizeof(info->album), "%s", album ? album + 1 : folder);
}

/**
 * @brief Read the song's details and try to find a picture beside it.
 *
 * A playable MP3 can have no tag, no picture or both. Begin with the same
 * labels the screen can already show. Read any useful text, close this copy
 * of the song and then look for artwork. Only failure to open the song makes
 * the function return zero.
 *
 * @param[out] info Place for the answer. It receives usable labels even on
 *        failure.
 * @param folder Directory to search for the cover and use as the album name.
 * @param path Full path to the song, including its filename.
 * @param cancelled Address of the number main sets to 1 when it no longer
 *        needs this song.
 * @return 1 when the file opened, 0 for fallback text only.
 */
int track_info_load(TrackInfo *info, const char *folder, const char *path,
                    const atomic_uint *cancelled) {
    track_info_defaults(info, folder, path);
    /* Open a separate read stream so seeking here cannot disturb audio.
     * Failure leaves the defaults in place and skips the cover lookup. */
    FILE *file = fopen(path, "rb");
    /* A NULL handle cannot be read or closed. Return zero to the startup
     * probe with the path-based defaults intact. */
    if (!file) return 0;
    /* Read speed from the actual file. A duration of 96,000 pairs at
     * 48,000 per second is two seconds. Unknown rates must skip division. */
    info->format = audio_format(path);
    /* Matroska keeps its credits apart from the audio packets. Only
     * Ogg needs the separate comment and final-page search below. */
    int movie = info->format == AUDIO_CONTAINER && matroska_candidate(file);
    /* Only a selected track needs the text fields. Read them alongside
     * speed and duration so a single pass through the header suffices. */
    AudioTags tags;
    int tagged = movie || info->format == AUDIO_WMA || info->format == AUDIO_AAC;
    /* The file suffix cannot tell us which Sony format to draw. */
    AtracLayout layout;
    int atrac = info->format == AUDIO_AT3 || info->format == AUDIO_AT1;
    /* Browse needs the codec and speed. Here we also need to follow the
     * same stream past any video pages to its credits and last sample. */
    OggComments comments;
    int ogg = !movie && info->format == AUDIO_CONTAINER;
    AudioHeader header = atrac ? audio_atrac(file, &layout) :
                         info->format == AUDIO_AAC ? m4a_header(file, &tags, NULL) :
                         info->format == AUDIO_WMA ? audio_wma(file, &tags) :
                         movie ? matroska_header(file, &tags, NULL) :
                         ogg ? audio_ogg(file, &comments) :
                         audio_probe(file, info->format);
    /* Only a complete probe initializes the packet description. */
    if (header.rate && atrac) info->format = layout.format;
    /* Use the verified profile for the badge. For example, an M4A
     * carrying HE v2 must show the same mono warning as Browse.
     * Unknown Ogg and Matroska tracks keep no badge. */
    if (movie || ogg || header.codec) info->format = header.codec;
    /* An identified Ogg stream supplies its own stream number and prefix. */
    if (ogg && header.rate) header.frames = ogg_details(info, file, comments);
    /* A 44.1k Opus badge describes the recording. Its 48,000 decoded
     * pairs still last one second. Use header.rate below for the clock. */
    info->rate = audio_badge_rate(header);
    /* Next can play a song before Browse has probed its row. The
     * selected song owns its own answer even after a folder change. */
    info->mono = header.mono;
    /* Preserve zero for a missing rate. A missing count also yields zero. */
    if (header.rate) {
        /* M4A, Ogg, ATRAC and ASF durations include fractions of a second. Show 58.8 as
         * 00:59, matching the listening test and the nearest clock tick. */
        unsigned int rounding = (tagged || atrac || ogg) ? header.rate / 2 : 0;
        info->duration = (header.frames + rounding) / header.rate;
    }
    /* OMA can use lowercase ea3 in place of the ID3 signature. The other readers can look up
     * credits after audio_probe has verified their file signatures. */
    if (info->format == AUDIO_MP3 || info->format == AUDIO_ADTS ||
        info->format == AUDIO_AT3 || info->format == AUDIO_AT3PLUS) {
        /* Keep the filename if we cannot rewind to the ID3 header. */
        if (!fseek(file, 0, SEEK_SET)) read_tags(info, file, cancelled);
    } else if (header.rate && tagged) {
        /* Keep the filename and folder when either label is missing.
         * The artist starts empty so the screen can supply its fallback. */
        if (tags.title[0]) strcpy(info->title, tags.title);
        /* An empty artist keeps the Unknown artist label. */
        if (tags.artist[0]) strcpy(info->artist, tags.artist);
        /* Without an album tag the folder name still identifies this record. */
        if (tags.album[0]) strcpy(info->album, tags.album);
    } else if (header.rate && !atrac && !ogg) {
        /* MiniDisc keeps the filename. Some encoders put a generic
         * test label in every AEA file, hiding the real title. */
        /* A recognized WAV or FLAC can still have no credits at all. */
        find_credits(info, file);
    }
    fclose(file);
    /* A skip during tag parsing cancels this cache read too. A miss
     * still leaves the title usable. The independent startup walk can
     * supply the picture later without reading these tags again. */
    info->cover = cover_load(folder, cancelled);
    /* Opening the track is enough for success even when artwork is missing. */
    return 1;
}
