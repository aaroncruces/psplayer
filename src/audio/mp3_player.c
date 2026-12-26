/**
 * @file
 * @brief Hand one track at a time to the PSP audio worker.
 *
 * The UI owns the latest request. Only the worker touches the decoder and
 * output. A skip replaces the waiting path while the old worker drains.
 * Only application exit can wait for a thread, with a finite time limit.
 */
#include "mp3_player.h"
#include "audio_output.h"
#include "decoder.h"

#include <pspkernel.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

/* One kernel flag per active track. Bits stay set until explicitly
 * cleared or the flag is deleted. STOP always wins over RUN. */
enum playback_event {
    AUDIO_RUN      = 1u << 0, /**< UI permits the next block. Pause clears it. */
    AUDIO_STOP     = 1u << 1, /**< UI cancels this worker, even while paused. */
    AUDIO_STARTED  = 1u << 2, /**< Worker submitted at least one block. */
    AUDIO_FINISHED = 1u << 3, /**< Natural end after closing the decoder. */
    AUDIO_FAILED   = 1u << 4  /**< Cancelled or failed. Never auto-advance. */
};

/* The UI owns the IDs. The worker borrows events until it exits. A
 * negative worker means no thread or event object needs collecting. */
static SceUID worker = -1;
static SceUID events;
/* One pending slot. While retiring is set, Loading requests a replacement.
 * Idle and Error discard the old result without starting another song. */
static char path[MP3_PATH_SIZE];
static PlaybackState state;
static int retiring;
/* Only the active worker writes the clock. A single atomic word lets
 * the UI read a whole second without locking across an audio call. */
static atomic_uint seconds;

/**
 * @brief Wait for permission to decode a block or for cancellation.
 * @return 1 to continue, 0 on Stop or kernel failure.
 */
static int wait_for_playback(void) {
    /* RUN stays set throughout playback, so the normal path returns
     * immediately. With neither bit set, sleep without a timer. OR lets
     * Stop wake a paused thread. The returned pattern can contain both. */
    u32 bits;
    if (sceKernelWaitEventFlag(events, AUDIO_RUN | AUDIO_STOP, PSP_EVENT_WAITOR,
                               &bits, NULL) < 0) return 0;
    return !(bits & AUDIO_STOP);
}

/**
 * @brief Submit stereo blocks until stop, error or natural completion.
 * @param rate Positive stereo frame rate returned by decoder_open().
 * @return 0 only after nonempty playback, natural EOF and clean release.
 */
static int output_track(int rate) {
    /* The first block determines the output channel's reservation size.
     * Until a nonempty track ends normally, assume the request failed. */
    AudioOutput output = {.rate = rate, .reserved = 0};
    unsigned int frames = 0;
    int result = -1;
    while (wait_for_playback()) {
        /* Zero means EOF. A negative count means a decoder error. Both
         * paths must drain any queued audio before releasing the decoder. */
        int16_t *samples;
        int count = decoder_read(&samples);
        if (count <= 0) {
            if (count == 0 && frames) result = 0;
            break;
        }
        /* Recheck after a potentially slow refill. A pause holds this
         * borrowed block until resume. Stop discards it without output. */
        if (!wait_for_playback()) break;
        if (audio_output_write(&output, samples, count) < 0) break;

        /* Count only accepted frames. The clock is independent of other
         * data, so the atomic store needs no additional ordering barrier. */
        int first = frames == 0;
        frames += count;
        atomic_store_explicit(&seconds, frames / rate, memory_order_relaxed);
        if (first) sceKernelSetEventFlag(events, AUDIO_STARTED);
    }
    /* A release failure overrides even a clean end of stream. */
    if (audio_output_close(&output) < 0) return -1;
    return result;
}

/**
 * @brief Run the private copy of one request and signal completion.
 * @param args Size in bytes of the terminated path copied by the kernel.
 * @param argp Path on the worker stack, valid for this invocation.
 * @return Zero to the kernel. The event carries the playback result.
 */
static int audio_thread(SceSize args, void *argp) {
    /* A cancelled request can be superseded before its first time slice.
     * Do not open it. A failed decoder setup unwinds its own resources. */
    int result = -1;
    if (args && wait_for_playback()) {
        int rate = decoder_open(argp);
        if (rate > 0) {
            result = output_track(rate);
            decoder_close();
        }
    }
    /* Signal only after releasing the stream. The UI discards this event
     * if it has already asked for Stop or selected a replacement. */
    sceKernelSetEventFlag(events, result == 0 ? AUDIO_FINISHED : AUDIO_FAILED);
    return 0;
}

/**
 * @brief Release the active worker and event IDs on the UI thread.
 * @return 1 when both are gone, 0 if the thread cannot yet be deleted.
 */
static int collect_worker(void) {
    /* A completion event can precede the thread's return. The kernel
     * refuses deletion of a running thread. Leave its flag intact and
     * retry on the next frame instead of waiting inside the UI loop. */
    if (sceKernelDeleteThread(worker) < 0) return 0;
    sceKernelDeleteEventFlag(events);
    worker = -1;
    retiring = 0;
    return 1;
}

/**
 * @brief Launch the latest resolved path when no other worker owns audio.
 */
