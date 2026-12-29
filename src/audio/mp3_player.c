/**
 * @file mp3_player.c
 * @brief Keep a song playing while the listener uses the rest of the player.
 *
 * Suppose you press Play and immediately open Files. The file list can
 * respond because main() never sits in a loop playing the whole song. It
 * asks the PSP to run audio_thread() separately. That thread reads a little
 * sound, sends it to the speakers and repeats until the song ends or you
 * stop it.
 *
 * To follow one song, start with mp3_play(). It saves the name and asks
 * start_worker() to run the audio thread. Inside that thread, decoder.c
 * chooses native MP3, plain WAV or software FLAC. audio_output.c sends samples to
 * the PSP. Back in the main loop, mp3_update() checks whether sound has
 * started or ended.
 *
 * The hardest case is Next. The PSP must finish with the old song before we
 * give its decoder to a new song. Look for retiring below. It means "we have
 * asked the old thread to stop and are still waiting for it".
 * System sleep uses a separate signal. An MP3 worker closes the file
 * before sleep and keeps the decoder until main asks it to stop on wake.
 * The next worker starts the selected song from the beginning.
 */
#include "mp3_player.h"
#include "audio_output.h"
#include "decoder.h"
#include "pcm_reader.h"

#include <pspkernel.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

/* Both threads use the same seven on/off signals. The PSP groups them into
 * an event flag, a number where each bit has its own meaning. Shifting 1u
 * left by six places, for example, makes 64 for the final bit.
 * Several signals can be on at once without overwriting each other. */
enum playback_event {
    AUDIO_RUN      = 1u << 0, /**< screen permits the next block. Pause clears it. */
    AUDIO_STOP     = 1u << 1, /**< screen cancels this worker, even while paused. */
    AUDIO_STARTED  = 1u << 2, /**< Worker submitted at least one block. */
    AUDIO_FINISHED = 1u << 3, /**< Natural end after closing the decoder. */
    AUDIO_FAILED   = 1u << 4, /**< Cancelled or failed. Never auto-advance. */
    AUDIO_SLEEP    = 1u << 5, /**< Main asks the worker to close the file. */
    AUDIO_PARKED   = 1u << 6  /**< Output and MP3 file closed, waiting for Stop. */
};

/* The PSP returns small numbers called IDs when we create a thread and
 * its signal storage. Save them here so main can refer to those same
 * objects later. A worker ID of -1 means no audio thread to manage. */
static SceUID worker = -1;
static SceUID events;
/* path holds the newest requested song. state is what we show the
 * listener. If retiring is 1, the old song is still closing. Loading
 * means there is a replacement to play after it closes. Idle means just
 * stop. */
static char path[MP3_PATH_SIZE];
/* Only main reads or writes this pending offset. The worker receives
 * its own starting value through the atomic clock at thread creation. */
static unsigned int requested_second;
static PlaybackState state;
static int retiring;
/* The audio thread writes seconds while main reads it. Declaring it
 * atomic lets main read a complete old or new number even if the PSP
 * switches threads at precisely that moment. */
static atomic_uint seconds;

/**
 * @brief Let the sound thread run, sleep while paused or leave on Stop.
 *
 * Think about pressing Stop on a paused song. The thread is asleep, so
 * checking a variable inside its playing loop would be too late. The PSP can
 * wake it for any of three signals. RUN means continue the song.
 * STOP or SLEEP leaves the loop, even if RUN is also set.
 *
 * @return 1 to continue, 0 on Stop, sleep or kernel failure.
 */
static int wait_for_playback(void) {
    /* bits receives the signals that are on when we wake. During play RUN
     * stays on, so usually this function has no waiting to do. During
     * Pause all three bits are off and the PSP lets other threads use the
     * processor. */
    u32 bits;
    /* Combining the bits with a vertical bar tells the PSP which signals
     * interest us. WAITOR means either one will do. The final NULL means
     * no time limit. If the wait itself fails, stop playing. */
    if (sceKernelWaitEventFlag(events, AUDIO_RUN | AUDIO_STOP | AUDIO_SLEEP, PSP_EVENT_WAITOR,
                               &bits, NULL) < 0) return 0;
    /* Either exit bit wins over RUN. Sleep and Stop differ only after
     * the speaker channel has finished with the last output block. */
    return !(bits & (AUDIO_STOP | AUDIO_SLEEP));
}

