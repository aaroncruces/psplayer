/**
 * @file at3.c
 * @brief Play ATRAC3 and ATRAC3plus with the PSP's own sound decoder.
 *
 * Selecting a song loads this user module. The player has already
 * removed the file's labels. Whether the song came in an OMA file or
 * a game sound file, the audio worker now writes one packet here and
 * asks Sony's library to turn it into a row of left and right samples.
 *
 * The decoder remembers part of the previous packet to join the sounds.
 * Reserve it once per song. After the speakers finish, stopping this
 * module returns that reservation and unloading frees all three rows.
 */
#include "audio/codec.h"
#include <pspkernel.h>
#include <pspatrac3.h>
#include <pspaudiocodec.h>

/* This module uses the normal game privileges, like the AAC reader. */
PSP_MODULE_INFO("PSPlayerAT3", PSP_MODULE_USER, 1, 0);

/**
 * @brief Configure a reserved decoder for fixed-size packets.
 *
 * Sony's packet interface takes three consecutive integers. For example
 * an LP2 recording supplies 2, 2, 384. The first two are channel counts.
 *
 * @param id Reservation from sceAtracGetAtracID.
 * @param settings Borrowed input channels, output channels and packet bytes.
 * @return Negative if the firmware refuses this combination.
 */
extern int sceAtracLowLevelInitDecoder(int id, int *settings);

/**
 * @brief Ask the firmware to write one complete output block.
 *
 * Both lengths here are in bytes. For stereo shorts the caller divides
 * the result by four to learn how many sample times it can play.
 *
 * @param id Live decoder reservation.
 * @param source Borrowed compressed packet of the configured size.
 * @param consumed Receives bytes used from source.
 * @param pcm Borrowed output space for 2,048 stereo pairs.
 * @param written Receives valid output bytes.
 * @return A negative status on failure, otherwise check both lengths.
 */
extern int sceAtracLowLevelDecode(int id, unsigned char *source, int *consumed,
                                  int16_t *pcm, int *written);

/* A 64-byte boundary keeps each row on its own cache lines.
 *
 *     packet [0,2048) bytes -> decoder -> output[0] [0,8192)
 *                                     or output[1] [0,8192)
 *     AT3 uses only the first 4,096 bytes of its output row.
 */
static unsigned char packet[2048] __attribute__((aligned(64)));
static int16_t output[2][2048 * 2] __attribute__((aligned(64)));
static int id;          /* Live from a successful reservation through stop. */
static int bytes;       /* Exactly one compressed packet per call. */
static int pairs;       /* Each stereo pair occupies four bytes. */
static int first;       /* Only packet zero may prime the plus decoder. */
static unsigned bank;   /* Initially zero. Only the audio worker changes it. */

/**
 * @brief Decode into the bank that the speakers have finished using.
 *
 * The player calls across module boundaries. Save its global pointer
 * register and restore it on every path. A short write could leave the
 * end of the previous song in the buffer. Only publish complete rows.
 *
 * @param samples Receives the next row until the following row is submitted.
 * @return Pair count, zero for initial plus warm-up or -1 with no row on failure.
 */
static int atrac_decode(int16_t **samples) {
    void *previous; /* Keep the player's address base while using our own. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int consumed = 0, written = 0; /* Firmware reports both lengths in bytes. */
    int result = -1; /* Missing or partial output must stop this song. */
    /* Accept only a successful call that used the whole input packet.
     * Losing part of a packet would put the next read out of step. */
    if (sceAtracLowLevelDecode(id, packet, &consumed, output[bank], &written) >= 0 &&
        consumed == bytes) {
        /* LP2 writes 4,096 bytes. Plus writes 8,192. Both give the worker
         * a complete block even when every sample happens to be silent. */
        if (written == pairs * 4) {
            *samples = output[bank];
            bank ^= 1; /* The next write must leave this row alone. */
            result = pairs;
        } else if (first && pairs == 2048 && written == 0) {
            /* The PSP-3000 consumes the first plus packet to get ready.
             * It produced no samples. Reuse this free row for packet two. */
            result = 0;
        }
    }
    first = 0; /* A second empty result is an error, even during startup. */
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* The worker distinguishes a failed decode from a normal file end. */
    return result;
}

/**
 * @brief Reserve a decoder and give the player the two addresses it needs.
 *
 * A plus packet lasts twice as long as an ATRAC3 packet. The reader has
 * already checked the container. Recheck the row sizes before exposing
 * any memory to another module, including an older installed player.
 *
 * @param args Byte count of the startup copy.
 * @param argp Borrowed AtracLink, never retained after this call.
 * @return Zero to stay loaded, one to reject this song without a callback.
 */
int module_start(SceSize args, void *argp) {
    AtracLink *link = argp;
    /* Reject stale interfaces before reading the pointer to the reply. */
    if (!link || args != sizeof(*link) || link->version != CODEC_VERSION ||
        !link->decoder || !link->bytes || link->bytes > sizeof(packet) ||
        (link->pairs != 1024 && link->pairs != 2048)) return 1;
    first = 1; /* A fresh decoder can need one packet to begin. */
    bytes = link->bytes;
    pairs = link->pairs;
    id = sceAtracGetAtracID(pairs == 2048 ? PSP_CODEC_AT3PLUS : PSP_CODEC_AT3);
    /* No reservation means there is nothing to return on this path. */
    if (id < 0) return 1;
    int settings[3] = {2, 2, bytes}; /* Stereo input and stereo speakers. */
    /* A failed start receives no stop call. Release the slot here. */
    if (sceAtracLowLevelInitDecoder(id, settings) < 0) {
        sceAtracReleaseAtracID(id);
        return 1;
    }
    *link->decoder = (AtracDecoder){packet, atrac_decode};
    /* Both addresses stay valid until the worker requests a stop. */
    return 0;
}

/**
 * @brief Return the decoder after the last sound block drains.
 *
 * A second track may need the same slot. On failure the player retains
 * the module and can retry cleanup before trying another recording.
 *
 * @param args Unused size of the stop request.
 * @param argp No message is needed because we own the reservation.
 * @return Zero on success, one to keep the module alive for cleanup.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Convert Sony's negative error to the module's keep-loaded result. */
    return sceAtracReleaseAtracID(id) < 0;
}
