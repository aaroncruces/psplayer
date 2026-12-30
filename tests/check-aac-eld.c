/**
 * @file check-aac-eld.c
 * @brief Check which AAC-ELD and xHE-AAC songs may start before loading a decoder.
 *
 * Browse identifies row 92 as stereo ELD. Changing one bit asks for
 * 480 pairs with the same badge. A second bit asking for an untested
 * extension should give Unsupported before playback starts. This PC test
 * borrows the same private reader as Browse by including its source
 * in this test alone. It never opens a music file or starts a PSP
 * thread. All the descriptions live on the stack until main returns.
 * Row 118 uses the same escape code as ELD. A different six-bit number
 * follows it, so a truncated xHE file must never fall through to ELD.
 */
#include <assert.h>
#include "audio/m4a.c"

/**
 * @brief Distinguish LD, ELD and xHE even when their headers share bits.
 *
 * The ordinary LD header is also a useful control. The two profiles
 * send the same number of samples to the speakers, but mixing up their
 * descriptions would make FDK interpret the wrong kind of packet.
 * Each assertion stops the test on its first mismatch.
 *
 * @return Zero when both lengths, the channel flags and the refusals agree.
 */
int main(void) {
    /* Rows 92 through 95. The second byte changes the clock, and the
     * third distinguishes two speakers from one duplicated channel. */
    const unsigned char songs[][4] = {
        {0xf8, 0xe8, 0x40, 0}, {0xf8, 0xe6, 0x40, 0},
        {0xf8, 0xe8, 0x20, 0}, {0xf8, 0xe6, 0x20, 0}
    };
    unsigned int mono = 0; /* Read this result only after a successful match. */
    /* Test each row once. Even indices use 44.1 kHz and odd ones use
     * 48 kHz. The last two rows must set MONO in both cases. */
    for (unsigned int i = 0; i < 4; ++i) {
        unsigned int rate = i % 2 ? 48000 : 44100;
        assert(aac_profile(songs[i], 4, rate, &mono) == AUDIO_AAC_ELD);
        assert(mono == (i >= 2));
    }
    /* A short record ends before the decoder flags. Matching the two
     * leading bytes cannot justify reading beyond the caller's length. */
    assert(aac_profile(songs[0], 2, 44100, &mono) == AUDIO_UNSUPPORTED);
    assert(aac_profile(songs[0], 3, 44100, &mono) == AUDIO_UNSUPPORTED);
    /* The clock in the sound entry must match the encoded rate. */
    assert(aac_profile(songs[0], 4, 48000, &mono) == AUDIO_UNSUPPORTED);
    /* Try each rate twice, first stereo then mono. Keep each
     * description local to one pass so changing a flag cannot affect
     * the next case. LD starts the channel field six bits earlier. */
    for (unsigned int i = 0; i < 4; ++i) {
        unsigned int rate = i % 2 ? 48000 : 44100;
        unsigned char eld[] = {0xf8, songs[i][1], songs[i][2] | 0x10, 0};
        /* In LD the clock index ends at bit 7 of the second byte.
         * 0xba is the start of a 44.1 kHz header. At 48 kHz the
         * index is 3, split between 0xb9 and the following 0x80. */
        unsigned char ld[] = {i % 2 ? 0xb9 : 0xba,
                              (i % 2 ? 0x80 : 0) | (i >= 2 ? 0x08 : 0x10) | 1, 0};
        assert(aac_profile(eld, 4, rate, &mono) == AUDIO_AAC_ELD_480);
        assert(mono == (i >= 2));
        assert(aac_profile(ld, 3, rate, &mono) == AUDIO_AAC_LD);
        assert(mono == (i >= 2));
        /* Toggle only the length. A mono file must stay mono. */
        ld[1] |= 4;
        assert(aac_profile(ld, 3, rate, &mono) == AUDIO_AAC_LD_480);
        assert(mono == (i >= 2));
        /* A missing or unfamiliar last byte makes even a short LD
         * packet unsafe. Neither result may select a decoder. */
        assert(aac_profile(ld, 2, rate, &mono) == AUDIO_UNSUPPORTED);
        ld[2] = 1;
        assert(aac_profile(ld, 3, rate, &mono) == AUDIO_UNSUPPORTED);
    }
    /* Keep refusing extra tools, three channels and nonzero padding
     * even when the 480-pair bit by itself is supported. */
    const unsigned char extra_tool[] = {0xf8, 0xe8, 0x51, 0};
    const unsigned char surround[] = {0xf8, 0xe8, 0x60, 0};
    const unsigned char extra[] = {0xf8, 0xe8, 0x40, 1};
    assert(aac_profile(extra_tool, 4, 44100, &mono) == AUDIO_UNSUPPORTED);
    assert(aac_profile(surround, 4, 44100, &mono) == AUDIO_UNSUPPORTED);
    assert(aac_profile(extra, 4, 44100, &mono) == AUDIO_UNSUPPORTED);
    /* The four music clips use one common clock for the compressed
     * and reconstructed sound. Rows 100 and 103 add five settings bits.
     * Rows 101 and 102 use a shorter description and shorter packets. */
    const unsigned char sbr[][7] = {
        {0xf8, 0xe8, 0x41, 0x2e, 0xc0, 0xae, 0},
        {0xf8, 0xe6, 0x51, 0x2e, 0xe0, 0},
        {0xf8, 0xe8, 0x31, 0x30, 0xc0, 0},
        {0xf8, 0xe6, 0x21, 0x28, 0x80, 0xbc, 0}
    };
    /* Try each row at its recorded rate. Removing the last byte
     * must fail even when the surviving prefix looks like ELD. */
    for (unsigned int i = 0; i < 4; ++i) {
        unsigned int rate = i % 2 ? 48000 : 44100;
        unsigned int size = i == 0 || i == 3 ? 7 : 6;
        AudioFormat expected = size == 6 ? AUDIO_AAC_ELD_SBR_480 : AUDIO_AAC_ELD_SBR;
        assert(aac_profile(sbr[i], size, rate, &mono) == expected);
        assert(mono == (i >= 2));
        assert(aac_profile(sbr[i], size - 1, rate, &mono) == AUDIO_UNSUPPORTED);
    }
    /* The clock bit and extra protection each require handling that
     * the ordinary single-rate worker does not provide. */
    unsigned char variant[] = {0xf8, 0xe8, 0x41, 0xae, 0xc0, 0xae, 0};
    assert(aac_profile(variant, 7, 44100, &mono) == AUDIO_UNSUPPORTED);
    variant[3] = 0x2e;
    variant[6] = 1;
    assert(aac_profile(variant, 7, 44100, &mono) == AUDIO_UNSUPPORTED);
    /* Row 118 uses one stereo element and two matching 44.1 kHz
     * clock fields. The last bytes carry the recording's loudness. */
    unsigned char xhe[] = {0xf9, 0x48, 0x44, 0x22, 0x1c, 0xc0, 0x58, 0x52,
                           0, 0x20, 0, 0x96, 0x98, 0x46, 0xe0, 0xb8, 0};
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_XHE && !mono);
    /* Byte two ends in 4. An outer 48 kHz clock would play the same
     * samples at a different speed, so neither clock may win by default. */
    assert(aac_profile(xhe, sizeof(xhe), 48000, &mono) == AUDIO_UNSUPPORTED);
    /* Starting at the two-byte minimum read by the caller, try each
     * incomplete prefix. Only the full layout may start the FDK worker. */
    for (unsigned int n = 2; n < sizeof(xhe); ++n) {
        assert(aac_profile(xhe, n, 44100, &mono) == AUDIO_UNSUPPORTED);
    }
    /* Keep both channel counts and the actual element in agreement.
     * A stereo element with a mono label would mislead the listener. */
    xhe[2] = 0x24;
    xhe[3] = 0x21;
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_UNSUPPORTED);
    xhe[6] = 0x18;
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_XHE && mono);
    /* Switch the frame length away from the tested 1,024 samples. */
    xhe[3] = 0x41;
    assert(aac_profile(xhe, sizeof(xhe), 44100, &mono) == AUDIO_UNSUPPORTED);
    /* All accepted and rejected descriptions produced the expected result. */
    return 0;
}