/**
 * @brief Play one song a small piece at a time and count how much has
 *        played.
 *
 * A stereo frame is a pair of numbers, one for the left speaker and one for
 * the right, at one instant. At 44,100 frames per second it takes 44,100
 * pairs to make one second of sound. We send many pairs together as a block
 * to reduce the number of calls to the PSP.
 *
 * One trip through the loop gets the next block, checks again for Pause or
 * Stop and gives that block to the audio output. Only then do we count it
 * toward the clock. The output call waits when the PSP is busy, so we
 * naturally follow the pace of the music.
 *
 * The local frame count always begins at zero, even on resume. That
 * lets the first successful output signal Playing exactly once.
 *
 * @param second Whole seconds skipped before the first audible block.
 * @param rate Positive stereo frame rate returned by decoder_open().
 * @return 0 after a real end and drain, DECODER_RETRY for an early MP3
 *         interruption in the first second, otherwise -1.
 */
static int output_track(int rate, unsigned int second) {
    /* We know the song's speed but learn how many frames the PSP must
     * accept per call only after decoding the first block. reserved
     * starts at zero. frames totals the blocks we have sent. Keep result
     * at -1 until we know we reached the end of real audio. */
    AudioOutput output = {.rate = rate, .reserved = 0};
    unsigned int frames = 0;
    int result = -1;
    /* Each successful turn sends one more block. Pause waits here without
     * spinning. Stop gives us zero and ends the loop. A break below also
     * lands at audio_output_close(), so even a broken song gives the
     * output channel back. */
    while (wait_for_playback()) {
        /* samples will point at the first value in the decoder's memory.
         * Passing &samples lets decoder_read() fill in that address. Its
         * return value, count, says how many left/right pairs are
         * available there. */
        int16_t *samples;
        int count = decoder_read(&samples);
        /* Zero means end of file and a negative value means an error.
         * Neither gives us samples to play. */
        if (count <= 0) {
            /* Only end of file after real output counts as Finished. A
             * file that never yielded a frame keeps the initial error
             * result. */
            if (count == 0 && frames) result = 0;
            /* Restarting a song minutes later would lose the listener's
             * place. Permit a single replay only before the first clock
             * tick. The normal output cleanup still runs below. */
            if (count == DECODER_RETRY && frames < (unsigned int)rate) result = DECODER_RETRY;
            /* Leave the loop through channel cleanup regardless of which
             * end condition occurred. */
            break;
        }
        /* Reading a slow file takes time. The listener might have pressed
         * Pause since the top of the loop. In that case wait here with
         * this exact block ready. Stop leaves without sending it. */
        if (!wait_for_playback()) break;
        /* A rejected block did not play. Leave before counting its frames
         * and before telling the main thread that playback started. */
        if (audio_output_write(&output, samples, count) < 0) break;

        /* Remember whether the total was zero before adding this block.
         * Divide the new total by frames per second. Both numbers are
         * integers, so the fractional second drops away. We share only
         * this number, so memory_order_relaxed is enough. Seeing it never
         * grants access to the sample buffer. */
        int first = frames == 0;
        frames += count;
        atomic_store_explicit(&seconds, second + frames / rate, memory_order_relaxed);
        /* Only the first successful submission moves Loading to Playing.
         * Later submissions update the clock alone. */
        if (first) sceKernelSetEventFlag(events, AUDIO_STARTED);
    }
    /* A release failure overrides even a clean end of stream. */
    if (audio_output_close(&output) < 0) return -1;
    /* Preserve the distinction between a natural finish and a failed or
     * interrupted stream for audio_thread(). */
    return result;
}

/**
 * @brief Reach a saved time when starting in the middle failed.
 *
 * Try the normal beginning once. Let the PSP unpack each block at its
 * own speed without opening a speaker channel. At 44,100 Hz, 25 seconds
 * means 1,102,500 stereo pairs. After 958 blocks of 1,152 pairs we are
 * within one block of that point. Only then may output_track() play.
 * A long song can take longer this way, so check Stop before every read.
 *
 * @param file Thread's private path, borrowed until this call returns.
 * @param second Whole seconds to skip, less than a day.
 * @return Sample rate with the decoder open at the target, or -1 after cleanup.
 */
