/**
 * @file matroska.c
 * @brief Find a song in an MKA, MKV or WebM and skip nonmusic tracks.
 *
 * Suppose the first track describes video and the second says A_VORBIS.
 * Browse needs the codec and rate. On Play the
 * Vorbis module opens the file independently and saves the track number.
 * A block for track 1 can then be skipped by its length, even if the
 * picture would be too big to fit in RAM. The caller supplies all state
 * and owns the file until the last read. No index grows with the song.
 *
 * Matroska groups fields inside larger fields. Each has a number (ID)
 * and a byte count. WebM uses the same structure. The IDs below follow
 * the Matroska element table. Vorbis stores three headers together.
 * For Opus we read one OpusHead. Its input rate supplies the badge.
 * Timing and padding still count pairs at 48 kHz.
 */
#include "matroska.h"

#include <stdint.h>
#include <string.h>
#include <strings.h>

/**
 * @brief Peek at a new file before choosing between Ogg and Matroska.
 *
 * Ogg starts with the letter O. A Matroska header starts with 0x1a.
 * Returning the byte keeps both readers at the start without a disk seek.
 *
 * @param file A caller's fresh binary stream.
 * @return One for the Matroska prefix, zero on another byte or read failure.
 */
int matroska_candidate(FILE *file) {
    int first = fgetc(file);
    /* There is no byte to restore in an empty file. */
    if (first == EOF) return 0;
    return ungetc(first, file) == 0x1a;
}

/**
 * @brief Read a number whose first set bit tells us its width.
 *
 * In binary 10000101 the leading 1 means one byte. A size drops that
 * bit and becomes 5. An ID keeps it and becomes 0x85. Never fetch
 * continuation bytes beyond the enclosing field.
 *
 * @param file Stream positioned at the number.
 * @param end First excluded file offset.
 * @param id Nonzero for a field identifier, zero for a size or track.
 * @param width Receives the byte count for signed differences and unknown sizes.
 * @return Decoded number or -1 for a missing marker or truncated field.
 */
static int64_t vint(FILE *file, long end, int id, int *width) {
    long start = ftell(file);
    /* A missing position or an empty range cannot supply a marker. */
    if (start < 0 || start >= end) return -1;
    int first = fgetc(file);
    /* Zero has no leading one within eight bytes of encoded width. */
    if (first <= 0) return -1;
    int bit = 128;
    *width = 1;
    /* Move the mask right one bit per leading zero. The first set
     * bit must appear because the first byte was nonzero. */
    while (!(first & bit)) {
        bit >>= 1;
        ++*width;
    }
    /* IDs fit four bytes. All sizes occupy at most 56 useful bits. */
    if ((id && *width > 4) || *width > end - start) return -1;
    int64_t value = id ? first : first ^ bit;
    /* Append one lower byte per step until the declared width is reached. */
    for (int i = 1; i < *width; ++i) {
        int byte = fgetc(file);
        /* Card removal must never become a valid size. */
        if (byte == EOF) return -1;
        value = value * 256 + byte;
    }
    return value;
}

/**
 * @brief Open the next field while saving where its sibling starts.
 *
 * For a 100-byte picture starting at byte 20, the parent resumes at
 * 120. Reading just the track number is enough to skip the rest.
 * A declared size can never extend a child past its parent's end.
 *
 * @param file Borrowed file, left at the first payload byte.
 * @param list Unread siblings, advanced past this field.
 * @param item Receives the byte range of this field's contents.
 * @return Positive ID, zero at the boundary or -1 on malformed input.
 */
static int element(FILE *file, MkvRange *list, MkvRange *item) {
    /* Exact exhaustion is the only normal end of a list. */
    if (list->next == list->end) return 0;
    /* Sequential audio usually lands here already. Seek past skipped data only. */
    if (ftell(file) != list->next && fseek(file, list->next, SEEK_SET)) return -1;
    int width;
    int64_t id = vint(file, list->end, 1, &width);
    /* An invalid ID gives no way to interpret the following length. */
    if (id < 0) return -1;
    int64_t size = vint(file, list->end, 0, &width);
    long start = ftell(file);
    /* Check both results before using the width or subtracting offsets. */
    if (size < 0 || start < 0 || start > list->end) return -1;
    /* Only a Segment or Cluster may extend to an unspecified end.
     * Seven value bits per encoded byte, all ones, mark that case. */
    if (size == ((INT64_C(1) << (7 * width)) - 1)) {
        /* A leaf without a known end cannot safely be skipped. */
        if (id != 0x18538067 && id != 0x1f43b675) return -1;
        size = list->end - start;
    }
    /* Test the distance before adding, so a huge size cannot wrap. */
    if (size > list->end - start) return -1;
    list->next = start + (long)size;
    *item = (MkvRange){start, list->next};
    return (int)id;
}

