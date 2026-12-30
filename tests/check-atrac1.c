/**
 * @file check-atrac1.c
 * @brief Compare every reconstructed MiniDisc sample with a desktop decode.
 *
 * The test reads a stereo AEA file with its 2,048-byte header removed
 * from standard input. Pass the filename of the same song decoded to
 * signed 16-bit stereo as the only argument. Keep both streams in step
 * by comparing one packet at a time. The desktop process owns both.
 *
 * Include the actual decoder here so the test can call its private
 * math without exporting a second interface to the PSP player.
 */
#define AT1_HOST_TEST
#include "modules/codecs/at1.c"
#include <stdio.h>

/**
 * @brief Check both ears, the last sample and a deliberately bad packet.
 *
 * A tone can have the right pitch at the wrong volume or with reversed
 * polarity. Comparing signed values detects both. Allow one unit for the
 * final rounding difference between two floating point implementations.
 *
 * @param argc Two including the executable name.
 * @param argv Argument one is the reference PCM path on a little-endian PC.
 * @return Zero only when every packet agrees and the corrupt input fails.
 */
int main(int argc, char **argv) {
    /* Require the reference before reading anything from the pipe. */
    if (argc != 2) return 1;
    FILE *reference = fopen(argv[1], "rb");
    /* No open reference means there can be no useful comparison. */
    if (!reference) return 1;
    channels = 2;
    prepare();
    int16_t *actual = NULL; /* Borrowed until the next packet. */
    int16_t expected[PAIRS * 2]; /* [0,1024) shorts, left and right alternating. */
    unsigned long compared = 0;
    int result = 1; /* Cleanup reports failure unless every check passed. */
    size_t n;
    /* Read 424 bytes at a time. An incomplete final packet fails below.
     * At clean end check the reference has no leftover samples either. */
    while ((n = fread(packet, 1, sizeof(packet), stdin)) != 0) {
        /* Bad data or an early end in either file invalidates the comparison. */
        if (n != sizeof(packet) || render(&actual) != PAIRS ||
            fread(expected, 1, sizeof(expected), reference) != sizeof(expected)) goto done;
        /* Walk the interleaved row, stopping on the first difference large
         * enough to survive rounding. Subtract in int to avoid short overflow. */
        for (int i = 0; i < PAIRS * 2; ++i) {
            int delta = actual[i] - expected[i];
            /* Never count a different sample as a success. */
            if (delta < -1 || delta > 1) goto done;
            ++compared;
        }
    }
    /* Empty input, a read error or extra reference data all fail the test. */
    if (!compared || ferror(stdin) || fgetc(reference) != EOF || ferror(reference)) goto done;
    /* Force an impossible width table. Even the largest legal group count
     * cannot fit 16 bits per frequency in a 212-byte unit. */
    memset(packet, 255, sizeof(packet));
    packet[0] = 0xac; /* Legal long blocks in all bands. */
    actual = NULL;
    /* Reject the packet without handing stale samples to the caller. */
    if (render(&actual) != -1 || actual) goto done;
    printf("PASS %lu samples within one unit and invalid width rejection\n", compared);
    result = 0;
done:
    fclose(reference);
    /* Every path after opening the file returns it before reporting. */
    return result;
}
