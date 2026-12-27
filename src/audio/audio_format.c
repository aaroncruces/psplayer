/**
 * @file audio_format.c
 * @brief Find a song's speed even when the title says nothing about it.
 *
 * The file worker reads a few bytes per song before displaying a folder.
 * Standalone AAC has a short ADTS header before each packet. The player
 * peels that header off before the same hardware call that handles M4A.
 * The audio worker rechecks headers on its own file. Both workers keep
 * their own positions and close their own files. A bad header leaves the
 * rate blank. Drawing a row never has to open the Memory Stick again.
 */
#include "audio_format.h"
#include "m4a.h"

#include <stdint.h>
#include <string.h>
#include <strings.h>

/**
 * @brief Identify a candidate song without opening it.
 *
 * Look back from the end so the period in an album name cannot hide the
 * real suffix. Compare letters without case because some rippers use .WAV.
 *
 * @param path Borrowed file or path name.
 * @return Reader for a recognized suffix, otherwise AUDIO_UNKNOWN.
 */
AudioFormat audio_format(const char *path) {
    const char *dot = strrchr(path, '.');
    /* Without an extension none of our readers has a claim. */
    if (!dot) return AUDIO_UNKNOWN;
    /* A zero comparison means the entire suffix matched, including its end. */
    if (!strcasecmp(dot, ".mp3")) return AUDIO_MP3;
    /* A FLAC needs decompression on the CPU. */
    if (!strcasecmp(dot, ".flac")) return AUDIO_FLAC;
    /* WAV still needs a check that its contents are plain stereo samples. */
    if (!strcasecmp(dot, ".wav")) return AUDIO_WAV;
    /* Only the header can confirm the WMA version inside the file. */
    if (!strcasecmp(dot, ".wma")) return AUDIO_WMA;
    /* M4A names a container. Check the actual audio before decoding. */
    if (!strcasecmp(dot, ".m4a")) return AUDIO_AAC;
    /* Standalone AAC stores packet lengths inside each ADTS header. */
    if (!strcasecmp(dot, ".aac")) return AUDIO_ADTS;
    /* MiniDisc sound units use an AEA header and a CPU decoder. */
    if (!strcasecmp(dot, ".aea")) return AUDIO_AT1;
    /* Both containers can carry either generation. The suffix gets a
     * row in Browse. Only the header can add the plus sign. */
    if (!strcasecmp(dot, ".oma") || !strcasecmp(dot, ".aa3") ||
        !strcasecmp(dot, ".at3")) return AUDIO_AT3;
    /* Leave pictures and other files out of the queue. */
    return AUDIO_UNKNOWN;
}

/**
 * @brief Read a four-byte WAV number with the smallest part first.
 *
 * For example, 44 AC 00 00 means 68 plus 172 × 256, or 44,100 Hz.
 * Shift unsigned values so even a damaged high byte is safe to inspect.
 *
 * @param p Four borrowed bytes, possibly at an unaligned address.
 * @return Their unsigned value in host arithmetic.
 */
