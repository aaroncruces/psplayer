/**
 * @file aac_main.c
 * @brief Pass AAC packets to the correct private FAAD2 worker.
 *
 * Yuseiboushi in Format Battery uses prediction. The recording tells
 * the decoder to estimate some frequencies from recent sound. Our PSP
 * rejected the first packet using that feature. Here FAAD2 keeps the
 * prediction history for one song and writes directly to the free bank.
 *
 * In an LTP song such as Kaikai Kitan the encoder gives a delay and
 * gain to reuse earlier samples. ER AAC-LTP uses the same calculation
 * but describes its channels in the file instead of each packet.
 * Row 80 therefore needs a different header from row 61. Row 84 also
 * limits the largest values allowed in some groups of frequencies.
 * FAAD2 understands those limits in the same prediction worker.
 * FAAD2 remembers earlier samples until the song closes.
 * A new song always starts with its own empty history.
 * The same adapter is compiled separately for ssr.prx. Its copy of
 * FAAD2 uses our four-band synthesis for SSR. Only the module chosen
 * by open_aac reserves a heap and a worker stack for this song.
 * Only the module's private thread decodes. The player supplies packets,
 * drains the last bank and stops the module before loading the next song.
 * Code from FAAD2 is copyright (c) Nero AG, www.nero.com
 */
#include "aac_worker.h"
#include "audio/audio_format.h"
#include <pspkernel.h>
#include <neaacdec.h>

/* Each build has a distinct PSP name. Only the SSR build understands
 * the per-band gain data. Both run in user space with a private heap. */
#ifdef YAPMP_SSR
PSP_MODULE_INFO("YAPMP_SSR", PSP_MODULE_USER, 1, 0);
#else
PSP_MODULE_INFO("YAPMP_Main", PSP_MODULE_USER, 1, 0);
#endif
PSP_HEAP_SIZE_KB(512);

/* A PRX with its own allocator starts and stops the C runtime itself. */
extern void __libcglue_init(int argc, char *argv[]);
extern void __libcglue_deinit(void);

static NeAACDecHandle decoder; /* Owned from successful open until close. */
static unsigned long rate;    /* Expected pairs per second for this song. */
static unsigned char channels; /* One for mono or two for stereo. */
static unsigned char packet[AAC_PACKET_BYTES]; /* Only the first bytes supplied are valid. */
/* The common AAC interface uses two 8 KiB rows, aligned to cache lines.
 * Each stereo packet fills the first 4 KiB of each. Mono first fills 2 KiB.
 *
 *  input [M0 M1 ... M1023]        <- expand from the right
 * output [M0 M0 M1 M1 ... M1023 M1023]
 */
static int16_t banks[2][AAC_HE_PAIRS * 2] __attribute__((aligned(64)));

/**
 * @brief Reconstruct one FAAD2 packet and return stereo pairs.
 *
 * The first packet can initialize the prediction history without
 * producing samples. A later packet must give exactly 1,024 instants
 * at the original rate. An unexpected layout leaves the bank unused.
 *
 * @param output Free bank borrowed until this function returns.
 * @param bytes Number of bytes in the shared packet slot.
 * @return Pairs ready, zero for warm-up or -1 for damaged audio.
 */
static int main_packet(int16_t *output, unsigned int bytes) {
    /* Never let the library read past the packet supplied by the player. */
    if (!bytes || bytes > sizeof(packet)) return -1;
    NeAACDecFrameInfo info = {0}; /* FAAD reports individual samples here. */
    void *row = output; /* Decode2 writes into the caller's fixed-size row. */
    /* Give it at most 4 KiB and refuse an error or partial consumption.
     * The file reader advances by a whole packet even on failure. */
    if (!NeAACDecDecode2(decoder, &info, packet, bytes, &row,
                         CODEC_PAIRS * 2 * sizeof(*output)) ||
        info.error || info.bytesconsumed != bytes) return -1;
    /* Ask for another packet without submitting a silent bank. */
    if (!info.samples) return 0;
    /* At 48 kHz, 2,048 individual stereo samples cover 21.33 ms.
     * A changed count or clock cannot use the existing speaker setup. */
    if (info.samplerate != rate || info.channels != channels ||
        info.samples != CODEC_PAIRS * channels) return -1;
    /* FAAD2 returns one sample per instant for a mono file. */
    if (channels == 1) {
        /* Work from sample 1,023 down to zero. Going forward would
         * overwrite sample 1 before it could be copied to both ears. */
        for (int i = CODEC_PAIRS - 1; i >= 0; --i) {
            int16_t value = output[i];
            output[2 * i] = output[2 * i + 1] = value;
        }
    }
    /* The driver counts pairs even when both channels are identical. */
    return CODEC_PAIRS;
}