/**
 * @brief Read a fixed-width field such as an audio track number.
 *
 * Unlike a size marker, every bit belongs to the number. For bytes
 * 1 and 2, the result is 1 times 256 plus 2, or 258.
 *
 * @param file Borrowed file at the field contents.
 * @param data Field extent in bytes.
 * @return Unsigned value or zero when absent or unreadable.
 */
static uint64_t number(FILE *file, MkvRange data) {
    uint64_t value = 0;
    /* Longer values would push useful bits out of the integer. */
    if (data.end - data.next > 8) return 0;
    /* Consume one byte at a time until the local range is empty. */
    for (long pos = data.next; pos < data.end; ++pos) {
        int byte = fgetc(file);
        /* A partial number cannot identify the music. */
        if (byte == EOF) return 0;
        value = value * 256 + byte;
    }
    return value;
}

/**
 * @brief Copy a short text field into a fixed-size label.
 *
 * Seek back to the saved field so tags work whichever comes first,
 * the name or the text. The caller skips leftover bytes by the next ID.
 *
 * @param file Borrowed stream for this one field.
 * @param field Saved text range, empty when absent.
 * @param out Destination with space for the final zero.
 * @param capacity Total writable bytes, at least one.
 */
static void label(FILE *file, MkvRange field, char *out, size_t capacity) {
    size_t bytes = field.end - field.next;
    /* A missing tag leaves the caller's default unchanged. */
    if (!bytes || fseek(file, field.next, SEEK_SET)) return;
    /* Reserve the last byte so even a long title ends safely. */
    if (bytes >= capacity) bytes = capacity - 1;
    out[fread(out, 1, bytes, file)] = 0;
}

/**
 * @brief Read artist, album and song names attached to the chosen track.
 *
 * A movie can have its own title. Skip tags explicitly addressed to a
 * different track. A missing target means the text describes the file.
 *
 * @param file Private file worker stream.
 * @param list Children of the Tags field.
 * @param uid Unique identifier of the selected audio track.
 * @param tags Caller-owned fallback labels to update.
 */
