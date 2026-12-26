/**
 * @file
 * @brief Stream one MP3 on a dedicated PSP thread.
 *
 * The main thread owns the worker ID and prepares the path. Only the
 * worker touches the stream, codec and audio channel. mp3_stop waits
 * for that worker before another song can reuse either aligned buffer.
 */
#include "mp3_player.h"

#include <pspkernel.h>
#include <pspaudio.h>
#include <pspmp3.h>
#include <psputility.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Compare this bit pattern as unsigned. A signed decoder result with its
 * high bit set would otherwise fall through to the generic error path. */
#define MP3_END_OF_STREAM 0x80671402u

/* The input ring holds compressed bytes. The PCM buffer holds two
 * decoded blocks, each up to 1152 stereo frames of two 16-bit samples.
 * The buffers are static so their lifetime covers every decoder call. */
/* Each array starts on a 64-byte boundary. The attribute sets alignment
 * independently of the number of bytes in the array. */
static unsigned char input[16 * 1024] __attribute__((aligned(64)));
static unsigned char pcm[2 * 1152 * 2 * sizeof(short)] __attribute__((aligned(64)));
/* The worker borrows this resolved filename until it finishes. A negative
 * ID means there is no thread for the UI to join. */
static char path[MP3_PATH_SIZE];
static SceUID worker = -1;
/* The UI writes the stop and pause requests. The worker reports state
 * and seconds as it submits audio. Volatile makes the accesses visible
 * to the compiler, but does not make a group of reads an atomic snapshot.
 * The thread join below governs reuse of the shared buffers. */
static volatile int stopping;
static volatile int paused;
/* The UI initializes state before launch. The worker publishes status and
 * elapsed whole seconds as it hands off PCM blocks. */
static volatile PlaybackState state;
static volatile unsigned int seconds;

/**
 * @brief Find the start of compressed data without loading the tag body.
 * @param fd Open PSP file descriptor positioned at the beginning of the file.
 * @return Offset in bytes, zero without an ID3 header, or -1 on invalid size
 *         or a short read. The caller checks the offset against the file end.
 *
 * Display metadata is bounded to 4 KiB. Playback skips the entire declared
 * tag, including an optional ten-byte v2.4 footer, even for large artwork.
 */
static int stream_start(int fd) {
    /* For tagged files, the first ten bytes hold the ID3 signature,
     * version, flags and size. A short read leaves the header incomplete. */
    unsigned char tag[10];
    if (sceIoRead(fd, tag, sizeof(tag)) != sizeof(tag)) return -1;
    /* Without a tag the first compressed byte can be at offset zero. */
    if (memcmp(tag, "ID3", 3) != 0) return 0;
    /* ID3 stores the length in four seven-bit groups. Shift the accumulated
     * count before appending each group. A set high bit invalidates it. */
    int size = 0;
    for (int i = 6; i < 10; ++i) {
        if (tag[i] & 0x80) return -1;
        size = (size << 7) | tag[i];
    }
    /* Include the header itself and, for v2.4 flag bit 4, a ten-byte
     * footer. */
    return size + 10 + (tag[3] == 4 && (tag[5] & 0x10) ? 10 : 0);
}

/**
 * @brief Fill the free region of the decoder's compressed input ring.
 * @param fd Worker-owned PSP file descriptor.
 * @param handle Native MP3 handle that supplies the offset and capacity.
 * @return Bytes supplied, zero at EOF or when full, negative on failure.
 *
 * sceMp3GetInfoToAddStreamData lends a writable pointer inside input.
 * The codec can ask for a different offset after a wrap. Report exactly
 * the bytes read so a short last block never exposes stale data.
 */
