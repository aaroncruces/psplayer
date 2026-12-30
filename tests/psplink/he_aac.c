/**
 * @file he_aac.c
 * @brief Check what the PSP actually decodes before enabling an AAC profile.
 *
 * Playing a song at the right pitch can still lose its treble. The PC
 * prepares left, right and high test tones in six small recordings.
 * This silent test feeds their packets to the same firmware call as
 * YAPMP. It writes the last decoded block of each trial back to the PC.
 * No audio channel opens. The companion script measures both ears.
 *
 * Main owns both files and the audio library on one thread. Each trial
 * reserves and returns its own Media Engine memory. The static arrays
 * stay aligned and alive until the program exits. None ship in YAPMP.
 */
#include <pspkernel.h>
#include <pspaudiocodec.h>
#include <psputility.h>
#include <stdio.h>
#include <string.h>

/* Ordinary user module. The small heap is for file buffers only. */
PSP_MODULE_INFO("YAPMPCheckAAC", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(256);

/* Wait past the first silent packets. Each source row includes its
 * seven-byte ADTS header. The PC pads every unused byte with zero.
 *
 * PC row [0,1600) -> aligned input [0,1600) -> firmware
 *                   optional header [0,7)        |
 * output [0,4096) normal  | [4096,8192) possible second half
 * guard  [8192,8256) must remain untouched
 *
 * The longest input window is 1,545 bytes. Round up to a whole
 * 64-byte cache line. The context holds 65 words as in modules/codecs/aac.c. */
enum { PACKETS = 16, ROW = 1600, BANK = 8192, GUARD = 64 };
static unsigned char source[PACKETS][ROW];
static unsigned char input[ROW] __attribute__((aligned(64)));
static unsigned char output[BANK + GUARD] __attribute__((aligned(64)));
static unsigned long context[65] __attribute__((aligned(64)));

/**
 * @brief Decode one recording at a chosen clock and save one observation.
 *
 * The ordinary game path uses raw packets and a 4 KiB result. The
 * alternative firmware settings can request twice as much space.
 * Prefill both halves so the PC can tell a genuine long frame from
 * a short frame with stale bytes. A rejected setup is useful data too.
 *
 * @param report Borrowed PC output stream, left ready for the next record.
 * @param rate Sample rate in Hz passed to the decoder for this trial.
 * @param flags Low bit requests header input, next bit the larger output.
 * @return One if the trial was recorded safely, zero to abort the test.
 */
static int observe(FILE *report, unsigned int rate, unsigned int flags) {
    /* Word 11 holds two separate option bytes at offsets 0x2c and
     * 0x2d. For example, flags 2 puts a one in the second byte only.
     * Reset all private words before asking for a fresh workspace. */
    memset(context, 0, sizeof(context));
    context[10] = rate;
    context[11] = (flags & 1) | ((flags >> 1) << 8);
    memset(output, 0x55, sizeof(output));
    /* The last three result words identify the call that stopped,
     * its signed return code and the size reported for the last block. */
    int stage = 1, status = sceAudiocodecCheckNeedMem(context, PSP_CODEC_AAC);
    /* Only a successful size query permits a memory request. */
    if (status >= 0) {
        stage = 2;
        status = sceAudiocodecGetEDRAM(context, PSP_CODEC_AAC);
    }
    /* Only the owner of a workspace may initialize or release it.
     * Even a refused option pair still owes the firmware a release. */
    if (status >= 0) {
        stage = 3;
        status = sceAudiocodecInit(context, PSP_CODEC_AAC);
        /* Advance one packet per call. Stop at the first failure or
         * after packet 16. A failed Init never enters the loop. */
        for (int i = 0; status >= 0 && i < PACKETS; ++i) {
            stage = 4 + i;
            const unsigned char *h = source[i]; /* One padded test frame. */
            /* Its 13-bit length spans three bytes and includes the header.
             * Refuse a checksum or an impossible size before subtraction. */
            unsigned int bytes = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);
            /* Invalid PC input ends this trial without sending it to the PSP. */
            if (h[0] != 255 || (h[1] & 0xf7) != 0xf1 || bytes <= 7 || bytes > 1543) {
                status = -1;
                break;
            }
            /* For raw input skip the header and move the payload to an
             * aligned address. Clear the rest of the firmware read window. */
            unsigned int skip = flags & 1 ? 0 : 7;
            memset(input, 0, sizeof(input));
            memcpy(input, h + skip, bytes - skip);
            memset(output, 0x55, BANK);
            context[6] = (unsigned long)input;
            context[7] = bytes - skip;
            context[8] = (unsigned long)output;
            context[9] = flags & 2 ? BANK : BANK / 2;
            status = sceAudiocodecDecode(context, PSP_CODEC_AAC);
        }
        /* Save the returned count before release can reuse private words. */
        unsigned long count = context[9];
        /* An uncertain release must stop the next reservation. */
        if (sceAudiocodecReleaseEDRAM(context) < 0) return 0;
        context[9] = count;
    }
    /* Compare one sentinel byte per step after the trial. If a write
     * reached past the larger bank, never start the next trial. */
    for (int i = BANK; i < BANK + GUARD; ++i) {
        /* A changed guard invalidates this measurement. */
        if (output[i] != 0x55) return 0;
    }
    /* Five 32-bit words precede the fixed-size bank even for errors.
     * A short write stops the run so later records cannot slide left. */
    unsigned int result[] = {rate, flags, stage, (unsigned int)status, context[9]};
    return fwrite(result, sizeof(result), 1, report) == 1 && fwrite(output, BANK, 1, report) == 1;
}