static int recover_position(const char *file, unsigned int second) {
    /* Passing zero bypasses the packet search and its warm-up completely.
     * Keep the real target separate for counting the discarded samples. */
    unsigned int beginning = 0;
    int rate = decoder_open(file, &beginning, wait_for_playback);
    /* A failed ordinary open already released its resources. */
    if (rate <= 0) return -1;

    /* At 48 kHz even 86,399 seconds fits in an unsigned 32-bit count.
     * Each read removes a block from the distance left to travel. */
    unsigned int left = second * rate;
    while (left) {
        /* Stop, Next and exit must all release the decoder promptly.
         * No pointer to the discarded samples outlives this turn. */
        int16_t *discard;
        int count = wait_for_playback() ? decoder_read(&discard) : -1;
        /* A cancellation, decoder error or early end cannot be counted
         * as a successful resume. Give back the stream before returning. */
        if (count <= 0) {
            decoder_close();
            return -1;
        }
        /* The target usually falls inside a block. Clamp to zero so
         * subtracting 1,152 from 36 cannot wrap to a huge unsigned value. */
        left = (unsigned int)count >= left ? 0 : left - count;
    }
    /* The next decoded block is the first one the speakers should hear. */
    return rate;
}

/**
 * @brief Open the requested song, play it and tell the main loop how it
 *        ended.
 *
 * The PSP starts here with a copy of the filename. If you press Next while
 * this song is still opening, the new filename cannot overwrite the copy we
 * are using. On the way out we close the song before telling main that it
 * may start another one.
 *
 * @param args Bytes in the copy of the path, including the final zero.
 * @param argp The thread's own copy of the filename. Use only while it runs.
 * @return 0 to the PSP. A separate signal tells main how the song ended.
 */
static int audio_thread(SceSize args, void *argp) {
    /* Default to failure. If Stop arrived before this thread even
     * started, we can skip opening the file and let main discard the
     * result. */
    int result = -1;
    /* A missing argument means there is no valid filename to open. */
    if (args) {
        /* Main seeds the clock before starting this worker. The next
         * worker cannot change it until this one releases the decoder. */
        unsigned int second = atomic_load_explicit(&seconds, memory_order_relaxed);
        /* The queue always starts at zero and gets one retry. The
         * decoder interface still accepts a seek request, which has
         * its own recovery path, so never stack another restart on it.
         * Check Stop before each attempt, including after cleanup. */
        int attempts = second ? 1 : 2;
        /* Each pass consumes an attempt. Stop cancels any remaining one. */
        for (int i = 0; i < attempts && wait_for_playback(); ++i) {
            int rate = decoder_open(argp, &second, wait_for_playback);
            /* An unsuccessful seek closed everything. Reopen at the
             * beginning and quietly decode up to the saved time. */
            if (rate < 0 && second && wait_for_playback()) {
                rate = recover_position(argp, second);
            }
            /* Only a successful open owns a stream. Drain output and
             * close the old file, handle and pool before starting over. */
            if (rate > 0) {
                result = output_track(rate, second);
                u32 bits; /* The poll copies pending worker signals here. */
                /* The output channel is now closed. A pending SLEEP lets
                 * the worker put down the MP3 file before the PSP sleeps.
                 * All other readers take their usual close path below. */
                if (sceKernelPollEventFlag(events, AUDIO_SLEEP, PSP_EVENT_WAITOR, &bits) >= 0 &&
                    decoder_prepare_sleep()) {
                    /* Main may already have timed out. STOP remains set
                     * until the thread ends, so even an early wake works.
                     * A failed signal or wait falls through to cleanup. */
                    if (sceKernelSetEventFlag(events, AUDIO_PARKED) >= 0)
                        sceKernelWaitEventFlag(events, AUDIO_STOP, PSP_EVENT_WAITOR, &bits, NULL);
                }
                decoder_close();
            } else {
                /* Setup already cleaned up. Preserve its reason for failing. */
                result = rate;
            }
            /* A normal end, cancellation or permanent error is final.
             * Two early failures also end the loop with a nonzero result,
             * so main stays on the same row instead of skipping the album. */
            if (result != DECODER_RETRY) break;
        }
    }
    /* Signal only after releasing the stream. Main discards this event
     * if it has already asked for Stop or selected a replacement. */
    sceKernelSetEventFlag(events, result == 0 ? AUDIO_FINISHED : AUDIO_FAILED);
    /* This zero reports that the thread itself ended. The event bits above
     * carry the separate playback outcome. */
    return 0;
}

/**
 * @brief Give back the PSP resources used by a thread that has ended.
 *
 * There is a small gap between sending the final message and actually
 * returning from audio_thread(). If the PSP still sees a live thread, leave
 * its message storage intact and try again on the next trip through main().
 * This avoids making the buttons wait.
 *
 * @return 1 when both are gone, 0 if the thread cannot yet be deleted.
 */
