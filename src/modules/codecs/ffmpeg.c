/**
 * @file ffmpeg.c
 * @brief Play several kinds of song through one on-demand PSP module.
 *
 * Switch from AC-3 to Apple Lossless. The player's audio thread closes
 * the first file, keeps ffmpeg.prx and asks it to open the second file.
 * libavformat splits each recording into packets, including raw WAV samples.
 * libavcodec selects the decoder from the contents and turns packets
 * into samples. The speaker always gets 1,024 pairs per full request.
 *
 * One worker owns all the storage below. Close returns the last packet
 * and song even when Open failed. Switching to a dedicated reader lets
 * the player unload the module and reclaim the heap. Browse never calls
 * this file. Use trusted local recordings with this legacy library.
 */
#include "audio/codec.h"
#include <pspkernel.h>
#include <libavformat/avformat.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

/* Only the active recording needs packet tables, decoder history and
 * file buffers. The heap is private to this PRX until module_stop. */
PSP_MODULE_INFO("YAPMPFFmpeg", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(2048);
extern void __libcglue_init(int argc, char *argv[]);
extern void __libcglue_deinit(void);

static AVFormatContext *song; /* Owns all stream descriptions and the file. */
static AVCodecContext *context; /* Borrowed from the single music stream. */
static AVPacket packet; /* Keep its original address until av_free_packet. */
static int offset; /* Bytes already decoded from this packet. */
static int rate; /* Pairs per second, fixed once the output channel opens. */
static unsigned int first, end; /* Unread interval in instants of sound. */

/* FFmpeg 0.8 asks for 192,000 bytes even for a short frame. A full
 * second of stereo 32-bit sound can occupy twice that. The union gives
 * each representation the same storage, outside the audio thread stack.
 *
 * AC-3    [0,1024) to bank A   [1024,1536) to first half of B
 * next    [0,512)  to rest of B [512,1536) to next bank A
 * ALAC    [0,1024) [1024,2048) [2048,3072) [3072,4096) four banks
 */
static union {
    /* A view of the same storage. Adding this member costs no extra RAM. */
    unsigned char bytes[AVCODEC_MAX_AUDIO_FRAME_SIZE * 2];
    int16_t pcm[AVCODEC_MAX_AUDIO_FRAME_SIZE];
    int32_t wide[AVCODEC_MAX_AUDIO_FRAME_SIZE / 2];
    float real[AVCODEC_MAX_AUDIO_FRAME_SIZE / 2];
} decoded __attribute__((aligned(64)));

/**
 * @brief Decode until a packet yields sound or the file ends.
 *
 * A packet can contain several frames. Give the decoder a temporary
 * view starting at offset so the original packet can still be released.
 * Some codecs consume a header without producing samples. Keep going
 * only if the decoder actually consumed bytes, preventing a busy loop.
 *
 * @return One for sound, zero at end, minus one for invalid input.
 */
static int ffmpeg_next(void) {
    /* Each turn consumes packet bytes or returns to the speaker worker. */
    for (;;) {
        /* Release the old packet only after the decoder has used it all. */
        if (offset == packet.size) {
            av_free_packet(&packet);
            offset = 0;
            int status = av_read_frame(song, &packet);
            /* The old MPEG audio reader reports EIO even for a normal
             * end. For a local file, check both the disk error and the
             * byte position before allowing the player to advance. */
            if (status < 0) {
                AVIOContext *input = song->pb; /* Borrowed until Close. */
                /* A real storage error takes precedence over an end marker. */
                if (!input || input->error) return -1;
                /* Most readers distinguish a clean end directly. */
                if (status == AVERROR_EOF) return 0;
                /* A damaged packet halfway through the file must stop playback. */
                if (status != AVERROR(EIO) || !input->eof_reached) return -1;
                int64_t position = avio_tell(input);
                /* A failed position query cannot establish a clean end. */
                return position > 0 && position == avio_size(input) ? 0 : -1;
            }
            /* Open admitted exactly one audio stream. Empty packets cannot advance. */
            if (packet.stream_index != 0 || packet.size <= 0) return -1;
        }
        AVPacket view = packet; /* Borrow data without changing the owner's pointer. */
        view.data += offset;
        view.size -= offset;
        int bytes = sizeof(decoded); /* Capacity on entry, actual PCM bytes on return. */
        int used = avcodec_decode_audio3(context, decoded.pcm, &bytes, &view);
        /* Refuse a stuck decoder or an impossible count before indexing the buffer. */
        if (used <= 0 || used > view.size || bytes < 0 || bytes > (int)sizeof(decoded)) return -1;
        offset += used;
        /* A header alone leaves no speaker samples. Try the next bytes. */
        if (!bytes) continue;
        /* An open channel cannot follow a new clock or surround layout mid-song. */
        if (context->sample_rate != rate || context->channels < 1 || context->channels > 2) return -1;
        enum AVSampleFormat type = context->sample_fmt;
        /* A packet of 4096 unsigned bytes is 4096 mono instants or 2048
         * stereo instants. Ask the library for the width of each sample
         * only after confirming that ffmpeg_sample knows its layout. */
        if (type != AV_SAMPLE_FMT_U8 && type != AV_SAMPLE_FMT_S16 &&
            type != AV_SAMPLE_FMT_S32 && type != AV_SAMPLE_FMT_FLT) return -1;
        int width = context->channels * av_get_bytes_per_sample(type);
        /* Never supply half of a stereo pair to the output thread. */
        if (bytes % width) return -1;
        first = 0;
        end = bytes / width;
        return 1;
    }
}

/**
 * @brief Open a local recording with the decoder selected by its stream header.
 *
 * The file: prefix lets FFmpeg pass ms0:/ to the PSP as part of the
 * filename. Only the local file protocol is compiled. Accept one music
 * stream. Decode the first frame so a bad file reports an error before
 * the player starts the clock.
 *
 * @param path Full path borrowed from the audio worker for this call.
 * @param second Whole playback seconds saved by the player.
 * @return Speaker rate or minus one. The caller sends Close on every failure.
 */
static int ffmpeg_open(const char *path, unsigned int second) {
    char local[1030]; /* Prefix, up to 1,024 path bytes and a final zero. */
    int size = snprintf(local, sizeof(local), "file:%s", path);
    /* Truncation could accidentally open a different file with a shorter name. */
    if (size < 0 || size >= (int)sizeof(local)) return -1;
    /* A failed probe leaves no usable file. Close checks song before releasing it. */
    if (avformat_open_input(&song, local, NULL, NULL) < 0) return -1;
    song->probesize = 65536; /* Limit discovery to 64 KiB of packet data. */
    song->max_analyze_duration = 500000; /* Half a second in microseconds. */
    /* Extra tracks could interleave video or another language with our packets. */
    if (av_find_stream_info(song) < 0 || song->nb_streams != 1) return -1;
    context = song->streams[0]->codec;
    rate = context->sample_rate;
    /* These two clocks match the player's output and header checks. */
    if (context->codec_type != AVMEDIA_TYPE_AUDIO || (rate != 44100 && rate != 48000)) return -1;
    AVCodec *codec = avcodec_find_decoder(context->codec_id);
    /* The file reader can recognize codecs outside this module's compiled list. */
    if (!codec) return -1;
    context->request_sample_fmt = AV_SAMPLE_FMT_S16;
    /* A missing decoder allocation must stop playback before the first packet. */
    if (avcodec_open(context, codec) < 0) return -1;
    /* A fresh start uses the packets cached during inspection. A bookmark
     * asks the reader for a packet near the saved time in microseconds. */
    if (second) {
        /* A failed seek must never silently restart the song at zero. */
        if (av_seek_frame(song, -1, (int64_t)second * AV_TIME_BASE, AVSEEK_FLAG_BACKWARD) < 0) return -1;
        avcodec_flush_buffers(context);
    }
    /* Empty files and undecodable first frames both leave the worker in Error. */
    return ffmpeg_next() == 1 ? rate : -1;
}

/**
 * @brief Convert one channel sample to the PSP's signed 16-bit range.
 *
 * A 24-bit recording arrives aligned to the high end of a 32-bit word.
 * Keep the high half. Floating-point decoders instead use 1.0 for full
 * scale, so clamp the two ends before a loud sample can wrap around.
 *
 * @param index Channel sample inside the current decoded frame.
 * @return One signed sample ready for the speaker.
 */
static int16_t ffmpeg_sample(unsigned int index) {
    /* In unsigned WAV, 128 means silence. Subtract it before scaling.
     * The endpoints become -32768 and 32512 without wrapping or
     * shifting a negative number. Mono duplication happens in Read. */
    if (context->sample_fmt == AV_SAMPLE_FMT_U8) return ((int)decoded.bytes[index] - 128) * 256;
    /* Native 16-bit samples keep their original bits. */
    if (context->sample_fmt == AV_SAMPLE_FMT_S16) return decoded.pcm[index];
    /* The PSP shifts signed integers with sign extension, preserving quiet negatives. */
    if (context->sample_fmt == AV_SAMPLE_FMT_S32) return decoded.wide[index] >> 16;
    float sample = decoded.real[index] * 32768.0f;
    /* A damaged floating-point result has no level. Substitute silence. */
    if (sample != sample) return 0;
    /* Saturate at the positive limit before narrowing to a signed short. */
    if (sample > 32767) return 32767;
    /* The negative end has one extra representable value. */
    return sample < -32768 ? -32768 : (int16_t)sample;
}

/**
 * @brief Fill one bank from as many decoded frames as needed.
 *
 * After copying 1,024 pairs from AC-3, the next call first takes the
 * remaining 512. For stereo 16-bit songs this is a single copy. Mono
 * needs a second copy of each sample so both ears get the same music.
 *
 * @param out Borrowed space for CODEC_PAIRS pairs, used only during Read.
 * @return Pair count, zero at a clean end or minus one on a decoder failure.
 */
static int ffmpeg_read(int16_t *out) {
    unsigned int count = 0; /* Pairs already written into this bank. */
    /* Each successful copy adds at least one pair. Stop at a full bank or EOF. */
    while (count < CODEC_PAIRS) {
        /* No sound remains from the last decoded frame. Refill before copying. */
        if (first == end) {
            int status = ffmpeg_next();
            /* Return any final partial bank. The speaker worker pads it. */
            if (!status) break;
            /* A decoder failure cannot be mistaken for the end of an album. */
            if (status < 0) return -1;
        }
        unsigned int take = end - first;
        /* Save everything beyond the free space for the next call. */
        if (take > CODEC_PAIRS - count) take = CODEC_PAIRS - count;
        unsigned int channels = context->channels;
        /* Most recordings already match the speaker's four bytes per pair. */
        if (channels == 2 && context->sample_fmt == AV_SAMPLE_FMT_S16) {
            memcpy(out + 2 * count, decoded.pcm + 2 * first, 4 * take);
        } else {
            /* Step one instant at a time through the portion that fits. */
            for (unsigned int i = 0; i < take; ++i) {
                unsigned int at = (first + i) * channels;
                int16_t left = ffmpeg_sample(at);
                out[2 * (count + i)] = left;
                out[2 * (count + i) + 1] = channels == 1 ? left : ffmpeg_sample(at + 1);
            }
        }
        first += take;
        count += take;
    }
    /* Report actual audio only, including the last short bank. */
    return count;
}

/**
 * @brief Run one command with the decoder's own PSP global pointer.
 *
 * The player calls through a borrowed address. Save the register that
 * locates its variables, use the module's register while inside FFmpeg,
 * then restore the original on every path. One exit covers all failures.
 *
 * @param command Open a track, read a speaker bank or release the track.
 * @param path Full filename for Open only.
 * @param second Resume point in whole seconds for Open.
 * @param output Player-owned writable bank for Read only.
 * @return Rate, number of pairs, zero for Close or minus one on failure.
 */
static int ffmpeg_command(CodecCommand command, const char *path, unsigned int second, int16_t *output) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* Reject commands out of order without leaking the song. */
    /* A live song owns the only decoder. Close must come before another Open. */
    if (command == CODEC_OPEN && !song) {
        result = ffmpeg_open(path, second);
    } else if (command == CODEC_READ && context && context->codec) {
        /* Only a successful Open can fill a speaker bank. */
        result = ffmpeg_read(output);
    } else if (command == CODEC_CLOSE) {
        /* Close is safe even if memory ran out before the decoder opened. */
        if (context && context->codec) avcodec_close(context);
        context = NULL; /* The stream owns this description. */
        av_free_packet(&packet);
        offset = first = end = 0;
        /* A partial open can still own a file. Forget it after closing. */
        if (song) av_close_input_file(song);
        song = NULL;
        result = 0;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}

/**
 * @brief Connect the shared fallback to YAPMP's existing audio worker.
 *
 * Only this module initialization registers codecs. It registers
 * file readers and decoders together. The player can now open multiple songs without repeated
 * library startup until a different module takes over.
 *
 * @param args Number of bytes the PSP copied into the startup message.
 * @param argp Borrowed message containing the player's function slot.
 * @return Zero to stay resident or one for an incompatible caller.
 */
int module_start(SceSize args, void *argp) {
    CodecLink *link = argp;
    /* Validate the layout before writing through the caller's address. */
    if (args != sizeof(*link) || !link || link->version != CODEC_VERSION || !link->entry) return 1;
    char *argv[] = {"ffmpeg.prx", NULL}; /* The C runtime expects a module name. */
    __libcglue_init(1, argv);
    av_log_set_level(AV_LOG_QUIET);
    av_register_all();
    *link->entry = ffmpeg_command;
    return 0;
}

/**
 * @brief Free the module heap after the last song closes.
 *
 * Keep the module alive if the caller still owes a Close. Releasing its
 * storage first would invalidate the file and the decoder in mid-read.
 *
 * @param args Unused count of stop message bytes.
 * @param argp Unused message address.
 * @return Zero if safe to unload, one when the decoder is busy.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A file or decoder still in use prevents the module from stopping. */
    if (song || context) return 1;
    __libcglue_deinit();
    return 0;
}