static int refill(int fd, int handle) {
    /* The codec supplies a writable region in its ring, its capacity in
     * bytes and the absolute file offset it wants next. It owns the region. */
    SceUChar8 *buffer;
    SceInt32 capacity, offset;
    if (sceMp3GetInfoToAddStreamData(handle, &buffer, &capacity, &offset) < 0) return -1;
    /* No free space means no read is needed. Reject negative ranges before
     * seeking, and stop if the file cannot reach the requested position. */
    if (capacity == 0) return 0;
    if (capacity < 0 || offset < 0 || sceIoLseek32(fd, offset, SEEK_SET) < 0) return -1;
    /* A short read is legal. Pass zero at EOF or a negative I/O error back
     * to the caller without announcing any bytes to the decoder. */
    int count = sceIoRead(fd, buffer, capacity);
    if (count <= 0) return count;
    /* Commit only bytes actually read. A failed notification leaves the
     * stream unusable even though the file read succeeded. */
    if (sceMp3NotifyAddStreamData(handle, count) < 0) return -1;
    return count;
}

/**
 * @brief Release the reserved sample rate conversion channel.
 * @return 0 when released, -1 after the retry budget is exhausted.
 *
 * Blocking output can return with the final samples still queued.
 * Delay values are microseconds. The initial 35 ms plus at most 43 waits
 * of 5 ms gives 250 ms of requested sleep before reporting failure.
 */
static int release_channel(void) {
    /* Give queued samples 35 ms to drain, then try at most 43 releases. A
     * nonnegative SDK result ends the loop immediately. */
    sceKernelDelayThread(35000);
    for (int retry = 0; retry < 43; ++retry) {
        if (sceAudioSRCChRelease() >= 0) return 0;
        /* Wait 5 ms between attempts so a busy channel can make progress. */
        sceKernelDelayThread(5000);
    }
    /* The caller must treat an unreleased channel as a playback failure. */
    return -1;
}

/**
 * @brief Refill, decode and submit one song, yielding while paused.
 * @param fd Worker-owned MP3 file, kept open by audio_thread().
 * @param handle Initialized MP3 decoder handle.
 * @return 0 only on natural completion after output and channel release.
 *         -1 covers a stop request or a decoding or audio failure.
 *
 * Looping is disabled in the codec. The UI owns the folder order and
 * advances only on PLAYBACK_FINISHED, preventing Stop from skipping ahead.
 */
static int output_track(int fd, int handle) {
    /* The rate is stereo frames per second. It must be positive for
     * division. Disabling codec repeats lets the UI choose the next song. */
    int rate = sceMp3GetSamplingRate(handle);
    if (rate <= 0 || sceMp3SetLoopNum(handle, 0) < 0) return -1;
    /* Count accepted frames across blocks. A zero reservation means no
     * channel needs releasing. Keep the failure result until a clean end. */
    unsigned int frames = 0;
    int reserved = 0;
    int result = -1;
    /* Stop is checked between blocks and after each pause sleep. Pausing
     * waits 20 ms and skips the decode step, preserving the stream
     * position. */
    while (!stopping) {
        if (paused) {
            sceKernelDelayThread(20000);
            continue;
        }
        /* Only refill on demand. Either a failed query or a failed refill
         * leaves the loop through the shared channel cleanup below. */
        int needed = sceMp3CheckStreamDataNeeded(handle);
        if (needed < 0 || (needed && refill(fd, handle) < 0)) break;

        /* The decoder lends a pointer to its PCM block and returns the byte
         * count separately. Use the samples before decoding the next block. */
        SceShort16 *samples = NULL;
        int bytes = sceMp3Decode(handle, &samples);
        /* Either signal ends decoding. Without previous output, an empty
         * stream counts as a failure. */
        if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) {
            if (frames) result = 0;
            break;
        }
        /* Reject a decoder error, missing buffer or incomplete stereo
         * frame. */
        if (bytes < 0 || !samples || bytes % 4 != 0) break;

        /* The PSP supplies interleaved 16-bit stereo PCM. The channel takes
         * a count of stereo frames, while sceMp3Decode returns bytes. */
        int count = bytes / 4;
        /* A reservation fixes the number of stereo frames per block.
         * Replace it only when the decoded block length changes. */
        if (count != reserved) {
            /* If release fails, return immediately to avoid a second
             * release attempt below. Clear the old size before reserving
             * stereo output. */
            if (reserved && release_channel() < 0) return -1;
            reserved = 0;
            if (sceAudioSRCChReserve(count, rate, 2) < 0) break;
            reserved = count;
        }
        /* Submit each block at full channel gain (0x8000). The PSP's +/-
         * buttons still control system volume. This blocking call paces the
         * worker at the output rate. On error, leave the loop for cleanup. */
        if (sceAudioSRCOutputBlocking(PSP_AUDIO_VOLUME_MAX, samples) < 0) break;
        /* Count a block only after successful output. Integer division
         * drops the fractional second between UI updates. */
        frames += count;
        seconds = frames / rate;
        state = PLAYBACK_PLAYING;
    }
    /* Every break and normal loop exit reaches here. A release error
     * overrides even a clean end of stream. */
    if (reserved && release_channel() < 0) return -1;
    return result;
}