static void credits(FILE *file, MkvRange list, uint64_t uid, AudioTags *tags) {
    MkvRange tag, item, value;
    int id;
    /* Each step consumes one Tag or padding. A malformed tail ends
     * the search without losing earlier text. */
    while ((id = element(file, &list, &tag)) > 0) {
        /* Only a Tag groups a target and one or more name/text pairs. */
        if (id != 0x7373) continue;
        MkvRange fields = tag;
        uint64_t target = 0; /* Zero applies to the whole recording. */
        /* Look for Targets before trusting any text, even if it comes last. */
        while ((id = element(file, &fields, &item)) > 0) {
            /* Other children are handled in the second pass. */
            if (id != 0x63c0) continue;
            /* TrackUID is a permanent identifier, distinct from the
             * short track number used for each sound packet. */
            while ((id = element(file, &item, &value)) > 0) {
                /* Leave album and chapter identifiers out of this comparison. */
                if (id == 0x63c5) target = number(file, value);
            }
        }
        /* A video title should not replace our song name. */
        if (target && target != uid) continue;
        /* Revisit this Tag and read each SimpleTag once. */
        while ((id = element(file, &tag, &item)) > 0) {
            /* Ignore the Targets we just checked. */
            if (id != 0x67c8) continue;
            char name[16] = {0}; /* Long unrelated names cannot match our three keys. */
            MkvRange text = {0};
            /* Save the key and value in either order. Skip embedded pictures. */
            while ((id = element(file, &item, &value)) > 0) {
                /* TagName holds the key. TagString holds the human-readable label. */
                if (id == 0x45a3) label(file, value, name, sizeof(name));
                /* Save the text range until its key is known. */
                else if (id == 0x4487) text = value;
            }
            /* Writers use either case. Unknown names leave all labels alone. */
            if (!strcasecmp(name, "ARTIST")) label(file, text, tags->artist, sizeof(tags->artist));
            /* Album names go on the third line. */
            else if (!strcasecmp(name, "ALBUM")) label(file, text, tags->album, sizeof(tags->album));
            /* A title can replace the default track name. */
            else if (!strcasecmp(name, "TITLE")) label(file, text, tags->title, sizeof(tags->title));
            /* The same value can supply another credit when a listener
             * asks for details. Unknown names are harmless and skipped. */
            else if (tags->credits) {
                char *out = NULL;
                /* Match the name inside this tag to a single text row. */
                if (!strcasecmp(name, "ALBUMARTIST") || !strcasecmp(name, "ALBUM_ARTIST"))
                    out = tags->credits->album_artist;
                /* A composer may be different from the track artist. */
                else if (!strcasecmp(name, "COMPOSER")) out = tags->credits->composer;
                /* Genre is descriptive text, so preserve its spelling. */
                else if (!strcasecmp(name, "GENRE")) out = tags->credits->genre;
                /* Accept either spelling used for the release date. */
                else if (!strcasecmp(name, "DATE_RELEASED") || !strcasecmp(name, "DATE")) out = tags->credits->date;
                /* Some writers use the generic part number for a song. */
                else if (!strcasecmp(name, "PART_NUMBER") || !strcasecmp(name, "TRACK")) out = tags->credits->track;
                /* A disc can have the same track number as another disc. */
                else if (!strcasecmp(name, "DISC")) out = tags->credits->disc;
                /* Do not treat a free-form comment as a title. */
                else if (!strcasecmp(name, "COMMENT")) out = tags->credits->comment;
                /* All rows have the same capacity as the ordinary title. */
                if (out) label(file, text, out, sizeof(tags->title));
            }
        }
    }
}

/**
 * @brief Split the Vorbis setup data into three packets before decoding.
 *
 * A count of two means two lengths are stored. The third packet takes
 * everything left. For example, lengths 30 and 40 in 4,000 bytes after
 * the table leave 3,930 bytes for the last packet.
 *
 * @param file Borrowed recording.
 * @param data CodecPrivate field holding the Vorbis headers.
 * @param stream Optional playback cursor to prime with all three lengths.
 * @return Supported stereo rate, or zero for bad sizes or identification.
 */
static unsigned int setup_packets(FILE *file, MkvRange data, MatroskaStream *stream) {
    /* The first length must be exactly 30 for the Vorbis identification. */
    if (data.end - data.next < 3 || fseek(file, data.next, SEEK_SET) ||
        fgetc(file) != 2 || fgetc(file) != 30) return 0;
    unsigned int comments = 0;
    int piece;
    long left = data.end - data.next - 2; /* Exclude the count and first size. */
    /* Each 255 adds another piece. A shorter byte terminates the length.
     * Reject a missing terminator or a packet too large for the scratch area. */
    do {
        /* Do not borrow a length byte from the following field. */
        if (left-- == 0) return 0;
        piece = fgetc(file);
        /* No valid comment can cross the end of this field. */
        if (piece < 0 || comments + piece > MKV_PACKET_LIMIT) return 0;
        comments += piece;
    /* A short piece ends the second length. */
    } while (piece == 255);
    long start = ftell(file);
    long used = 30 + comments; /* Combined lengths before the final setup packet. */
    /* Check remaining space before calculating or publishing the third size. */
    if (start < 0 || comments < 7 || data.end - start <= used ||
        data.end - start - used > MKV_PACKET_LIMIT) return 0;
    unsigned char header[30];
    /* Bytes 7–10 are version zero, byte 11 counts channels, and byte
     * 29 ends a valid identification packet with its framing bit set. */
    if (fread(header, 1, 30, file) != 30 || header[0] != 1 ||
        memcmp(header + 1, "vorbis", 6) || header[7] || header[8] ||
        header[9] || header[10] || header[11] != 2 || !(header[29] & 1)) return 0;
    unsigned int rate = header[12] | (header[13] << 8);
    /* Both supported rates fit two bytes. Reject higher nonzero bytes. */
    if (header[14] || header[15] || (rate != 44100 && rate != 48000)) return 0;
    /* A folder scan never keeps a packet cursor. */
    if (stream) {
        stream->block = (MkvRange){start, data.end};
        stream->count = 3;
        stream->lengths[0] = 30;
        stream->lengths[1] = comments;
        stream->lengths[2] = data.end - start - used;
    }
    return rate;
}

