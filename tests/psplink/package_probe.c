/**
 * @file package_probe.c
 * @brief Measure the wait before the player can ask for its largest decoder.
 *
 * Run from a disposable copy with a cache directory. A cold launch should
 * open ffmpeg.prx once, then skip the second read. The scan should remember
 * that result. A forced rebuild must open it again. A damaged file should
 * never reach the stand-in loader when a fresh check is due.
 *
 * This single test thread writes package-test.txt beside the program.
 * No decoder executes. The times include file access and checksum work
 * but exclude the report and the PSP's actual module loading.
 */
#include "lib/package.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* A small user program with space for the file buffers. No audio heap. */
PSP_MODULE_INFO("YAPMPCheckFiles", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(256);

static unsigned opens; /* FFmpeg read attempts since the previous report line. */

/**
 * @brief Open the actual file after the test counts it.
 *
 * The linker connects this name to the SDK. Calling fopen from the
 * wrapper would call the wrapper again forever.
 * @param path Borrowed name supplied by the caller.
 * @param mode Borrowed C file access mode.
 * @return A stream the caller must close, or NULL on failure.
 */
extern FILE *__real_fopen(const char *path, const char *mode);

/**
 * @brief Count checks of the large decoder without including other modules.
 *
 * The scan opens a relative path while the loader supplies a device path.
 * Both include the same final filename. Merely asking for its date never
 * reaches this function.
 * @param path Borrowed name for this open.
 * @param mode Borrowed access mode, unchanged.
 * @return The SDK stream or NULL, just as in the regular player.
 */
FILE *__wrap_fopen(const char *path, const char *mode) {
    /* Ignore the report itself, the saved dates and every other module. */
    if (strstr(path, "codecs/ffmpeg.prx")) ++opens;
    return __real_fopen(path, mode); /* Preserve real I/O and errors. */
}

/**
 * @brief Record permission to load without running any decoder code.
 *
 * A return of one stands in for the ID of a loaded module. A failed
 * verification never calls us, so it still produces a negative ID.
 * @param path Unused name already checked by package_load.
 * @param flags Unused SDK flags.
 * @param options Unused SDK configuration.
 * @return One for an accepted file.
 */
static SceUID accept_module(const char *path, int flags, SceKernelLMOption *options) {
    (void)path;
    (void)flags;
    (void)options;
    return 1; /* No real module needs unloading. */
}

/**
 * @brief Compare first use, reuse, the normal scan and a forced rebuild.
 *
 * Read each line as phase, number of FFmpeg opens, success and elapsed
 * microseconds. A scan time covers all fixed files. The other lines
 * measure just one request. Launch again for a warm first request.
 * @return Zero after writing the results, or one for a missing test folder.
 */
int main(void) {
    char path[1088]; /* The player's 1024-byte base plus slash and filename. */
    /* Without a real device path we could only test the relative scan. */
    if (!getcwd(path, 1024) || !path[0]) return 1;
    /* Use exactly one slash even at a device root. */
    if (path[strlen(path) - 1] != '/') strcat(path, "/");
    strcat(path, "codecs/ffmpeg.prx");
    FILE *report = fopen("package-test.txt", "w");
    /* Never treat a missing report as a successful run. */
    if (!report) return 1;
    package_begin();
    static const char *const phase[] = {"first", "again", "scan", "force", "after"};
    /* Each turn measures one operation. Stop after the post-rebuild load. */
    for (unsigned i = 0; i < sizeof(phase) / sizeof(*phase); ++i) {
        opens = 0;
        int ok = 1; /* A single failed row makes the whole scan fail. */
        unsigned start = sceKernelGetSystemTimeLow();
        /* Scan the installation on turns two and three, counting from zero. */
        if (i == 2 || i == 3) {
            unsigned row = 0;
            int done;
            /* Each call advances through cached rows or one full check.
             * Keep even a failure from an early turn until the last row. */
            do {
                const char *problem; /* Borrowed result for this turn only. */
                done = package_step(&row, i == 3, NULL, &problem);
                /* A damaged file must be visible in the final report. */
                if (problem) ok = 0;
                /* Stop when the worker has examined the last file. */
            } while (!done);
        } else {
            /* Positive means the checker called our stand-in loader. */
            ok = package_load(path, accept_module) > 0;
        }
        /* Unsigned subtraction tolerates a clock wrap during a short test. */
        unsigned elapsed = sceKernelGetSystemTimeLow() - start;
        fprintf(report, "%s %u %d %u\n", phase[i], opens, ok, elapsed);
    }
    fclose(report);
    sceKernelExitGame();
    return 0; /* Some test runners return after recording the exit. */
}