static int collect_worker(void) {
    /* A still-running thread can use its event. Keep it alive and retry
     * collection on a later poll. */
    if (sceKernelDeleteThread(worker) < 0) return 0;
    sceKernelDeleteEventFlag(events);
    worker = -1;
    retiring = 0;
    /* The decoder slot is now free. A pending Play may start its own
     * worker. */
    return 1;
}

/**
 * @brief Ask the PSP to run audio_thread() for the saved song.
 *
 * First we need a way to exchange signals with the new thread. Then we ask
 * the PSP for a thread and finally tell it to start. These are three
 * separate operations that can fail. For instance, if creating the thread
 * fails, we still have to give back the place we made for its signals.
 */
static void start_worker(void) {
    /* Start with Error so that any early return tells the screen setup
     * failed. Create fresh signals with just RUN set. WAITMULTIPLE lets
     * the audio thread wait for permission while main checks for a reply. */
    state = PLAYBACK_ERROR;
    events = sceKernelCreateEventFlag("psplayer_audio", PSP_EVENT_WAITMULTIPLE,
                                      AUDIO_RUN, NULL);
    /* Without a shared event object the main thread could never stop the thread.
     * Abort before creating it. */
    if (events < 0) return;

    /* 0x18 is 24 written in hexadecimal. The PSP gives this thread
     * priority over the main thread at 32 because delays can leave a gap
     * in the sound. The 32 KiB is private working space for function
     * calls and the copy of the path. */
    worker = sceKernelCreateThread("psplayer_audio", audio_thread, 0x18,
                                    32 * 1024, PSP_THREAD_ATTR_USER, NULL);
    /* Thread creation failed after allocating the event. Delete that lone
     * resource and keep the error state. */
    if (worker < 0) {
        sceKernelDeleteEventFlag(events);
        return;
    }
    /* Seed the new worker only after the previous one has retired. */
    atomic_store_explicit(&seconds, requested_second, memory_order_relaxed);
    /* strlen counts letters up to the final zero. Add one so the PSP
     * copies that zero too and the new thread knows where the path ends.
     * A failed start still leaves a thread ID for us to release. */
    if (sceKernelStartThread(worker, strlen(path) + 1, path) < 0) {
        /* A never-started thread is dormant and still owns an ID. */
        collect_worker();
        return;
    }
    /* Only the main thread sets state. Even a fast completion waits in the flag. */
    state = PLAYBACK_LOADING;
}

/**
 * @brief Check whether the current song has started or ended.
 *
 * Imagine pressing Next twice while A is playing. A is still closing, B was
 * requested first, and C is now the saved choice. When A reports that it
 * ended, we ignore its outcome and start C. Treating that same message as a
 * normal end would skip another song.
 *
 * The function checks once and returns immediately when there is nothing to
 * do. Main calls it again on the next turn, even while browsing albums.
 */
void mp3_update(void) {
    /* Main gives the queue one turn to start the next song after an end.
     * If no worker took over, release any cached decoder now. With no
     * module this is just an ID check. There is no audio event to poll. */
    if (worker < 0) {
        pcm_release();
        return;
    }
    u32 bits;
    /* Poll without waiting. A negative result supplies no new state, so
     * let the main thread continue processing input. */
    if (sceKernelPollEventFlag(events, AUDIO_STARTED | AUDIO_FINISHED | AUDIO_FAILED,
                               PSP_EVENT_WAITOR, &bits) < 0) return;
    /* We got a reply, but neither Finished nor Failed is set. That leaves
     * Started. A song that started and ended before we checked would have
     * both bits set, and must go through the end handling below. */
    if (!(bits & (AUDIO_FINISHED | AUDIO_FAILED))) {
        /* STARTED remains set. Apply it only once and never to a new
         * selection, a paused track or an explicit Stop. */
        if (!retiring && state == PLAYBACK_LOADING) state = PLAYBACK_PLAYING;
        /* The worker is still playing or paused. Leave the collection code
         * for a terminal event. */
        return;
    }

    /* Save the answer to "did we ask this song to stop?" before
     * collect_worker resets retiring. We need it to distinguish a Skip
     * from a song reaching the end on its own. */
    int cancelled = retiring;
    /* A completion bit can precede actual thread termination. Retry on the
     * next frame until the old resources are free. */
    if (!collect_worker()) return;
    /* The old result belongs to a cancelled request. Never publish it as a
     * natural finish. */
    if (cancelled) {
        /* A replacement left Loading behind. Plain Stop left Idle instead,
         * so in that case no new thread starts. */
        if (state == PLAYBACK_LOADING) start_worker();
        return;
    }
    /* Automatic advance requires an uncancelled natural end. */
    state = bits & AUDIO_FINISHED ? PLAYBACK_FINISHED : PLAYBACK_ERROR;
}