unsigned int audio_little_word(const unsigned char *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/**
 * @brief Locate the sound packets in an unprotected Sony song.
 *
 * MiniDisc uses a 2,048-byte header. In OMA
 * a lowercase ea3 label holds optional credits. Uppercase EA3 describes
 * the sound. In a RIFF file the same two questions are answered by the
 * fmt and data sections. All paths leave the file ready to read.
 *
 * @verbatim
 * AEA    [header, 2048 bytes][left, 212][right, 212 if stereo]...
 * OMA    [credits?][EA3, 96 bytes][packet 0][packet 1]...
 * RIFF   [WAVE][fmt ][other sections?][data][packet 0]...
 * AT3+   28 FF -> stereo at 44100 Hz, (255 + 1) × 8 = 2048 bytes
 * @endverbatim
 *
 * @param file Borrowed stream. Only the owning worker moves its cursor.
 * @param layout Caller storage left untouched when validation fails.
 * @return Rate and pair count, both zero on a failed seek, read or size check.
 */
AudioHeader audio_atrac(FILE *file, AtracLayout *layout) {
    AudioHeader empty = {0}; /* A missing rate keeps the decoder unloaded. */
    unsigned char h[96]; /* Reuse the EA3 header space for RIFF and AEA. */
    unsigned int bytes = 0, size = 0; /* Bytes per packet and total sound bytes. */
    int plus = 0; /* The two generations have different output lengths. */
    /* Bound all later jumps by the physical file, including a final packet
     * missing because the Memory Stick copy was interrupted. */
    if (fseek(file, 0, SEEK_END)) return empty;
    long end = ftell(file);
    /* A negative length also catches an offset outside the PSP seek range. */
    if (end < 12 || end > INT32_MAX || fseek(file, 0, SEEK_SET) ||
        fread(h, 1, 12, file) != 12) return empty;
    /* An AEA header begins with its own size in little-endian order.
     * Byte 264 gives the number of ears. Some writers put an estimated
     * unit count beside it, so use the complete packets on disk instead. */
    if (audio_little_word(h) == 2048) {
        /* A missing channel byte or a header without sound cannot play. */
        if (end <= 2048 || fseek(file, 264, SEEK_SET)) return empty;
        int channels = fgetc(file);
        /* Stereo contains two successive sound units. For mono the
         * decoder will duplicate each sample into the other speaker. */
        if (channels != 1 && channels != 2) return empty;
        bytes = 212 * channels;
        size = end - 2048;
        /* Refuse a half-written unit before publishing a playable rate. */
        if (size % bytes || fseek(file, 2048, SEEK_SET)) return empty;
        *layout = (AtracLayout){AUDIO_AT1, bytes, 512, size / bytes};
        /* Count time in pairs, even when the input has only one channel. */
        return (AudioHeader){44100, (uint64_t)layout->packets * 512};
    }
    /* A .at3 normally wraps its packets in a WAVE file. */
    if (!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4)) {
        unsigned int left = audio_little_word(h + 4); /* Includes WAVE. */
        /* The four letters were just consumed. Reject a borrowed length
         * from another file before subtracting them from the unsigned size. */
        if (left < 4 || left > (unsigned long)end - 8) return empty;
        left -= 4;
        /* Consume a section header and its padded payload on each pass.
         * Stop at music or when even a header no longer fits. */
        while (left >= 8) {
            /* No partial label can give us a trustworthy next offset. */
            if (fread(h, 1, 8, file) != 8) return empty;
            unsigned int n = audio_little_word(h + 4);
            left -= 8;
            /* Check the section before rounding odd lengths to even. */
            if (n > left) return empty;
            /* Keep the cursor at packet zero. A missing fmt fails below. */
            if (!memcmp(h, "data", 4)) {
                size = n;
                break;
            }
            unsigned int padded = n + (n & 1); /* An odd label has a spare byte. */
            unsigned int read = 0; /* Unknown labels are skipped in full. */
            /* The extended WAVE tag also appears on ordinary PCM. Its
             * 16-byte identifier must specifically name ATRAC3plus. */
            if (!memcmp(h, "fmt ", 4)) {
                static const unsigned char guid[16] = {
                    0xbf,0xaa,0x23,0xe9,0x58,0xcb,0x71,0x44,
                    0xa1,0x19,0xff,0xfa,0x01,0xe4,0xce,0x62
                };
                read = n < 40 ? n : 40;
                /* Reject duplicate formats, mono and any other clock rate. */
                if (bytes || read < 16 || fread(h, 1, read, file) != read ||
                    h[2] != 2 || h[3] || audio_little_word(h + 4) != 44100) return empty;
                plus = read == 40 && h[0] == 0xfe && h[1] == 0xff && !memcmp(h + 24, guid, 16);
                /* Little-endian 70 02 is the older ATRAC3 tag. */
                if (!plus && (h[0] != 0x70 || h[1] != 2)) return empty;
                bytes = h[12] | h[13] << 8;
                /* A zero size would allow division by zero at the end. */
                if (!bytes) return empty;
            }
            /* Skip only the bytes still unread, including any pad byte. */
            if (padded > left || fseek(file, padded - read, SEEK_CUR)) return empty;
            left -= padded;
        }
    } else {
        /* OMA credits store four groups of seven bits, largest group first.
         * An absent tag means the audio header starts at byte zero. */
        unsigned int offset = 0;
        /* Some writers use the ordinary ID3 spelling for the same layout. */
        if (!memcmp(h, "ea3", 3) || !memcmp(h, "ID3", 3)) {
            /* An eighth bit is illegal in the length and could move us
             * past the beginning of a perfectly good audio header. */
            if ((h[6] | h[7] | h[8] | h[9]) & 128) return empty;
            offset = 10 + (h[6] << 21 | h[7] << 14 | h[8] << 7 | h[9]);
            /* Version four may put another ten bytes after the credits. */
            if (h[3] == 4 && (h[5] & 16)) offset += 10;
        }
        /* FF FF marks unprotected audio. Refuse encrypted data and
         * unfamiliar versions before interpreting the codec fields. */
        if (offset + sizeof(h) > (unsigned long)end || fseek(file, offset, SEEK_SET) ||
            fread(h, 1, sizeof(h), file) != sizeof(h) || memcmp(h, "EA3", 3) ||
            h[4] || h[5] != 96 || h[6] != 255 || h[7] != 255 ||
            h[32] > 1 || h[34] >> 5 != 1) return empty;
        plus = h[32];
        /* Bits 2 through 4 describe the channel layout on plus recordings. */
        if (plus && ((h[34] >> 2) & 7) != 2) return empty;
        bytes = (((h[34] & 3) << 8 | h[35]) + plus) * 8;
        size = end - offset - sizeof(h);
    }
    /* Limit the PSP input row to 2 KiB. ATRAC3 has three standard
     * packet lengths. A short tail or empty track is never playable. */
    if ((plus ? bytes < 8 || bytes > 2048 || bytes % 8 :
                bytes != 192 && bytes != 304 && bytes != 384) ||
        !size || size % bytes) return empty;
    unsigned int pairs = plus ? 2048 : 1024; /* Stereo instants per packet. */
    *layout = (AtracLayout){plus ? AUDIO_AT3PLUS : AUDIO_AT3, bytes, pairs, size / bytes};
    /* Count in 64 bits so a long recording cannot wrap to a short time. */
    return (AudioHeader){44100, (uint64_t)layout->packets * pairs};
}

