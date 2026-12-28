/**
 * @file ogg.c
 * @brief Turn a stereo Vorbis song into sound when the listener presses Play.
 *
 * An MKA, MKV or WebM stores music in blocks. Read those packets
 * directly with libvorbis. Ordinary Ogg files keep the libvorbisfile
 * reader, including its built-in seek. Both feed the same speaker banks.
 * Browse finds the music header without loading this module. On Play the
 * audio worker loads ogg.prx and receives vorbis_command(). libvorbisfile uses
 * the CPU to unpack the file directly into the player's next sound buffer.
 * A pause leaves the file open. Closing releases the recording and a later
 * module stop gives the code and its private memory back to the PSP.
 *
 * For OGV, libvorbisfile follows the music past interleaved video pages.
 * No video decoder or frame buffer is needed. All reads run on the one
 * audio worker. Ogg can carry Opus or several recordings joined together.
 * Accept only one Vorbis stream to keep the output format constant.
 */
#include "audio/codec.h"
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include "audio/matroska.h"
#include <vorbis/vorbisfile.h>

/* A normal user module needs no kernel privileges. Its private heap is
 * capped at 1,024 KiB (one MiB) and returned on module stop. */
PSP_MODULE_INFO("YAPMPVorbis", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(1024);

/* A PRX started without main must start and stop its own C file and
 * memory services. These are the same SDK hooks used by the FLAC reader. */
extern void __libcglue_init(int argc, char *argv[]);
extern void __libcglue_deinit(void);

/* libvorbisfile keeps the file, compressed packets and decode position together.
 * Only a successful open transfers cleanup to ov_clear(). */
static OggVorbis_File song;
static int opened;
static ogg_int64_t remaining; /* Stereo pairs still owed by the last page. */

/* Only a Matroska or WebM song needs these. Keep the file, the three
 * startup headers and the most recent compressed packet in the PRX heap.
 * The DSP state holds the decoder's overlap between packets. A block
 * supplies workspace for one packet. Neither belongs to the display. */
typedef struct movie_song {
    FILE *file;
    MatroskaStream stream;
    vorbis_info info;
    vorbis_comment comments;
    vorbis_dsp_state dsp;
    vorbis_block block;
    int ready; /* Clear the DSP and block only after successful initialization. */
    int64_t sequence; /* Vorbis numbers its packets from the first header. */
    uint64_t skip; /* Stereo pairs before the requested playback position. */
    unsigned char data[MKV_PACKET_LIMIT];
} MovieSong;
static MovieSong *movie; /* NULL during ordinary Ogg playback. */

/**
 * @brief Release one Matroska file, including a partially opened song.
 *
 * Start with the short-lived block because it borrows the longer-lived
 * decoder state. The headers can then go away, followed by the file.
 * Clearing the pointer makes a later Close harmless.
 */
static void movie_close(void) {
    /* No Matroska resources were acquired for a regular Ogg. */
    if (!movie) return;
    /* Header rejection can happen before the decoder workspace exists. */
    if (movie->ready) {
        vorbis_block_clear(&movie->block);
        vorbis_dsp_clear(&movie->dsp);
    }
    vorbis_comment_clear(&movie->comments);
    vorbis_info_clear(&movie->info);
    fclose(movie->file);
    free(movie);
    movie = NULL;
}

/**
 * @brief Turn the next Matroska payload into a packet libvorbis can read.
 *
 * The file uses Matroska timestamps. A value of -1 for the Ogg sample
 * position tells the decoder to derive overlap from the audio blocks.
 * The returned pointer lasts until the next packet or Close.
 *
 * @param packet Destination borrowed for this call.
 * @return Number of bytes, zero at the end or -1 for a broken block.
 */
static int movie_packet(ogg_packet *packet) {
    int bytes = matroska_packet(movie->file, &movie->stream, movie->data);
    /* A failed or empty read must never reuse the preceding packet. */
    if (bytes <= 0) return bytes;
    *packet = (ogg_packet){.packet = movie->data, .bytes = bytes,
        .b_o_s = movie->sequence == 0, .granulepos = -1, .packetno = movie->sequence};
    ++movie->sequence;
    return bytes;
}

/**
 * @brief Start a Vorbis decoder from the three headers stored beside a track.
 *
 * The first header sets channels and sample rate. The second describes
 * comments. The third tells the decoder how to reconstruct the music.
 * Unlike Ogg pages, Matroska supplies each of these packets separately.
 *
 * @param file Newly opened recording. This call takes ownership even on failure.
 * @param second Saved whole seconds to skip before the first audible pair.
 * @return Validated rate in Hz or -1. The caller closes any partial decoder.
 */
static int movie_open(FILE *file, unsigned int second) {
    movie = calloc(1, sizeof(*movie));
    /* Before the allocation succeeds Close has no way to find the file. */
    if (!movie) {
        fclose(file);
        return -1;
    }
    movie->file = file;
    vorbis_info_init(&movie->info);
    vorbis_comment_init(&movie->comments);
    AudioHeader header = matroska_header(file, NULL, &movie->stream);
    /* The file can change after the player chose this module. Never
     * send packets for an Opus track to the Vorbis decoder. */
    if (header.codec != AUDIO_VORBIS || !header.rate) return -1;
    ogg_packet packet;
    /* A missing or invalid header prevents every later decoding step. */
    for (int i = 0; i < 3; ++i) {
        /* Consume this header before the next read reuses its bytes. */
        if (movie_packet(&packet) <= 0 ||
            vorbis_synthesis_headerin(&movie->info, &movie->comments, &packet)) return -1;
    }
    /* Both the container reader and the actual decoder must agree. */
    if (movie->info.channels != 2 || movie->info.rate != header.rate ||
        vorbis_synthesis_init(&movie->dsp, &movie->info)) return -1;
    /* A failed block has no workspace to clear, but the DSP is live. */
    if (vorbis_block_init(&movie->dsp, &movie->block)) {
        vorbis_dsp_clear(&movie->dsp);
        return -1;
    }
    movie->ready = 1;
    movie->skip = (uint64_t)second * header.rate;
    return header.rate;
}

/**
 * @brief Decode the next packet, counting past a saved position cheaply.
 *
 * Adjacent Vorbis blocks overlap. Two 2,048-sample blocks produce
 * (2,048 + 2,048) / 4 = 1,024 new pairs. While seeking, inspect sizes
 * without reconstructing unused music. Decode the last skipped packet
 * to supply the overlap needed by the first audible one.
 *
 * @return One when another block was submitted, zero at end or -1 on error.
 */
static int movie_decode(void) {
    ogg_packet packet;
    long previous = 0; /* The first block primes the overlap and produces no pairs. */
    /* Each pass consumes a packet. Stop at the first block needed by
     * the decoder, a damaged packet or the end of the recording. */
    for (;;) {
        int bytes = movie_packet(&packet);
        /* Reaching the end before the bookmark is a failed seek. */
        if (bytes <= 0) return movie->skip ? -1 : bytes;
        /* The largest legal Vorbis block is 8,192 samples. Keeping
         * 4,096 pairs in hand prevents a skipped overlap from crossing
         * the target. Only the first call after Open can take this path. */
        if (previous || movie->skip > 4096) {
            long size = vorbis_packet_blocksize(&movie->info, &packet);
            /* Invalid mode bits mean there is no reliable time to resume. */
            if (size <= 0 || size > 8192) return -1;
            /* No preceding block means no samples to count yet. */
            if (previous) movie->skip -= (previous + size) / 4;
            previous = size;
            /* Leave the first overlap to the decoder once close enough. */
            if (movie->skip > 4096) continue;
        }
        /* Only a successfully reconstructed block may enter the overlap
         * buffer. A bad block stops playback instead of advancing songs. */
        if (vorbis_synthesis(&movie->block, &packet) ||
            vorbis_synthesis_blockin(&movie->dsp, &movie->block)) return -1;
        return 1;
    }
}

/**
 * @brief Interleave the decoder's left and right channels for PSP output.
 *
 * A channel sample of 0.5 becomes 16,384. Limit peaks before the
 * conversion so a loud positive value cannot wrap into a negative click.
 * The decoder keeps any extra samples ready for the next speaker buffer.
 *
 * @param output Borrowed space for CODEC_PAIRS left and right samples.
 * @return Stereo pairs produced, zero after the last pair or -1 on failure.
 */
static int movie_read(int16_t *output) {
    int filled = 0;
    /* Each pass consumes samples or requests the next compressed packet.
     * Stop at one full bank. A short final bank is also valid. */
    while (filled < CODEC_PAIRS) {
        float **pcm; /* Borrow both channel pointers until synthesis_read. */
        int count = vorbis_synthesis_pcmout(&movie->dsp, &pcm);
        /* No remaining samples means the decoder needs another packet. */
        if (!count) {
            int result = movie_decode();
            /* On normal end return the final partial bank once. */
            if (result <= 0) return result < 0 ? -1 : filled;
            continue; /* Recheck how many pairs the new block supplied. */
        }
        /* Invalid decoder state cannot safely supply channel pointers. */
        if (count < 0) return -1;
        /* Discard only the remaining fraction of a saved position. */
        if (movie->skip) {
            /* A bookmark inside this block leaves the rest audible. */
            if (movie->skip < (uint64_t)count) count = (int)movie->skip;
            movie->skip -= count;
        } else {
            /* Cap the transfer at the empty part of this PSP bank. */
            if (count > CODEC_PAIRS - filled) count = CODEC_PAIRS - filled;
            /* Each pair advances the output by two signed 16-bit values. */
            for (int i = 0; i < count; ++i) {
                /* Write the left channel first, then its matching right. */
                for (int ch = 0; ch < 2; ++ch) {
                    float value = pcm[ch][i] * 32768.0f;
                    output[2 * (filled + i) + ch] = value > 32767 ? 32767 :
                        value < -32768 ? -32768 : (int16_t)value;
                }
            }
            filled += count;
        }
        /* Tell the decoder exactly how many pairs we consumed. */
        if (vorbis_synthesis_read(&movie->dsp, count)) return -1;
    }
    return filled;
}

/**
 * @brief Check one recording and seek to its saved playback time.
 *
 * A bookmark at five seconds in a 48 kHz file means pair 240,000.
 * For Ogg, libvorbisfile seeks to that pair directly. For Matroska,
 * the first read counts past earlier packets. The worker will issue
 * Close even after a failed open, so one reader at most owns the file.
 *
 * @param path Absolute name borrowed for the duration of this call.
 * @param second Whole seconds, zero to start at the beginning.
 * @return Pairs per second, or -1 when playback cannot start.
 */
static int vorbis_open(const char *path, unsigned int second) {
    FILE *file = fopen(path, "rb");
    /* A missing file leaves both readers closed. */
    if (!file) return -1;
    /* The actual container chooses the reader. A partial Matroska open
     * still owns resources, so close them before returning an error. */
    if (matroska_candidate(file)) {
        int rate = movie_open(file, second);
        /* A rejected track can still own a file and setup data. */
        if (rate < 0) movie_close();
        /* Only a live decoder may service a later Read request. */
        else opened = 1;
        return rate;
    }
    /* Only a successful ov_open transfers ownership to libvorbisfile. */
    if (ov_open(file, &song, NULL, 0) < 0) {
        fclose(file);
        return -1;
    }
    opened = 1;
    vorbis_info *info = ov_info(&song, 0);
    /* Our one PSP channel expects two signed samples per pair and one
     * fixed rate. Refuse chained files before submitting any sound. */
    if (!info || ov_streams(&song) != 1 || info->channels != 2 ||
        (info->rate != 44100 && info->rate != 48000)) return -1;
    int rate = info->rate;
    ogg_int64_t total = ov_pcm_total(&song, 0);
    /* Widen before multiplying so even a damaged bookmark cannot wrap
     * around to an apparently valid position near the beginning. */
    ogg_int64_t skip = (ogg_int64_t)second * rate;
    /* A missing end position or an empty remainder cannot start a song. */
    if (total <= skip) return -1;
    /* A fresh open already starts at zero. A failed seek must never
     * make a track silently restart at the wrong time. */
    if (skip && ov_pcm_seek(&song, skip) < 0) return -1;
    remaining = total - skip;
    return rate;
}

/**
 * @brief Fill one speaker buffer, joining short reads without inserting silence.
 *
 * libvorbisfile reports bytes. The player counts left and right pairs. If a
 * packet provides 512 bytes we have 128 pairs, so the next read starts
 * 512 bytes into the same buffer. Only the final block may be shorter.
 *
 * @param output Borrowed space for CODEC_PAIRS interleaved signed stereo pairs.
 * @return Real pairs produced, zero at the expected end, -1 for damaged audio.
 */
static int vorbis_read(int16_t *output) {
    /* Two 16-bit values occupy four bytes. The limit is at most 4,096
     * bytes, including when a long file has billions of pairs left. */
    int pairs = remaining < CODEC_PAIRS ? (int)remaining : CODEC_PAIRS;
    int bytes = 0;
    /* Each successful read shrinks the unfilled tail. With no pairs
     * left, skip the loop and report a normal end to the queue. */
    while (bytes < pairs * 4) {
        int stream = 0; /* Only the original stream, number zero, is valid. */
        /* Request little-endian (0), two-byte (2), signed (1)
         * samples. Those are the bytes the PSP speaker channel uses. */
        long got = ov_read(&song, (char *)output + bytes, pairs * 4 - bytes, 0, 2, 1, &stream);
        /* A hole, an early end or half a pair is a playback error.
         * Reporting zero here would skip to the next song by mistake. */
        if (got <= 0 || got % 4 || stream != 0) return -1;
        bytes += got;
    }
    remaining -= pairs;
    return pairs;
}

/**
 * @brief Perform one request from the audio worker using this module's data.
 *
 * The worker arrives with its own global pointer in the PSP's gp register.
 * Switch to the module's pointer so libvorbisfile can find its variables. Every
 * command returns through the same instruction that restores the caller's gp.
 *
 * @param command Open, read or close for the current recording.
 * @param path Borrowed filename for Open only.
 * @param second Whole seconds for Open only.
 * @param output Borrowed speaker bank for Read only.
 * @return Rate on Open, pairs on Read, zero on Close or -1 on failure.
 */
static int vorbis_command(CodecCommand command, const char *path,
                          unsigned int second, int16_t *output) {
    void *previous; /* Keep the caller's register until this command ends. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* A second open or a read without a song is invalid. */
    /* Never replace a file that the caller has yet to close. */
    if (command == CODEC_OPEN && !opened) {
        result = vorbis_open(path, second);
    } else if (command == CODEC_READ && opened) {
        /* Only a live track can fill a speaker bank. */
        result = movie ? movie_read(output) : vorbis_read(output);
    } else if (command == CODEC_CLOSE) {
        /* Exactly one reader owns the file. A rejected Open may
         * already have released everything, making Close a no-op. */
        if (movie) movie_close();
        /* An ordinary Ogg has no movie cursor but owns a libvorbisfile handle. */
        else if (opened) ov_clear(&song);
        opened = 0;
        result = 0;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}

/**
 * @brief Give a compatible player the address of the Vorbis reader.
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
    char *argv[] = {"ogg.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    *link->entry = vorbis_command;
    return 0;
}

/**
 * @brief Release the module's C runtime before returning its memory.
 *
 * The player must close the stream first. Otherwise libvorbisfile would still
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
    if (opened) return 1;
    __libcglue_deinit();
    return 0;
}