static void start_worker(void) {
    /* The worker can wait for RUN while the UI checks the result bits
     * on the same object. Start enabled, with no stale completion bits. */
    state = PLAYBACK_ERROR;
    events = sceKernelCreateEventFlag("psplayer_audio", PSP_EVENT_WAITMULTIPLE,
                                      AUDIO_RUN, NULL);
    if (events < 0) return;

    /* Retain priority 24 and the 32 KiB stack. The kernel copies the path
     * including its terminator onto that stack before StartThread returns.
     * Later UI requests may therefore reuse the one static path array. */
    worker = sceKernelCreateThread("psplayer_audio", audio_thread, 0x18,
                                    32 * 1024, PSP_THREAD_ATTR_USER, NULL);
    if (worker < 0) {
        sceKernelDeleteEventFlag(events);
        return;
    }
    atomic_store_explicit(&seconds, 0, memory_order_relaxed);
    if (sceKernelStartThread(worker, strlen(path) + 1, path) < 0) {
        /* A never-started thread is dormant and still owns an ID. */
        collect_worker();
        return;
    }
    /* Only the UI sets state. Even a fast completion waits in the flag. */
    state = PLAYBACK_LOADING;
}

/**
 * @brief Apply pending playback events once per UI update without waiting.
 */
void mp3_update(void) {
    /* No worker means no kernel query. The result bits remain readable
     * even if the first block and completion arrived in the same frame. */
    if (worker < 0) return;
    u32 bits;
    if (sceKernelPollEventFlag(events, AUDIO_STARTED | AUDIO_FINISHED | AUDIO_FAILED,
                               PSP_EVENT_WAITOR, &bits) < 0) return;
    if (!(bits & (AUDIO_FINISHED | AUDIO_FAILED))) {
        /* STARTED remains set. Apply it only once and never to a new
         * selection, a paused track or an explicit Stop. */
        if (!retiring && state == PLAYBACK_LOADING) state = PLAYBACK_PLAYING;
        return;
    }

    /* Snapshot cancellation before collecting the worker clears it.
     * Only the latest pending Play can use the released decoder. */
    int cancelled = retiring;
    if (!collect_worker()) return;
    if (cancelled) {
        if (state == PLAYBACK_LOADING) start_worker();
        return;
    }
    /* Automatic advance requires an uncancelled natural end. */
    state = bits & AUDIO_FINISHED ? PLAYBACK_FINISHED : PLAYBACK_ERROR;
}

/**
 * @brief Cancel output and any waiting request without joining the worker.
 */
void mp3_stop(void) {
    /* Repeated Stop or Skip requests share a single cancellation. The
     * old clock is hidden immediately and the selection stays replayable. */
    if (worker >= 0 && !retiring) {
        retiring = 1;
        sceKernelSetEventFlag(events, AUDIO_STOP);
    }
    state = PLAYBACK_IDLE;
}

/**
 * @brief Cancel playback during application shutdown and bound the final wait.
 */
void mp3_shutdown(void) {
    mp3_stop();
    /* Only after leaving the input loop, allow 500 ms for a final block
     * and the output drain (up to 250 ms). A stalled firmware call must
     * never make START wait forever. Leave live resources to process exit
     * on timeout rather than deleting an event a worker could still use. */
    SceUInt timeout = 500000;
    if (worker >= 0 && sceKernelWaitThreadEnd(worker, &timeout) >= 0) {
        collect_worker();
    }
}

/**
 * @brief Replace the pending request, resolving relative paths on the UI.
 * @param file Borrowed device or relative path. NULL fails the request.
 */
void mp3_play(const char *file) {
    mp3_stop();
    /* Invalid requests also supersede the old track. Leave Error visible
     * and reserve space for the trailing zero on every successful copy. */
    state = PLAYBACK_ERROR;
    if (!file || strlen(file) >= sizeof(path)) return;
    /* The new thread has no working directory. A device path already
     * includes its prefix, while a relative name needs the UI's cwd. */
    if (strchr(file, ':')) {
        strcpy(path, file);
    } else {
        if (!getcwd(path, sizeof(path))) return;
        /* Budget one slash and the terminator. Check used before looking
         * at the last character so an empty prefix cannot underflow. */
        size_t used = strlen(path);
        if (!used || used + 1 + strlen(file) >= sizeof(path)) return;
        if (path[used - 1] != '/') path[used++] = '/';
        strcpy(path + used, file);
    }
    /* While draining, mp3_update will launch the most recent path.
     * Otherwise the decoder is available immediately. */
    if (retiring) state = PLAYBACK_LOADING;
    else start_worker();
}

/**
 * @brief Change permission for the next block without losing decoder position.
 */
void mp3_toggle_pause(void) {
    /* ClearEventFlag takes a mask of bits to KEEP. Preserve STOP and the
     * result bits. Only reflect a change accepted by the kernel. */
    if (state == PLAYBACK_PLAYING) {
        if (sceKernelClearEventFlag(events, ~AUDIO_RUN) >= 0) state = PLAYBACK_PAUSED;
    } else if (state == PLAYBACK_PAUSED) {
        /* Setting RUN wakes the sleeping worker. Other states ignore pause. */
        if (sceKernelSetEventFlag(events, AUDIO_RUN) >= 0) state = PLAYBACK_PLAYING;
    }
}

/**
 * @brief Read the UI's current playback decision.
 * @return Latest state after requests and the last mp3_update().
 */
PlaybackState mp3_state(void) {
    /* A worker event cannot change the UI halfway through a frame. */
    return state;
}

/**
 * @brief Sample the clock without waiting for a block or channel release.
 * @return Whole seconds submitted for the visible request.
 */
unsigned int mp3_seconds(void) {
    /* Old audio may still be draining after Stop or a replacement. Never
     * attribute that worker's clock to a new selection or failed request. */
    if (retiring || state == PLAYBACK_IDLE || state == PLAYBACK_LOADING || state == PLAYBACK_ERROR) return 0;
    return atomic_load_explicit(&seconds, memory_order_relaxed);
}

/**
 * @brief Find the last path separator without allocating a second string.
 * @return Borrowed filename inside the saved path until the next request.
 */
const char *mp3_name(void) {
    /* Both paths point inside the UI's array. Skip only a real separator. */
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