/**
 * @brief Find the first playable sample past WAV labels and padding.
 *
 * Each section starts with a four-letter name and a byte count. A LIST
 * of credits can sit between fmt and data, so assuming music starts at
 * byte 44 would play the credits as noise. Stay inside the declared RIFF.
 *
 * @param file Borrowed stream at byte zero, left at sound on success.
 * @return Rate and stereo frame count, both zero for malformed or unsupported WAV.
 */
static AudioHeader wave_header(FILE *file) {
    /* Reuse the scratch bytes for the file signature, then each section.
     * [0,12) RIFF header | [12,20) section name + size | payload | pad */
    unsigned char b[16];
    AudioHeader empty = {0};
    /* The RIFF size includes the four letters WAVE. Check before subtracting. */
    if (fread(b, 1, 12, file) != 12 || memcmp(b, "RIFF", 4) ||
        memcmp(b + 8, "WAVE", 4) || audio_little_word(b + 4) < 4) return empty;
    unsigned int left = audio_little_word(b + 4) - 4, rate = 0;
    /* Each section consumes at least eight bytes. Limit even an album
     * full of empty sections to 128 reads of section headers per song. */
    for (int i = 0; i < 128 && left >= 8; ++i) {
        /* A short header cannot tell us where the next section starts. */
        if (fread(b, 1, 8, file) != 8) return empty;
        unsigned int size = audio_little_word(b + 4);
        left -= 8;
        /* Odd payloads have a pad byte. Check room before rounding up. */
        if (size > left || (size == left && (size & 1))) return empty;
        unsigned int skip = size + (size & 1);
        left -= skip;
        /* data must follow a valid fmt. Four bytes make one stereo pair. */
        if (!memcmp(b, "data", 4)) {
            /* A fraction of a pair means we cannot play the section as given. */
            if (!rate || !size || size % 4) return empty;
            /* Stop before the payload. Trailing tags never count as samples. */
            return (AudioHeader){rate, size / 4};
        }
        /* The first 16 format bytes describe how to interpret each pair. */
        if (!memcmp(b, "fmt ", 4)) {
            /* 01 00 is integer PCM, 02 00 is stereo. Check the pair size
             * and 16 bits per channel before accepting the file's speed. */
            if (size < 16 || fread(b, 1, 16, file) != 16 ||
                audio_little_word(b) != 0x00020001 || audio_little_word(b + 12) != 0x00100004) return empty;
            rate = audio_little_word(b + 4);
            /* Stay within the two rates this playback path supports. */
            if (rate != 44100 && rate != 48000) return empty;
            skip -= 16;
        }
        /* A PSP seek takes a signed offset. Reject huge skips and stop
         * on a failed seek instead of treating labels as the next header. */
        if (skip > INT32_MAX || (skip && fseek(file, skip, SEEK_CUR))) return empty;
    }
    /* Running out of sections without finding sound leaves the badge blank. */
    return empty;
}