/**
 * @brief PSP worker entry point. Own every resource for one stream.
 * @param args Unused argument size in bytes, required by the PSP callback type.
 * @param argp Unused argument pointer. The UI has already copied path.
 * @return Zero to the kernel. The UI reads the playback result from state.
 *
 * Cleanup runs in reverse acquisition order. For example, if MP3 module
 * loading fails, unload_codec releases only the previously loaded codec.
 * On explicit Stop, the main thread replaces the worker result with IDLE
 * after waiting for the thread to finish.
 */
static int audio_thread(SceSize args, void *argp) {
    /* The kernel requires both parameters. Casting to void marks them
     * intentionally unused because startup passes no argument block. */
    (void)args;
    (void)argp;
    /* Default to failure through every setup step. A negative file
     * descriptor means there is nothing to close. */
    int result = -1;
    int fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0) goto done;
    /* start skips metadata. end is the file length in bytes. An invalid
     * offset or an empty audio range sends us straight to file cleanup. */
    int start = stream_start(fd);
    int end = sceIoLseek32(fd, 0, SEEK_END);
    if (start < 0 || end <= start) goto close_file;
    /* Each error jumps to the last resource acquired successfully. For
     * example, a failed MP3 load still leaves the codec module loaded. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto close_file;
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto unload_codec;
    if (sceMp3InitResource() < 0) goto unload_mp3;

    /* Named initializers pair the valid file range with two distinct
     * buffers. sizeof reports their capacities in bytes. */
    SceMp3InitArg config = {
        .mp3StreamStart = start, .mp3StreamEnd = end,
        .mp3Buf = input, .mp3BufSize = sizeof(input),
        .pcmBuf = pcm, .pcmBufSize = sizeof(pcm)
    };
    /* A nonnegative handle must be released even if its first refill fails.
     * Short-circuiting keeps initialization from reading an empty buffer. */
    int handle = sceMp3ReserveMp3Handle(&config);
    if (handle >= 0) {
        if (refill(fd, handle) > 0 && sceMp3Init(handle) >= 0)
            result = output_track(fd, handle);
        sceMp3ReleaseMp3Handle(handle);
    }
    /* Once initialized, the resource pool needs termination even if
     * reservation failed. The following labels fall through in reverse
     * setup order. */
    sceMp3TermResource();
unload_mp3:
    sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
unload_codec:
    sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
close_file:
    sceIoClose(fd);
done:
    /* The UI reads the result from state. Returning zero simply ends the
     * thread. On Stop the UI replaces this state after the join. */
    state = result == 0 ? PLAYBACK_FINISHED : PLAYBACK_ERROR;
    return 0;
}

/**
 * @brief Join and delete the worker before resetting UI counters. The
 *        selection survives so Cross can replay it.
 */
