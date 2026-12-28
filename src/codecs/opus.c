/**
 * @file opus.c
 * @brief Play Opus music from an Ogg, Matroska or WebM file.
 *
 * Selecting an Opus song loads this user module on the audio thread.
 * The player's two speaker buffers each hold 1,024 stereo pairs.
 * A common Opus packet produces 960 pairs. Fill the last 64 from
 * the next packet and keep its other 896 for the following call.
 * This prevents a click at every packet boundary.
 *
 * libopusfile handles Ogg pages and seeking. For Matroska the shared
 * reader skips pictures and gives libopus one audio packet at a time.
 * Pause keeps that position. Close frees the one live decoder, even
 * after a failed Open. Module stop returns the private heap to the PSP.
 */
#include "audio/codec.h"
#include "audio/matroska.h"
#include <pspkernel.h>
#include <opus/opusfile.h>
#include <stdlib.h>
#include <string.h>

/* No kernel access. The heap limit applies only while this PRX is
 * loaded. Both the library and any packet storage come from this heap. */
PSP_MODULE_INFO("YAPMPOpus", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(1024);

/* A module without main starts and stops its own C runtime. */
extern void __libcglue_init(int argc, char *argv[]);
extern void __libcglue_deinit(void);

/* All positions count pairs at the output rate. At most 120 ms of
 * music can arrive in one compressed Opus packet.
 *
 *    packet bytes -> decoded[0 .. 5759 pairs] -> next speaker bank
 *                     | used | available |         1,024 pairs
 *                             ^ next     ^ count (excluded)
 */
enum { OPUS_RATE = 48000, PACKET_PAIRS = OPUS_RATE * 120 / 1000 };

typedef struct opus_movie {
    FILE *file;                    /* Open until Close, private to this worker. */
    MatroskaStream stream;         /* Next block and any grouped packets. */
    OpusDecoder *decoder;          /* Created only for a supported audio track. */
    uint64_t skip;                 /* Startup delay plus saved position in pairs. */
    int next, count;               /* Unread range [next, count) in decoded. */
    unsigned char packet[MKV_PACKET_LIMIT]; /* One compressed packet, reused each read. */
    int16_t decoded[2 * PACKET_PAIRS]; /* Interleaved left and right. */
} OpusMovie;

/* Only one of these pointers owns a song. A NULL pair means closed. */
static OggOpusFile *ogg;
static OpusMovie *movie;

/**
 * @brief Release the file and all per-song buffers before a switch.
 *
 * An unsuccessful open can leave just a file or a partially initialized
 * decoder. Check each acquired resource so the next song starts cleanly.
 */
static void opus_close_song(void) {
    /* libopusfile owns both the Ogg decoder and its opened file. */
    if (ogg) op_free(ogg);
    ogg = NULL;
    /* An Ogg song never allocates the Matroska packet area. */
    if (!movie) return;
    /* Header rejection happens before a decoder exists. */
    if (movie->decoder) opus_decoder_destroy(movie->decoder);
    fclose(movie->file);
    free(movie);
    movie = NULL;
}

/**
 * @brief Prepare the selected song, keeping a saved offset in audible samples.
 *
 * At 00:05 the listener wants pair 240,000. libopusfile already removes
 * the encoder delay. With raw Matroska packets, 312 lead-in pairs mean
 * dropping 240,312 decoded pairs. Apply the file's own signed gain once.
 *
 * @param path Absolute path borrowed for Open only.
 * @param second Saved whole seconds, zero for a fresh start.
 * @return 48,000 on success or -1. The command handler cleans up on failure.
 */
static int opus_open_song(const char *path, unsigned int second) {
    FILE *file = fopen(path, "rb");
    /* A removed song owns no resources and cannot start the speaker. */
    if (!file) return -1;
    uint64_t target = (uint64_t)second * OPUS_RATE;
    /* Matroska stores complete packets. The cursor survives until Close. */
    if (matroska_candidate(file)) {
        movie = calloc(1, sizeof(*movie));
        /* No owner exists to close the file if allocation failed. */
        if (!movie) {
            fclose(file);
            return -1;
        }
        movie->file = file;
        AudioHeader music = matroska_header(file, NULL, &movie->stream);
        /* A file replaced since Browse may now hold a different codec. */
        if (music.codec != AUDIO_OPUS || music.rate != OPUS_RATE) return -1;
        int error;
        movie->decoder = opus_decoder_create(OPUS_RATE, 2, &error);
        /* Both mono and stereo input use the same stereo speaker banks.
         * A failed decoder cannot accept the track's gain setting. */
        if (!movie->decoder || error != OPUS_OK ||
            opus_decoder_ctl(movie->decoder, OPUS_SET_GAIN(movie->stream.gain)) != OPUS_OK) return -1;
        movie->skip = target + movie->stream.skip;
        return OPUS_RATE;
    }
    /* libopusfile opens and keeps its own seekable file. Release the
     * short-lived probe first. Chained recordings need another clock. */
    fclose(file);
    ogg = op_open_file(path, NULL);
    /* Do not accept a non-Opus file or seek to an empty remainder. */
    if (!ogg || op_link_count(ogg) != 1 || op_pcm_total(ogg, 0) <= (int64_t)target) return -1;
    const OpusHead *head = op_head(ogg, 0);
    /* Support simple mono/stereo routing only, as in the badge probe. */
    if (!head || head->mapping_family || head->channel_count > 2) return -1;
    /* A fresh open is already at zero. A failed seek must never restart
     * a song at zero under a clock that says something else. */
    if (target && op_pcm_seek(ogg, target) < 0) return -1;
    return OPUS_RATE;
}

/**
 * @brief Provide the next audible Matroska samples, including after a seek.
 *
 * A bookmarked song may have thousands of earlier packets. Count their
 * lengths without decoding until at least 80 ms before the target. Decode
 * that lead-in to rebuild the sound history, then drop it. Matroska can
 * also mark silent samples to trim from the last packet of a block.
 *
 * @return One for available samples, zero for normal end, -1 for damage.
 */
static int opus_next_packet(void) {
    /* One pass consumes a packet. Stop at audible music, a broken
     * packet, or the end of the chosen audio stream. */
    for (;;) {
        int bytes = matroska_packet(movie->file, &movie->stream, movie->packet);
        /* Ending before a bookmark is a failed seek, never a request
         * to continue with the following song. */
        if (bytes <= 0) return movie->skip ? -1 : bytes;
        int pairs = opus_packet_get_nb_samples(movie->packet, bytes, OPUS_RATE);
        /* Refuse impossible lengths before indexing the sample array. */
        if (pairs <= 0 || pairs > PACKET_PAIRS) return -1;
        /* Padding belongs only to the last packet in a grouped block. */
        unsigned int trim = movie->stream.index == movie->stream.count ? movie->stream.trim : 0;
        /* A field longer than this packet cannot be applied safely. */
        if (trim > (unsigned int)pairs) return -1;
        int audible = pairs - (int)trim;
        /* Keep 3,840 pairs of history immediately before a bookmark.
         * Earlier packets affect only the remaining distance. */
        if (movie->skip >= (uint64_t)audible + OPUS_RATE * 80 / 1000) {
            movie->skip -= audible;
            continue;
        }
        /* Zero requests ordinary decoding, without packet loss recovery.
         * A short decode would make the next bookmark inaccurate. */
        if (opus_decode(movie->decoder, movie->packet, bytes, movie->decoded,
                        PACKET_PAIRS, 0) != pairs) return -1;
        /* A whole packet may be startup or seek history. Keep decoding
         * until at least one sample belongs in the speaker buffer. */
        if (movie->skip >= (uint64_t)audible) {
            movie->skip -= audible;
            continue;
        }
        movie->next = (int)movie->skip;
        movie->count = audible;
        movie->skip = 0;
        return 1;
    }
}

/**
 * @brief Join Opus packets into one continuous PSP speaker buffer.
 *
 * The PSP counts stereo pairs. libopusfile takes the number of writable
 * individual samples, twice the free pairs. It returns a count of pairs.
 * Both paths can give a short final bank, followed by zero on the next read.
 *
 * @param output Player-owned space for 1,024 pairs until this call returns.
 * @return Audible pairs written, zero at end, or -1 for a decode error.
 */
static int opus_read_song(int16_t *output) {
    int filled = 0;
    /* Each successful pass consumes samples and shrinks the empty tail. */
    while (filled < CODEC_PAIRS) {
        int room = CODEC_PAIRS - filled;
        /* Ogg owns its leftover samples and converts mono to stereo. */
        if (ogg) {
            int got = op_read_stereo(ogg, output + 2 * filled, 2 * room);
            /* A hole is a playback error. Only zero means a clean end. */
            if (got <= 0) return got < 0 ? -1 : filled;
            filled += got;
        } else {
            /* Refill only when even the last pair was already copied. */
            if (movie->next == movie->count) {
                int result = opus_next_packet();
                /* Preserve a partial final bank but never mask damage. */
                if (result <= 0) return result < 0 ? -1 : filled;
            }
            int take = movie->count - movie->next;
            /* Leave the unused part of a long packet for the next bank. */
            if (take > room) take = room;
            memcpy(output + 2 * filled, movie->decoded + 2 * movie->next,
                   2 * take * sizeof(*output));
            movie->next += take;
            filled += take;
        }
    }
    return filled;
}

/**
 * @brief Run a player request with this PSP module's global variables.
 *
 * The PSP uses register gp to locate module data. Save the caller's
 * register and restore it on the common return path even after a bad file.
 *
 * @param command Open, Read or Close issued by the audio worker.
 * @param path Borrowed filename on Open.
 * @param second Whole seconds on Open.
 * @param output Borrowed speaker bank on Read.
 * @return Output rate, pair count, zero for Close, or -1 for a rejected request.
 */
static int opus_command(CodecCommand command, const char *path,
                        unsigned int second, int16_t *output) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* Reject a second Open or Read before Open. */
    /* A paused song still owns its decoder. Close it before replacing it. */
    if (command == CODEC_OPEN && !ogg && !movie) {
        result = opus_open_song(path, second);
        /* Release partial startup state even if the caller retries. */
        if (result < 0) opus_close_song();
    } else if (command == CODEC_READ && (ogg || movie)) {
        /* A live reader can safely fill the borrowed buffer. */
        result = opus_read_song(output);
    } else if (command == CODEC_CLOSE) {
        /* A second Close after a rejected file is harmless. */
        opus_close_song();
        result = 0;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}

/**
 * @brief Give a compatible player the address of the Opus reader.
 *
 * The PSP copies the request. Its entry field still points into the
 * player, so writing through that address publishes the callable function.
 *
 * @param args Size of the startup message in bytes.
 * @param argp Borrowed copy of the player's CodecLink until startup returns.
 * @return Zero to stay loaded, one for an incompatible request.
 */
int module_start(SceSize args, void *argp) {
    CodecLink *link = argp;
    /* A wrong size or version means we cannot trust the destination. */
    if (args != sizeof(*link) || !link || link->version != CODEC_VERSION || !link->entry) return 1;
    char *argv[] = {"opus.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    *link->entry = opus_command;
    return 0;
}

/**
 * @brief Release the module's C runtime before returning its memory.
 *
 * The player must close the stream first. Otherwise the decoder would still
 * own buffers in the very heap we are about to release.
 *
 * @param args Unused stop message size.
 * @param argp Unused stop message.
 * @return One while busy, zero once safe to unload.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Refuse an early stop so the worker can still close the file. */
    if (ogg || movie) return 1;
    __libcglue_deinit();
    return 0;
}