/**
 * @brief Read a little-endian number occupying two bytes in a WMA header.
 *
 * The first byte counts units and the second counts groups of 256.
 * For example, the bytes 61 01 in hexadecimal identify WMA v2 as 0x0161.
 *
 * @param p Two readable bytes borrowed from this object's header.
 * @return Unsigned 16-bit value widened for length comparisons.
 */
static unsigned int asf_short(const unsigned char *p) {
    /* Each byte is unsigned, so shifting the high byte cannot change its sign. */
    return p[0] | p[1] << 8;
}

/**
 * @brief Copy a bounded UTF-16LE label into a Classic text field.
 *
 * Names use two bytes per character. Read at most 95 characters and
 * consume the rest so the following artist still starts at the right
 * byte. A missing character in the current font appears as a question mark.
 *
 * @param file Current text position, borrowed from the header reader.
 * @param length Text length in bytes, already bounded by the object.
 * @param out Writable 96-byte row including its final zero.
 * @return One after consuming the field, zero on malformed or missing data.
 */
static int asf_text(FILE *file, unsigned int length, char *out) {
    unsigned char data[190]; /* Two bytes for each of 95 visible letters. */
    unsigned int take = length < sizeof(data) ? length : sizeof(data);
    /* Reject partial character pairs and stop on a truncated field. */
    if ((length & 1) || fread(data, 1, take, file) != take) return 0;
    unsigned int used = 0;
    /* Each pair adds one display character until a zero or the byte limit. */
    for (unsigned int i = 0; i < take; i += 2) {
        unsigned int ch = asf_short(data + i);
        /* Some encoders include a terminator in the length. */
        if (!ch) break;
        out[used++] = ch >= 32 && ch < 127 ? (char)ch : '?';
    }
    out[used] = 0;
    /* Long strings can have bytes left after the part that fits on screen. */
    return take == length || !fseek(file, length - take, SEEK_CUR);
}

/**
 * @brief Read the title, artist or named fields in one ASF credit object.
 *
 * An ASF file wraps its music in sections called objects. One stores
 * title and author at fixed positions. Another stores named values such
 * as WM/AlbumTitle. Keep every length inside this object's payload so
 * a broken credit cannot consume the following audio header.
 *
 * @param file Borrowed file at the beginning of the payload.
 * @param left Remaining bytes before the next object.
 * @param named Nonzero for a list of named values.
 * @param tags Borrowed output rows owned by the file worker.
 * @return One for complete fields, zero for an invalid size or read.
 */