void mp3_stop(void) {
    /* An ID can still need cleanup after natural playback has finished.
     * Even without an ID, reset the counter and pause flag. */
    if (worker >= 0) {
        stopping = 1;
        /* A request is not completion. Join before deleting the PSP
         * thread ID or allowing the next request to overwrite path. */
        sceKernelWaitThreadEnd(worker, NULL);
        sceKernelDeleteThread(worker);
        worker = -1;
    }
    state = PLAYBACK_IDLE;
    seconds = 0;
    paused = 0;
}

/**
 * @brief Stop the previous worker, resolve the path and launch a decoder
 *        thread. Use mp3_state() to check for setup and playback errors.
 * @param file Borrowed device or relative path, copied before thread startup.
 *             NULL fails.
 */
void mp3_play(const char *file) {
    mp3_stop();
    /* Each early return leaves an error visible. Check NULL before strlen
     * and leave one byte in the destination for the terminating zero. */
    state = PLAYBACK_ERROR;
    if (!file || strlen(file) >= sizeof(path)) return;
    /* A new PSP thread has no working directory. Resolve app-relative
     * files on the UI thread before giving the worker its private path. */
    /* A colon marks a device path such as ms0:/MUSIC/song.mp3. Otherwise
     * the current directory must supply the prefix. */
    if (strchr(file, ':')) {
        strcpy(path, file);
    } else {
        if (!getcwd(path, sizeof(path))) return;
        /* used counts bytes before the terminator. Budget one slash and a
         * final zero. Reject an empty prefix before indexing used - 1. */
        size_t used = strlen(path);
        if (!used || used + 1 + strlen(file) >= sizeof(path)) return;
        /* Append a separator only when missing. The postfix increment
         * leaves used pointing to the first byte of the filename. */
        if (path[used - 1] != '/') path[used++] = '/';
        strcpy(path + used, file);
    }
    /* Clear the previous worker's stop request only after the path is
     * ready. */
    stopping = 0;
    /* 0x18 is the PSP scheduling priority. The following argument
     * reserves a 32 KiB stack. The large codec buffers live outside it. */
    worker = sceKernelCreateThread("psplayer_audio", audio_thread, 0x18, 32 * 1024, PSP_THREAD_ATTR_USER, NULL);
    /* A negative ID cannot be started. Publish Loading before starting a
     * valid thread because it may begin writing state immediately. */
    if (worker < 0) return;
    state = PLAYBACK_LOADING;
    if (sceKernelStartThread(worker, 0, NULL) < 0) {
        /* A failed start still owns a thread ID. Discard it so Stop will
         * skip the join and the UI can report the failure. */
        sceKernelDeleteThread(worker);
        worker = -1;
        state = PLAYBACK_ERROR;
    }
}

/**
 * @brief Flip the request only during playback. The worker checks it between
 *        audio blocks.
 */
void mp3_toggle_pause(void) {
    /* Pause is a separate request flag. Ignore toggles while opening, idle,
     * finished or failed so a later track cannot inherit them. */
    if (state == PLAYBACK_PLAYING) paused = !paused;
}

/**
 * @brief Read the worker state once before applying the UI pause request.
 * @return Playback snapshot with pause shown only for a playing worker.
 */
PlaybackState mp3_state(void) {
    /* Keep one snapshot of state. A completion or error takes precedence
     * over a pause request that has yet to be cleared. */
    PlaybackState current = state;
    return current == PLAYBACK_PLAYING && paused ? PLAYBACK_PAUSED : current;
}

/**
 * @brief Read the time counter published by the worker.
 * @return Whole seconds submitted to audio output, including queued frames.
 */
unsigned int mp3_seconds(void) {
    /* This counter measures submitted audio. Buffered samples may still be
     * waiting to reach the speakers. */
    return seconds;
}

/**
 * @brief Find the last path separator without allocating a second string.
 * @return Borrowed filename inside the saved path, subject to change on the
 *         next play request.
 */
const char *mp3_name(void) {
    /* strrchr finds the final slash. Advance past it only on a match. Both
     * return paths point inside the same static array. */
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
