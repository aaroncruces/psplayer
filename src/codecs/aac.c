/**
 * @file aac.c
 * @brief Ask the PSP Media Engine to turn one AAC packet into stereo sound.
 *
 * Selecting an AAC song starts this user module. The audio worker strips M4A or ADTS framing and writes
 * one compressed packet into the input row, then calls the function we
 * give it. The PSP writes directly into the player's next free sound bank.
 * No second copy of the output or separate decoder thread is necessary.
 *
 * The caller loads Sony's audio library before us. Once the last speaker
 * block drains, stopping this module returns its decoder memory. Only then
 * can the player unload that library and switch formats safely.
 */
#include "audio/codec.h"
#include "audio/audio_format.h"
#include <pspkernel.h>
#include <pspaudiocodec.h>

/* Ordinary application privileges suffice for the SDK audio interface. */
PSP_MODULE_INFO("PSPlayerAAC", PSP_MODULE_USER, 1, 0);

/* Use 64-byte cache lines. The firmware reads a full input window even
 * for short packets. The audio worker pads unused input bytes with zero.
 *
 *   input [0,1536) -> context[6] -> Media Engine -> context[8]
 *                                               -> output [0,4096)
 *                                                  1024 pairs × 4 bytes
 *
 * The firmware also uses private words beyond the fields we set. */
static unsigned long context[65] __attribute__((aligned(64)));
static unsigned char input[AAC_PACKET_BYTES] __attribute__((aligned(64)));

/**
 * @brief Decode one prepared packet into the free speaker bank.
 *
 * The two modules have different global pointer registers. Save the
 * caller's value and restore it even if the firmware rejects the packet.
 * A first call can succeed with zero output. The caller then feeds a new
 * packet into the same bank until the decoder has warmed up.
 *
 * @param output Player-owned aligned row of 2,048 signed shorts.
 * @param bytes Compressed byte count validated by the packet reader.
 * @return 1,024 pairs for a full bank, zero during warm-up or -1 on error.
 */
static int aac_decode(int16_t *output, unsigned int bytes) {
    void *previous; /* Saved player global pointer, valid for this call. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    context[6] = (unsigned long)input;
    context[7] = bytes; /* Also lets older emulators see the exact length. */
    context[8] = (unsigned long)output;
    context[9] = CODEC_PAIRS * 4; /* Available bytes in, actual bytes out. */
    int result = -1;
    /* AAC-LC always fills one 1,024-pair block after warm-up. Firmware
     * reports 4,096 bytes. PPSSPP 1.20.4 reports 1,024 pairs in the same
     * field. Accept only those complete-frame values or an empty result. */
    if (sceAudiocodecDecode(context, PSP_CODEC_AAC) >= 0) {
        /* An empty output keeps the same bank available for another try. */
        if (!context[9]) result = 0;
        /* Both conventions describe exactly 2,048 signed short values. */
        else if (context[9] == CODEC_PAIRS * 4 || context[9] == CODEC_PAIRS) result = CODEC_PAIRS;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* A negative result keeps the failed song selected for inspection. */
    return result;
}

/**
 * @brief Reserve the firmware's AAC workspace for the selected song.
 *
 * A 48 kHz file supplies 48,000 in word 10. The adjacent option bytes
 * stay zero for raw low-complexity frames with 1,024 pairs. Publish
 * neither pointer until the firmware has accepted this configuration.
 *
 * @param args Number of bytes in the startup message.
 * @param argp Borrowed copy of AacLink, discarded on return.
 * @return Zero to stay loaded, one if the caller must abandon this open.
 */
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject an incompatible caller before following the result pointer. */
    if (!link || args != sizeof(*link) || link->version != CODEC_VERSION || !link->decoder ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    context[10] = link->rate;
    /* Query the workspace before requesting it. An unavailable decoder
     * leaves both the input row and function address unpublished. */
    if (sceAudiocodecCheckNeedMem(context, PSP_CODEC_AAC) < 0 ||
        sceAudiocodecGetEDRAM(context, PSP_CODEC_AAC) < 0) return 1;
    /* Failure after reservation still owes the firmware its memory. */
    if (sceAudiocodecInit(context, PSP_CODEC_AAC) < 0) {
        sceAudiocodecReleaseEDRAM(context);
        return 1;
    }
    link->decoder->packet = input;
    link->decoder->decode = aac_decode;
    /* The module must remain resident while these addresses are in use. */
    return 0;
}

/**
 * @brief Give back the AAC workspace before another decoder needs it.
 *
 * Only successful starts receive a stop call. A failed release requests
 * another cleanup attempt with the context still alive.
 *
 * @param args Unused message length.
 * @param argp Unused stop message.
 * @return Zero to allow unloading, one when the reservation is still live.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* The player checks this result before discarding the module ID. */
    return sceAudiocodecReleaseEDRAM(context) < 0;
}