static int asf_credits(FILE *file, unsigned int left, int named, AudioTags *tags) {
    unsigned char h[10]; /* Five 16-bit lengths precede the ordinary title. */
    /* The first two lengths describe title and author, in that order. */
    if (!named) {
        /* A short table cannot tell us where the author begins. */
        if (left < 10 || fread(h, 1, 10, file) != 10) return 0;
        unsigned int title = asf_short(h), author = asf_short(h + 2);
        /* Bound both strings before moving the file cursor. */
        return title + author <= left - 10 && asf_text(file, title, tags->title) &&
               asf_text(file, author, tags->artist);
    }
    /* The named object begins with the number of key/value records. */
    if (left < 2 || fread(h, 1, 2, file) != 2) return 0;
    unsigned int count = asf_short(h);
    left -= 2;
    /* Cap the work for a corrupt list. Normal albums have a few keys. */
    if (count > 256) return 0;
    /* Read one name and value per pass. Each consumes six header bytes
     * plus its two declared lengths. Stop after the last record. */
    for (unsigned int i = 0; i < count; ++i) {
        char key[96]; /* Only the name lives here. Pictures can stay on disk. */
        /* Two name-length bytes and four value-header bytes must fit. */
        if (left < 6 || fread(h, 1, 2, file) != 2) return 0;
        unsigned int name = asf_short(h);
        /* Reject a name extending into the next object. */
        if (name > left - 6 || !asf_text(file, name, key) || fread(h, 1, 4, file) != 4) return 0;
        left -= 6 + name;
        unsigned int size = asf_short(h + 2);
        /* A value can never borrow bytes from the following object. */
        if (size > left) return 0;
        left -= size;
        char *field = NULL;
        /* Only type zero is text. Use album artist only as a fallback. */
        if (asf_short(h) == 0) {
            /* Match known keys without guessing what a binary field means. */
            if (!strcasecmp(key, "WM/AlbumTitle")) field = tags->album;
            /* Use a named title when the fixed section was missing or shorter. */
            else if (!strcasecmp(key, "Title")) field = tags->title;
            /* Prefer a track performer over the album-wide credit. */
            else if (!strcasecmp(key, "Author") ||
                     (!tags->artist[0] && !strcasecmp(key, "WM/AlbumArtist"))) field = tags->artist;
        }
        /* Reading or skipping must leave the next name aligned. */
        if (field) {
            /* Invalid UTF-16 prevents trusting the remaining fields. */
            if (!asf_text(file, size, field)) return 0;
        } else {
            /* Ignore unrelated credits and embedded images in one jump. */
            if (size && fseek(file, size, SEEK_CUR)) return 0;
        }
    }
    /* The outer reader jumps to the next object's absolute position. */
    return 1;
}

/**
 * @brief Find the audio stream and duration without starting the Media Engine.
 *
 * A .wma suffix alone says nothing about the codec inside. Check the ASF
 * signatures and accept one stereo Standard v2 stream. A stored play time
 * includes a startup delay called preroll. Subtract that delay to show
 * the duration the listener expects. No track list or PC file is needed.
 *
 * @param file Private stream opened at byte zero by the caller.
 * @param tags Optional destination for Now Playing. NULL skips credit objects.
 * @return Verified rate and estimated stereo pairs, or zeroes on failure.
 */
