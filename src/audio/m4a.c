/**
 * @file m4a.c
 * @brief Open a music-only M4A without loading the whole song into RAM.
 *
 * For Kaizin, the folder list needs the rate, Now Playing needs the
 * credits and the decoder needs the compressed packets. The file stores
 * them in sections called boxes. Each box begins with its size and name.
 * Look inside only the named parents, skipping pictures and audio by size.
 * The two workers keep independent files. Nothing here outlives a call.
 *
 *    moov / trak / mdia / minf / stbl    description and length table
 *    moov / udta / meta / ilst           title, artist and album
 *    mdat                                adjacent compressed packets
 *
 * The first reader accepts successive audio chunks with 32-bit offsets.
 * Interleaved files need a chunk map before we can play them safely.
 */
#include "m4a.h"
#include <stdint.h>
#include <string.h>

/* Both ends describe the contents, excluding the eight-byte box header.
 * [0,0) signals that a lookup failed and cannot contain another box. */
typedef struct box { unsigned int begin, end; } Box;

/**
 * @brief Assemble an M4A length with its largest byte first.
 *
 * For 00 00 01 20 the answer is 256 + 32 bytes. Widen before shifting
 * so a large leading byte cannot overflow a signed integer.
 *
 * @param p Four readable bytes starting with the most significant.
 * @return The unsigned number stored in those bytes.
 */
