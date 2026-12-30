/**
 * @file m4a.c
 * @brief Play one AAC song from M4A or MP4 without loading it all into RAM.
 *
 * When Yuseiboushi contains Apple Lossless, report ALAC to both tabs.
 * Its packets belong to FFmpeg. Only AAC can receive a hardware cursor.
 * For Kaizin, the folder list needs the rate, Now Playing needs the
 * credits and the decoder needs the compressed packets. The file stores
 * them in sections called boxes. Each box begins with its size and name.
 * Look inside only the named parents, skipping pictures and audio by size.
 * The two workers keep independent files. Nothing here outlives a call.
 * A mono song still plays for the same length of time as its stereo
 * copy. Each AAC-LC packet describes 1,024 instants for either layout.
 * High-efficiency AAC uses a half-speed recording plus extra information
 * for the treble. Report the full rate and count 2,048 instants instead.
 * Keep the layout too. A mono HE v1 file needs a different
 * packet header from stereo HE v1 even though their clocks match.
 *
 *    moov / trak / mdia / hdlr           track type (soun for audio)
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
 * @brief Identify AAC-LC, Main, LTP or an explicitly declared high-efficiency song.
 *
 * A 24 kHz AAC core alone cannot tell us whether to play 24,000
 * or 48,000 samples per second. Require the recording to declare its
 * extension. In both forms below, the same 48 kHz HE v2 song contains
 * a mono core and extra stereo instructions. The dedicated decoder
 * restores both channels. The badge describes that final layout.
 * For mono v1 at 44.1 kHz, the bytes 2b 8a 08 00 give type 5, rate
 * index 7 and one channel. Keep the mono flag for the packet writer.
 * A single channel on its own cannot distinguish v1 from v2.
 *
 * @verbatim
 * First form, bit positions counted from the left, end excluded
 * [0,5)  [5,9)    [9,13)   [13,17)   [17,22)   [22,25)
 * type   core Hz  channels full Hz   LC type   flags
 * 29     6        1        3         2         0
 * Second form, byte positions
 * [0,2) LC core | [2,5) treble marker and rate
 * The stereo marker shares byte 4 and finishes in bytes 5 and 6.
 * @endverbatim
 *
 * @param p Borrowed decoder description beginning at its first type bit.
 * @param size Readable bytes in this description, at least two.
 * @param rate Full output rate from the sound entry, in Hz.
 * @param mono Receives the one-channel flag. Use it only on a valid result.
 * @return Verified profile, or AUDIO_UNKNOWN for unsupported settings.
 */