/**
 * @brief Stop the sound while remembering which track was selected.
 *
 * There are two moments to distinguish. Right now the screen can show Ready.
 * A little later the sound thread finishes the samples already sent to the
 * PSP and frees its resources. Mark it as retiring so mp3_update() knows to
 * ignore its final song result.
 */
void mp3_stop(void) {
    /* If a thread exists and has not already been asked to stop, set STOP
     * once. It wakes a paused thread too. The assignment after this block
     * also cancels a replacement that was waiting to play. */
    if (worker >= 0 && !retiring) {
        retiring = 1;
        sceKernelSetEventFlag(events, AUDIO_STOP);
    }
    state = PLAYBACK_IDLE;
}

/**
 * @brief Close the file for sleep without unloading MP3 during the switch.
 *
 * A paused worker must also wake to release the file. The existing event
 * lets either side arrive first. Main resumes its normal shutdown path
 * after wake, or immediately if the worker already finished.
 *
 * @verbatim
 * main sends SLEEP -> worker drains output and closes the MP3 file
 * main sees PARKED <- worker waits with the codec still loaded
 * main sends STOP  -> worker releases the codec on wake or exit
 * @endverbatim
 */
void mp3_prepare_sleep(void) {
    /* A previous Stop must finish normally. If the PSP rejects the new
     * signal, still try the ordinary Stop path before going to sleep. */
    if (worker < 0 || retiring || sceKernelSetEventFlag(events, AUDIO_SLEEP) < 0) {
        mp3_shutdown();
        return;
    }
    SceUInt timeout = 500000; /* Half a second, within the callback wait. */
    u32 bits; /* The first reply tells us which cleanup path took effect. */
    /* A parked MP3 keeps its resources. On timeout leave the live worker
     * alone too. Main sends STOP in both cases when the system returns. */
    if (sceKernelWaitEventFlag(events, AUDIO_PARKED | AUDIO_FINISHED | AUDIO_FAILED,
                               PSP_EVENT_WAITOR, &bits, &timeout) < 0 ||
        (bits & AUDIO_PARKED)) return;
    /* A different format or an already finished song can close now. */
    mp3_shutdown();
}

/**
 * @brief Give the current song time to close after sleep or on exit.
 *
 * Main normally keeps checking for a finished worker as you browse.
 * After wake it needs the old worker to release its decoder. Stop also
 * signals a parked worker so it can close the song. If it takes too long, mp3_play() can queue a new
 * request after wake, but only mp3_update() can finish the handover.
 */
void mp3_shutdown(void) {
    mp3_stop();
    /* Allow 500 ms for the last block and for buffered sound to finish
     * (up to 250 ms). A driver may stall. On timeout the worker still
     * owns its event until main can check again after wake or the whole
     * application exits. Deleting that event here could strand the worker. */
    SceUInt timeout = 500000;
    /* Only wait if a thread exists. A successful wait means it can no
     * longer touch its signals, so it is safe to give them back to the
     * PSP. */
    if (worker >= 0 && sceKernelWaitThreadEnd(worker, &timeout) >= 0) {
        collect_worker();
    }
    /* Sleep and exit have no next poll. After a timeout the worker
     * still owns the module and may be executing its instructions. */
    if (worker < 0) pcm_shutdown();
}

/**
 * @brief Remember the newest song request and arrange to play it.
 *
 * A path like demo/track.mp3 depends on which directory we start from. A new
 * PSP thread does not inherit that directory. Resolve the name here while
 * main still knows it. If another song is closing, leave the full name for
 * mp3_update() to start later.
 *
 * @param second Whole seconds to resume, zero for an ordinary start.
 * @param file Song path to copy. NULL stops playback and signals an error.
 */