static unsigned int big_word(const unsigned char *p) {
    /* The four shifted parts occupy separate groups of eight bits. */
    return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

/**
 * @brief Find a child by walking only its parent's direct children.
 *
 * A 100-byte box at offset 20 ends just before byte 120. Reject a
 * smaller-than-header length before moving, or a zero could loop forever.
 *
 * @param file Borrowed input repositioned for each header.
 * @param parent Allowed range containing the children.
 * @param skip Bytes of fixed fields before the first child.
 * @param name Four bytes identifying the child we want.
 * @return Contents of the first match, or an empty range on failure.
 */
static Box child(FILE *file, Box parent, unsigned int skip, const char *name) {
    unsigned char h[8]; /* Four size bytes followed by the name. */
    /* A missing parent cannot have a valid prefix or child. */
    if (skip > parent.end - parent.begin) return (Box){0};
    unsigned int pos = parent.begin + skip;
    /* Each pass skips one complete sibling. Stop at the parent's edge
     * or after 256 boxes so a damaged file cannot stall a folder scan. */
    for (int i = 0; i < 256 && parent.end - pos >= 8; ++i) {
        /* A truncated header gives us no safe next offset. */
        if (fseek(file, pos, SEEK_SET) || fread(h, 1, 8, file) != 8) break;
        unsigned int size = big_word(h);
        /* Check before adding. A long or extended box is unsupported. */
        if (size < 8 || size > parent.end - pos) break;
        /* Return only the matched contents. The caller owns the cursor. */
        if (!memcmp(h + 4, name, 4)) return (Box){pos + 8, pos + size};
        pos += size;
    }
    /* Missing optional fields leave the filename or folder visible. */
    return (Box){0};
}

/**
 * @brief Read fixed fields without borrowing bytes from the next box.
 *
 * A missing box has zero available bytes. Requiring the whole request to
 * fit makes a failed lookup safe even if the next section looks plausible.
 *
 * @param file Borrowed input file.
 * @param box Range returned by child.
 * @param out Destination for the requested prefix.
 * @param size Number of bytes required.
 * @return One only for a complete read inside this box.
 */
static int prefix(FILE *file, Box box, unsigned char *out, unsigned int size) {
    /* Stop at the first failure so a bad seek never reads another box. */
    return size <= box.end - box.begin && !fseek(file, box.begin, SEEK_SET) &&
           fread(out, 1, size, file) == size;
}

/**
 * @brief Check the actual AAC settings before showing a speed badge.
 *
 * The esds box describes the stream, then the decoder, then the two
 * configuration bytes. Read the nested lengths instead of searching
 * for a matching byte in arbitrary data. A 12 10 configuration means
 * low complexity AAC, rate index 4 (44.1 kHz) and two channels.
 *
 * @param file Borrowed M4A file.
 * @param description Sample descriptions from the stsd box.
 * @return Stereo rate in Hz or zero for an unsupported description.
 */
static unsigned int aac_rate(FILE *file, Box description) {
    unsigned char h[128]; /* Bound the work for unusual private descriptors. */
    /* The first eight bytes contain flags and the number of descriptions. */
    if (!prefix(file, description, h, 8) || big_word(h + 4) != 1) return 0;
    Box audio = child(file, description, 8, "mp4a");
    /* Version zero uses 28 fixed bytes and a 16.16 sample rate. */
    if (!prefix(file, audio, h, 28) || h[8] || h[9]) return 0;
    unsigned int rate = big_word(h + 24) >> 16;
    Box config = child(file, audio, 28, "esds");
    unsigned int end = config.end - config.begin;
    /* Reject missing or oversized descriptions before touching h. */
    if (end < 6 || end > sizeof(h) || !prefix(file, config, h, end)) return 0;
    unsigned int pos = 4; /* Skip version and flags before descriptor 3. */
    /* Each pass descends one level. Tag 5 contains AudioSpecificConfig. */
    for (unsigned int tag = 3; tag <= 5; ++tag) {
        /* Each nested descriptor must be present in the expected order. */
        if (pos >= end || h[pos++] != tag) return 0;
        unsigned int length = 0, parts = 0;
        unsigned char part;
        /* Seven length bits per byte. Bit 7 says another byte follows. */
        do {
            /* Four bytes is the longest legal length encoding. */
            if (pos >= end || ++parts > 4) return 0;
            part = h[pos++];
            length = length * 128 + (part & 127);
            /* Repeat only while the high bit promises more length bits. */
        } while (part & 128);
        /* Descend only when the whole child fits its enclosing record. */
        if (length > end - pos) return 0;
        end = pos + length;
        /* Three bytes hold the stream ID and flags, thirteen describe
         * the codec and bit rate. The final record needs two bytes. */
        unsigned int fixed = tag == 3 ? 3 : tag == 4 ? 13 : 2;
        /* Optional stream prefixes would change the next offset. */
        if (length < fixed || (tag == 3 && (h[pos + 2] & 0xe0))) return 0;
        /* Object type 0x40 names MPEG-4 Audio. Reject other codec families. */
        if (tag == 4 && h[pos] != 0x40) return 0;
        pos += fixed;
    }
    /* LC stereo with 1,024 pairs per frame. Reject explicit HE-AAC,
     * mono and descriptions that disagree with the declared rate. */
    unsigned int bits = h[pos - 2] * 256u + h[pos - 1];
    /* Index 3 encodes 48 kHz. Index 4 encodes 44.1 kHz. */
    return (rate == 44100 && bits == 0x1210) || (rate == 48000 && bits == 0x1190) ? rate : 0;
}

/**
 * @brief Copy a short text credit without reading embedded artwork.
 *
 * Under a title or artist box, data begins with a type and locale. Keep
 * printable bytes that the current Classic font can draw. Missing data
 * leaves the caller's initially empty slot unchanged.
 *
 * @param file Borrowed input.
 * @param list Parent containing the named credits.
 * @param name Four-byte key for this particular field.
 * @param out A 96-byte label owned by the file worker.
 */
static void credit(FILE *file, Box list, const char *name, char *out) {
    Box text = child(file, child(file, list, 0, name), 0, "data");
    unsigned char h[8]; /* UTF-8 is type 1, followed by a locale word. */
    /* Unknown types and empty labels leave the normal fallback in use. */
    if (!prefix(file, text, h, 8) || big_word(h) != 1) return;
    unsigned int n = text.end - text.begin - 8;
    /* Save one byte for the terminating zero, even for a very long title. */
    if (n > 95) n = 95;
    /* A failing read must not publish a partial label. */
    if (fread(out, 1, n, file) != n) {
        out[0] = 0;
        return;
    }
    /* Advance by one byte until every stored character is safe to display. */
    for (unsigned int i = 0; i < n; ++i) {
        /* Classic lacks non-ASCII glyphs. Keep their positions visible. */
        if (out[i] < 32 || (unsigned char)out[i] > 126) out[i] = '?';
    }
    out[n] = 0;
}

/**
 * @brief Connect one song's labels and packet table to its audio bytes.
 *
 * Walk the named boxes to stbl, the sample table. A long song
 * may have several adjacent chunks. Keep the next boundary so a packet
 * cannot straddle it. Skip all text
 * when the caller needs just the speed or the audio positions.
 *
 * @param file Borrowed song. Absolute seeks work with moov at either end.
 * @param tags Optional selected-song credits, cleared before filling.
 * @param stream Optional worker layout, usable only on success.
 * @return Rate and approximate sample pairs, or zeroes on any bad layout.
 */
AudioHeader m4a_header(FILE *file, AudioTags *tags, M4aStream *stream) {
    AudioHeader bad = {0};
    unsigned char h[20]; /* Reuse this space for fixed table headers. */
    /* Stay within the signed byte positions used by the PSP file library. */
    if (fseek(file, 0, SEEK_END)) return bad;
    long length = ftell(file);
    /* A failed size query or an address beyond 2 GiB cannot be used. */
    if (length <= 0 || length > INT32_MAX) return bad;
    Box root = {0, length};
    Box movie = child(file, root, 0, "moov");
    Box data = child(file, root, 0, "mdat");
    Box track = child(file, movie, 0, "trak");
    Box media = child(file, track, 0, "mdia");
    Box table = child(file, child(file, media, 0, "minf"), 0, "stbl");
    unsigned int rate = aac_rate(file, child(file, table, 0, "stsd"));
    /* A second track, including video, would need separate indexing. */
    if (!rate || child(file, movie, track.end - movie.begin, "trak").begin) return bad;
    /* A long recording can have a new chunk every MiB. Read only the
     * first two offsets here, leaving the rest on the card until needed. */
    Box offsets = child(file, table, 0, "stco");
    /* A count and at least one position must fit. */
    if (!prefix(file, offsets, h, 12)) return bad;
    unsigned int chunks = big_word(h + 4), start = big_word(h + 8);
    /* All offsets must fit their table. Require audio from the very first
     * byte of mdat so we never start inside a different stream. */
    if (!chunks || chunks > (offsets.end - offsets.begin - 8) / 4 ||
        start != data.begin || start >= data.end) return bad;
    unsigned int next = data.end;
    /* A single chunk occupies the entire media box. Otherwise its end
     * is the byte just before the second chunk begins. */
    if (chunks > 1) {
        /* A missing or reversed boundary cannot guide playback. */
        if (!prefix(file, offsets, h, 16)) return bad;
        next = big_word(h + 12);
        /* Every chunk must hold at least one compressed byte. */
        if (next <= start || next >= data.end) return bad;
    }
    Box sizes = child(file, table, 0, "stsz");
    /* A zero default size indicates an individual length for each packet. */
    if (!prefix(file, sizes, h, 12) || big_word(h + 4)) return bad;
    unsigned int count = big_word(h + 8);
    /* Refuse an empty, truncated or impossible table before publishing it. */
    if (!count || count > (sizes.end - sizes.begin - 12) / 4 || count > data.end - start) return bad;
    /* Version zero mdhd gives time units per second and total units.
     * Use the actual duration since the final packet can include padding. */
    if (!prefix(file, child(file, media, 0, "mdhd"), h, 20) || h[0] ||
        big_word(h + 12) != rate || !big_word(h + 16)) return bad;
    AudioHeader result = {rate, big_word(h + 16)};
    /* Only playback needs the two starting positions. */
    if (stream) *stream = (M4aStream){sizes.begin + 12, start, count, data.end - start,
                                      chunks, offsets.begin + 16, next - start};
    /* The selected song shares the same three labels as a WMA. */
    if (tags) {
        *tags = (AudioTags){0};
        Box meta = child(file, child(file, movie, 0, "udta"), 0, "meta");
        Box list = child(file, meta, 4, "ilst");
        credit(file, list, "\251nam", tags->title);
        credit(file, list, "\251ART", tags->artist);
        credit(file, list, "\251alb", tags->album);
    }
    /* No cursor or pointer into our stack is retained. */
    return result;
}

/**
 * @brief Take one size from the table and charge it against the song.
 *
 * If only 200 bytes remain, a length of 201 must fail even when more
 * bytes follow in a metadata box. Positioning and playback share this
 * check so a bookmark cannot jump over a broken packet unnoticed.
 *
 * @param index Borrowed cursor at the next length.
 * @param stream Packet and byte counts advanced only for valid lengths.
 * @return Positive length in bytes, zero at end, or -1 for invalid input.
 */
static int packet_size(FILE *index, M4aStream *stream) {
    unsigned char raw[4]; /* One size, in big-endian order. */
    /* Only exhausting the advertised packet count is a normal end. */
    if (!stream->packets) return 0;
    /* Reaching the exact boundary advances to the next chunk. In a
     * two-chunk song the second one lasts until the media box ends. */
    if (!stream->until) {
        /* More packets after the last declared chunk means damage. */
        if (stream->chunks <= 1) return -1;
        --stream->chunks;
        stream->until = stream->bytes;
        /* Borrow the table cursor for one offset and return it to the
         * next packet size. The audio file keeps streaming sequentially. */
        if (stream->chunks > 1) {
            long saved = ftell(index);
            /* Any failed jump invalidates both cursors for this song. */
            if (saved < 0 || fseek(index, stream->offsets, SEEK_SET) ||
                fread(raw, 1, 4, index) != 4 || fseek(index, saved, SEEK_SET)) return -1;
            stream->offsets += 4;
            unsigned int next = big_word(raw);
            /* Later chunks must still begin within the same media box. */
            if (next <= stream->start || next - stream->start >= stream->bytes) return -1;
            stream->until = next - stream->start;
        }
    }
    /* A missing entry cannot safely be treated as a final packet. */
    if (fread(raw, 1, 4, index) != 4) return -1;
    unsigned int size = big_word(raw);
    /* Neither the file boundary nor the native input buffer may be crossed. */
    if (!size || size > stream->until || size > AAC_PACKET_BYTES) return -1;
    stream->start += size;
    stream->until -= size;
    stream->bytes -= size;
    --stream->packets;
    /* End only when all the media bytes and sizes agree. */
    if (!stream->packets && stream->bytes) return -1;
    /* The caller can now read or skip exactly this many bytes. */
    return size;
}

/**
 * @brief Resume using just the small length entries before the bookmark.
 *
 * Skipping lengths 311 and 420 advances the music cursor by 731 bytes
 * in one seek. No decompression or copy of those packets is needed.
 *
 * @param index Borrowed file for four-byte sizes.
 * @param data Independent file for the compressed audio.
 * @param stream Worker-owned positions from m4a_header.
 * @param skip Number of packets to pass before playback.
 * @return One with both cursors ready, zero if the caller must close them.
 */
int m4a_position(FILE *index, FILE *data, M4aStream *stream, unsigned int skip) {
    /* At least one packet must remain after a successful seek. */
    if (skip >= stream->packets || fseek(index, stream->sizes, SEEK_SET)) return 0;
    unsigned int pos = stream->start;
    /* Consume one size per pass. Stop exactly before the requested packet. */
    for (unsigned int i = 0; i < skip; ++i) {
        int size = packet_size(index, stream);
        /* The cursor cannot be recovered from an invalid entry. */
        if (size <= 0) return 0;
        pos += size;
    }
    /* A seek returning zero placed us at the next compressed byte. */
    return fseek(data, pos, SEEK_SET) == 0;
}

/**
 * @brief Hand the decoder one complete AAC packet with a clean tail.
 *
 * The PSP may read all 1,536 bytes. After a 410-byte packet, clear
 * bytes [410,1536) so a previous packet's tail cannot be interpreted
 * as part of this one. Leave all buffers untouched at a normal end.
 *
 * @param index Borrowed table cursor.
 * @param data Borrowed compressed byte cursor.
 * @param stream Counters for this song.
 * @param packet Module-owned writable input row.
 * @return Number of bytes, zero at end or -1 if the stream is unusable.
 */
int m4a_packet(FILE *index, FILE *data, M4aStream *stream, unsigned char *packet) {
    int size = packet_size(index, stream);
    /* Preserve the distinction between Next and Cannot play. */
    if (size <= 0) return size;
    /* A removed card must never produce half a frame of sound. */
    if (fread(packet, 1, size, data) != (unsigned int)size) return -1;
    memset(packet + size, 0, AAC_PACKET_BYTES - size);
    /* The module keeps this packet until the synchronous decode returns. */
    return size;
}