static AudioFormat aac_profile(const unsigned char *p, unsigned int size, unsigned int rate,
                               unsigned int *mono) {
    /* Only these two clocks have a tested speaker path and rate artwork. */
    if (rate != 44100 && rate != 48000) return AUDIO_UNKNOWN;
    unsigned int full = rate == 44100 ? 4 : 3; /* MPEG frequency indices. */
    unsigned int core = full + 3; /* 7 means 22,050 Hz and 6 means 24,000 Hz. */
    unsigned int bits = p[0] * 256u + p[1]; /* First 16 bits, high byte first. */
    unsigned int type = bits >> 11; /* 1 Main, 2 LC, 4 LTP, 5 HE v1, 29 HE v2. */
    unsigned int speed = (bits >> 7) & 15;
    unsigned int channels = (bits >> 3) & 15; /* One or two channels in the core. */
    /* Reject an external channel map and any layout needing a surround mix. */
    if (channels != 1 && channels != 2) return AUDIO_UNKNOWN;
    /* This is the core channel count. The caller clears the mono flag
     * after confirming v2 because the extra instructions restore stereo.
     * A rejected description never reaches either screen. */
    *mono = channels == 1;
    /* Main and LTP use the full clock and 1,024 samples per packet. Accept
     * a two-byte description or an explicit "no SBR" extension.
     * Other flags can change the frame length or add another layer. */
    if (type == 1 || type == 4) {
        /* A mismatched rate would give the speaker the wrong pitch. */
        if (speed != full || (bits & 7)) return AUDIO_UNKNOWN;
        /* FFmpeg writes 56 e5 00 after the basic settings to indicate
         * no extra treble layer. A truncated marker cannot prove that. */
        if (size == 2 || (size == 5 && p[2] == 0x56 && p[3] == 0xe5 && !p[4]))
            /* 22 10 begins with 00100 (type 4). Losing that distinction
             * would make FAAD2 treat the LTP delay as Main reset flags. */
            return type == 4 ? AUDIO_AAC_LTP : AUDIO_AAC_MAIN;
        /* Do not feed any unknown extensions to FAAD2. */
        return AUDIO_UNKNOWN;
    }
    /* An HE type comes first in the explicit, hierarchical description.
     * Four bytes are needed because the last required flag is bit 25. */
    if (type == 5 || type == 29) {
        /* Both one and two channels are valid for type 5. Only type 29
         * needs exactly one core channel for its stereo instructions.
         * Four readable bytes are essential before calling big_word. */
        if (size < 4 || speed != core || (type == 29 && channels != 1)) return AUDIO_UNKNOWN;
        unsigned int config = big_word(p);
        /* The extension names the full rate and a normal LC core. The
         * three flags after type 2 must all be zero for 1,024 core samples. */
        if (((config >> 15) & 15) != full || ((config >> 7) & 255) != (2u << 3)) return AUDIO_UNKNOWN;
        return type == 5 ? AUDIO_HE1 : AUDIO_HE2;
    }
    /* The remaining descriptions start with ordinary LC. A nonzero
     * flag can request shorter frames or additional parsing. */
    if (type != 2 || (bits & 7)) return AUDIO_UNKNOWN;
    /* Some writers put a sync extension after those two bytes. The
     * 11-bit marker 0x2b7, type 5 and the presence bit make 56 e5 8x.
     * AAC-LC encoders can also write the marker with that bit clear. */
    int sbr = size >= 5 && p[2] == 0x56 && p[3] == 0xe5 && (p[4] & 0x80);
    /* Ordinary stereo or mono AAC has no rate doubling. A bare
     * half-rate header gives us too little information to choose HE. */
    if (!sbr) return speed == full ? AUDIO_AAC : AUDIO_UNKNOWN;
    /* Confirm the extension doubles precisely the core speed we expect. */
    if (speed != core || ((p[4] >> 3) & 15) != full) return AUDIO_UNKNOWN;
    /* A second marker, 0x548 followed by a one, signals parametric
     * stereo. It starts in the last three bits of byte 4. */
    if ((p[4] & 7) == 5) {
        /* A cut-off stereo marker must not silently become mono v1.
         * Byte 6 holds the flag, so seven bytes must be available. */
        if (size < 7 || p[5] != 0x48) return AUDIO_UNKNOWN;
        /* Explicit stereo reconstruction requires a single core channel. */
        if (p[6] & 0x80) return channels == 1 ? AUDIO_HE2 : AUDIO_UNKNOWN;
    }
    /* The file declared treble reconstruction without declaring stereo.
     * For example 13 08 56 e5 98 is 48 kHz mono v1. The earlier check
     * still rejects a bare half-rate core with no extension at all. */
    return AUDIO_HE1;
}

/**
 * @brief Check the actual AAC settings before showing a speed badge.
 *
 * The esds box describes the stream, then the decoder, then the
 * configuration bytes. Read the nested lengths instead of searching
 * for a matching byte in arbitrary data. At 44.1 kHz the two bytes
 * 12 08 describe mono and 12 10 describe stereo, written in hexadecimal.
 * The mp4a box alone cannot tell us whether the encoder chose AAC-LC
 * or another profile. The inner description supplies both answers.
 *
 * @param file Borrowed M4A file.
 * @param description Sample descriptions from the stsd box.
 * @param song Borrowed result. A nonzero rate confirms its profile and mono flag.
 * @return Recording rate in Hz or zero for an unsupported description.
 */