void mp3_play(const char *file, unsigned int second) {
    mp3_stop();
    /* Keep the offset paired with the newest path while an earlier
     * song closes. The decoder accepts less than one day of samples. */
    requested_second = second < 86400 ? second : 0;
    /* Invalid requests also supersede the old track. Leave Error visible
     * and reserve space for the trailing zero on every successful copy. */
    state = PLAYBACK_ERROR;
    /* Check for NULL first. The length must leave room for the terminating
     * zero or the worker could read past the path. */
    if (!file || strlen(file) >= sizeof(path)) return;
    /* The new thread has no working directory. A device path already
     * includes its prefix, while a relative name needs the folder where
     * main started. */
    if (strchr(file, ':')) {
        strcpy(path, file);
    } else {
        /* Relative names need the directory prefix from this thread. Build it
         * in the same buffer that the kernel later copies.
         * An unknown working directory makes a relative filename
         * ambiguous. Keep the failed request from reaching the worker. */
        if (!getcwd(path, sizeof(path))) return;
        /* Count the letters in the folder we just found. We may need a
         * slash before the filename, and we always need a final zero. */
        size_t used = strlen(path);
        /* Leave space for a separator and the final zero. Check used
         * before looking at the preceding character. */
        if (!used || used + 1 + strlen(file) >= sizeof(path)) return;
        /* Add exactly one separator. Increment used only when we actually
         * stored a slash. */
        if (path[used - 1] != '/') path[used++] = '/';
        strcpy(path + used, file);
    }
    /* A retiring worker still owns the codec. Leave the replacement in
     * Loading for mp3_update, otherwise start immediately. */
    if (retiring) state = PLAYBACK_LOADING;
    /* No previous owner remains. Hand the path to the kernel immediately. */
    else start_worker();
}

/**
 * @brief Pause a playing song or continue a paused song at the same place.
 *
 * The decoder has already found our place in the song. To pause we let the
 * sound thread go to sleep at its next check. To resume we wake the same
 * thread, which still has its samples and its place in the file. No second
 * file open or search is needed.
 */
void mp3_toggle_pause(void) {
    /* This PSP call takes the bits to keep. Flipping RUN with ~ makes a
     * number with every bit set except RUN. Passing it clears only
     * permission to play, preserving any other message. */
    if (state == PLAYBACK_PLAYING) {
        /* Update the screen only if the PSP really changed that
         * permission. */
        if (sceKernelClearEventFlag(events, ~AUDIO_RUN) >= 0) state = PLAYBACK_PAUSED;
    } else if (state == PLAYBACK_PAUSED) {
        /* A paused worker is waiting for a bit. Restoring RUN wakes it at its
         * current block. */
        if (sceKernelSetEventFlag(events, AUDIO_RUN) >= 0) state = PLAYBACK_PLAYING;
    }
}

/**
 * @brief Read the playback status that the screens should use.
 *
 * The audio thread sends messages. Only mp3_update() and the main thread's
 * playback commands change this variable. That means the label cannot change
 * halfway through drawing a screen just because a new audio message arrived.
 *
 * @return Latest state after requests and the last mp3_update().
 */
PlaybackState mp3_state(void) {
    /* A worker event cannot change the main thread halfway through a frame. */
    return state;
}

/**
 * @brief Get the number of complete seconds to show on the clock.
 *
 * At 44,100 frames per second, 88,199 frames count as one whole second. The
 * next frame brings the total to two. During a song change the counter may
 * still belong to the old thread. Show the new song's requested time.
 *
 * @return Whole seconds of sound sent to the PSP for the current song.
 */
unsigned int mp3_seconds(void) {
    /* During startup show the requested time instead of briefly
     * displaying zero or the outgoing song's final clock. */
    if (state == PLAYBACK_LOADING) return requested_second;
    /* Hide the old counter during a change of song. A paused or finished
     * song still has a useful final time, so let those states read it. */
    if (retiring || state == PLAYBACK_IDLE || state == PLAYBACK_ERROR) return 0;
    /* The result belongs to the current displayable track. No pointer into
     * the worker is returned. */
    return atomic_load_explicit(&seconds, memory_order_relaxed);
}

/**
 * @brief Find the filename at the end of the saved path.
 *
 * For ms0:/MUSIC/Piano/First.mp3 the last slash sits right before First.mp3.
 * Adding one moves from the slash to F. Returning that position lets the
 * screen read the name without making a second string.
 *
 * @return Filename within the current path. The next Play can replace it.
 */
const char *mp3_name(void) {
    /* Both paths point inside the main thread's array. Skip only a real
     * separator. */
    const char *slash = strrchr(path, '/');
    /* With a separator, advance past it. A bare filename already starts at
     * the correct byte. */
    return slash ? slash + 1 : path;
}
