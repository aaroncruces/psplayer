/**
 * @file audio_format.c
 * @brief Find a song's speed even when the title says nothing about it.
 *
 * The file worker reads a few bytes per song after publishing the folder names.
 * Two .at3 files can show different labels. The packet length that
 * playback needs also tells Browse whether to draw LP4 or LP2.
 * A 96 kHz FLAC has a readable header even though our decoder cannot
 * play it. Return AUDIO_UNSUPPORTED in that case. An interrupted read
 * still gives no verdict and can be retried.
 * Preserve the channel count here. Later the speaker receives two
 * samples per instant even for songs originally recorded in mono.
 * WAV gives us a byte count per instant of sound. The same count drives
 * the duration shown by the file worker and the audio worker’s seek.
 * Standalone AAC has a short ADTS header before each packet. The player
 * removes it before sending LC to the PSP hardware or Main and MPEG-4
 * LTP to FAAD2. A low-rate LC core gets an extra opening check.
 * Verified HE v1 uses hardware and HE v2 uses FDK to recover stereo.
 * An Ogg video can begin with a picture description. Find the music
 * by its Opus or Vorbis signature and follow its stream number past video pages.
 * The audio worker rechecks headers on its own file. Both workers keep
 * their own positions and close their own files. A bad header leaves the
 * rate blank. Keep the original Opus rate alongside the playback clock
 * so drawing a row never has to open the Memory Stick again.
 */
#include "audio_format.h"
#include "flac_format.h"
#include "m4a.h"
#include "matroska.h"

#include <stdint.h>
#include <string.h>
#include <strings.h>

/**
 * @brief Give both tabs the rate recorded in the song.
 *
 * Most readers count samples at the rate printed on the label. Opus
 * counts at 48 kHz even when the file reports a 44.1 kHz recording.
 * Choosing the source here keeps that distinction out of the renderer.
 *
 * @param header Copy of the probe result, with no file or decoder attached.
 * @return Source Hz, including zero when an Opus encoder omitted the rate.
 */
unsigned int audio_badge_rate(AudioHeader header) {
    /* Falling back to 48k for an unknown Opus source would invent a label. */
    return header.codec == AUDIO_OPUS ? header.opus_input_rate : header.rate;
}

/**
 * @brief Keep the decoder choice and FFmpeg symbol in agreement.
 *
 * Most fallback codecs occupy one consecutive group in AudioFormat.
 * WAV also needs a separate choice after we know its sample type.
 * For instance, AC-3 and MP2 share the same module. FLAC is outside
 * the group even though its decoder also runs on the CPU.
 *
 * @param format One file type supplied by the folder or audio worker.
 * @return One for a shared decoder and zero for a dedicated reader.
 */
int audio_uses_ffmpeg(AudioFormat format) {
    /* Check both ends so an invalid number cannot request a module. */
    return (format >= AUDIO_AC3 && format <= AUDIO_TRUEHD) || format == AUDIO_WAV_FFMPEG;
}

/**
 * @brief Identify a candidate song without opening it.
 *
 * Look back from the end so the period in an album name cannot hide the
 * real suffix. Compare letters without case because some rippers use .WAV.
 * A name like Live.01.MP4 earns a row immediately. The background
 * worker checks the track before either screen can show an AAC badge.
 *
 * @param path Borrowed file or path name.
 * @return A reader, AUDIO_UNSUPPORTED for known music without a reader,
 *         or AUDIO_UNKNOWN for unrelated files such as a folder cover.
 */