AudioHeader audio_wma(FILE *file, AudioTags *tags) {
    /* ASF stores 16-byte identifiers in the following on-disk order.
     * The length after each identifier includes its own 24-byte header.
     * [0,16) identifier | [16,24) object bytes | [24,end) payload */
    static const unsigned char header[] = "\x30\x26\xb2\x75\x8e\x66\xcf\x11\xa6\xd9\x00\xaa\x00\x62\xce\x6c";
    static const unsigned char properties[] = "\xa1\xdc\xab\x8c\x47\xa9\xcf\x11\x8e\xe4\x00\xc0\x0c\x20\x53\x65";
    static const unsigned char stream[] = "\x91\x07\xdc\xb7\xb7\xa9\xcf\x11\x8e\xe6\x00\xc0\x0c\x20\x53\x65";
    static const unsigned char audio[] = "\x40\x9e\x69\xf8\x4d\x5b\xcf\x11\xa8\xfd\x00\x80\x5f\x5c\x44\x2b";
    static const unsigned char basic[] = "\x33\x26\xb2\x75\x8e\x66\xcf\x11\xa6\xd9\x00\xaa\x00\x62\xce\x6c";
    static const unsigned char extra[] = "\x40\xa4\xd0\xd2\x07\xe3\xd2\x11\x97\xf0\x00\xa0\xc9\x5e\xa8\x50";
    unsigned char h[80]; /* Largest fixed prefix inspected below. */
    AudioHeader empty = {0};
    /* Never carry text over from the previous song. */
    if (tags) memset(tags, 0, sizeof(*tags));
    /* Reject a different container or a header longer than a 32-bit seek. */
    if (fread(h, 1, 30, file) != 30 || memcmp(h, header, 16) || audio_little_word(h + 20)) return empty;
    unsigned int end = audio_little_word(h + 16), count = audio_little_word(h + 24);
    /* Bound both file offsets and the work a folder scan can do per file. */
    if (end > INT32_MAX || end < 30 || count > 128) return empty;
    unsigned int next = 30, rate = 0;
    uint64_t ms = 0; /* Audible milliseconds after removing preroll. */
    /* Each pass advances next by the entire object, including unused data.
     * Stop at the advertised count. Every jump stays inside the header. */
    for (unsigned int i = 0; i < count; ++i) {
        /* A missing length or a high word would invalidate the next offset. */
        if (end - next < 24 || fseek(file, next, SEEK_SET) ||
            fread(h, 1, 24, file) != 24 || audio_little_word(h + 20)) return empty;
        unsigned int size = audio_little_word(h + 16);
        /* Zero-sized objects must never keep us in place. */
        if (size < 24 || size > end - next) return empty;
        next += size;
        size -= 24;
        /* Play duration is in 100 ns ticks. Preroll is already milliseconds. */
        if (!memcmp(h, properties, 16)) {
            /* The 64-bit duration starts at byte 40 of this payload. */
            if (size < 80 || fread(h, 1, 80, file) != 80 || audio_little_word(h + 60)) return empty;
            uint64_t ticks = audio_little_word(h + 40) | (uint64_t)audio_little_word(h + 44) << 32;
            unsigned int delay = audio_little_word(h + 56);
            /* Limit playback to the player's signed millisecond seek range. */
            if (ticks / 10000 <= delay || ticks / 10000 - delay > INT32_MAX) return empty;
            ms = ticks / 10000 - delay;
        } else if (!memcmp(h, stream, 16)) {
            /* Stream 1 must be unencrypted audio with a WAVEFORMATEX
             * description at byte 54. Refuse multiple streams and video. */
            if (rate || size < 72 || fread(h, 1, 72, file) != 72 || memcmp(h, audio, 16) ||
                asf_short(h + 48) != 1 || audio_little_word(h + 40) < 18 ||
                audio_little_word(h + 40) > size - 54 || asf_short(h + 54) != 0x161 ||
                asf_short(h + 56) != 2 || !asf_short(h + 66) || asf_short(h + 66) > 8192 ||
                asf_short(h + 68) != 16) return empty;
            rate = audio_little_word(h + 58);
            /* Other rates cannot use our tested speaker configuration. */
            if (rate != 44100 && rate != 48000) return empty;
        } else if (tags && (!memcmp(h, basic, 16) || !memcmp(h, extra, 16))) {
            /* Browse skips text. The selected song reads only its own tags. */
            if (!asf_credits(file, size, !memcmp(h, extra, 16), tags)) return empty;
        }
    }
    /* A missing duration or audio stream leaves no trustworthy stopping point. */
    if (!rate || !ms) return empty;
    /* Convert time back to pairs so the other readers share the same units. */
    return (AudioHeader){rate, (ms * rate + 500) / 1000};
}