/**
 * @brief Compare normal AAC with both high-efficiency profiles, silently.
 *
 * The PC supplies LC, HE and HE v2 at 44.1 kHz, then again at 48 kHz.
 * An HE packet can describe a 22.05 kHz core plus extra treble for
 * 44.1 kHz output. Try both clocks. The two LC recordings serve as
 * controls so a broken setup cannot be mistaken for missing HE support.
 *
 * @param argc Argument count including the program name.
 * @param argv Pass usb under PSPLink. Without it use the emulator's card.
 * @return Zero for a complete report, one for a setup or transfer error.
 */
int main(int argc, char **argv) {
    /* USB points at this checkout's tmp folder. The emulator uses a
     * private Memory Stick. Both paths keep results outside MUSIC. */
    int usb = argc == 2 && !strcmp(argv[1], "usb");
    FILE *data = fopen(usb ? "host0:/he/cases.bin" : "ms0:/cases.bin", "rb");
    FILE *report = fopen(usb ? "host0:/he/report.bin" : "ms0:/report.bin", "wb");
    /* Do not start a firmware session without both files. */
    int loaded = data && report && sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) >= 0;
    int ok = loaded;
    /* Each pass consumes exactly one recording. Stop on a transfer
     * failure. A codec rejection still produces a complete record. */
    for (int song = 0; ok && song < 6; ++song) {
        /* Never combine a partial recording with the previous rows. */
        if (fread(source, sizeof(source), 1, data) != 1) {
            ok = 0;
            break;
        }
        unsigned int rate = song < 3 ? 44100 : 48000;
        /* LC only needs the regular settings. For either HE profile,
         * compare both clocks and all four combinations of option bytes.
         * The first four use the core rate and the rest the full rate. */
        int trials = song % 3 ? 8 : 1;
        /* Each step records a different setting for the same packets.
         * Keep even failed Init results so the PC can explain a refusal. */
        for (int i = 0; ok && i < trials; ++i) {
            unsigned int clock = trials > 1 && i < 4 ? rate / 2 : rate;
            ok = observe(report, clock, i % 4);
        }
    }
    /* Release only the library opened by this run. */
    if (loaded) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    /* Each open can fail independently. Close whichever handles exist. */
    if (data) fclose(data);
    /* A buffered error on the last write also invalidates the report. */
    if (report && fclose(report)) ok = 0;
    sceKernelExitGame();
    /* Some launchers return here after closing the application. */
    return ok ? 0 : 1;
}
