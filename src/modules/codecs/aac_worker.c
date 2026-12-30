/**
 * @file aac_worker.c
 * @brief Give software AAC its own stack for the duration of one song.
 *
 * When you switch from Main to HE v2 the player drains the speakers,
 * stops the old module and loads the new one. Each PRX links this file
 * separately. Only the active module owns a thread and an event flag.
 * The normal player still makes one call per packet and can reuse its
 * 32 KiB stack for any format. No request copies the decoded sound.
 */
#include "aac_worker.h"
#include <pspkernel.h>

/* Points inside the loaded module until its thread has finished. */
static AacDecode decode_packet;
/* One packet can be outstanding. The caller owns the slots until it
 * posts REQUEST. Only the decoder touches them until it posts COMPLETE.
 * A null destination asks the thread to leave instead of decoding. */
enum { REQUEST = 1, COMPLETE = 2 };
static SceUID events, thread; /* Created once per song, released before unload. */
static int16_t *destination;  /* Borrowed bank, valid through the reply. */
static unsigned int length;   /* Compressed bytes in packet for this call. */
static int result;            /* Number of stereo pairs or a negative error. */

/**
 * @brief Sleep until the player lends us a packet or closes this song.
 *
 * Each pass consumes one request. The two bits act like a doorbell
 * and its reply. Clearing the bit we received prevents a second pass
 * from reading the same compressed bytes twice.
 *
 * @param args Unused startup byte count. The module holds the slots.
 * @param argp Unused startup pointer.
 * @return Zero after shutdown or a lost event handle.
 */
static int decode_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Stop waits for the thread itself, so a shutdown needs no reply. */
    while (sceKernelWaitEventFlag(events, REQUEST, PSP_EVENT_WAITCLEAR, NULL, NULL) == 0) {
        /* A null bank belongs to module_stop. No packet follows it. */
        if (!destination) break;
        result = decode_packet(destination, length);
        /* Release the bank even on failure so the caller can close us. */
        sceKernelSetEventFlag(events, COMPLETE);
    }
    /* Return to the kernel before module_stop releases our stack. */
    return 0;
}

/**
 * @brief Lend the decoder one free row and wait for the finished sound.
 *
 * The player expects a synchronous call. It sleeps while the decoder writes
 * straight into the chosen row, so there is no copy or polling loop.
 * Restore the player's global pointer before handing control back.
 *
 * @param output One of the module's two aligned stereo banks.
 * @param bytes Compressed packet length, checked by decode_packet.
 * @return Verified stereo pairs or -1 if the handoff or decode failed.
 */
static int submit_packet(int16_t *output, unsigned int bytes) {
    void *previous; /* The module and player address different globals. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    destination = output;
    length = bytes;
    int pairs = -1; /* Never play a stale result after a failed exchange. */
    /* Wait only after a successful request. The reply releases the row. */
    if (sceKernelSetEventFlag(events, REQUEST) == 0 &&
        sceKernelWaitEventFlag(events, COMPLETE, PSP_EVENT_WAITCLEAR, NULL, NULL) == 0)
        pairs = result;
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* The worker submits only a verified row and closes on failure. */
    return pairs;
}

/**
 * @brief Start one sleeping decoder and return the player's entry point.
 *
 * A 25,040-byte FAAD2 stereo call can nest several 8 KiB calls.
 * FDK has a 35,552-byte call of its own. A private 64 KiB stack
 * handles either chain. Thread creation happens once per song.
 *
 * @param decode Module function to run on that stack.
 * @param name Short PSPLink name for the thread, valid during creation.
 * @param flag Short name for the two-way event.
 * @return A synchronous decoder or NULL after releasing partial resources.
 */
AacDecode aac_worker_start(AacDecode decode, const char *name, const char *flag) {
    decode_packet = decode;
    /* The empty flag lets both sides wait for their respective bits. */
    events = sceKernelCreateEventFlag(flag, PSP_EVENT_WAITMULTIPLE, 0, NULL);
    /* A missing flag leaves nothing to release. */
    if (events < 0) return NULL;
    /* Priority 24 matches the player thread waiting for our answer. */
    thread = sceKernelCreateThread(name, decode_thread, 0x18,
                                   64 * 1024, PSP_THREAD_ATTR_USER, NULL);
    /* Only a running thread can answer a request. Short circuiting
     * skips the start call when creation itself failed. */
    if (thread >= 0 && sceKernelStartThread(thread, 0, NULL) == 0)
        return submit_packet;
    /* An allocated thread that never ran does not need a stop signal. */
    if (thread >= 0) sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
    /* The module still owns its library handle and must close it. */
    return NULL;
}

/**
 * @brief Wait for the decoder to finish before its library disappears.
 *
 * After the speaker drains, the last packet has already been answered.
 * Send an empty request and wait for the thread to exit. Reversing the
 * order would leave the player waiting for a thread still asleep.
 */
void aac_worker_stop(void) {
    /* The last synchronous call has returned. Wake the idle decoder
     * with the shutdown marker, then join it before freeing its code. */
    destination = NULL;
    sceKernelSetEventFlag(events, REQUEST);
    sceKernelWaitThreadEnd(thread, NULL);
    sceKernelDeleteThread(thread);
    sceKernelDeleteEventFlag(events);
}
