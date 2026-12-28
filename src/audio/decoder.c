/**
 * @file decoder.c
 * @brief Turn a supported recording into numbers the PSP can play.
 *
 * Opus, Vorbis and the other non-MP3 readers supply stereo pairs through
 * pcm_reader.c. Only MP3 uses the firmware setup steps below. All paths
 * share one output channel.
 *
 * An MP3 stores sound in a compact form. The speakers need a steady sequence
 * of values instead. The PSP's built-in MP3 decoder does the conversion. It
 * calls the resulting values PCM samples. One left value and one right value
 * together describe one instant of stereo sound.
 *
 * Follow the trip from file to sound. decoder_open() finds where the music
 * begins. refill() reads part of the file into input. decoder_read() asks
 * the PSP to unpack some of it into pcm. The audio thread hands that memory
 * straight to audio_output.c, then asks for more. The whole song never has
 * to fit in RAM.
 *
 * There is one set of work areas for the player. The audio thread must
 * finish sending the last samples and call decoder_close() before another
 * song can use them.
 */
#include "decoder.h"
#include "pcm_reader.h"

#include <pspkernel.h>
#include <pspmp3.h>
#include <psputility.h>
#include <stdio.h>
#include <string.h>

/* Some PSP versions of the decoder report this value when the song ends.
 * The u tells C to treat the number as unsigned. Check for this exact
 * code before treating a negative result as an error. */
#define MP3_END_OF_STREAM 0x80671402u

/* input holds up to 16 KiB of the MP3. The decoder wraps back to the
 * start when space becomes available. pcm has room for two blocks of
 * sound. Each has up to 1,152 pairs with two bytes per side, for 9,216
 * bytes in all. static keeps both arrays alive between calls. aligned(64)
 * asks the compiler to start each array at an address divisible by 64. */
static unsigned char input[16 * 1024] __attribute__((aligned(64)));
static unsigned char pcm[2 * 1152 * 2 * sizeof(int16_t)] __attribute__((aligned(64)));

/* PCM_OPEN is below zero so it never releases an MP3 resource.
 * CLOSED is zero, the initial value for a static variable. Each successful
 * setup step moves stage up one place. When we close the song we can
 * compare stage to each name to find out which steps actually ran. */
static enum decoder_stage {
    PCM_OPEN = -1, CLOSED = 0, FILE_OPEN, CODEC_LOADED, MP3_LOADED, POOL_READY, HANDLE_RESERVED
} stage;
/* stream_fd identifies the open file. stream_handle identifies the PSP
 * decoder reading that file. Both are integers, so take care to pass the
 * file number to the file calls and the decoder number to the MP3 calls. */
static int stream_fd;
static int stream_handle;
/* Only the audio thread writes these. stream_end is the first byte past
 * this file. input_complete becomes true when the PSP accepts its tail.
 * The decoder can return zero much earlier, so keep independent evidence
 * before reporting Finished to the queue.
 *
 *     [tag][........ MP3 sound ........) stream_end
 *                   [last refill ......)
 *                    offset   +   count
 */
static int stream_end;
static int input_complete;

/**
 * @brief Find the first byte of music after the optional song information.
 *
 * Many MP3s begin with an ID3 tag, a section containing information such as
 * the title. The first ten bytes tell us how much to skip. For example, a
 * tag with 128 bytes of content and no footer occupies 138 bytes in all. We
 * can go straight there without reading every character or picture in the
 * tag.
 *
 * @param fd Open PSP file descriptor positioned at the beginning of the file.
 * @return Offset in bytes, zero without an ID3 header, or -1 on invalid size
 *         or a short read. The caller checks the offset against the file end.
 */
