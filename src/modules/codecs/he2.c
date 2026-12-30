/**
 * @file he2.c
 * @brief Restore left and right separation in HE-AAC v2 songs.
 *
 * Listen to a low tone on the left and a high tone on the right. The
 * PSP's AAC decoder put both tones in the center. These songs store one
 * main channel and instructions for rebuilding stereo. Here the FDK AAC
 * decoder follows both parts on the main CPU. AAC-LC and HE v1 keep
 * using the Media Engine and never load this code or its heap.
 *
 * open_aac loads this module for one song. The player's audio worker
 * lends one compressed packet at a time to a private decoder thread.
 * The decoder sleeps between requests. The player alternates output rows
 * so the speakers can finish one while we fill the other. After playback
 * drains, module_stop joins that thread and returns its larger stack.
 * AAC Main uses its own copy of this handoff when it is active.
 */
#include "audio/audio_format.h"
#include "aac_worker.h"
#include <pspkernel.h>
#include <aacdecoder_lib.h>

/* User privileges suffice. This heap exists only during v2 playback. */
PSP_MODULE_INFO("YAPMP_HE2", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(1024);

/* A loadable module has no main. These SDK calls open and close its
 * own allocator, independent of the player's heap. */
extern void __libcglue_init(int argc, char *argv[]);
extern void __libcglue_deinit(void);

/* Only the audio worker calls decode. No pointers survive module_stop.
 *
 * packet [0,bytes) -> decoder -> bank 0 or 1, aligned to a cache line
 *   one bank in shorts [L0 R0 ... L2047 R2047] = 4096 x 2 bytes
 *   bytes [0,8192) per bank, 16 KiB total
 */
static HANDLE_AACDECODER decoder;
static unsigned int rate; /* Expected stereo pairs per second. */
static unsigned char packet[AAC_PACKET_BYTES];
static int16_t banks[2][AAC_HE_PAIRS * 2] __attribute__((aligned(64)));

/**
 * @brief Expand one whole packet on the private v2 stack.
 *
 * The largest FDK call alone takes 35,552 bytes in this build. Run it
 * here so an MP3 playing later can keep the usual 32 KiB audio stack.
 * The decoder has already been configured for this song's clock.
 *
 * @param output One bank that the speakers have finished using.
 * @param bytes Number of compressed bytes the player placed in packet.
 * @return 2,048 stereo pairs, or -1 for invalid input or output.
 */
static int decode_packet(int16_t *output, unsigned int bytes) {
    UCHAR *input = packet; /* FDK takes an array of one input pointer. */
    UINT left = bytes; /* Fill subtracts consumed bytes from this value. */
    int pairs = -1;
    /* Each packet has its own length. Never combine a leftover fragment
     * with the next packet or ask FDK to read beyond our input row. */
    if (bytes && bytes <= sizeof(packet) &&
        aacDecoder_Fill(decoder, &input, &bytes, &left) == AAC_DEC_OK && !left &&
        aacDecoder_DecodeFrame(decoder, output, AAC_HE_PAIRS * 2, 0) == AAC_DEC_OK) {
        CStreamInfo *info = aacDecoder_GetStreamInfo(decoder); /* Borrowed until the next call. */
        /* One frame contains 2,048 pairs. A mono or half-rate result
         * would sound wrong on the stereo channel the worker reserved. */
        if (info && info->numChannels == 2 && info->frameSize == AAC_HE_PAIRS &&
            info->sampleRate == (int)rate) pairs = AAC_HE_PAIRS;
    }
    /* A rejected packet never reaches the speaker driver. */
    return pairs;
}

/**
 * @brief Open a stereo decoder for a verified 44.1 or 48 kHz HE v2 song.
 *
 * The file reader already checked the profile, clock and one-channel
 * core. Give FDK the equivalent four-byte description regardless of where
 * the file originally put the stereo flag. This lets both kinds of M4A
 * share the same packet reader without another file handle.
 *
 * @param args Byte count of the copied startup message.
 * @param argp Borrowed AacLink containing the player's result slot.
 * @return Zero when the player may call decode, one on a clean refusal.
 */
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Only a checked v2 song belongs here. Reject stale messages before
     * reserving any decoder memory or writing to the caller's slot. */
    if (args != sizeof(*link) || !link || link->version != AAC_LINK_VERSION ||
        !link->decoder || link->profile != AUDIO_HE2 || link->channels != 1 ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    char *argv[] = {"he2.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    rate = link->rate;
    /* Bits from the left, end excluded, in the same order as aac_profile.
     * [0,5)   [5,9)   [9,13)   [13,17)  [17,22)   [22,32)
     * v2=29   7 or 6  mono=1   4 or 3   LC=2      flags and padding
     * Index 7 is 22,050 Hz. Index 4 doubles it to 44,100 Hz. */
    UCHAR config[] = {0xeb, 0x8a, 0x08, 0};
    /* The 48 kHz version has a 24 kHz core and changes both indices. */
    if (rate == 48000) {
        config[1] = 0x09;
        config[2] = 0x88;
    }
    UCHAR *settings = config; /* The library consumes these bytes during setup. */
    UINT size = sizeof(config);
    decoder = aacDecoder_Open(TT_MP4_RAW, 1);
    /* A failed start gets no stop call. Unwind only the resources
     * we own, starting with the most recent successful allocation. */
    if (!decoder || aacDecoder_ConfigRaw(decoder, &settings, &size) != AAC_DEC_OK)
        goto close_decoder;
    /* Publish the decoder only after its private stack is available. */
    AacDecode submit = aac_worker_start(decode_packet, "he2_decode", "he2_packets");
    /* The library still belongs to this module if worker setup fails. */
    if (!submit) goto close_decoder;
    *link->decoder = (AacDecoder){packet, submit, banks};
    /* The player can now lend the worker alternate output rows. */
    return 0;

close_decoder:
    /* A refused allocation never produced a handle to close. */
    if (decoder) aacDecoder_Close(decoder);
    __libcglue_deinit();
    /* Nothing was published, so the player can unload the failed PRX. */
    return 1;
}

/**
 * @brief Release the v2 decoder once its last output has drained.
 *
 * Only a successful start receives this call. Free decoder tables before
 * closing the allocator they belong to. The module loader can then give
 * the whole region back to the PSP for the next song.
 *
 * @param args Unused stop message size.
 * @param argp Unused stop message.
 * @return Zero to permit unloading.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Return the private stack before closing its decoder. */
    aac_worker_stop();
    aacDecoder_Close(decoder);
    __libcglue_deinit();
    /* The caller can now unload the module and reuse the memory. */
    return 0;
}