AudioFormat audio_format(const char *path) {
    const char *dot = strrchr(path, '.');
    /* Without an extension none of our readers has a claim. */
    if (!dot) return AUDIO_UNKNOWN;
    /* A zero comparison means the entire suffix matched, including its end. */
    if (!strcasecmp(dot, ".mp3")) return AUDIO_MP3;
    /* Only music extensions with a compiled reader can request the
     * fallback. Keep native and dedicated formats on their own paths.
     * Each loop step compares one suffix, ending after the final row. */
    static const struct { const char *suffix; AudioFormat type; } extra[] = {
        {".ac3", AUDIO_AC3}, {".eac3", AUDIO_EAC3}, {".ec3", AUDIO_EAC3},
        {".dts", AUDIO_DTS}, {".tta", AUDIO_TTA}, {".wv", AUDIO_WV},
        {".mpc", AUDIO_MPC}, {".ape", AUDIO_APE}, {".mp1", AUDIO_MP1},
        {".mp2", AUDIO_MP2}, {".mlp", AUDIO_MLP}, {".thd", AUDIO_TRUEHD},
        {".truehd", AUDIO_TRUEHD}
    };
    /* A full suffix match gives Browse a candidate without loading a library. */
    for (unsigned int i = 0; i < sizeof(extra) / sizeof(extra[0]); ++i) {
        /* Return the matching row. FFmpeg checks the stream itself on Play. */
        if (!strcasecmp(dot, extra[i].suffix)) return extra[i].type;
    }
    /* A FLAC needs decompression on the CPU. */
    if (!strcasecmp(dot, ".flac")) return AUDIO_FLAC;
    /* The suffix admits a possible recording. For example, both Opus
     * and Vorbis use .ogg. Trust only a track header for the actual
     * codec so a video without supported sound never gets a badge. */
    if (!strcasecmp(dot, ".ogg") || !strcasecmp(dot, ".oga") ||
        !strcasecmp(dot, ".ogv") || !strcasecmp(dot, ".ogx") ||
        !strcasecmp(dot, ".opus") || !strcasecmp(dot, ".mka") ||
        !strcasecmp(dot, ".mkv") || !strcasecmp(dot, ".webm")) return AUDIO_CONTAINER;
    /* WAV still needs a check that its contents are integer PCM samples. */
    if (!strcasecmp(dot, ".wav")) return AUDIO_WAV;
    /* Only the header can confirm the WMA version inside the file. */
    if (!strcasecmp(dot, ".wma") || !strcasecmp(dot, ".asf")) return AUDIO_WMA;
    /* Both names can wrap the same AAC song. The M4A reader checks
     * for one sound track containing LC or a supported HE profile. */
    if (!strcasecmp(dot, ".m4a") || !strcasecmp(dot, ".mp4")) return AUDIO_AAC;
    /* Standalone AAC stores packet lengths inside each ADTS header. */
    if (!strcasecmp(dot, ".aac")) return AUDIO_ADTS;
    /* MiniDisc sound units use an AEA header and a CPU decoder. */
    if (!strcasecmp(dot, ".aea")) return AUDIO_AT1;
    /* Both containers can carry either generation. The suffix gets a
     * row in Browse. Only the header can add the plus sign. */
    if (!strcasecmp(dot, ".oma") || !strcasecmp(dot, ".aa3") ||
        !strcasecmp(dot, ".at3")) return AUDIO_AT3;
    /* List known audio extensions even without a decoder. Checking
     * the entire suffix keeps notes.aiff.txt out. The worker can publish
     * these rows immediately without loading an extra library. */
    static const char *const unavailable[] = {
        ".aif", ".aiff", ".aifc", ".caf", ".au", ".amr", ".pcm", ".dsf", ".dff",
        ".m4b", ".adif", ".adts", ".latm", ".loas", ".wave", ".3gp"
    };
    /* Each pass checks one complete extension, stopping at the first match. */
    for (unsigned int i = 0; i < sizeof(unavailable) / sizeof(unavailable[0]); ++i) {
        /* The item stays visible but must never fall through to the MP3 decoder. */
        if (!strcasecmp(dot, unavailable[i])) return AUDIO_UNSUPPORTED;
    }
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
 * LP4    20 18 -> 24 × 8 = 192 bytes per 1,024 stereo pairs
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
        /* A mono packet still lasts 512 pairs. Each AEA sound unit
         * belongs to one channel. A single
         * 212-byte unit per packet earns the MONO label. */
        return (AudioHeader){44100, (uint64_t)layout->packets * 512, .mono = channels == 1};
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
    /* Both wrappers now give us a verified packet length. Check the
     * generation first because a plus packet can also be 192 bytes.
     * A shorter ATRAC3 packet changes the bitrate, never the clock. */
    AudioFormat variant = AUDIO_AT3PLUS;
    if (!plus) {
        /* The size check above leaves only three choices. A packet
         * matching neither LP4 nor 105 must be the 384-byte LP2. */
        variant = bytes == 192 ? AUDIO_AT3_LP4 :
                  bytes == 304 ? AUDIO_AT3_105 : AUDIO_AT3_LP2;
    }
    *layout = (AtracLayout){variant, bytes, pairs, size / bytes};
    /* Count in 64 bits so a long recording cannot wrap to a short time. */
    return (AudioHeader){44100, (uint64_t)layout->packets * pairs};
}

/**
 * @brief Read a little-endian number occupying two bytes in a WAV or WMA header.
 *
 * The first byte counts units and the second counts groups of 256.
 * For example, the bytes 61 01 in hexadecimal identify WMA v2 as 0x0161.
 *
 * @param p Two readable bytes borrowed from this object's header.
 * @return Unsigned 16-bit value widened for length comparisons.
 */
static unsigned int little_short(const unsigned char *p) {
    /* Each byte is unsigned, so shifting the high byte cannot change its sign. */
    return p[0] | p[1] << 8;
}

/**
 * @brief Find the stored size of one instant of sound in a WAV format section.
 *
 * A 24-bit stereo frame takes six bytes. Mono at the same precision takes
 * three. A four-byte frame could hold two integers or one float.
 * Keep the channel count and sample type when reading the width.
 * A recorder can use an extended header even for ordinary PCM, so
 * verify the full subtype before treating those bytes as samples.
 *
 * @param b Format payload borrowed from audio_wave, at most the first 40 bytes.
 * @param size Declared payload length in bytes, at least 16.
 * @return One to eight bytes per frame, or zero for a rejected layout.
 */