/**
 * @brief Check one seven-byte ADTS header and find the compressed length.
 *
 * ADTS puts a short description before every AAC packet. For a 417-byte
 * frame with no checksum, the music occupies the last 410 bytes. The
 * PSP receives those bytes alone. Accept one AAC-LC stereo block per frame.
 *
 * @verbatim
 * byte 0    1        2        3        4        5        6
 * 11111111  1111M00P 01rrrrXC CCxxxxLL LLLLLLLL LLLxxxxx xxxxxx00
 * M MPEG version   P no checksum   r speed   C channels   L total bytes
 * x fields that do not change where this packet starts or ends
 * @endverbatim
 *
 * @param h Seven readable bytes before the payload.
 * @param size Destination for the payload length, valid only on success.
 * @return Stereo rate in Hz, or zero for an unsupported or damaged header.
 */
static unsigned int adts_rate(const unsigned char *h, unsigned int *size) {
    /* Check twelve sync bits and layer zero. Either MPEG version works.
     * The high profile bits 01 mean LC. The low two bits of the last
     * byte must be zero so a frame contains exactly one raw block. */
    if (h[0] != 255 || (h[1] & 0xf6) != 0xf0 || (h[2] >> 6) != 1 || (h[6] & 3)) return 0;
    unsigned int channels = ((h[2] & 1) << 2) | (h[3] >> 6);
    unsigned int speed = (h[2] >> 2) & 15; /* Index 4 is 44.1 kHz, 3 is 48 kHz. */
    /* The player reserves a stereo channel at one of these two speeds. */
    if (channels != 2 || (speed != 3 && speed != 4)) return 0;
    unsigned int total = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);
    unsigned int header = h[1] & 1 ? 7 : 9; /* Optional two-byte CRC follows. */
    /* Reject zero audio and oversized frames before writing to the module. */
    if (total <= header || total - header > AAC_PACKET_BYTES) return 0;
    *size = total - header;
    /* The caller can reserve the channel without guessing from bitrate. */
    return speed == 4 ? 44100 : 48000;
}

/**
 * @brief Strip one ADTS header and keep the audio worker on a frame boundary.
 *
 * After a successful read the cursor already points at the next header.
 * A bookmark uses a scratch row to pass earlier frames without decoding
 * them. Sequential reads also detect a truncated skipped frame.
 *
 * @param file Borrowed audio cursor immediately before a header.
 * @param rate Fixed speed from the initial probe.
 * @param packet Module input row, or NULL while seeking.
 * @return Compressed bytes, zero on a clean end, -1 on a malformed frame.
 */
int adts_packet(FILE *file, unsigned int rate, unsigned char *packet) {
    unsigned char h[7], crc[2]; /* Only the fixed seven bytes are mandatory. */
    size_t got = fread(h, 1, sizeof(h), file);
    /* Ending exactly between frames is the only normal end of an ADTS song. */
    if (!got && feof(file) && !ferror(file)) return 0;
    unsigned int size;
    /* Reject a short header or rate change before trusting the next size. */
    if (got != sizeof(h) || !rate || adts_rate(h, &size) != rate) return -1;
    /* When protection is present, skip the checksum. It is not sound. */
    if (!(h[1] & 1) && fread(crc, 1, 2, file) != 2) return -1;
    unsigned char discard[AAC_PACKET_BYTES]; /* Temporary on the worker stack. */
    /* Read exactly the advertised bytes. A short read invalidates the song. */
    if (fread(packet ? packet : discard, 1, size, file) != size) return -1;
    /* The decoder can inspect the whole window. Clear the unused end only
     * when this packet will actually be submitted to the hardware. */
    if (packet) memset(packet + size, 0, AAC_PACKET_BYTES - size);
    /* A positive count advances the caller by one packet of 1,024 pairs. */
    return size;
}