/**
 * @brief Check an Opus track and remember how its first samples should sound.
 *
 * OpusHead includes the original source rate. A 44.1 kHz recording
 * still plays at 48 kHz after decoding. A 6.5 ms lead-in becomes
 * 312 pairs of startup sound to discard once. Matroska can express
 * that same delay in nanoseconds. Never subtract both values.
 *
 * @param file Borrowed recording containing the private track header.
 * @param data Exact header range, excluding the Matroska field length.
 * @param delay CodecDelay in nanoseconds, zero to use OpusHead.
 * @param stream Optional playback state, omitted during browsing.
 * @return Opus clock, source rate and mono flag, or zeroes for an unusable track.
 */
static AudioHeader opus_setup(FILE *file, MkvRange data, uint64_t delay, MatroskaStream *stream) {
    unsigned char head[19]; /* Mapping family zero needs no channel table. */
    /* Check the full signature, version and mono/stereo layout before
     * using offsets in a header supplied by a music file. */
    if (data.end - data.next != sizeof(head) || fseek(file, data.next, SEEK_SET) ||
        fread(head, 1, sizeof(head), file) != sizeof(head) || memcmp(head, "OpusHead", 8) ||
        head[8] != 1 || (head[9] != 1 && head[9] != 2) || head[18]) return (AudioHeader){0};
    /* Bound the conversion by the largest lead-in OpusHead can describe.
     * 65,535 pairs at 48 kHz last 1,365,312,500 ns. Adding half the
     * divisor rounds the conversion back to the nearest pair. */
    if (delay > 1365312500) return (AudioHeader){0};
    /* Browse needs the rate and channel count. The decoder also needs the
     * signed gain and delay before it submits the first output buffer. */
    if (stream) {
        stream->skip = delay ? (delay * 48 + 500000) / 1000000 : head[10] | (head[11] << 8);
        stream->gain = (int16_t)(head[16] | (head[17] << 8));
    }
    /* OpusHead keeps the low byte first even inside Matroska. Read all
     * four bytes so a large rate cannot look like 44,100 after truncation.
     * The unsigned cast keeps the highest bit safe during the shift. */
    unsigned int input = head[12] | head[13] << 8 | head[14] << 16 | (uint32_t)head[15] << 24;
    /* As in Ogg, byte 9 counts the recorded channels. The same
     * mono Opus song keeps its label when moved into WebM. */
    return (AudioHeader){48000, 0, AUDIO_OPUS, input, head[9] == 1};
}

/**
 * @brief Choose one supported audio track and skip the video.
 *
 * Track type 2 identifies audio. The codec name must also match and
 * the private data must match that name. Encoded or encrypted
 * blocks need another reader, so skip them here.
 *
 * @param file Borrowed recording.
 * @param list Track entries before the first cluster of music.
 * @param uid Receives the identifier for credits on success.
 * @param tags Optional title destination.
 * @param stream Optional cursor for the playback thread.
 * @return Rate and selected codec, or zeroes without suitable audio.
 */