static unsigned int wave_frame_bytes(const unsigned char *b, unsigned int size) {
    unsigned int tag = little_short(b);          /* 1 for PCM, 0xfffe for an extension. */
    unsigned int channels = little_short(b + 2); /* Samples at one instant. */
    unsigned int bits = little_short(b + 14);    /* Stored bits per channel. */
    /* Neither reader can downmix surround to the PSP speakers. */
    if (channels != 1 && channels != 2) return 0;
    /* The extended format puts a 16-byte identifier after the speaker mask.
     * Float and compressed formats can have the same apparent frame size. */
    if (tag == 0xfffe) {
        /* The first two bytes at 24 give the sample type. All fourteen
         * following bytes must match the standard WAV subtype family. */
        static const unsigned char suffix[14] = {
            0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71
        };
        /* The two-byte length at 16 excludes itself. Require all 22
         * extension bytes and full precision in each sample slot. */
        if (size < 40 || little_short(b + 16) < 22 || little_short(b + 16) > size - 18 ||
            little_short(b + 18) != bits || memcmp(b + 26, suffix, sizeof(suffix))) return 0;
        tag = little_short(b + 24);
        unsigned int mask = audio_little_word(b + 20);
        /* Zero leaves speakers unspecified. Otherwise accept front center
         * for mono (bit 2) or front left and right for stereo (bits 0 and 1). */
        if (mask && mask != (channels == 1 ? 4u : 3u)) return 0;
    }
    /* Tag 1 stores integers. Tag 3 uses floating point. Reject 32-bit
     * integers and 64-bit floats even when the alignment looks plausible. */
    if (tag == 1) {
        /* The shared reader handles unsigned bytes. The direct reader
         * handles the two signed widths without loading a module. */
        if (bits != 8 && bits != 16 && bits != 24) return 0;
    } else if (tag != 3 || bits != 32) {
        /* No other combination has a verified conversion to speaker PCM. */
        return 0;
    }
    unsigned int bytes = channels * (bits / 8);
    /* The block alignment is the distance between consecutive frames.
     * A mismatch would move the start of every sample after the first. */
    return little_short(b + 12) == bytes ? bytes : 0;
}

/**
 * @brief Position the WAV reader at the first complete frame of sound.
 *
 * A LIST of credits can sit between fmt and data. Follow each section's
 * length so playback skips labels and pad bytes. For example, 15 bytes
 * of mono 24-bit sound make five frames. The sixteenth byte aligns the
 * next section and must never be counted as part of the music.
 *
 * @param file Borrowed stream at byte zero, left at sound on success.
 * @param frame_bytes Optional destination for the file stride, valid on success.
 * @return Hz and frame count, both zero on failure. A rejected format
 *         section also tells Browse to label this row unsupported.
 */
