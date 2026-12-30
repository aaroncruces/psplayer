/**
 * @file decoder.c
 * @brief Choose one decoder when you press Play or change songs.
 *
 * The audio worker opens a track, borrows blocks for the speaker and
 * closes the track after output drains. An MP3 needs Sony's services
 * and mp3.prx. The other formats use the common PCM reader. For example,
 * an M4A can contain Apple Lossless or AAC, so first inspect its header.
 * This file keeps only the route and three MP3 function addresses.
 * The large buffers live with the decoder that needs them.
 */
#include "decoder.h"
#include "pcm_reader.h"
#include <stdio.h>

/* CLOSED is also the initial state before anyone has pressed Play.
 * Only the audio thread changes the route or calls a borrowed address. */
static enum { CLOSED, PCM_OPEN, MP3_OPEN } stage;
static Mp3Decoder mp3; /* Valid from a successful load until release. */

/**
 * @brief Release the current song after the PSP stops using its samples.
 *
 * MP3 must give back the handle before its code and buffers go away.
 * Even if that close fails, try the remaining releases and report the
 * failure so the power manager does not request an unsafe suspend.
 *
 * @return One after cleanup or an idle close, zero on failed MP3 cleanup.
 */
int decoder_close(void) {
    int clean = 1; /* Closing an idle player is harmless. */
    /* PCM readers handle their own release and reuse decisions. */
    if (stage == PCM_OPEN) pcm_close();
    /* Only an open MP3 owns a callable close function. */
    if (stage == MP3_OPEN) {
        clean = mp3.close();
        mp3 = (Mp3Decoder){0};
        /* A refused unload must survive even if the file closed cleanly. */
        if (!pcm_release()) clean = 0;
    }
    stage = CLOSED;
    /* A second close cannot call the previous module again. */
    return clean;
}

/**
 * @brief Open the selected recording and return its speaker rate.
 *
 * Inspect ambiguous formats before loading code. The MP3 adapter owns
 * its file and both buffers. If the file is missing, release even the
 * successfully loaded module so the next song gets all its memory back.
 *
 * @param path Borrowed full filename, needed through this call.
 * @param second Requested playback time in whole seconds.
 * @param running Audio worker check for Stop during an MP3 bookmark scan.
 * @return Pairs per second or a negative failure as described in decoder.h.
 */
int decoder_open(const char *path, unsigned int second, DecoderRunning running) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    AudioFormat format = audio_format(path);
    /* A bookmark may point at a known but unplayable extension even
     * before the browser loads. Never feed an AIFF to the MP3 hardware. */
    if (format == AUDIO_UNSUPPORTED) return -1;
    /* Cross can start a song before Browse finishes its badges.
     * Inspect this worker's own file so a stale row cannot choose the
     * wrong module. Close it before the decoder opens its own stream. */
    if (format == AUDIO_CONTAINER || format == AUDIO_AAC || format == AUDIO_WMA ||
        format == AUDIO_AC3) {
        FILE *file = fopen(path, "rb");
        /* A missing file cannot provide a decoder choice. */
        if (!file) return -1;
        AudioHeader header = audio_probe(file, format);
        fclose(file);
        /* Reject a partial AC-3 frame before FFmpeg can turn it into
         * concealed audio and advance past the failed song. */
        if (format == AUDIO_AC3 && !header.rate) return -1;
        /* A shared extension can identify a dedicated reader or FFmpeg.
         * Keep AAC with its profile reader and WMA v2 on the hardware path. */
        if (format == AUDIO_CONTAINER || audio_uses_ffmpeg(header.codec)) format = header.codec;
        /* Unsupported Ogg streams must never fall through to MP3 startup. */
        if (format == AUDIO_UNKNOWN) return -1;
    }
    /* One FFmpeg module survives AC-3 to ALAC. The loader compares
     * module names before reusing it for the next software song. */
    int software = format == AUDIO_FLAC || format == AUDIO_VORBIS ||
                   format == AUDIO_OPUS || audio_uses_ffmpeg(format);
    /* Return that memory before a different playback path starts. */
    if (!software && !pcm_release()) return DECODER_RELEASE_ERROR;
    /* WAV already contains samples. Opus, Vorbis, FLAC and ATRAC1 use the CPU.
     * AAC chooses hardware or a private Main or v2 module. All bypass MP3 setup. */
    if (format == AUDIO_WAV || software || format == AUDIO_WMA ||
        format == AUDIO_AAC || format == AUDIO_ADTS || format == AUDIO_AT3 || format == AUDIO_AT1) {
        int speed = pcm_open(path, format, second);
        /* A failed reader has already cleaned up. Keep CLOSED for retry. */
        if (speed > 0) stage = PCM_OPEN;
        return speed;
    }
    /* Only MP3 may load Sony's streaming service. An unknown filename
     * cannot become a decoder request just by falling through. */
    if (format != AUDIO_MP3) return -1;
    int loaded = pcm_load_mp3(&mp3);
    /* Startup unwinds its own partial reservations on failure. */
    if (loaded < 0) return loaded;
    int rate = mp3.open(path, second, running);
    /* Only a live stream may receive a later read or close. */
    if (rate > 0) {
        stage = MP3_OPEN;
        return rate;
    }
    mp3 = (Mp3Decoder){0};
    /* Preserve a retry request only if the previous code is gone. */
    return pcm_release() ? rate : DECODER_RELEASE_ERROR;
}

/**
 * @brief Lend the worker the next row from the active decoder.
 *
 * A full MP3 block is 1,152 stereo pairs. A normal AAC block has 1,024.
 * Forward the actual count so the speaker never plays leftover samples.
 *
 * @param[out] samples Receives a borrowed row or NULL on an idle read.
 * @return Stereo pairs, zero for the end or a negative failure.
 */
int decoder_read(int16_t **samples) {
    *samples = NULL; /* A failed read cannot replay the preceding row. */
    /* The PCM reader selects the appropriate bank for its format. */
    if (stage == PCM_OPEN) return pcm_read(samples);
    /* MP3 returns the address written by the PSP itself. */
    if (stage == MP3_OPEN) return mp3.read(samples);
    /* Neither route is open, so there is no valid buffer to lend. */
    return -1;
}