static AudioHeader music_track(FILE *file, MkvRange list, uint64_t *uid,
                                AudioTags *tags, MatroskaStream *stream) {
    MkvRange entry, field;
    int id;
    /* Each TrackEntry can describe a different language, sound or picture. */
    while ((id = element(file, &list, &entry)) > 0) {
        /* Ignore padding outside an actual track. */
        if (id != 0xae) continue;
        uint64_t track = 0, type = 0, delay = 0; /* No implicit Matroska delay. */
        MkvRange data = {0}, name = {0};
        char codec[16] = {0};
        *uid = 0;
        /* Read one field per step. Defer setup until all the fields agree. */
        while ((id = element(file, &entry, &field)) > 0) {
            /* Keep the block number, tag identifier, media type, codec,
             * setup bytes and display name. Skip unsupported transformations. */
            switch (id) {
                case 0xd7: track = number(file, field); break;
                case 0x73c5: *uid = number(file, field); break;
                case 0x83: type = number(file, field); break;
                case 0x86: label(file, field, codec, sizeof(codec)); break;
                case 0x56aa: delay = number(file, field); break; /* Opus CodecDelay. */
                case 0x63a2: data = field; break;
                case 0x536e: name = field; break;
                case 0x6d80: id = -1; break;
            }
            /* ContentEncodings means these bytes may not be plain audio. */
            if (id < 0) break;
        }
        /* A failed entry or different codec can precede a valid track. */
        if (id < 0 || type != 2 || !track || track > UINT32_MAX) continue;
        AudioHeader music = {0}; /* Unrecognized names leave both fields empty. */
        /* Vorbis starts with three setup packets. Opus stores its
         * startup settings separately, before the first music packet. */
        if (!strcmp(codec, "A_VORBIS")) {
            music.codec = AUDIO_VORBIS;
            music.rate = setup_packets(file, data, stream);
        } else if (!strcmp(codec, "A_OPUS")) {
            /* Keep both rates even when Browse requested no playback cursor. */
            music = opus_setup(file, data, delay, stream);
        }
        /* Only validated headers can publish a track or label. */
        if (!music.rate) continue;
        /* The decoder needs the number, the file worker may need the name. */
        if (stream) stream->track = track;
        /* Only the selected track supplies a visible title. */
        if (tags) label(file, name, tags->title, sizeof(tags->title));
        return music;
    }
    /* A video or unsupported soundtrack gets no codec badge. */
    return (AudioHeader){0};
}

/**
 * @brief Collect the rate, clock and optional credits before the first audio block.
 *
 * Matroska stores a movie length as a floating-point count of ticks.
 * With the default millisecond tick, 3,000 ticks at 48 kHz means
 * 144,000 pairs. This estimate drives only the display. The last
 * audio packet decides when sound ends, even if video runs longer.
 *
 * @param file Private recording at byte zero.
 * @param tags Optional labels cleared before use.
 *        Initialize tags->credits to NULL or lend a cleared SongCredits for this call.
 * @param stream Optional playback cursor, safe to use only on success.
 * @return Stereo rate and estimated sample count or zeroes on failure.
 */
AudioHeader matroska_header(FILE *file, AudioTags *tags, MatroskaStream *stream) {
    AudioHeader empty = {0};
    /* Find the outer bound once. A failed seek makes all child sizes unsafe. */
    if (fseek(file, 0, SEEK_END)) return empty;
    MkvRange root = {0, ftell(file)}, segment, item, field, text = {0};
    /* EBML describes the file before its Segment. Require a complete header. */
    if (root.end <= 0 || element(file, &root, &item) != 0x1a45dfa3) return empty;
    char type[16] = {0};
    int id;
    /* DocType distinguishes Matroska and WebM from unrelated EBML files. */
    while ((id = element(file, &item, &field)) > 0) {
        /* Skip version fields and keep only the document name. */
        if (id == 0x4282) label(file, field, type, sizeof(type));
    }
    /* A malformed or different document cannot supply music. */
    if (id < 0 || (strcmp(type, "matroska") && strcmp(type, "webm"))) return empty;
    /* Skip padding until the first Segment or a failed read. */
    do {
        id = element(file, &root, &segment);
    /* Void (0xec) is padding, so try the next ID. */
    } while (id == 0xec);
    /* Without a Segment there are no playable tracks. */
    if (id != 0x18538067) return empty;
    AudioHeader music = {0}; /* A track must supply both codec and rate. */
    uint64_t uid = 0, scale = 1000000; /* Nanoseconds per tick. */
    double ticks = 0;
    /* The two callers may independently omit either result. */
    if (tags) *tags = (AudioTags){.credits = tags->credits};
    /* A new decoder starts with no buffered packets. */
    if (stream) *stream = (MatroskaStream){0};
    /* Inspect only the fields preceding the first Cluster. Large pictures
     * and seek tables cost a jump over their declared byte range. */
    while ((id = element(file, &segment, &item)) > 0) {
        /* Segment Info has a title, tick length and optional duration. */
        if (id == 0x1549a966) {
            /* Each pass advances to the next independent property. */
            while ((id = element(file, &item, &field)) > 0) {
                /* Numeric fields are big-endian. Copy their bit pattern
                 * into the matching float type without converting to integer. */
                if (id == 0x2ad7b1) scale = number(file, field);
                /* A segment title can serve as a fallback. */
                else if (id == 0x7ba9 && tags) label(file, field, tags->title, sizeof(tags->title));
                /* Duration needs the scale even if it comes first. */
                else if (id == 0x4489) {
                    uint64_t bits = number(file, field);
                    /* Only the standard four- and eight-byte floats carry a clock. */
                    if (field.end - field.next == 8) memcpy(&ticks, &bits, 8);
                    /* Four bytes describe a single-precision duration. */
                    else if (field.end - field.next == 4) {
                        uint32_t word = bits;
                        float value;
                        memcpy(&value, &word, 4);
                        ticks = value;
                    }
                }
            }
        } else if (id == 0x1654ae6b) {
            /* Select by track type and validated setup, never by filename. */
            music = music_track(file, item, &uid, tags, stream);
            /* An unsupported track list must not reach the speaker. */
            if (!music.rate) return empty;
        } else if (id == 0x1254c367) {
            /* Save Tags for later because Tracks can follow them. */
            text = item;
        } else if (id == 0x1f43b675) {
            /* The first Cluster starts the payload. Save its children
             * and the position of all later clusters separately. */
            if (!music.rate) return empty;
            /* Browse needs no position after it learns the speed. */
            if (stream) {
                stream->segment = segment;
                stream->cluster = item;
            }
            /* Only the selected song needs text. An invalid or implausible
             * duration leaves its clock unknown without silencing playback. */
            if (tags) credits(file, text, uid, tags);
            double pairs = ticks * scale * music.rate / 1e9;
            music.frames = pairs > 0 && pairs < 1e15 ? (uint64_t)pairs : 0;
            return music;
        }
    }
    /* A header alone never earns a playable row. */
    return empty;
}

