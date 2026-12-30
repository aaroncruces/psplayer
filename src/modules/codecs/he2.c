/**
 * @file he2.c
 * @brief Play xHE, HE-AAC v2 and low-delay AAC through the same FDK library.
 *
 * Listen to a low tone on the left and a high tone on the right. The
 * PSP's AAC decoder put both tones in the center. These songs store one
 * main channel and instructions for rebuilding stereo. Here the FDK AAC
 * decoder follows both parts on the main CPU. AAC-LC and HE v1 keep
 * using the Media Engine and never load this code or its heap.
 *
 * The PSP rejected the first low-delay test tone packet. On row 88,
 * FDK reads 512 samples per ear. Row 90 contains just one channel,
 * so we copy each sample to both speakers. The driver gets a shorter
 * block on these tracks. Row 92 uses enhanced low delay (ELD).
 * Its description needs four bytes, but the same 512 pairs fill only
 * the first 2 KiB of the bank. Rows 96 to 99 need just 480 pairs
 * (1,920 bytes). Only that prefix goes to the speakers.
 * Row 100 adds spectral band replication, or SBR. FDK needs the
 * original description to reconstruct the treble for this recording.
 *
 * Row 118 carries xHE-AAC. Its original 17 bytes tell FDK how the
 * sound was compressed. Each accepted packet supplies 1,024 pairs,
 * half of the v2 bank. A mono song like row 120 fills both speakers.
 * The file also describes its loudness. Leave its original level alone
 * so changing tracks does not cause an automatic volume drop.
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

/* User privileges suffice. This heap exists only during xHE, v2, LD or ELD playback. */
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
/* Set once before starting the worker. The two values distinguish
 * 480, 512 or 1,024 pairs from a 2,048-pair v2 packet before touching output. */
static unsigned int expected_pairs;
static unsigned int expected_channels;
static unsigned char packet[AAC_PACKET_BYTES];
static int16_t banks[2][AAC_HE_PAIRS * 2] __attribute__((aligned(64)));

/**
 * @brief Expand one whole packet on the private FDK stack.
 *
 * The largest FDK call alone takes 35,552 bytes in this build. Run it
 * here so an MP3 playing later can keep the usual 32 KiB audio stack.
 * The decoder has already been configured for this song's clock.
 *
 * @param output One bank that the speakers have finished using.
 * @param bytes Number of compressed bytes the player placed in packet.
 * @return 480 or 512 LD or ELD pairs, 1,024 xHE pairs, 2,048 v2 pairs, or -1 for invalid input or output.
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
        /* Never submit the unused tail of the bank. For example, sending
         * 2,048 pairs for LD would play stale sound after the decoded pairs. */
        if (info && info->numChannels == (int)expected_channels &&
            info->frameSize == (int)expected_pairs && info->sampleRate == (int)rate) {
            pairs = info->frameSize;
            /* Mono LD, ELD and xHE must reach both ears at the original level. */
            if (expected_channels == 1) {
                /* Expand backwards from the last sample through zero. Going
                 * forwards would overwrite sample 1 with a copy of 0
                 * before the loop had a chance to read it. */
                for (int i = pairs - 1; i >= 0; --i) {
                    int16_t value = output[i]; /* Save before replacing the source. */
                    output[2 * i] = value;
                    output[2 * i + 1] = value;
                }
            }
        }
    }
    /* A rejected packet never reaches the speaker driver. */
    return pairs;
}