static int stream_start(int fd) {
    /* For tagged files, the first ten bytes hold the ID3 signature,
     * version, flags and size. A short read leaves the header incomplete. */
    unsigned char tag[10];
    /* A short read cannot distinguish a valid header from a truncated
     * file. Reject it before indexing tag. */
    if (sceIoRead(fd, tag, sizeof(tag)) != sizeof(tag)) return -1;
    /* memcmp returns zero when all three letters match. If the file does
     * not start with ID3, tell the decoder to start at byte zero.
     * refill() will move the file back there before reading. */
    if (memcmp(tag, "ID3", 3) != 0) return 0;
    /* ID3 uses only seven bits in each of its four size bytes. Start at
     * zero. Every time we append a byte we make room for seven more bits.
     * This is like reading digits from left to right, except the base is
     * 128. */
    int size = 0;
    /* Bytes 6 through 9 contribute seven bits each. After four iterations
     * the accumulated length excludes the ten header bytes. */
    for (int i = 6; i < 10; ++i) {
        /* The high bit must be clear in every group. A set bit would make
         * our seek destination unreliable. */
        if (tag[i] & 0x80) return -1;
        /* Shifting left seven places multiplies the old value by 128. The
         * vertical bar inserts the next seven bits. For the last two
         * groups 1 and 0 the answer is 1 times 128 plus 0. */
        size = (size << 7) | tag[i];
    }
    /* Add the ten header bytes that the stored length leaves out. In
     * version 4 the 0x10 bit announces ten more bytes at the end. The
     * question mark chooses between adding ten and adding zero. */
    return size + 10 + (tag[3] == 4 && (tag[5] & 0x10) ? 10 : 0);
}

/* Ten compressed packets supply about a quarter second of history at
 * 44.1 kHz. Later packets can refer back to bytes in earlier ones. */
#define WARMUP_PACKETS 10

/**
 * @brief Find the MP3 packet just before a saved whole second.
 *
 * Each MPEG-1 Layer III packet describes 1,152 stereo sample pairs.
 * At 44,100 Hz the tenth second starts about 382 packets into the file.
 * The packets can all have different byte lengths. Read their headers
 * in batches, without decoding the preceding music or building a table.
 * Stop ten packets early so the decoder can rebuild its recent history.
 *
 * @verbatim
 *   file  [tags][0][1] ... [372] ... [381][382] ... [end excluded)
 *                start      return         first audible packet
 *                           |-- silent --|
 *   RAM   [16 KiB input reused for each batch] → then owned by sceMp3
 * @endverbatim
 *
 * @param start First audio byte after tags.
 * @param end Byte immediately after the file.
 * @param seconds Requested whole seconds, from 1 to 86,399.
 * @param running Audio thread check that allows Stop during a long scan.
 * @return Byte offset, start to replay an unsupported or changed file,
 *         or -1 when the listener cancelled.
 */