/**
 * @brief Separate packets when a writer groups them into one audio block.
 *
 * Matroska calls this grouping lacing. For a 300-byte payload with two
 * packets, an explicit first length of 120 leaves 180 for the last.
 * In fixed-size mode both would instead hold 150. No payload is read
 * until every length fits the block and the decoder's buffer.
 *
 * @param file Open file at the first byte following the flags.
 * @param block Current audio block, including its small header.
 * @param mode Two lacing bits shifted down to a value from zero to three.
 * @param stream Receives the lengths and first payload position.
 * @return One for a complete set of lengths or zero on malformed input.
 */
static int split_block(FILE *file, MkvRange block, int mode, MatroskaStream *stream) {
    /* The common ungrouped case has one packet and no count byte. */
    int count = mode ? fgetc(file) + 1 : 1;
    long start = ftell(file);
    /* A lace needs at least two packets. Require some payload too. */
    if ((mode && count < 2) || start < 0 || start >= block.end) return 0;
    long remaining = block.end - start;
    long table_limit = remaining; /* Xiph lengths must stay inside this block. */
    /* Equal-sized packets must divide the payload exactly. */
    if (mode == 2 && remaining % count) return 0;
    /* Store each explicit length. The last always consumes the remainder. */
    for (int i = 0; i < count - 1; ++i) {
        int64_t length = (block.end - start) / count; /* Fixed-size case. */
        /* Xiph counts bytes in pieces no larger than 255. */
        if (mode == 1) {
            length = 0;
            int part;
            /* Each full piece promises another byte. Keep even malformed
             * lengths bounded by the scratch capacity. */
            do {
                /* The next block cannot finish this length table. */
                if (table_limit-- == 0) return 0;
                part = fgetc(file);
                /* Stop on missing input or an impossible packet. */
                if (part < 0 || length + part > MKV_PACKET_LIMIT) return 0;
                length += part;
            /* Only 255 asks for one more length byte. */
            } while (part == 255);
        } else if (mode == 3) {
            /* EBML gives the first size directly, then signed changes.
             * One byte uses bias 63, so value 65 adds two bytes. */
            int width;
            length = vint(file, block.end, 0, &width);
            /* A missing size invalidates the entire group. */
            if (length < 0) return 0;
            /* Only the second and later explicit sizes use a difference. */
            if (i) length += stream->lengths[i - 1] - ((INT64_C(1) << (7 * width - 1)) - 1);
        }
        /* Reject empty or oversized packets before narrowing to 32 bits. */
        if (length <= 0 || length > MKV_PACKET_LIMIT || length >= remaining) return 0;
        stream->lengths[i] = length;
        remaining -= length;
    }
    long data = ftell(file);
    /* Subtract the length table itself as well as the earlier packets. */
    if (data < start || data - start >= remaining) return 0;
    remaining -= data - start;
    /* The implicit last packet shares the same scratch space. */
    if (remaining > MKV_PACKET_LIMIT) return 0;
    stream->lengths[count - 1] = remaining;
    stream->index = 0;
    stream->count = count;
    stream->block = (MkvRange){data, block.end};
    return 1;
}

