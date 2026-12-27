/**
 * @file audio_format.c
 * @brief Find a song's speed even when the title says nothing about it.
 *
 * The file worker reads a few bytes per song before displaying a folder.
 * The audio worker uses the same WAV rules on its own file. Both keep
 * their own positions and close their own files. A bad header leaves the
 * rate blank. Drawing a row never has to open the Memory Stick again.
 */
#include "audio_format.h"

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
    /* Without an extension none of our three readers has a claim. */
    if (!dot) return AUDIO_UNKNOWN;
    /* A zero comparison means the entire suffix matched, including its end. */
    if (!strcasecmp(dot, ".mp3")) return AUDIO_MP3;
    /* A FLAC needs decompression on the CPU. */
    if (!strcasecmp(dot, ".flac")) return AUDIO_FLAC;
    /* WAV still needs a check that its contents are plain stereo samples. */
    if (!strcasecmp(dot, ".wav")) return AUDIO_WAV;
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
    /* Ten bytes are enough for the optional MP3 tag header. */
    if (format != AUDIO_MP3 || fread(h, 1, 10, file) != 10) return empty;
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
        /* A failed jump or missing packet leaves no reliable rate. */
        if (fseek(file, skip, SEEK_CUR) || fread(h, 1, 4, file) != 4) return empty;
    }
    /* Require MPEG-1 Layer III. The last bit only signals a checksum. */
    if (h[0] != 255 || (h[1] & 254) != 250) return empty;
    /* Bits 3 and 2 select the rate. Index three is reserved. */
    static const unsigned int rates[] = {44100, 48000, 32000, 0};
    return (AudioHeader){rates[(h[2] >> 2) & 3], 0};
}