static int resume_start(int start, int end, unsigned int seconds, DecoderRunning running) {
    /* Header indices select kilobits per second and samples per second.
     * Zero marks a reserved value or a packet of unspecified size. */
    static const int rates[] = {44100, 48000, 32000, 0};
    static const int kbps[] = {0, 32, 40, 48, 56, 64, 80, 96,
                               112, 128, 160, 192, 224, 256, 320, 0};
    /* offset is an absolute file position. base is the first byte of
     * input and count says how many bytes in it are safe to inspect. */
    int offset = start, base = start, count = 0, rate = 0;
    /* Keep the earlier byte position until the target itself proves
     * to be a complete packet. A shortened song can end between them. */
    int lead_in = start;
    unsigned int packets = 0;
    /* Advance one complete packet each turn. A bad header or a file
     * ending before the saved time falls back to ordinary playback. */
    while (end - offset >= 4) {
        /* A header can cross a batch boundary. Read again starting at
         * that exact header so all four bytes are together in memory. */
        if (offset - base + 4 > count) {
            /* Check Stop once per batch, including before the first read. */
            if (!running()) return -1;
            base = offset;
            /* A failed seek or short header gives no trustworthy offset. */
            if (sceIoLseek32(stream_fd, base, SEEK_SET) != base) return start;
            count = sceIoRead(stream_fd, input, sizeof(input));
            /* Fewer than four bytes cannot supply a complete header. */
            if (count < 4) return start;
        }
        /* FF FA or FF FB identifies MPEG-1 Layer III. The lowest bit
         * indicates a checksum and does not change the packet length. */
        const unsigned char *header = input + (offset - base);
        /* Other packet formats still get their normal decoder path. */
        if (header[0] != 0xff || (header[1] & 0xfe) != 0xfa) return start;
        /* Byte two is bbbb rr p x. Read four bitrate bits, two rate
         * bits and one extra padding byte flag. A rate change would
         * invalidate our conversion between packets and seconds. */
        int bitrate = kbps[header[2] >> 4];
        int hz = rates[(header[2] >> 2) & 3];
        /* Stop counting at an unknown bitrate or inconsistent speed. */
        if (!bitrate || !hz || (rate && rate != hz)) return start;
        rate = hz;
        /* 1,152 pairs × 1,000 bits per kilobit / 8 bits per byte.
         * For 192 kbps at 44.1 kHz that is 626 bytes plus padding. */
        int bytes = 144000 * bitrate / rate + ((header[2] >> 1) & 1);
        /* Never give the PSP a partial packet or step beyond EOF. */
        if (bytes > end - offset) return start;
        /* Keep ten packets of history. Only accept that earlier position
         * once we have checked the first audible packet as well. */
        unsigned int target = seconds * rate / 1152;
        /* Save this position once, ten packets before the target. */
        if (packets + WARMUP_PACKETS == target) lead_in = offset;
        /* The caller can now start safely at the saved lead-in. */
        if (packets == target) return lead_in;
        offset += bytes;
        ++packets;
    }
    /* A shorter replacement cannot resume at the old position. */
    return start;
}

/**
 * @brief Read the piece of the MP3 that the PSP needs next.
 *
 * The decoder reuses a small area of memory as it plays. It tells us where
 * the free part begins, how much will fit and where to start reading the
 * file. Suppose it offers 4,096 bytes but there are only 200 left in the
 * file. We tell it we supplied 200. Reporting 4,096 would let it play stale
 * bytes from an earlier read.
 *
 * @param fd Number the PSP gave us when we opened this file.
 * @param handle Number the PSP gave this decoder when we set it up.
 * @return Bytes supplied, zero at EOF or when full, negative on failure.
 */
static int refill(int fd, int handle) {
    /* These three variables are answers from the PSP. The & signs below
     * give it the addresses where it can write the start of free space,
     * the number of bytes available and the position to read in the file. */
    SceUChar8 *buffer;
    SceInt32 capacity, offset;
    /* A failed query leaves the three output parameters unusable. Do not
     * read through an uninitialized buffer pointer. */
    if (sceMp3GetInfoToAddStreamData(handle, &buffer, &capacity, &offset) < 0) return -1;
    /* The decoder already has a full supply. Returning zero here saves a
     * file read. */
    if (capacity == 0) return 0;
    /* SEEK_SET counts bytes from the start of the file. Reject a negative
     * size, a negative position or a failed move before attempting to
     * fill the memory the PSP gave us. */
    if (capacity < 0 || offset < 0 || sceIoLseek32(fd, offset, SEEK_SET) < 0) return -1;
    /* A short read is legal. Pass zero at EOF or a negative I/O error back
     * to the caller without announcing any bytes to the decoder. */
    int count = sceIoRead(fd, buffer, capacity);
    /* Zero means no more bytes and a negative value reports failure.
     * Neither case gives the decoder new input. */
    if (count <= 0) return count;
    /* Reading the file changes the bytes in memory. A separate call tells
     * the PSP how many of those bytes are ready. If that call fails, we
     * cannot safely ask it to use the new data. */
    if (sceMp3NotifyAddStreamData(handle, count) < 0) return -1;
    /* Count only a read the firmware accepted. For Kaizin the final
     * 6,687 bytes start at 2,353,064 and end at 2,359,751. Subtraction
     * avoids overflowing a signed offset on a very large recording. */
    if (offset <= stream_end && count == stream_end - offset) input_complete = 1;
    /* Return how many bytes we actually gave the decoder. The caller can
     * use this count to check that we supplied audio. */
    return count;
}