/**
 * @brief Supply one compressed packet, skipping video without copying it.
 *
 * Vorbis serves three setup packets first. Opus skips that step. Then
 * visit blocks in order. A video block needs only its track number.
 * The next element starts after its entire payload. A grouped audio
 * block can feed several consecutive calls without another search.
 *
 * @param file Reader's own open recording.
 * @param stream Cursor retained from the header or the preceding read.
 * @param data Borrowed scratch area of MKV_PACKET_LIMIT bytes.
 * @return Packet bytes, zero at the segment end or -1 for damaged data.
 */
int matroska_packet(FILE *file, MatroskaStream *stream, unsigned char *data) {
    /* Each pass takes one block or moves to the next cluster. Stop as
     * soon as the cursor holds one or more packets for our track. */
    while (stream->index == stream->count) {
        MkvRange block;
        int id = element(file, &stream->cluster, &block);
        /* Never turn a broken block into an automatic song change. */
        if (id < 0) return -1;
        /* An exhausted cluster hands control back to the outer list. */
        if (!id) {
            /* Skip indexes and tags. End of Segment ends the song. */
            do {
                id = element(file, &stream->segment, &stream->cluster);
                /* Propagate zero for clean end and -1 for truncated data. */
                if (id <= 0) return id;
            /* Repeat until the next group of blocks begins. */
            } while (id != 0x1f43b675);
            continue; /* Read the first block from this new cluster. */
        }
        /* A group may describe silent padding after its last packet.
         * A plain SimpleBlock has no such field. Reset it per block. */
        stream->trim = 0;
        if (id == 0xa0) {
            /* Visit every child because DiscardPadding may follow Block.
             * Keep the payload range so we can return to its track number. */
            MkvRange group = block, child;
            block = (MkvRange){0};
            /* Each pass consumes a field until the group ends or a read fails. */
            while ((id = element(file, &group, &child)) > 0) {
                /* A Block contains the audio or video bytes. */
                if (id == 0xa1) block = child;
                /* A positive padding duration trims the end. One Opus
                 * packet holds at most 120 ms. Ignore unrelated durations. */
                else if (id == 0x75a2) {
                    uint64_t ns = number(file, child);
                    /* Round nanoseconds to the nearest 48 kHz pair. */
                    if (ns <= 120000000) stream->trim = (ns * 48 + 500000) / 1000000;
                }
            }
            /* Missing payload or failed seek is damage, never Next. */
            if (id < 0 || !block.next || fseek(file, block.next, SEEK_SET)) return -1;
        } else if (id != 0xa3) {
            /* Timestamps, padding and indexes carry no samples. */
            continue;
        }
        int width;
        int64_t track = vint(file, block.end, 0, &width);
        /* Zero is reserved. A missing number cannot select a track. */
        if (track <= 0) return -1;
        /* Jump to the next block before touching any picture bytes. */
        if (track != stream->track) continue;
        unsigned char head[3]; /* Two timestamp bytes followed by flags. */
        /* Continuous music follows packet order. Bits 1 and 2 select
         * the size table layout. Reject a missing or short payload. */
        if (block.end - block.next < width + 4 || fread(head, 1, 3, file) != 3 ||
            !split_block(file, block, (head[2] >> 1) & 3, stream)) return -1;
    }
    unsigned int bytes = stream->lengths[stream->index];
    long next = stream->block.next;
    /* Setup may be far from the first cluster. Later audio packets
     * normally follow each other without a seek. */
    if (ftell(file) != next && fseek(file, next, SEEK_SET)) return -1;
    /* Only hand over complete packets. An interrupted read ends playback. */
    if (fread(data, 1, bytes, file) != bytes) return -1;
    ++stream->index;
    stream->block.next += bytes;
    return bytes;
}
