/**
 * @file ffmpeg_aac.c
 * @brief Check whether a new AAC recording actually produces both ears of music.
 *
 * PPSSPP or PSPLink launches this silent test with an experimental copy
 * of ffmpeg.prx. The player normally sends AAC elsewhere. Calling the
 * module directly here keeps a successful hardware decode from being
 * mistaken for a successful fallback. No speaker channel opens.
 *
 * Main runs the entire comparison on one thread. It reads one trusted
 * local path per line from cases.txt and writes a row to report.tsv
 * after each attempt. The PC compares the counts and levels against
 * its own decode. No decoded music is written to disk.
 */
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio/codec.h"

/* The diagnostic uses its own stack and heap. They disappear on exit.
 * A passing test does not prove the regular audio thread is large enough. */
PSP_MODULE_INFO("YAPMPCheckAAC", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_STACK_SIZE_KB(64);
PSP_HEAP_SIZE_KB(256);

/**
 * @brief Decode a clip without playing it and measure both output channels.
 *
 * For 20 seconds at 48 kHz expect roughly 960,000 stereo pairs. A mono
 * recording should have zero unequal pairs. Two equal channels on a known
 * stereo test warn us that the decoder may have missed stereo information.
 *
 * @param entry Borrowed function pointer valid until the module stops.
 * @param path One complete test path valid until the next line is read.
 * @param report Borrowed output file. A negative rate indicates failed Open.
 */
static void measure_clip(CodecEntry entry, const char *path, FILE *report) {
    /* One bank of 1,024 interleaved left and right samples, reused only
     * after both levels have been measured. Keep it off the thread stack. */
    static int16_t pcm[CODEC_PAIRS * 2] __attribute__((aligned(64)));
    long long energy[2] = {0}; /* A million squared 16-bit values exceed 32 bits. */
    int peak[2] = {0}, different = 0, total = 0;
    int count = -1; /* Zero means the decoder reached its own end marker. */
    unsigned int start = sceKernelGetSystemTimeLow();
    int hz = entry(CODEC_OPEN, path, 0, NULL);
    /* Limit a looping decoder to 1,500 banks, enough for a 20-second
     * clip with encoder padding. A positive final count exposes that cap. */
    for (int bank = 0; hz > 0 && bank < 1500; ++bank) {
        count = entry(CODEC_READ, NULL, 0, pcm);
        /* Stop at EOF, an error or a size that would overrun the bank. */
        if (count <= 0 || count > CODEC_PAIRS) break;
        total += count;
        /* Each pair contains two signed samples. Visit only the returned
         * pairs so a short last block cannot reuse old sound. */
        for (int i = 0; i < count; ++i) {
            /* Count stereo differences before discarding this pair. */
            if (pcm[2*i] != pcm[2*i+1]) ++different;
            /* Channel zero is left, channel one is right. Squaring keeps
             * positive and negative waves from cancelling each other. */
            for (int c = 0; c < 2; ++c) {
                int sample = pcm[2*i+c];
                energy[c] += sample * sample;
                /* Keep the largest magnitude even if the peak is negative. */
                if (abs(sample) > peak[c]) peak[c] = abs(sample);
            }
        }
    }
    /* Close also releases a partly opened file. The next clip can now
     * reuse this module. Elapsed microseconds include reads and metering. */
    entry(CODEC_CLOSE, NULL, 0, NULL);
    fprintf(report, "%s\t%d\t%d\t%d\t%u\t%lld\t%lld\t%d\t%d\t%d\n",
            path, hz, total, count, sceKernelGetSystemTimeLow() - start,
            energy[0], energy[1], peak[0], peak[1], different);
    fflush(report);
}

/**
 * @brief Load the test module once and run the list in file order.
 *
 * The PSPLink run stores the list and report on the PC. PPSSPP uses its
 * private emulated card. A missing module or list prevents a comparison.
 * Individual decoder failures still produce a report row and allow the
 * next file to test recovery.
 *
 * @param argc Number of arguments including the executable.
 * @param argv Pass usb as the only extra argument when running via PSPLink.
 * @return Zero after a completed list, one for a setup or input failure.
 */
int main(int argc, char **argv) {
    const char *base = argc == 2 && !strcmp(argv[1], "usb") ? "host0:/ffaac/probe/" : "ms0:/";
    char path[1026]; /* Up to 1,024 path bytes, one newline and a terminator. */
    snprintf(path, sizeof(path), "%sffmpeg.prx", base);
    int id = sceKernelLoadModule(path, 0, NULL);
    int status = -1, result = 1; /* Only a complete list clears the failure. */
    CodecEntry entry = NULL;
    CodecLink link = {CODEC_VERSION, &entry}; /* Borrowed during module startup. */
    /* A failed load owns no module. Never pass its error code to Start. */
    if (id >= 0) {
        int started = sceKernelStartModule(id, sizeof(link), &link, &status, NULL);
        /* Only a resident module can lend us an entry point. */
        if (started >= 0 && !status) {
            snprintf(path, sizeof(path), "%scases.txt", base);
            FILE *cases = fopen(path, "r");
            snprintf(path, sizeof(path), "%sreport.tsv", base);
            FILE *report = fopen(path, "w");
            /* Require both handles and the verified interface before decoding. */
            if (cases && report && entry) {
                /* Advance one complete line at a time. Stop before a truncated
                 * name can select an unrelated song. Each line ends in LF. */
                while (fgets(path, sizeof(path), cases)) {
                    char *line = strchr(path, '\n');
                    /* Reject a missing terminator or empty name. */
                    if (!line || line == path) break;
                    *line = 0;
                    measure_clip(entry, path, report);
                }
                /* Only a clean end after the last record means success. */
                result = !feof(cases) || ferror(cases) || ferror(report);
            }
            /* Each open can fail independently. Close only owned handles. */
            if (cases) fclose(cases);
            /* Flush and release the output even if the input was missing. */
            if (report) fclose(report);
            sceKernelStopModule(id, 0, NULL, &status, NULL);
        }
        sceKernelUnloadModule(id);
    }
    /* Return to the test launcher even when the list could not open. */
    sceKernelExitGame();
    return result;
}