/**
 * @brief Release the parts of the decoder that we managed to set up.
 *
 * For example, we might open a file and discover it contains only a title
 * and no sound. Then the file is the only thing to close. A fully playing
 * song also has decoder memory and PSP services to release. The stage
 * variable tells us how far we got in both cases.
 */
void decoder_close(void) {
    /* All formats except MP3 use the PCM reader. Its negative stage skips all
     * MP3 tests below and reaches the shared reset to CLOSED. */
    if (stage == PCM_OPEN) pcm_close();
    /* These are separate if statements. A song that reached
     * HANDLE_RESERVED needs all the cleanup steps below. An else-if chain
     * would run just the first one and leave the rest in use. */
    if (stage >= HANDLE_RESERVED) sceMp3ReleaseMp3Handle(stream_handle);
    /* Free the shared pool after releasing its last handle. */
    if (stage >= POOL_READY) sceMp3TermResource();
    /* MP3 must stay loaded until the pool's cleanup code has run. */
    if (stage >= MP3_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    /* Release the lower-level codec only after its MP3 user is gone. */
    if (stage >= CODEC_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    /* An invalid header can leave just the file open. Close it even
     * when none of the firmware setup steps succeeded. */
    if (stage >= FILE_OPEN) sceIoClose(stream_fd);
    /* A second close must never act on a stale file or codec handle. */
    stage = CLOSED;
}

/**
 * @brief Prepare one song for the audio thread and find its playback speed.
 *
 * Two things have to agree. The decoder needs to know which bytes of the
 * file hold music and where it may put the sound it produces. We give it
 * both pieces of information in config, then read some compressed bytes so
 * it can recognize the recording's sample rate.
 *
 * A failure anywhere after the file opens jumps to failed at the bottom.
 * That label gives every error the same way to clean up. The stage field
 * keeps track of exactly what needs undoing.
 *
 * MP3 restarts need a few silent packets before the first audible one.
 * Opus, Vorbis, WAV and FLAC seek to a sample pair. WMA seeks in milliseconds.
 * AAC and ATRAC resume at the packet containing the saved second.
 *
 * @param[in,out] second Whole seconds below 86,400, reset to zero on fallback.
 * @param running Audio worker permission check, false when stopped.
 * @param path Full path to the song. Needed only until this call returns.
 * @return Stereo pairs per second, DECODER_RETRY for a native startup error,
 *         or -1 on other failures. Both errors leave the failed open closed.
 */
int decoder_open(const char *path, unsigned int *second, DecoderRunning running) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    AudioFormat format = audio_format(path);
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
         * Keep AAC profiles and WMA v2 on their original hardware paths. */
        if (format == AUDIO_CONTAINER || audio_uses_ffmpeg(header.codec)) format = header.codec;
        /* Unsupported Ogg streams must never fall through to MP3 startup. */
        if (format == AUDIO_UNKNOWN) return -1;
    }
    /* One FFmpeg module survives AC-3 to ALAC. The loader compares
     * module names before reusing it for the next software song. */
    int software = format == AUDIO_FLAC || format == AUDIO_VORBIS ||
                   format == AUDIO_OPUS || audio_uses_ffmpeg(format);
    /* Return that memory before a different playback path starts. */
    if (!software) pcm_release();
    /* WAV already contains samples. Opus, Vorbis, FLAC and ATRAC1 use the CPU.
     * WMA, ATRAC3, ATRAC3plus and AAC use native modules. All bypass MP3 setup. */
    if (format == AUDIO_WAV || software || format == AUDIO_WMA ||
        format == AUDIO_AAC || format == AUDIO_ADTS || format == AUDIO_AT3 || format == AUDIO_AT1) {
        int speed = pcm_open(path, format, *second);
        /* A failed reader has already cleaned up. Keep CLOSED for retry. */
        if (speed > 0) stage = PCM_OPEN;
        return speed;
    }
    stream_fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* No file was acquired. Returning here avoids passing an invalid
     * descriptor to the header reader. */
    if (stream_fd < 0) return -1;
    stage = FILE_OPEN;
    /* A failed file read is not a reason to reload firmware. Only the
     * native initialization failures below ask for another attempt. */
    int failure = -1;

    /* start counts the bytes before the audio. Seeking zero bytes from
     * SEEK_END puts us just past the last byte of the file and tells us
     * that position. refill() will move back to the right place to begin
     * reading. */
    int start = stream_start(stream_fd);
    int end = sceIoLseek32(stream_fd, 0, SEEK_END);
    /* No audio can follow an invalid or empty interval. The failure label
     * closes the descriptor already held. */
    if (start < 0 || end <= start) goto failed;
    /* The previous track may have ended normally. Its final read says
     * nothing about the new file, even when both paths are identical. */
    stream_end = end;
    input_complete = 0;

    /* The input buffer is still ours until we reserve the PSP handle.
     * A normal Play skips all extra reads. Stop goes through cleanup. */
    if (*second) {
        int offset = resume_start(start, end, *second, running);
        /* A cancelled request should never open the decoder. */
        if (offset < 0) goto failed;
        /* An unfamiliar header means ordinary playback from zero. */
        if (offset == start) *second = 0;
        start = offset;
    }

    /* Load the underlying audio codec first, then its MP3 streaming
     * interface. Each stage advances only after a successful SDK call. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
    stage = CODEC_LOADED;
    /* The MP3 module needs the lower level codec module. Keep the earlier
     * stage if this second load fails. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto failed;
    stage = MP3_LOADED;
    /* The PSP needs a shared area of memory for its MP3 service. A
     * failure here leaves the two services loaded, so jump down to close
     * them. */
    if (sceMp3InitResource() < 0) {
        /* We own both modules but no pool. Release them before retrying. */
        failure = DECODER_RETRY;
        goto failed;
    }
    stage = POOL_READY;

    /* Each name following a dot selects a field in the PSP's setup
     * record. The first two values are byte positions in the file.
     * The remaining pairs give the PSP addresses and capacities in RAM.
     *
     *   MP3 file     [optional ID3 tag][compressed stream ... )
     *                                  start                 end
     *                                    ↓ refill as requested
     *   input        [16 KiB of compressed bytes, reused in a ring]
     *                                    ↓ PSP decoder
     *   pcm          [4,608 bytes of sound][4,608 bytes of sound]
     *
     * The last line shows capacity for two full stereo blocks. A read
     * can return fewer frames. Always use the actual result. sizeof
     * gives the full capacity here because input and pcm are arrays. */
    SceMp3InitArg config = {
        .mp3StreamStart = start, .mp3StreamEnd = end,
        .mp3Buf = input, .mp3BufSize = sizeof(input),
        .pcmBuf = pcm, .pcmBufSize = sizeof(pcm)
    };
    stream_handle = sceMp3ReserveMp3Handle(&config);
    /* A negative identifier cannot be passed to the decoding calls.
     * Cleanup still owns the pool and the modules. */
    if (stream_handle < 0) goto failed;
    stage = HANDLE_RESERVED;

    /* The PSP reads the first part of the MP3 to learn how it was
     * recorded. If we could not supply even one byte, close immediately
     * without handing empty memory to sceMp3Init(). */
    if (refill(stream_fd, stream_handle) <= 0) goto failed;
    /* Here the PSP had real input but could not start. Discard this
     * handle and its pool before the worker considers reopening. */
    if (sceMp3Init(stream_handle) < 0) {
        failure = DECODER_RETRY;
        goto failed;
    }
    /* The player divides the submitted frame count by this rate. Leave
     * repeat disabled so the folder queue decides what plays next. */
    int rate = sceMp3GetSamplingRate(stream_handle);
    /* A usable rate is required to time playback. Disable automatic codec
     * looping so the folder queue sees the end of this song. */
    if (rate <= 0 || sceMp3SetLoopNum(stream_handle, 0) < 0) goto failed;
    /* On resume, let the decoder see the preceding packets without
     * delivering them to the speakers. Each successful read consumes
     * one packet. Stop or a broken stream releases all resources. */
    if (*second) {
        /* Ten packets match the lead-in chosen by resume_start(). */
        for (int packet = 0; packet < WARMUP_PACKETS; ++packet) {
            int16_t *discard;
            /* Never count a rejected or missing packet as real audio. */
            if (!running() || decoder_read(&discard) <= 0) goto failed;
        }
    }
    /* The worker can now interpret frame counts as seconds using this rate
     * in hertz. */
    return rate;

failed:
    /* Every goto failed above lands here. Even a partly opened song has
     * to release what it has already acquired. */
    decoder_close();
    /* Preserve the reason for closing so the worker can distinguish
     * a native startup error from a missing file or cancellation. */
    return failure;
}