/**
 * @brief Tell FDK the rate, packet length and channel layout of one song.
 *
 * Row 88 uses three bytes and row 92 four. Row 53 uses a mono core plus
 * instructions to restore stereo. Rebuild the description from the
 * checked header while the caller still owns the startup message.
 * The worker keeps only the expected numbers, never the caller's pointer.
 * When opening xHE, turn off automatic loudness matching before the
 * first packet. That setting belongs to this decoder instance alone.
 *
 * @param args Byte count of the copied startup message.
 * @param argp Borrowed AacLink, extended to AacFileLink for ELD with SBR or xHE.
 *        FDK consumes the file bytes before the startup copy expires.
 * @return Zero when the player may call decode, one on a clean refusal.
 */
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject stale messages before reading the profile or reserving memory. */
    if (args < sizeof(*link) || !link || link->version != AAC_LINK_VERSION ||
        !link->decoder || (link->rate != 44100 && link->rate != 48000)) return 1;
    int sbr = link->profile == AUDIO_AAC_ELD_SBR || link->profile == AUDIO_AAC_ELD_SBR_480;
    int xhe = link->profile == AUDIO_XHE; /* A whole 1,024-pair USAC frame. */
    /* A short message ends after the common fields. Verify its length
     * before borrowing any file settings that follow those fields. */
    if (args != (sbr || xhe ? sizeof(AacFileLink) : sizeof(*link))) return 1;
    AacFileConfig *file_config = sbr || xhe ? &((AacFileLink *)argp)->file_config : NULL;
    /* Reject a stale count before FDK can read past the startup copy.
     * ELD's treble settings and xHE's layout have different lengths. */
    if (xhe && file_config->size != 17) return 1;
    /* The two accepted ELD descriptions differ by one byte. */
    if (sbr && file_config->size != 6 && file_config->size != 7) return 1;
    /* The header layout and packet duration are independent. Row 98
     * needs the four-byte ELD description and the short frame bit. */
    int short_frame = link->profile == AUDIO_AAC_LD_480 || link->profile == AUDIO_AAC_ELD_480 ||
                      link->profile == AUDIO_AAC_ELD_SBR_480;
    int eld = sbr || link->profile == AUDIO_AAC_ELD || link->profile == AUDIO_AAC_ELD_480;
    int ld = eld || short_frame || link->profile == AUDIO_AAC_LD; /* Both LD families. */
    /* Low delay and xHE carry one or two actual channels. Only a mono core can carry the
     * v2 instructions we tested. Reject any other profile or arrangement. */
    if ((ld || xhe) ? (link->channels != 1 && link->channels != 2) :
             (link->profile != AUDIO_HE2 || link->channels != 1)) return 1;
    /* decode_packet checks this length before copying mono samples.
     * A short packet leaves 32 old pairs at the end of a 512-pair row. */
    expected_pairs = ld ? AAC_LD_PAIRS : AAC_HE_PAIRS;
    /* Exclude that unused tail from the length we accept from FDK. */
    if (short_frame) expected_pairs = AAC_LD_SHORT_PAIRS;
    /* xHE fills half of a v2 bank. A different frame size would
     * give the wrong song clock, so decode_packet rejects it. */
    if (xhe) expected_pairs = CODEC_PAIRS;
    expected_channels = ld || xhe ? link->channels : 2;
    char *argv[] = {"he2.prx", NULL}; /* The SDK expects a program name. */
    __libcglue_init(1, argv);
    rate = link->rate;
    /* Bits from the left, end excluded, in the same order as aac_profile.
     * [0,5)   [5,9)   [9,13)   [13,17)  [17,22)   [22,32)
     * v2=29   7 or 6  mono=1   4 or 3   LC=2      flags and padding
     * Index 7 is 22,050 Hz. Index 4 doubles it to 44,100 Hz. */
    UCHAR config[] = {0xeb, 0x8a, 0x08, 0};
    UINT size = sizeof(config); /* The stereo extension uses all four bytes. */
    UCHAR *settings = config; /* Ordinary profiles use the local description below. */
    /* Rows 100, 103 and 118 each supply their own settings. Rebuilding
     * the usual four bytes would lose those instructions. Pass the
     * checked copy intact and keep the full output clock for both. */
    if (file_config) {
        settings = file_config->bytes;
        size = file_config->size;
    /* Build the same description the file reader accepted. ELD uses
     * five ones followed by six bits for 39 minus 32. This leaves
     * byte 1 starting with 111. The four clock bits follow, then a
     * zero for the high bit of the channel count. For example, row 92
     * gives f8 e8 40 00. Byte 3 stays zero from the initializer. */
    } else if (eld) {
        unsigned int index = rate == 44100 ? 4 : 3;
        config[0] = 0xf8;
        config[1] = 0xe0 | (index << 1);
        /* Bit 4 follows the channel count. Mono with 480 pairs is
         * 0x20 | 0x10, giving the original 0x30 of row 98. */
        config[2] = (link->channels << 5) | (short_frame ? 0x10 : 0);
    /* Ordinary LD uses the full clock and no stereo extension.
     * [0,5) type 23 | [5,9) clock | [9,13) channels | [13,16) 001 or 101
     * [16,24) zero flags and padding. At 44.1 kHz with two channels
     * the three bytes are ba 11 00, just as they were in the file. */
    } else if (ld) {
        unsigned int index = rate == 44100 ? 4 : 3;
        unsigned int bits = (23u << 11) | (index << 7) | (link->channels << 3) | 1u;
        /* In LD the length bit sits two places above the extension
         * bit. Setting it turns ba 11 00 into ba 15 00 on row 96. */
        if (short_frame) bits |= 4u;
        config[0] = bits >> 8; /* FDK reads the high byte first. */
        config[1] = bits & 255;
        config[2] = 0;
        size = 3;
    /* A 48 kHz v2 song has a 24 kHz core and changes both indices. */
    } else if (rate == 48000) {
        config[1] = 0x09;
        config[2] = 0x88;
    }
    decoder = aacDecoder_Open(TT_MP4_RAW, 1);
    /* A failed start gets no stop call. Unwind only the resources
     * we own, starting with the most recent successful allocation. */
    if (!decoder || aacDecoder_ConfigRaw(decoder, &settings, &size) != AAC_DEC_OK)
        goto close_decoder;
    /* FDK normally aims for a reference level of -24 dBFS, measured
     * against the loudest digital signal. On New me that made playback
     * 12.25 dB quieter. A negative reference disables normalization.
     * This keeps the encoded level without multiplying speaker samples.
     * If FDK refuses the setting, close this unpublished decoder. */
    if (xhe && aacDecoder_SetParam(decoder, AAC_DRC_REFERENCE_LEVEL, -1) != AAC_DEC_OK)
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
 * @brief Release the FDK decoder once its last output has drained.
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