/**
 * @brief Open one supported FAAD2 stream before publishing any buffer address.
 *
 * The reader has verified the channel layout and clock. Rebuild the
 * configuration for FAAD2. For example, 0a 10 in hexadecimal
 * means Main, rate index 4 (44.1 kHz), two channels, ordinary frames.
 * The same layout with long-term prediction starts with 22 10.
 * Picking the wrong type can sound fine for the first three packets,
 * then fail as soon as a band refers back to earlier sound.
 *
 * @param args Size of the copied player message.
 * @param argp Borrowed message containing the player's decoder slot.
 * @return Zero on success or one after releasing a failed start.
 */
int module_start(SceSize args, void *argp) {
    AacLink *link = argp;
    /* Reject incompatible callers before starting the private allocator. */
    if (!link || args != sizeof(*link) || link->version != AAC_LINK_VERSION ||
        !link->decoder ||
        (link->channels != 1 && link->channels != 2) ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    /* The profile numbers below are AAC file codes, independent of
     * our enum. A mismatched module must refuse the request before
     * reserving its heap or handing a packet buffer to the player. */
#ifdef YAPMP_SSR
    /* Only this build has the four-band transform and delay lines. */
    if (link->profile != AUDIO_AAC_SSR) return 1;
    unsigned int type = 3;
    char *argv[] = {"ssr.prx", NULL};
#else
    /* These are the only profiles routed to this private prediction
     * worker. A stale profile must fail before allocating the heap. */
    int predicted_er = link->profile == AUDIO_AAC_ER_LTP ||
                       link->profile == AUDIO_AAC_ER_LTP_VCB;
    /* No other layout has a compatible packet reader in this module. */
    if (!predicted_er && link->profile != AUDIO_AAC_MAIN && link->profile != AUDIO_AAC_LTP)
        return 1;
    unsigned int type = link->profile == AUDIO_AAC_MAIN ? 1u : 4u;
    /* Both ER layouts take the channel arrangement from the file. */
    if (predicted_er) type = 19;
    char *argv[] = {"aac_main.prx", NULL};
#endif
    __libcglue_init(1, argv);
    /* FAAD2 reads the high byte first. For stereo at 44.1 kHz, plain
     * LTP needs 22 10. ER LTP adds a byte. Row 80 sends 9a 11 00
     * and row 84 sends 9a 11 80. Bit 7 selects five-bit book numbers
     * and makes some sections exactly one frequency band long.
     *
     * bytes [0,2) type | rate | channels | flags
     *       [2,3) ER only, 0x80 for virtual books or zero for ordinary
     */
    unsigned int speed = link->rate == 44100 ? 4 : 3;
    unsigned int bits = (type << 11) | (speed << 7) | (link->channels << 3);
    unsigned int er = type == 19; /* Adds one flag and one following byte. */
    unsigned char sections = link->profile == AUDIO_AAC_ER_LTP_VCB ? 0x80 : 0;
    unsigned char config[] = {bits >> 8, (bits & 255) | er, sections};
    decoder = NeAACDecOpen();
    /* A failed module start receives no later stop. Unwind here if
     * the library disagrees with the header or runs out of memory. */
    if (!decoder || NeAACDecInit2(decoder, config, 2 + er, &rate, &channels) ||
        rate != link->rate || channels != link->channels) goto failed;
    AacDecode submit = aac_worker_start(main_packet, "main_decode", "main_packets");
    /* No worker means there is no private stack for decoding. */
    if (!submit) goto failed;
    *link->decoder = (AacDecoder){packet, submit, banks};
    /* The worker now owns decode requests until stop. */
    return 0;
failed:
    /* The allocator can be live even when Open returned no handle. */
    if (decoder) NeAACDecClose(decoder);
    __libcglue_deinit();
    /* No pointer has escaped. The caller can unload this module. */
    return 1;
}

/**
 * @brief Release the prediction history and stack for the next codec.
 *
 * The speaker has stopped borrowing our banks. Join the sleeping worker
 * first so it cannot touch the library after its memory is returned.
 *
 * @param args Unused stop message size.
 * @param argp Unused stop message.
 * @return Zero to allow unloading.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    aac_worker_stop();
    NeAACDecClose(decoder);
    __libcglue_deinit();
    /* No code or output row remains in use. */
    return 0;
}