/**
 * @brief Get the next piece of sound and tell the caller where it is.
 *
 * This function has two answers. Its return value tells us how many stereo
 * frames we got. The argument samples lets us put the address of the sound
 * in the caller's variable. That is what the two stars in int16_t **samples
 * are for.
 *
 * For example, 4,608 bytes of decoded audio contain 1,152 frames. Each frame
 * has two 16-bit values, four bytes total. We divide the size by four and
 * send the address back without copying any audio.
 *
 * @param[out] samples Address of a pointer that will receive the start of
 *        the sound, or NULL if there is no sound.
 * @return Positive pair count, 0 at the end, DECODER_RETRY on a premature
 *         MP3 end, or -1 for another failure.
 */
int decoder_read(int16_t **samples) {
    /* An unsuccessful read must never expose the previous block. */
    *samples = NULL;
    /* The worker counts identical stereo pairs regardless of file format. */
    if (stage == PCM_OPEN) return pcm_read(samples);
    /* A closed or partially initialized stream has no usable handle. */
    if (stage != HANDLE_RESERVED) return -1;

    /* The firmware decides when free ring space needs more file data.
     * Zero bytes at the end still allow it to decode buffered frames. */
    int needed = sceMp3CheckStreamDataNeeded(stream_handle);
    /* Ask for file data only when the codec requests it. A failed query or
     * failed refill stops the worker from decoding stale input. */
    if (needed < 0 || (needed && refill(stream_fd, stream_handle) < 0)) return -1;

    /* Let the PSP write the sound address into a temporary pointer. Only
     * copy it to the caller after we know the returned byte count makes
     * sense. */
    SceShort16 *block = NULL;
    int bytes = sceMp3Decode(stream_handle, &block);
    /* A decoder that stops after the first 7,456 bytes of a 2 MiB
     * song has not proved the track is over. Never turn that into Next.
     * A genuine end can arrive several packets after the final refill. */
    if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) {
        return input_complete ? 0 : DECODER_RETRY;
    }

    /* sizeof(*block) is the size of one sample, two bytes. Multiplying by
     * two allows one sample per side. The % below gives the remainder
     * after division. A remainder means the final left/right pair is
     * incomplete. */
    const int frame_bytes = 2 * sizeof(*block);
    /* A missing pointer or a fraction of a stereo frame cannot be
     * submitted safely. */
    if (bytes < 0 || !block || bytes % frame_bytes != 0) return -1;
    *samples = block;
    /* Only whole frames reach the output API. For stereo each one spans
     * two 16-bit samples. */
    return bytes / frame_bytes;
}