/**
 * @brief Get the speed from the stream before drawing the badge.
 *
 * An MP3 may start with a large ID3 picture. Jump over it in one seek.
 * A native FLAC always begins with STREAMINFO, which also gives a duration.
 * Neither case requires inspecting a whole song or trusting its filename.
 *
 * @param file Private stream at its beginning, still owned by the caller.
 * @param format Candidate reader for this song.
 * @return Header numbers, or zeroes if no suitable header was found.
 */
AudioHeader audio_probe(FILE *file, AudioFormat format) {
    /* A caller interested in duration alone can discard the layout. */
    if (format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) {
        AtracLayout layout;
        return audio_atrac(file, &layout);
    }
    /* Browse skips ASF credits and never loads the WMA module. */
    if (format == AUDIO_WMA) return audio_wma(file, NULL);
    /* Browse needs a rate without opening the decoder or reading tags. */
    if (format == AUDIO_AAC) return m4a_header(file, NULL, NULL);
    /* WAV has a variable number of sections before its audio. */
    if (format == AUDIO_WAV) return wave_header(file);
    unsigned char h[26];
    AudioHeader empty = {0};
    /* FLAC packs speed and sample count into a shared eight-byte field. */
    if (format == AUDIO_FLAC) {
        /* Check the first block type and mandatory 34-byte payload size. */
        if (fread(h, 1, 26, file) != 26 || memcmp(h, "fLaC", 4) ||
            (h[4] & 127) || h[5] || h[6] || h[7] != 34) return empty;
        /* Bytes [18,26) hold 20 rate bits, 8 channel/depth bits and
         * 36 count bits. Start with four count bits then append four bytes. */
        unsigned int rate = h[18] << 12 | h[19] << 4 | h[20] >> 4;
        unsigned long long count = h[21] & 15;
        /* Each byte contributes eight more bits, ending just before the MD5. */
        for (int i = 22; i < 26; ++i) count = count << 8 | h[i];
        return (AudioHeader){rate, count};
    }
    /* Both MP3 and ADTS can begin with a ten-byte ID3 header. */
    if ((format != AUDIO_MP3 && format != AUDIO_ADTS) || fread(h, 1, 10, file) != 10) return empty;
    unsigned int first = 0; /* Absolute byte offset of the first audio header. */
    /* An untagged file already has the first audio header in h. */
    if (!memcmp(h, "ID3", 3)) {
        unsigned int skip = 0;
        /* Append seven bits per size byte, from byte six through nine. */
        for (int i = 6; i < 10; ++i) {
            /* ID3 reserves the high bit. A set bit makes the offset unsafe. */
            if (h[i] & 128) return empty;
            skip = skip << 7 | h[i];
        }
        /* ID3v2.4 can add a ten-byte footer after the stated payload. */
        if (h[3] == 4 && (h[5] & 16)) skip += 10;
        first = 10 + skip;
        size_t need = format == AUDIO_ADTS ? 7 : 4;
        /* A failed jump or missing packet leaves no reliable rate. */
        if (fseek(file, first, SEEK_SET) || fread(h, 1, need, file) != need) return empty;
    }
    /* The audio worker will recheck the header and consume the whole
     * packet. Leave the cursor at its first byte even for untagged AAC. */
    if (format == AUDIO_ADTS) {
        unsigned int size;
        unsigned int rate = adts_rate(h, &size);
        /* There is no duration table. Avoid scanning the whole album. */
        if (!rate || fseek(file, first, SEEK_SET)) return empty;
        return (AudioHeader){rate, 0};
    }
    /* Require MPEG-1 Layer III. The last bit only signals a checksum. */
    if (h[0] != 255 || (h[1] & 254) != 250) return empty;
    /* Bits 3 and 2 select the rate. Index three is reserved. */
    static const unsigned int rates[] = {44100, 48000, 32000, 0};
    return (AudioHeader){rates[(h[2] >> 2) & 3], 0};
}
