/**
 * @file aac_main.c
 * @brief Play AAC Main and AAC-LTP songs whose sound depends on earlier packets.
 *
 * Yuseiboushi in Format Battery uses prediction. The recording tells
 * the decoder to estimate some frequencies from recent sound. Our PSP
 * rejected the first packet using that feature. Here FAAD2 keeps the
 * prediction history for one song and writes directly to the free bank.
 *
 * In an LTP song such as Kaikai Kitan the encoder gives a delay and
 * gain to reuse earlier samples. FAAD2 remembers those samples until
 * the song closes. A new song always starts with its own empty history.
 * open_aac starts this module only for Main or LTP in M4A or MP4.
 * Only the module's private thread decodes. The player supplies packets,
 * drains the last bank and stops the module before loading the next song.
 * Code from FAAD2 is copyright (c) Nero AG, www.nero.com
 */
#include "aac_worker.h"
#include "audio/audio_format.h"
#include <pspkernel.h>
#include <neaacdec.h>

/* The decoder has no kernel privileges. Only Main or LTP reserves this heap
 * for prediction history, frequency tables and temporary samples. */
PSP_MODULE_INFO("YAPMP_Main", PSP_MODULE_USER, 1, 0);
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
 * @brief Reconstruct one Main or LTP packet and return stereo pairs.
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
 * @brief Open one AAC Main or LTP stream before publishing any buffer address.
 *
 * The reader has verified the channel layout and clock. Rebuild the
 * two configuration bytes for FAAD2. For example, 0a 10 in hexadecimal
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
        !link->decoder || (link->profile != AUDIO_AAC_MAIN && link->profile != AUDIO_AAC_LTP) ||
        (link->channels != 1 && link->channels != 2) ||
        (link->rate != 44100 && link->rate != 48000)) return 1;
    char *argv[] = {"aac_main.prx", NULL}; /* C runtime program name. */
    __libcglue_init(1, argv);
    /* Five type bits, four rate bits, four channel bits and three zero
     * flags fill a 16-bit word. FAAD expects the high byte first. */
    unsigned int speed = link->rate == 44100 ? 4 : 3;
    /* The player enum groups codecs by route. The file assigns its own
     * numbers to profiles. Put that number into the top five bits. */
    unsigned int type = link->profile == AUDIO_AAC_LTP ? 4u : 1u;
    unsigned int bits = (type << 11) | (speed << 7) | (link->channels << 3);
    unsigned char config[] = {bits >> 8, bits & 255};
    decoder = NeAACDecOpen();
    /* A failed module start receives no later stop. Unwind here if
     * the library disagrees with the header or runs out of memory. */
    if (!decoder || NeAACDecInit2(decoder, config, sizeof(config), &rate, &channels) ||
        rate != link->rate || channels != link->channels) goto failed;
    AacDecode submit = aac_worker_start(main_packet, "main_decode", "main_packets");
    /* No worker means there is no stack large enough for prediction. */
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