AudioHeader audio_wave(FILE *file, unsigned int *frame_bytes) {
    /* Reuse the scratch bytes for the file signature and each section.
     * [0,12) RIFF header | [12,20) section name + size | payload | pad
     * fmt payload [0,16) common fields | [16,40) optional extension */
    unsigned char b[40];
    AudioHeader empty = {0};
    /* The RIFF size includes the four letters WAVE. Check before subtracting. */
    if (fread(b, 1, 12, file) != 12 || memcmp(b, "RIFF", 4) ||
        memcmp(b + 8, "WAVE", 4) || audio_little_word(b + 4) < 4) return empty;
    unsigned int left = audio_little_word(b + 4) - 4;
    unsigned int rate = 0, width = 0; /* No usable format until fmt succeeds. */
    /* The next section overwrites b. Remember the speaker count and
     * which reader understands these samples until we reach data. */
    int mono = 0;
    AudioFormat codec = AUDIO_UNKNOWN; /* Zero keeps the direct WAV path. */
    /* Consume at least eight bytes per pass. A limit of 128 headers
     * bounds the work of scanning a file full of empty sections. */
    for (int i = 0; i < 128 && left >= 8; ++i) {
        /* A short header cannot tell us where the next section starts. */
        if (fread(b, 1, 8, file) != 8) return empty;
        unsigned int size = audio_little_word(b + 4);
        left -= 8;
        /* Odd payloads have a pad byte. Check room before rounding up. */
        if (size > left || (size == left && (size & 1))) return empty;
        unsigned int skip = size + (size & 1);
        left -= skip;
        /* Stop at the music. Tags after data do not extend the clock. */
        if (!memcmp(b, "data", 4)) {
            /* Require fmt first, then a nonempty number of whole frames. */
            if (!width || !size || size % width) return empty;
            /* Only the audio worker needs the byte stride for seeking. */
            if (frame_bytes) *frame_bytes = width;
            /* A 960,000-byte mono recording at 8 bits has 960,000 frames.
             * At 48 kHz that gives both tabs a twenty-second duration. */
            return (AudioHeader){rate, size / width, .codec = codec, .mono = mono};
        }
        /* Read the fields once and skip any remaining extension bytes. */
        if (!memcmp(b, "fmt ", 4)) {
            unsigned int take = size < sizeof(b) ? size : sizeof(b);
            /* A second format or incomplete description is ambiguous. */
            if (width || take < 16 || fread(b, 1, take, file) != take) return empty;
            rate = audio_little_word(b + 4);
            width = wave_frame_bytes(b, size);
            /* A known incompatible layout stays visible as Unsupported.
             * Never give FFmpeg a bad header or a clock outside our range. */
            if (!width || (rate != 44100 && rate != 48000))
                return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
            mono = little_short(b + 2) == 1;
            unsigned int bits = little_short(b + 14);
            /* The validated type distinguishes 32-bit float from the
             * rejected 32-bit integer layout. Neither fallback needs
             * to load a module while the user is just browsing. */
            if (bits == 8 || bits == 32) codec = AUDIO_WAV_FFMPEG;
            skip -= take;
        }
        /* A PSP seek takes a signed offset. Reject huge skips and stop
         * on a failed seek instead of treating labels as the next header. */
        if (skip > INT32_MAX || (skip && fseek(file, skip, SEEK_CUR))) return empty;
    }
    /* Running out of sections without finding sound leaves the badge blank. */
    return empty;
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
        unsigned int ch = little_short(data + i);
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
        unsigned int title = little_short(h), author = little_short(h + 2);
        /* Bound both strings before moving the file cursor. */
        return title + author <= left - 10 && asf_text(file, title, tags->title) &&
               asf_text(file, author, tags->artist);
    }
    /* The named object begins with the number of key/value records. */
    if (left < 2 || fread(h, 1, 2, file) != 2) return 0;
    unsigned int count = little_short(h);
    left -= 2;
    /* Cap the work for a corrupt list. Normal albums have a few keys. */
    if (count > 256) return 0;
    /* Read one name and value per pass. Each consumes six header bytes
     * plus its two declared lengths. Stop after the last record. */
    for (unsigned int i = 0; i < count; ++i) {
        char key[96]; /* Only the name lives here. Pictures can stay on disk. */
        /* Two name-length bytes and four value-header bytes must fit. */
        if (left < 6 || fread(h, 1, 2, file) != 2) return 0;
        unsigned int name = little_short(h);
        /* Reject a name extending into the next object. */
        if (name > left - 6 || !asf_text(file, name, key) || fread(h, 1, 4, file) != 4) return 0;
        left -= 6 + name;
        unsigned int size = little_short(h + 2);
        /* A value can never borrow bytes from the following object. */
        if (size > left) return 0;
        left -= size;
        char *field = NULL;
        /* Only type zero is text. Use album artist only as a fallback. */
        if (little_short(h) == 0) {
            /* Match known keys without guessing what a binary field means. */
            if (!strcasecmp(key, "WM/AlbumTitle")) field = tags->album;
            /* Use a named title when the fixed section was missing or shorter. */
            else if (!strcasecmp(key, "Title")) field = tags->title;
            /* Prefer a track performer over the album-wide credit. */
            else if (!strcasecmp(key, "Author")) field = tags->artist;
            /* Inspection keeps both credits. Playback needs just a fallback. */
            else if (!strcasecmp(key, "WM/AlbumArtist"))
                field = tags->credits ? tags->credits->album_artist : !tags->artist[0] ? tags->artist : NULL;
            /* These optional text descriptors use the same bounded UTF-16 reader. */
            else if (tags->credits) {
                /* Pick one destination, leaving unrecognized names for the skip below. */
                if (!strcasecmp(key, "WM/Composer")) field = tags->credits->composer;
                /* Keep genre text as written, including multiple styles. */
                else if (!strcasecmp(key, "WM/Genre")) field = tags->credits->genre;
                /* Preserve a date even when only the year is available. */
                else if (!strcasecmp(key, "WM/Year") || !strcasecmp(key, "date")) field = tags->credits->date;
                /* Text numbers can include a total such as 4/12. */
                else if (!strcasecmp(key, "WM/TrackNumber")) field = tags->credits->track;
                /* PartOfSet names the disc within a box set. */
                else if (!strcasecmp(key, "WM/PartOfSet")) field = tags->credits->disc;
                /* Description is the free-form note beside the song. */
                else if (!strcasecmp(key, "Description")) field = tags->credits->comment;
            }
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
 * signatures and use the stream identifier to distinguish native v2 from
 * Voice, Pro or v1 music sent to the fallback. A stored play time
 * includes a startup delay called preroll. Subtract that delay to show
 * the duration the listener expects. No track list or PC file is needed.
 *
 * @param file Private stream opened at byte zero by the caller.
 * @param tags Optional destination for Now Playing. NULL skips credit objects.
 *        Initialize tags->credits to NULL or lend a cleared SongCredits for this call.
 * @return Verified rate and estimated stereo pairs, or zeroes on failure.
 */
AudioHeader audio_wma(FILE *file, AudioTags *tags) {
    AudioFormat fallback = AUDIO_UNKNOWN; /* Zero preserves the native WMA v2 route. */
    unsigned int mono = 0; /* Only the stream description establishes channels. */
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
    if (tags) *tags = (AudioTags){.credits = tags->credits};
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
                little_short(h + 48) != 1 || audio_little_word(h + 40) < 18 ||
                audio_little_word(h + 40) > size - 54) return empty;
            unsigned int type = little_short(h + 54), channels = little_short(h + 56);
            /* WMA v2 is still a firmware job. Only accept the stereo
             * block sizes and sample precision that its buffers can hold. */
            if (type == 0x161) {
                /* Malformed v2 data must never be retried with another decoder. */
                if (channels != 2 || !little_short(h + 66) || little_short(h + 66) > 8192 ||
                    little_short(h + 68) != 16) return empty;
            } else {
                /* WAVE identifiers 160 and 162 (hex) mean v1 and Pro.
                 * Voice is 0x0a. Lossless (163) has no decoder here. */
                if (!channels || channels > 2 || (type != 0x160 && type != 0x162 && type != 10)) return empty;
                fallback = type == 0x160 ? AUDIO_WMA1 : type == 0x162 ? AUDIO_WMAPRO : AUDIO_WMAVOICE;
                mono = channels == 1;
            }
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
    return (AudioHeader){rate, (ms * rate + 500) / 1000, fallback, 0, mono};
}

/**
 * @brief Check one seven-byte ADTS header and find the compressed length.
 *
 * ADTS puts a short description before every AAC packet. For a 417-byte
 * frame with no checksum, the music occupies the last 410 bytes. The
 * selected decoder receives those bytes alone. One LC, Main or LTP
 * block carries 1,024 instants of sound in either mono or stereo.
 * The two profile bits tell the worker which decoder can read it.
 *
 * @verbatim
 * byte 0    1        2        3        4        5        6
 * 11111111  1111M00P AArrrrXC CCxxxxLL LLLLLLLL LLLxxxxx xxxxxx00
 * AA 00 Main, 01 LC, 10 SSR (unverified here), 11 MPEG-4 LTP
 * M MPEG version   P no checksum   r speed   C channels   L total bytes
 * x fields that do not change where this packet starts or ends
 * @endverbatim
 *
 * @param h Seven readable bytes before the payload.
 * @param size Destination for the payload length, valid only on success.
 * @param profile Receives the matching codec identifier on success.
 * @return Core rate in Hz, including provisional 22,050 or 24,000 for HE, or zero for an unsupported or damaged header.
 */
static unsigned int adts_rate(const unsigned char *h, unsigned int *size, AudioFormat *profile) {
    /* Require twelve sync bits, layer zero and one raw block. Two
     * blocks would advance the playback clock by twice our estimate. */
    if (h[0] != 255 || (h[1] & 0xf6) != 0xf0 || (h[6] & 3)) return 0;
    unsigned int type = h[2] >> 6; /* ADTS stores the object type minus one. */
    /* SSR needs a separate synthesis check. Type 3 is reserved when
     * byte one's bit 3 indicates MPEG-2. Only MPEG-4 uses 3 for LTP. */
    if (type == 2 || (type == 3 && (h[1] & 8))) return 0;
    /* Join the last bit of byte 2 with the first two of byte 3.
     * For mono, 0 followed by 01 makes 1. Stereo uses 0 then 10. */
    unsigned int channels = ((h[2] & 1) << 2) | (h[3] >> 6);
    unsigned int speed = (h[2] >> 2) & 15; /* Index 4 is 44.1 kHz, 3 is 48 kHz. */
    /* Zero would require a separate channel description. More than
     * two channels would require mixing before speaker output. */
    int half = type == 1 && (speed == 6 || speed == 7);
    /* Only LC can hide an HE extension. Do not promote a low-rate Main
     * or LTP recording just because its clock can be doubled. */
    if ((channels != 1 && channels != 2) || (!half && speed != 3 && speed != 4)) return 0;
    unsigned int total = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);
    unsigned int header = h[1] & 1 ? 7 : 9; /* Optional two-byte CRC follows. */
    /* Reject zero audio and oversized frames before writing to the module. */
    if (total <= header || total - header > AAC_PACKET_BYTES) return 0;
    *size = total - header;
    /* Only LC stays on the PSP hardware path. Main and LTP use the
     * same raw blocks as the existing FAAD2 adapter for M4A songs. */
    *profile = type == 0 ? AUDIO_AAC_MAIN : type == 3 ? AUDIO_AAC_LTP : AUDIO_ADTS;
    /* Pass half rates only to the first packet check or to compare
     * with a previously verified HE stream during playback. */
    if (half) return speed == 7 ? 22050 : 24000;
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
 * @param expected First probe result borrowed from the audio worker.
 * @param packet Module input row, or NULL while seeking.
 * @return Compressed bytes, zero on a clean end, -1 on a malformed frame.
 */
int adts_packet(FILE *file, const AudioHeader *expected, unsigned char *packet) {
    unsigned char h[7], crc[2]; /* Only the fixed seven bytes are mandatory. */
    size_t got = fread(h, 1, sizeof(h), file);
    /* Ending exactly between frames is the only normal end of an ADTS song. */
    if (!got && feof(file) && !ferror(file)) return 0;
    unsigned int size;
    AudioFormat profile; /* Valid only after the header gives a positive rate. */
    /* The ADTS fields describe the stored LC core. For example,
     * Biri-Biri is 24 kHz mono here and 48 kHz stereo at the speakers. */
    int he = expected->codec == AUDIO_HE1 || expected->codec == AUDIO_HE2;
    unsigned int core = he ? expected->rate / 2 : expected->rate;
    int mono = expected->mono || expected->codec == AUDIO_HE2;
    /* Even a skipped packet must agree with the open decoder. Test the
     * length first so a truncated header cannot expose unread bytes. */
    if (got != sizeof(h) || !core ||
        adts_rate(h, &size, &profile) != core || profile != (he ? AUDIO_ADTS : expected->codec) ||
        ((h[3] >> 6) == 1) != mono) return -1;
    /* When protection is present, skip the checksum. It is not sound. */
    if (!(h[1] & 1) && fread(crc, 1, 2, file) != 2) return -1;
    unsigned char discard[AAC_PACKET_BYTES]; /* Temporary on the worker stack. */
    /* Read exactly the advertised bytes. A short read invalidates the song. */
    if (fread(packet ? packet : discard, 1, size, file) != size) return -1;
    /* The decoder can inspect the whole window. Clear the unused end only
     * when a decoder will receive this packet. Skipped data stays private. */
    if (packet) memset(packet + size, 0, AAC_PACKET_BYTES - size);
    /* A positive count advances the caller by one packet, 2,048 pairs for HE or 1,024 otherwise. */
    return size;
}

/**
 * @brief Find the music rate and optionally the beginning of its credits.
 *
 * An Ogg file stores small groups of bytes called pages. Music and video
 * can take turns. Each page repeats a number called the serial so we can
 * follow just the music. Browse reads a 47-byte page for ordinary Opus
 * or 58 bytes for Vorbis. The song name never chooses the decoder.
 *
 * @verbatim
 *   [0,27) fixed header    [27,27+N) lengths     remaining bytes
 *   flags at 5             N from byte 26       sum of the lengths
 *   serial at 14           255,12,90            267 bytes then 90
 * @endverbatim
 *
 * @param file Borrowed stream at its start, never shared with the decoder.
 * @param comments Optional destination for the stream number and packet size.
 * @return Codec, clock and any Opus source rate, or zeroes without supported music.
 */
AudioHeader audio_ogg(FILE *file, OggComments *comments) {
    AudioHeader music = {0}; /* A zero rate means we still need the first music page. */
    unsigned char page[27], lengths[255], id[30]; /* Enough for either identification packet. */
    /* Each pass consumes one page. Limit work on broken files or many
     * unrelated streams. A late comment can cost tags, never a known rate. */
    for (int i = 0; i < 32; ++i) {
        /* Without a complete header and table there is no safe next offset. */
        if (fread(page, 1, sizeof(page), file) != sizeof(page) ||
            memcmp(page, "OggS", 4) || page[4] || (page[5] & ~7) ||
            fread(lengths, 1, page[26], file) != page[26]) break;
        unsigned int bytes = 0; /* At most 255 pieces of 255 bytes each. */
        unsigned int first = 0; /* Count only the first packet for the tag reader. */
        /* Add one piece per step. A length below 255 ends the packet.
         * Still count all following pieces so we can skip an entire video page. */
        for (int piece = 0; piece < page[26]; ++piece) {
            bytes += lengths[piece];
            /* For piece 2, only 510 means both earlier pieces were full.
             * Even a zero-length packet breaks that equality. */
            if (first == 255u * piece) first += lengths[piece];
        }
        unsigned int serial = audio_little_word(page + 14);
        /* All opening pages precede ordinary data. Bit 1 (value 2)
         * marks an opening page. Stop probing a video-only file early. */
        if (!music.rate && !(page[5] & 2)) break;
        /* A common mono or stereo OpusHead is 19 bytes. A Vorbis
         * identification packet takes 30. Both start on their own page. */
        if (!music.rate && page[5] == 2 && page[26] == 1 && (bytes == 19 || bytes == 30)) {
            /* An incomplete packet cannot supply a reliable rate. */
            if (fread(id, 1, bytes, file) != bytes) break;
            unsigned int skip = 0; /* Vorbis counts only audible pairs. */
            /* Opus stores the encoder's input rate too. Use the decoder's
             * 48 kHz clock even for a song originally recorded at 44.1 kHz. */
            if (bytes == 19 && !memcmp(id, "OpusHead", 8)) {
                /* Version 1 and mapping family zero describe a single
                 * mono or stereo stream. Other layouts need routing. */
                if (id[8] != 1 || (id[9] != 1 && id[9] != 2) || id[18]) break;
                skip = id[10] | (id[11] << 8);
                /* In OpusHead bytes 12..15, 44 AC 00 00 means 44,100 Hz.
                 * Save it for the label without changing the clock above. */
                /* Byte 9 counts channels even when the source rate is
                 * unspecified. Only the mono layout needs a label. */
                music = (AudioHeader){48000, 0, AUDIO_OPUS, audio_little_word(id + 12), id[9] == 1};
            } else if (bytes == 30 && id[0] == 1 && !memcmp(id + 1, "vorbis", 6)) {
                /* For Vorbis, bytes 12 through 15 give the real speed. */
                unsigned int rate = audio_little_word(id + 12);
                /* Require version zero, stereo and the framing bit. */
                if (audio_little_word(id + 7) || id[11] != 2 || !(id[29] & 1) ||
                    (rate != 44100 && rate != 48000)) break;
                music = (AudioHeader){rate, 0, AUDIO_VORBIS};
            } else {
                /* A video header of the same length was already consumed. */
                continue;
            }
            /* Browse has its answer. It never scans ahead for comments. */
            if (!comments) return music;
            *comments = (OggComments){serial, 0, skip};
            continue; /* The next page may belong to another stream. */
        }
        /* A known rate means Now Playing supplied a destination. Stop
         * at the first following page of this stream. Flags zero means
         * a fresh packet, with no continuation from an earlier page. */
        if (music.rate && serial == comments->serial) {
            /* Without a fresh packet leave the default filename in place. */
            if (!page[5]) comments->bytes = first;
            break;
        }
        /* Skip a foreign payload without allocating space for a video
         * frame. A seek failure ends this search at the last valid page. */
        if (fseek(file, bytes, SEEK_CUR)) break;
    }
    /* An incomplete comment does not invalidate an earlier identification. */
    return music;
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
 * @return Header numbers, or a zero rate when no usable header was
 *         found. Known incompatible layouts also set AUDIO_UNSUPPORTED.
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
    if (format == AUDIO_AAC) return m4a_header(file, NULL, NULL, NULL);
    /* WAV has a variable number of sections before its audio. */
    if (format == AUDIO_WAV) return audio_wave(file, NULL);
    unsigned char h[42]; /* Four signature bytes, four block bytes and all 34 STREAMINFO bytes. */
    AudioHeader empty = {0};
    /* Known raw streams can show a rate without borrowing FFmpeg's heap.
     * Parse familiar headers here. Other layouts leave
     * unverified fields empty and go through the shared reader on Play. */
    if (audio_uses_ffmpeg(format)) {
        /* These fixed prefixes cover the rates in the comparison album. */
        if (fread(h, 1, 32, file) != 32) return empty;
        /* WavPack stores total pairs at byte 12 and a rate index in
         * flag bits 23..26. All ones means an unknown total length. */
        if (format == AUDIO_WV && !memcmp(h, "wvpk", 4)) {
            unsigned int flags = audio_little_word(h + 24), index = (flags >> 23) & 15;
            unsigned int pairs = audio_little_word(h + 12);
            return (AudioHeader){index == 9 ? 44100 : index == 10 ? 48000 : 0,
                                 pairs == UINT32_MAX ? 0 : pairs, .mono = !!(flags & 4)};
        }
        /* TTA stores channels at byte six, then bit depth, Hz and sample count. */
        if (format == AUDIO_TTA && !memcmp(h, "TTA1", 4))
            return (AudioHeader){audio_little_word(h + 10), audio_little_word(h + 14),
                                 .mono = little_short(h + 6) == 1};
        /* For MPEG-1 Layer II the high four bits in byte two choose
         * kilobits per second. The next two choose the sample clock. */
        if (format == AUDIO_MP2 && h[0] == 255 && (h[1] & 254) == 252) {
            static const unsigned short kbps[] = {0,32,48,56,64,80,96,112,128,160,192,224,256,320,384,0};
            unsigned int index = (h[2] >> 2) & 3, speed = kbps[h[2] >> 4];
            /* Free format and other clocks need a more detailed parser. */
            if (!speed || index > 1 || fseek(file, 0, SEEK_END)) return empty;
            long size = ftell(file);
            unsigned int hz = index ? 48000 : 44100;
            /* Eight bits per byte divided by 1,000 gives a factor of 1/125. */
            if (size <= 0) return empty;
            return (AudioHeader){hz, (uint64_t)size * hz / (125 * speed), .mono = (h[3] >> 6) == 3};
        }
        /* AC-3 frame size codes come in pairs. At 48k each frame of
         * 1,536 pairs lasts 32 ms. For example 192 kb/s means 768 bytes.
         * At 44.1k the padding bit adds one 16-bit word to some frames. */
        if (format != AUDIO_AC3 || h[0] != 11 || h[1] != 119 || h[5] >> 3 > 8 ||
            (h[4] >> 6) > 1 || (h[4] & 63) > 37 || fseek(file, 0, SEEK_END)) return empty;
        static const unsigned short rates[] = {32,40,48,56,64,80,96,112,128,160,
                                                192,224,256,320,384,448,512,576,640};
        unsigned int speed = rates[(h[4] & 63) >> 1];
        unsigned int hz = h[4] & 64 ? 44100 : 48000;
        unsigned int bytes = hz == 48000 ? 4 * speed : 2 * (320 * speed / 147 + (h[4] & 1));
        long size = ftell(file);
        /* The old decoder can conceal missing data. Reject a short first
         * frame and incomplete fixed-length tracks before it can do so. */
        if (size < (long)bytes || (hz == 48000 && size % bytes)) return empty;
        return (AudioHeader){hz, (uint64_t)size * hz / (125 * speed), .mono = (h[6] >> 5) == 1};
    }
    /* Browse stops as soon as we know the rate. Only the chosen song
     * needs a second search for the page that contains its credits. */
    if (format == AUDIO_CONTAINER) {
        /* Read the actual container marker. A renamed file must go
         * through the same reader here and on the playback thread. */
        if (matroska_candidate(file)) return matroska_header(file, NULL, NULL);
        return audio_ogg(file, NULL);
    }
    /* FLAC packs speed and sample count into a shared eight-byte field. */
    if (format == AUDIO_FLAC) {
        /* A partial STREAMINFO cannot confirm a song. Bit 7 of the
         * block type marks the final metadata block, so ignore it. */
        if (fread(h, 1, sizeof(h), file) != sizeof(h) || memcmp(h, "fLaC", 4) ||
            (h[4] & 127) || h[5] || h[6] || h[7] != 34) return empty;
        /* Block sizes put the high byte first. 12 00 in hexadecimal
         * means 18 × 256 = 4,608 samples in each channel. */
        unsigned int minimum = h[8] << 8 | h[9];
        unsigned int maximum = h[10] << 8 | h[11];
        /* STREAMINFO packs the fields across byte boundaries.
         *
         * [18,20)    byte 20     byte 21     [22,26)
         * 16 R bits  RRRR CCCD   DDDD NNNN   32 N bits
         *
         * R is the rate. C and D store one less than the real channel
         * count and depth. For 24-bit stereo they contain 1 and 23.
         * N counts instants of sound, independent of channel count. */
        unsigned int rate = h[18] << 12 | h[19] << 4 | h[20] >> 4;
        unsigned int channels = ((h[20] >> 1) & 7) + 1;
        unsigned int bits = (((h[20] & 1) << 4) | (h[21] >> 4)) + 1;
        /* Use the same limits as the decoder even if playback has not
         * started. A 96 kHz track is still music. Keep the refusal
         * separate from the short read above so the listener can tell. */
        if (!flac_format_supported(rate, channels, bits, minimum, maximum))
            return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
        /* Start with the four high bits of the 36-bit sample count. */
        unsigned long long count = h[21] & 15;
        /* Each byte contributes eight more bits, ending just before the MD5. */
        for (int i = 22; i < 26; ++i) count = count << 8 | h[i];
        /* A mono FLAC will fill both speaker slots from one sample.
         * Remember the original layout before that duplication. */
        return (AudioHeader){rate, count, .mono = channels == 1};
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
        AudioFormat profile; /* The filename describes the wrapper only. */
        unsigned int rate = adts_rate(h, &size, &profile);
        /* No valid header means neither output parameter can be used. */
        if (!rate) return empty;
        unsigned int mono = (h[3] >> 6) == 1; /* Layout before stereo reconstruction. */
        /* Ordinary LC needs no second read. Half-rate LC requires
         * evidence in the compressed packet after the optional checksum. */
        if (rate == 22050 || rate == 24000) {
            long start = first + ((h[1] & 1) ? 7 : 9);
            /* A failed seek or read must leave this file eligible for retry. */
            if (fseek(file, start, SEEK_SET)) return empty;
            profile = aac_implicit(file, size, rate * 2, mono);
            /* A short read cannot establish a permanent format limitation. */
            if (profile == AUDIO_UNKNOWN) return empty;
            /* An unverified extension must never double a plain LC clock. */
            if (profile == AUDIO_UNSUPPORTED) return (AudioHeader){.codec = profile};
            rate *= 2;
            /* The single compressed channel in v2 becomes two different ears. */
            if (profile == AUDIO_HE2) mono = 0;
        }
        /* Restore the very first header so the decoder gets its settings. */
        if (fseek(file, first, SEEK_SET)) return empty;
        /* No duration table here. Keep the clock and verified output layout. */
        return (AudioHeader){rate, 0, .codec = profile, .mono = mono};
    }
    /* A Layer III frame starts with eleven one bits. Version bits
     * 10 or 00 identify MPEG-2 or 2.5. Our MP3 reader expects MPEG-1.
     * Ignore the checksum bit and reject reserved rate and bitrate
     * fields as evidence, since ordinary tag padding is not a song. */
    if (h[0] == 255 && ((h[1] & 254) == 0xf2 || (h[1] & 254) == 0xe2) &&
        (h[2] & 12) != 12 && (h[2] >> 4) != 15)
        return (AudioHeader){.codec = AUDIO_UNSUPPORTED};
    /* Require MPEG-1 Layer III. The last bit only signals a checksum. */
    if (h[0] != 255 || (h[1] & 254) != 250) return empty;
    /* Bits 3 and 2 select the rate. Index three is reserved. */
    static const unsigned int rates[] = {44100, 48000, 32000, 0};
    unsigned int rate = rates[(h[2] >> 2) & 3];
    /* In MP3 the top two bits of byte 3 give the channel mode.
     * Only binary 11 is mono. Joint stereo still carries two ears.
     * A reserved speed leaves every header-derived badge blank. */
    if (!rate) return empty;
    return (AudioHeader){rate, 0, .mono = (h[3] >> 6) == 3};
}