static unsigned int aac_rate(FILE *file, Box description, AudioHeader *song) {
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
    /* The loop consumed the first two settings bytes. Step back to
     * include both and stop at the innermost record's exclusive end.
     * No following metadata may supply a missing profile flag. */
    song->codec = aac_profile(h + pos - 2, end - (pos - 2), rate, &song->mono);
    /* A mono core plus parametric stereo is a stereo song. Keep MONO
     * only for actual single-channel playback, including HE v1. */
    if (song->codec == AUDIO_HE2) song->mono = 0;
    /* Both screens and the audio worker need the full playback clock. */
    return song->codec == AUDIO_UNKNOWN ? 0 : rate;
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
 * An MP4 can have two tracks even when its first track is music.
 * We read consecutive packets from one track, so a second track
 * could put unrelated bytes between them. Check the track count
 * and the sound label before walking to stbl, the sample table.
 * A long song may span several chunks. Keep the next boundary so
 * a packet cannot straddle it. Read text only for Now Playing.
 *
 * @param file Borrowed song. Absolute seeks work with moov at either end.
 * @param tags Optional selected-song credits, cleared before filling.
 *        Initialize tags->credits to NULL or lend a cleared SongCredits for this call.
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
    /* Search again starting just past the first track. The search
     * expects an offset from the start of moov. A missing first
     * track stops us before that subtraction could go below zero. */
    if (!track.begin || child(file, movie, track.end - movie.begin, "trak").begin) return bad;
    Box media = child(file, track, 0, "mdia");
    /* The track's handler describes what its packets carry. In hdlr,
     * bytes [0,4) are version and flags, [4,8) are reserved and
     * [8,12) must spell soun. A missing or different label leaves
     * the row without a badge and stops playback before module load. */
    if (!prefix(file, child(file, media, 0, "hdlr"), h, 12) || memcmp(h + 8, "soun", 4)) return bad;
    Box table = child(file, child(file, media, 0, "minf"), 0, "stbl");
    /* Keep the profile and MONO together until every size and rate
     * passes. Failure always returns the separate empty header. */
    AudioHeader result = {0};
    Box description = child(file, table, 0, "stsd");
    unsigned int rate = aac_rate(file, description, &result);
    /* A second kind of M4A contains Apple Lossless. Its sample entry
     * stores channel count at byte 16 and a 16.16 Hz value at byte 24.
     * Only the probe may report ALAC. Never feed it to the AAC worker. */
    if (!rate) {
        unsigned char entry[28];
        /* A missing or short ALAC description leaves both routes unavailable. */
        if (stream || !prefix(file, child(file, description, 8, "alac"), entry, sizeof(entry))) return bad;
        rate = big_word(entry + 24) >> 16;
        unsigned int channels = entry[16] * 256u + entry[17];
        /* The player accepts one or two channels at its two output rates. */
        if ((rate != 44100 && rate != 48000) || !channels || channels > 2) return bad;
        result.codec = AUDIO_ALAC;
        result.mono = channels == 1;
    }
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
    result.rate = rate;
    result.frames = big_word(h + 16);
    /* Only playback needs the two starting positions. */
    if (stream) *stream = (M4aStream){sizes.begin + 12, start, count, data.end - start,
                                      chunks, offsets.begin + 16, next - start};
    /* The selected song shares the same three labels as a WMA. */
    if (tags) {
        *tags = (AudioTags){.credits = tags->credits};
        Box meta = child(file, child(file, movie, 0, "udta"), 0, "meta");
        Box list = child(file, meta, 4, "ilst");
        credit(file, list, "\251nam", tags->title);
        credit(file, list, "\251ART", tags->artist);
        credit(file, list, "\251alb", tags->album);
        /* Only Song information pays for extra searches through the list.
         * \251 is the single copyright byte at the start of iTunes keys. */
        if (tags->credits) {
            SongCredits *more = tags->credits;
            credit(file, list, "aART", more->album_artist);
            credit(file, list, "\251wrt", more->composer);
            credit(file, list, "\251day", more->date);
            credit(file, list, "\251gen", more->genre);
            credit(file, list, "\251cmt", more->comment);
            /* Read track first, then disc. Both store a binary number
             * after eight type/locale bytes and two reserved bytes. */
            for (int disc = 0; disc < 2; ++disc) {
                Box item = child(file, list, 0, disc ? "disk" : "trkn");
                unsigned char pair[14];
                /* Missing boxes or short records leave the row empty. */
                if (!prefix(file, child(file, item, 0, "data"), pair, sizeof(pair))) continue;
                unsigned int number = pair[10] * 256 + pair[11];
                unsigned int total = pair[12] * 256 + pair[13];
                char *out = disc ? more->disc : more->track;
                /* A zero number means the encoder supplied no position. */
                if (!number) continue;
                /* A missing total should read 3 instead of 3/0. */
                if (total) snprintf(out, sizeof(more->track), "%u/%u", number, total);
                /* Keep the known position even when the total is absent. */
                else snprintf(out, sizeof(more->track), "%u", number);
            }
        }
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
