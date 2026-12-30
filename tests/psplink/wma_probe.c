/**
 * @file wma_probe.c
 * @brief Listen to WMA songs from the card or check two generated tones.
 *
 * PSPLink loads Sony's ASF reader and the test helper before starting
 * this program. The helper requests a mode once. main() reads the saved
 * answer, then selects a test by its launch argument. ASF is the file layout around
 * the compressed audio. The reader extracts packets and the PSP Media
 * Engine turns them into left and right samples. No PC decoder is used.
 *
 * The test runs on one ordinary thread. All files, sample buffers and
 * decisions about sound stay here. With "album", Cross starts the first
 * song on the card. Left and Right close it before opening another. The
 * PC supplies a list of packet counts, the cover and Classic graphics. Without an
 * argument, Cross plays two checked excerpts from the PC. "album-silent"
 * and "silent" check the respective inputs with the speakers closed.
 * The silent album check also returns a short decoded excerpt to the PC.
 *
 * While you hear one piece of a song, the decoder can fill the other
 * of two buffers. The audio driver reads directly from those buffers.
 * A packet with no sound leaves the same buffer free for another try.
 * An early read error stops playback and closes the audio channel before
 * the decoder is released. Only the comparison and tone tests keep clips.
 */
#include "modules/system/wma_helper.h"
#include "modules/system/volume_reader.h"
#include "lib/psp_status.h"
#include "lib/graphics/framebuffer.h"
#include <pspkernel.h>
#include "audio/audio_output.h"
#include <pspaudiocodec.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <psputility.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PSP_MODULE_INFO("WmaProbe", PSP_MODULE_USER, 1, 0);
/* Classic keeps 469 KiB of tab pictures. Leave room in the same heap
 * for the temporary icon uploads, file handles and C library. */
PSP_HEAP_SIZE_KB(1024);

/* The debug console and Classic both use video memory. Even one debug
 * line during playback could overwrite the displayed picture or an icon.
 * The conditional evaluates the message only when the console owns it. */
static int graphical;
#define REPORT(...) (graphical ? 0 : pspDebugScreenPrintf(__VA_ARGS__))

/* These four user functions come from flash0:/kd/libasfparser.prx.
 * See the linked LightMP3 interface notes in specs/wma-probe.md. The
 * parser calls read and seek on this thread while it owns the input. */
typedef int (*ReadBytes)(void *, void *, SceSize);
typedef SceOff (*SeekBytes)(void *, void *, SceOff, int);
extern int sceAsfCheckNeedMem(void *parser);
extern int sceAsfInitParser(void *parser, void *owner, ReadBytes read, SeekBytes seek);
extern int sceAsfSeekTime(void *parser, int stream, int *milliseconds);
extern int sceAsfGetFrameData(void *parser, int stream, void *frame);

/* The SDK names MP3 as 0x1002. The firmware uses 0x1005 for WMA.
 * One short excerpt holds 24 blocks of 1,024 left/right pairs. At
 * 48,000 pairs per second that gives just over half a second of sound. */
enum { WMA = 0x1005, BLOCK = 1024, PAIRS = 24 * BLOCK };
static const unsigned int rates[] = {44100, 48000}; /* File order and output clock in Hz. */
static SceUID input; /* Only valid between the open and close in try_file. */

/* Sony's parser and decoder expect aligned work areas. Each word is
 * four bytes on this PSP. Both tones reuse all but the final excerpts.
 *
 * parser[0..4095]     [8] scratch byte count   [9] scratch address
 *                     [3338..3345] compressed frame description
 * codec[0..64]        [6] input -> [8] output, [9] bytes produced
 * pcm[0] and pcm[1]   each has room for 4096 stereo pairs per call
 */
#define ALIGNED __attribute__((aligned(64)))
static unsigned long parser[4096] ALIGNED;
static unsigned short scratch[16384] ALIGNED;
static unsigned long codec[65] ALIGNED;
static unsigned char packet[8192] ALIGNED;
/* One 16 KiB destination per turn. Both start on a 64-byte cache line.
 * Each pair takes two shorts. Here is the common 2,048-pair result.
 *
 *                  pair 0      1024        2048           4096
 * pcm[0] or [1]         | write 1 | write 2 | spare capacity |
 * byte offset           0       4096        8192          16384
 *
 * The decoder may use the whole row. The audio driver receives only
 * the complete blocks that the decoder says it filled on this turn. */
static short pcm[2][8192] ALIGNED;
_Static_assert(sizeof(pcm) == 32768, "Two 16 KiB PCM buffers required.");

/* A clip holds 24,576 pairs in 96 KiB. main reserves two for the tone
 * test, one for the silent PC comparison, and none for album listening.
 * Each row contains [0, 49152) shorts, alternating left and right.
 * A pointer to a row keeps sizeof(clips[0]) equal to the full clip size. */
typedef short Clip[PAIRS * 2];
static Clip *clips;
_Static_assert(sizeof(unsigned long) == 4, "The firmware interface uses 32-bit words.");

/**
 * @brief Supply the next bytes of this test file to the ASF parser.
 *
 * The parser decides how many bytes it needs. Pass through a short read
 * unchanged so an early end never looks like a complete sound packet.
 *
 * @param owner Unused callback context. Only one file is open at a time.
 * @param buffer Writable memory borrowed from the parser for this read.
 * @param size Maximum number of bytes to copy.
 * @return Bytes read, zero at end, or a negative file error.
 */
static int read_bytes(void *owner, void *buffer, SceSize size) {
    (void)owner;
    /* The PSP advances the file cursor by the number actually read. */
    return sceIoRead(input, buffer, size);
}

/**
 * @brief Let Sony's parser move from the header to a sound packet.
 *
 * A seek from the beginning measures bytes from zero. A seek relative to
 * the end may use a negative distance. Keep both the sign and all 64 bits.
 *
 * @param owner Unused parser context.
 * @param reserved Second argument in the firmware callback convention.
 * @param offset Distance in bytes from the selected reference point.
 * @param origin Beginning, current position or end as chosen by the parser.
 * @return New absolute position in bytes or a negative file error.
 */
static SceOff seek_bytes(void *owner, void *reserved, SceOff offset, int origin) {
    (void)owner;
    (void)reserved;
    /* Report the position reached so the parser can detect a failed seek. */
    return sceIoLseek(input, offset, origin);
}

/**
 * @brief Check whether WMA reports a plausible workspace size.
 *
 * The call can return zero yet put an error value in word 4. Print both
 * numbers and reject implausible sizes before requesting decoder memory.
 * Check again from a clean record after each rate change.
 *
 * @return One when the firmware supplied a positive size within 2 MiB.
 */
static int workspace(void) {
    memset(codec, 0, sizeof(codec));
    codec[5] = 1; /* WMA setup flag used by LightMP3 before the size query. */
    int status = sceAudiocodecCheckNeedMem(codec, WMA);
    REPORT("query %08x  bytes %08lx\n", status, codec[4]);
    /* This upper bound also rejects a negative error stored as unsigned. */
    return status >= 0 && codec[4] && codec[4] <= 2 * 1024 * 1024;
}

/**
 * @brief Ask the firmware for the next piece of stereo sound.
 *
 * Both tests use the same reader and decoder. The reader supplies the
 * compressed bytes and the description Sony expects with them. Word 8
 * tells the decoder which row to fill. Word 9 starts as available bytes
 * and returns the actual byte count. Each call replaces that count, but
 * the previous row stays untouched while the speakers finish reading it.
 *
 * @param i Zero-based packet number for the diagnostic display.
 * @param row Index of the free PCM buffer, zero or one. The caller owns
 *        the choice because it knows which row the driver still needs.
 * @return One for a valid response, zero on failure, or minus one for
 *         the parser stop code observed at the end of the first song.
 */
static int decode_packet(int i, unsigned int row) {
    unsigned long *frame = parser + 3338; /* Eight words inside the parser's own record. */
    frame[0] = (unsigned long)packet;
    int status = sceAsfGetFrameData(parser, 1, frame);
    /* Firmware 6.61 returned this code after 1,266 of 1,267 packets
     * on track 01. Only the caller knows whether that is near the end. */
    if ((unsigned int)status == 0x86400404u) return -1;
    /* Other parser errors always stop the test, even at the last packet. */
    if (status < 0) {
        REPORT("packet %d error %08x\n", i, status);
        return 0;
    }
    /* Clear only the free row. A decoder that writes nothing must not
     * fool the tone check by leaving the previous sound in memory.
     * Passing the size of both rows would let a write cross the boundary. */
    memset(pcm[row], 0, sizeof(pcm[row]));
    codec[6] = (unsigned long)packet;
    codec[8] = (unsigned long)pcm[row];
    codec[9] = sizeof(pcm[row]);
    /* Firmware frame fields 2,3,5,6,4 are passed in this exact order.
     * In particular the first-frame marker belongs in word 19. */
    codec[15] = frame[2];
    codec[16] = frame[3];
    codec[17] = frame[5];
    codec[18] = frame[6];
    codec[19] = frame[4];
    /* Record one frame description per file for comparing sample rates. */
    if (i == 0) REPORT("Frame %lu %lu %lu %lu %lu\n",
        codec[15], codec[16], codec[17], codec[18], codec[19]);
    status = sceAudiocodecDecode(codec, WMA);
    /* Word 9 now reports bytes. Each 16-bit stereo pair needs four.
     * Reject an overrun or a partial pair before copying anything. */
    if (status < 0 || codec[9] > sizeof(pcm[row]) || codec[9] % 4) {
        REPORT("decode %08x bytes %lu\n", status, codec[9]);
        return 0;
    }
    /* The caller now owns a temporary view of zero or more whole pairs. */
    return 1;
}

/**
 * @brief Collect half a second of the known 440 Hz test signal.
 *
 * Each parser call gives one compressed packet and several fields that
 * describe it to the Media Engine. Keep the order used by the firmware.
 * The decoder may delay its first samples. A hard packet limit prevents
 * a successful call that produces nothing from trapping this test.
 *
 * @param index Zero for 44,100 Hz or one for 48,000 Hz.
 * @return One only for an excerpt near the expected frequency on both channels.
 */
static int collect_tone(int index) {
    unsigned int pairs = 0; /* First free left/right position in this clip. */
    /* Advance one compressed packet each pass, stopping at a full clip
     * or after 40 attempts, enough for the two-second test inputs. */
    for (int i = 0; i < 40 && pairs < PAIRS; ++i) {
        /* Tone playback starts later from a saved clip, so row zero is
         * free again after each copy. A missing packet fails this clip. */
        if (decode_packet(i, 0) != 1) return 0;
        unsigned int count = codec[9] / 4;
        /* The final packet may contain more sound than the clip needs. */
        if (count > PAIRS - pairs) count = PAIRS - pairs;
        memcpy(clips[index] + pairs * 2, pcm[0], count * 4);
        pairs += count;
    }
    /* A short buffer cannot be sent to the speaker as a full clip. */
    if (pairs != PAIRS) return 0;
    /* Count positive-going crossings in the second half to skip any initial
     * decoder delay. At 48 kHz, 12,288 pairs should span about 113 cycles. */
    int expected = (PAIRS / 2) * 440 / rates[index];
    /* Check left, then right. A silent channel must fail independently. */
    for (int channel = 0; channel < 2; ++channel) {
        int cycles = 0, peak = 0; /* Positive crossings and largest absolute sample. */
        /* Step by stereo pairs. Multiplying by two skips the other channel. */
        for (int i = PAIRS / 2; i < PAIRS; ++i) {
            int pos = 2 * i + channel;
            int value = clips[index][pos];
            /* Crossing zero once in this direction marks one new cycle. */
            if (value > 0 && clips[index][pos - 2] <= 0) ++cycles;
            int magnitude = value < 0 ? -value : value;
            /* Track the loudest sample to reject silence or excessive noise. */
            if (magnitude > peak) peak = magnitude;
        }
        REPORT("%c %d cycles peak %d  ", channel ? 'R' : 'L', cycles, peak);
        /* Allow rounding and a little codec noise around the expected count. */
        if (cycles < expected - 3 || cycles > expected + 3 || peak < 500 || peak > 6000) return 0;
    }
    /* Both channels have plausible amplitude and pitch. */
    return 1;
}

/* Only the test list lives on the PC. The PSP streams each song from
 * the card. Index 0 names track 01. Index 14 is outside this table.
 *
 * album[0..13]   -> packet count | filename[0..62] | terminating zero
 * packet         -> pcm[row] -> [0..1023] [1024..2047] stereo pairs
 *                              first write   second write
 */
enum { TRACKS = 14 };
typedef struct {
    unsigned int packets; /* Measured by ffprobe before the listening run. */
    char name[64]; /* A single filename, including .wma and the final zero. */
} Track;
static Track album[TRACKS];
/* Failure must stay zero so setup and playback errors share one exit. */
enum { FAILED, NEXT, PREVIOUS, EXIT_TEST };
static unsigned int last_buttons = ~0u; /* Ignore buttons down at startup. */

/**
 * @brief Show the physical volume setting during either listening test.
 *
 * The reader returns steps from zero to thirty and special values for
 * mute and read failures. Pad each line so "Muted" disappears after unmute.
 * This changes only the display, leaving the system in charge of loudness.
 */
static void show_volume(void) {
    int volume = psplayer_system_volume();
    pspDebugScreenSetXY(0, 28);
    /* A negative value cannot be displayed as a volume step. */
    if (volume < 0) REPORT("Volume %-10s", volume == PSP_VOLUME_MUTED ? "Muted" : "?");
    /* Show both the current setting and its maximum for ordinary readings. */
    else REPORT("Volume %2d / 30   ", volume);
}

/* Reuse the player's 168-pixel cover rectangle in the 256-pixel page.
 * The host pads the rows once when it makes the private album.
 *
 *                 columns [0,168)     [168,256)
 * rows [0,168)    album artwork       unused
 *      [168,256)  unused              unused
 */
static unsigned short artwork[256][256] ALIGNED;
static const TexturePage page = {artwork, 256, 256, 256, TEXTURE_RGB565};
static const TextureRegion cover = {&page, 0, 0, 168, 168};

/**
 * @brief Draw Classic controls for this one album while testing WMA.
 *
 * The full browser still owns its normal playback state. This separate
 * test knows the album and artist in advance and gets titles from names
 * such as "01 - Kaizin.wma". All graphics are already in memory when a
 * song starts. Only refresh when a visible value changes.
 *
 * @param track Borrowed entry in album, used to find the one-based number.
 * @param seconds Whole seconds submitted to the audio driver.
 * @param paused Nonzero when Cross will start or resume playback.
 * @param volume System step from zero to thirty or a negative meter state.
 */
static void draw_song(const Track *track, unsigned int seconds, int paused, int volume) {
    /* Round packet time to seconds. Half a second is 22,050 pairs.
     * The list caps counts at 99,999, so these products fit in 32 bits. */
    unsigned int total = (track->packets * 2048 + 22050) / rates[0];
    char text[72]; /* One formatted label at a time, copied into the draw list. */
    framebuffer_begin_frame();
    framebuffer_clear(0xffffffff);
    framebuffer_background(BACKGROUND_NOW_PLAYING_HEADER, 0, 0);
    framebuffer_background(BACKGROUND_NOW_PLAYING_BODY, 0, 31);
    framebuffer_background(BACKGROUND_NOW_PLAYING_FOOTER, 0, 250);
    /* Select colors after the header selects the player palette.
     * Keep Classic's cover and controls in their usual pixel rectangles.
     * [19,187) x [47,215) cover     [208,458) x [46,210) labels and keys
     * [66,414) x [231,239) time bar       [250,272) footer rows */
    unsigned int ink = theme_colors[COLOR_PLAYER_INK];
    unsigned int accent = theme_colors[COLOR_PLAYER_ACCENT];
    unsigned int gray = theme_colors[COLOR_PLAYER_MUTED];
    framebuffer_text(201, 11, "Now Playing", ink);
    framebuffer_draw_region(19, 47, &cover);
    framebuffer_icon(paused ? ICON_PAUSE : ICON_PLAY, 218, 50);
    framebuffer_text(234, 46, paused ? "Paused" : "Playing", accent);
    snprintf(text, sizeof(text), "%d of %d", (int)(track - album) + 1, TRACKS);
    framebuffer_text(458 - 7 * (int)strlen(text), 46, text, ink);
    /* Skip five prefix bytes and omit four extension bytes from the name.
     * The validated filename contains at least ten bytes including a title. */
    snprintf(text, sizeof(text), "%.*s", (int)strlen(track->name) - 9, track->name + 5);
    framebuffer_text(208, 72, text, ink);
    framebuffer_text(209, 72, text, ink);
    framebuffer_text(208, 95, "Eve", accent);
    framebuffer_text(208, 114, "Kaizin", gray);
    framebuffer_icon(ICON_LEFT, 218, 174);
    framebuffer_icon(ICON_PREVIOUS, 245, 174);
    framebuffer_icon(ICON_NEXT, 421, 174);
    framebuffer_icon(ICON_RIGHT, 448, 174);
    framebuffer_fill_rect(279, 159, 108, 30, accent);
    framebuffer_background(BACKGROUND_PLAYBACK_BUTTON, 279, 159);
    framebuffer_icon(ICON_CROSS, 311, 174);
    framebuffer_text(328, 170, paused ? "Play" : "Pause", theme_colors[COLOR_PLAYER_BUTTON]);
    framebuffer_text(208, 205, "WMA", gray);
    framebuffer_icon(ICON_RATE_44100, 248, 209);
    /* Mute and unavailable readings have no numerical bar. */
    if (volume < 0) framebuffer_text(390, 205, volume == PSP_VOLUME_MUTED ? "Muted" : "Vol ?", accent);
    /* Two pixels per step fill the 60-pixel meter at maximum volume. */
    else {
        framebuffer_text(364, 205, "Vol", gray);
        framebuffer_background(BACKGROUND_VOLUME_TRACK, 390, 206);
        framebuffer_fill_rect(390, 206, volume * 2, 5, accent);
        snprintf(text, sizeof(text), "%d", volume);
        framebuffer_text(456, 205, text, ink);
    }
    snprintf(text, sizeof(text), "%02u:%02u", seconds / 60, seconds % 60);
    framebuffer_text(19, 231, text, ink);
    snprintf(text, sizeof(text), "%02u:%02u", total / 60, total % 60);
    framebuffer_text(423, 231, text, gray);
    framebuffer_background(BACKGROUND_PROGRESS_TRACK, 65, 230);
    /* Keep the fill inside the border even if the total rounds down. */
    unsigned int width = seconds < total ? seconds * 348 / total : 348;
    framebuffer_fill_rect(66, 231, width, 8, accent);
    framebuffer_fill_rect(66, 231, width, 3, theme_colors[COLOR_PROGRESS_LIGHT]);
    framebuffer_text(19, 257, "WMA playback test", gray);
    framebuffer_icon(ICON_SELECT, 417, 261);
    framebuffer_text(439, 257, "Exit", gray);
    framebuffer_swap_buffers(NULL); /* The probe has no menu to draw over the song. */
}

/**
 * @brief Play one song in small pieces or check it with the speakers closed.
 *
 * Start the first track paused. Pressing Cross again freezes the packet
 * position until the next press. A typical packet yields 2,048 stereo
 * pairs, about 46 ms at 44,100 Hz. Send both halves from the same row,
 * then decode into the other row. A successful blocking write can leave
 * the block just submitted playing. With one writer, a later successful
 * write lets us reuse the previous block. A failed write ends the song.
 * With sound off, check two songs through to the end and open the rest.
 *
 * @param track Borrowed list entry valid until the test exits.
 * @param silent Nonzero for automatic checks with no output or buttons.
 * @param paused Nonzero to wait for Cross before reading the first packet.
 * @return NEXT, PREVIOUS or EXIT_TEST after cleanup, FAILED on any error.
 */
static int play_song(const Track *track, int silent, int paused) {
    AudioOutput output = { .rate = rates[0] }; /* Lazy reservation at 44.1 kHz. */
    unsigned int limit = track->packets, pairs = 0, i = 0;
    unsigned int row = 0; /* Both rows are free when a new song opens. */
    /* For a PC comparison, save half a second beginning about four
     * seconds into track 01. Only the silent test keeps this excerpt.
     * Stereo pairs [180224, 204800) -> clips[0] pairs [0, 24576). */
    const unsigned int start = 88 * 2048;
    int result = NEXT; /* Reaching the measured end advances to the next song. */
    /* In the silent run, check the first transition and both complete
     * songs. On tracks 03 to 14 check 40 packets each, about 1.86 s.
     * All track pointers point into album, so their order is defined. */
    if (silent && track >= album + 2 && limit > 40) limit = 40;
    /* Seconds can never reach this sentinel. Force one initial frame,
     * then let a steady picture stay on the display without another swap. */
    unsigned int shown = ~0u;
    int previous_pause = -1, previous_volume = 0;
    /* Every decoded packet advances i, even during decoder startup when
     * it produces no sound. Pausing waits here without consuming a packet. */
    while (i < limit) {
        /* Only the listening run responds to the physical controls. */
        if (!silent) {
            SceCtrlData pad;
            /* Peek keeps the audio clock in charge. A failed read leaves
             * the last good state intact so a held key cannot trigger twice. */
            if (sceCtrlPeekBufferPositive(&pad, 1) > 0) {
                unsigned int pressed = pad.Buttons & ~last_buttons;
                last_buttons = pad.Buttons;
                /* Leave through channel cleanup. Select wins over a skip. */
                if (pressed & PSP_CTRL_SELECT) {
                    result = EXIT_TEST;
                    break;
                }
                /* Pass the direction back to the owner of the file list. */
                if (pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
                    result = pressed & PSP_CTRL_LEFT ? PREVIOUS : NEXT;
                    break;
                }
                /* A single press toggles pause even if Cross stays down. */
                if (pressed & PSP_CTRL_CROSS) paused = !paused;
            }
            unsigned int seconds = pairs / rates[0]; /* Whole seconds already submitted. */
            int volume = psplayer_system_volume();
            /* Redrawing every packet would wait for the LCD even when
             * nothing changed, leaving less time to prepare the sound. */
            if (seconds != shown || paused != previous_pause || volume != previous_volume) {
                draw_song(track, seconds, paused, volume);
                shown = seconds;
                previous_pause = paused;
                previous_volume = volume;
            }
            /* Without blocking sound writes, sleep 20 ms between key checks. */
            if (paused) {
                sceKernelDelayThread(20000);
                continue;
            }
        }
        int decoded = decode_packet(i, row);
        /* Accept the observed stop code only on the final expected read.
         * For track 01 that means i is 1,266 and limit is 1,267. A
         * genuine read error at packet 42 still stops the entire album. */
        if (decoded == -1 && i + 1 == track->packets) break;
        /* A negative result earlier in the file or a partial output block
         * cannot be passed to the speaker. Release the channel and stop. */
        if (decoded != 1 || codec[9] % (BLOCK * 4)) {
            result = FAILED;
            break;
        }
        unsigned int count = codec[9] / 4; /* Two 16-bit samples per pair. */
        /* Only the automatic run keeps a clip. Copy the overlap with
         * [start, start + PAIRS). If a packet starts 1,024 pairs early,
         * skip those pairs and put the rest at position zero in the clip.
         * Each pair advances two short values and takes four bytes. */
        if (silent && track == album && pairs + count > start && pairs < start + PAIRS) {
            unsigned int first = pairs < start ? start : pairs;
            unsigned int end = pairs + count < start + PAIRS ? pairs + count : start + PAIRS;
            memcpy(clips[0] + (first - start) * 2, pcm[row] + (first - pairs) * 2,
                   (end - first) * 4);
        }
        /* A successful call can delay its first output. Zero pairs need no write. */
        if (!silent && count) {
            /* Publish the filled bytes once before the hardware reads
             * them directly. 2,048 pairs occupy the first 8,192 bytes.
             * Each write advances 1,024 pairs or 2,048 short values. */
            sceKernelDcacheWritebackRange(pcm[row], codec[9]);
            for (unsigned int pos = 0; pos < count; pos += BLOCK) {
                /* A failed second write can leave the first half playing.
                 * Close the channel before either row can be reused. */
                if (audio_output_write(&output, pcm[row] + pos * 2, BLOCK) < 0) {
                    result = FAILED;
                    goto done;
                }
            }
        }
        /* Switch only after a packet produced sound. For example, after
         * playing A, an empty decode into B must retry B. Switching back
         * to A then could clear the music still playing. The silent run
         * follows the same sequence so its excerpt checks both rows. */
        if (count) row = 1 - row;
        pairs += count;
        ++i;
    }
    /* Track 01 produced 1,264 blocks of 2,048 pairs for 1,267 packets.
     * Allow two delayed outputs and the final parser stop. For automatic
     * checks, a larger shortfall or excess fails even if every read worked. */
    if (silent && (!pairs || pairs / 2048 + 3 < limit || pairs / 2048 > limit)) result = FAILED;
    /* A shortened first song must never send an unfinished clip to the PC. */
    if (silent && track == album && pairs < start + PAIRS) result = FAILED;
done:
    /* A busy channel makes it unsafe to start the following track. */
    if (audio_output_close(&output) < 0) result = FAILED;
    /* Keep the exact failing position visible for the operator. */
    if (result == FAILED || silent)
        REPORT("Packets %u/%u   stereo pairs %u\n", i, limit, pairs);
    /* The caller still owns the decoder reservation and input file. */
    return result;
}

/**
 * @brief Open a single WMA file and lend its decoder to the chosen test.
 *
 * A null track selects a PC tone. Otherwise open the named song on the
 * Memory Stick. Either way, the parser, file and special decoder memory
 * have one owner. Even Select returns here before the next file can open.
 *
 * @param index Expected rate, zero for 44.1 kHz and one for 48 kHz.
 * @param track Borrowed album entry or NULL for the tone test.
 * @param silent Nonzero for unattended album checks.
 * @param paused Nonzero to await Cross on the first song.
 * @return Zero on failure, one for a good tone, or the album navigation action.
 */
static int try_file(int index, const Track *track, int silent, int paused) {
    char path[128]; /* Fixed directory plus a name of at most 63 bytes and zero. */
    /* Only the small test list crosses USB when playing from the card. */
    if (track) snprintf(path, sizeof(path), "ms0:/PSP/MUSIC/Kaizin Formats/WMA 44100/%s", track->name);
    /* A tone on the PC takes its filename from the expected rate. */
    else snprintf(path, sizeof(path), "host0:/wma/%u.wma", rates[index]);
    input = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* A missing fixture has no handle to close. */
    if (input < 0) return 0;
    int ok = 0, reserved = 0; /* Track the result separately from memory ownership. */
    memset(parser, 0, sizeof(parser));
    memset(scratch, 0, sizeof(scratch));
    /* LightMP3's parser setup for the first audio stream. These two
     * firmware selectors are independent of the song's sample rate. */
    parser[0] = 1;
    parser[2] = 0x000cc003;
    int status = sceAsfCheckNeedMem(parser);
    /* The parser may write only inside the 32 KiB we have set aside. */
    if (status < 0 || !parser[8] || parser[8] > sizeof(scratch)) goto done;
    parser[9] = (unsigned long)scratch;
    status = sceAsfInitParser(parser, NULL, read_bytes, seek_bytes);
    /* Do not inspect unfinished header fields after a parser failure. */
    if (status < 0) goto done;
    /* The rate and byte rate occupy two 16-bit slots each. Copying the
     * bytes avoids treating the same storage as incompatible C types. */
    unsigned int rate, bytes;
    memcpy(&rate, scratch + 2, sizeof(rate));
    memcpy(&bytes, scratch + 4, sizeof(bytes));
    unsigned int block = scratch[6]; /* Compressed bytes per frame. */
    REPORT("%u Hz %u B/s block %u flags %x\n", rate, bytes, block, scratch[7]);
    /* Refuse other layouts or a packet too large for the input array. */
    if (scratch[0] != 2 || rate != rates[index] || bytes != 16000 || !block ||
        block > sizeof(packet) || !workspace()) goto done;
    status = sceAudiocodecGetEDRAM(codec, WMA);
    /* Release only a reservation we actually acquired. */
    if (status < 0) goto done;
    reserved = 1;
    /* Pack the two half-words in each PSP word. For example 0x00020161
     * means two channels in the upper half and WMA v2 in the lower. */
    codec[10] = (2u << 16) | 0x0161;
    codec[11] = rate;
    codec[12] = bytes;
    codec[13] = (16u << 16) | block;
    codec[14] = scratch[7];
    status = sceAudiocodecInit(codec, WMA);
    /* Even a rejected format can already own working memory. */
    if (status < 0) goto done;
    int start = 0; /* The parser seeks in milliseconds on stream one. */
    status = sceAsfSeekTime(parser, 1, &start);
    /* Collect only after the parser has located the first packet. */
    if (status >= 0) ok = track ? play_song(track, silent, paused) : collect_tone(index);
done:
    /* Release the codec before the next rate. A failed release invalidates
     * this run even if the tone itself happened to sound right. */
    if (reserved && sceAudiocodecReleaseEDRAM(codec) < 0) ok = 0;
    sceIoClose(input);
    REPORT("%s (%08x)\n", ok ? "PASS" : "FAIL", status);
    /* Only a successful close of the decoder allows another test file. */
    return ok;
}

/**
 * @brief Follow the private album list and release one file before the next.
 *
 * Read the small PC list once before opening the card. For example,
 * "1267 01 - Kaizin.wma" asks for 1,267 packets from the first song.
 * Checking the name here keeps the test inside its own music directory.
 * One failed track ends the run with its name and error still visible.
 *
 * @param silent Nonzero for the automatic check without speaker output.
 * @return One for a clean Select exit or end of the album, zero on failure.
 */
static int test_album(int silent) {
    FILE *list = fopen("host0:/wma/album.txt", "rb");
    /* No track can be checked without the expected counts. */
    if (!list) return 0;
    /* Fill one table slot per line. A missing or malformed row cancels
     * the whole run before any audio channel can open. */
    for (int i = 0; i < TRACKS; ++i) {
        char line[80]; /* Five digits, space, up to 63 name bytes, newline and zero. */
        Track *track = &album[i];
        /* The width leaves room for the terminating zero. Reject paths,
         * short lists and zero counts before using the captured name. */
        if (!fgets(line, sizeof(line), list) ||
            sscanf(line, "%5u %63[^\r\n]", &track->packets, track->name) != 2 ||
            !track->packets || track->packets > 99999 || strpbrk(track->name, "/\\:") ||
            strlen(track->name) < 10 || strcmp(track->name + strlen(track->name) - 4, ".wma")) {
            fclose(list);
            return 0;
        }
    }
    fclose(list);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    /* Prepare the picture once. Missing or short artwork fails before
     * the graphics chip or audio driver borrows any of our buffers. */
    if (!silent) {
        FILE *picture = fopen("host0:/wma/cover.rgb565", "rb");
        /* Without this fixture we cannot check the intended screen. */
        if (!picture) return 0;
        size_t bytes = fread(artwork, 1, sizeof(artwork), picture);
        fclose(picture);
        /* Never show leftover rows from a partial image. */
        if (bytes != sizeof(artwork)) return 0;
        sceKernelDcacheWritebackRange(artwork, sizeof(artwork));
        graphical = 1;
        framebuffer_init();
    }
    int current = 0, paused = 1; /* Launch silently on song 01. */
    /* After each closed file, follow Left, Right or natural completion.
     * Finishing the last song ends the run without wrapping to the first. */
    while (current < TRACKS) {
        /* Clear the text console between automatic checks only. */
        if (silent) pspDebugScreenClear();
        REPORT("WMA 44.1 kHz   %d/%d   %s\n", current + 1, TRACKS, album[current].name);
        int action = try_file(0, &album[current], silent, paused);
        /* Keep a failure on this song. A clean Select exit needs no retry. */
        if (action == FAILED || action == EXIT_TEST) return action == EXIT_TEST;
        paused = 0; /* Subsequent tracks start playing after a skip or completion. */
        /* Left on track 01 restarts that song without indexing before the table. */
        if (action == PREVIOUS) current = current ? current - 1 : 0;
        /* NEXT follows either Right or a successfully decoded last packet. */
        else ++current;
    }
    /* After decoding, let the PC compare one excerpt with its own decode.
     * The listening run never writes samples to the PC or Memory Stick. */
    if (silent) {
        FILE *file = fopen("host0:/wma/check.pcm", "wb");
        /* A missing destination leaves no handle to close. */
        if (!file) return 0;
        size_t written = fwrite(clips[0], 1, sizeof(clips[0]), file);
        /* Close first so buffered writes can fail before we report success. */
        if (fclose(file) != 0 || written != sizeof(clips[0])) return 0;
    }
    /* All requested tracks closed successfully. */
    return 1;
}

/**
 * @brief Let the listener hear the two verified excerpts with a short gap.
 *
 * Use exactly the output path used by the player. At 44.1 kHz each
 * block lasts about 23 milliseconds. Only mark an excerpt complete after
 * all 24 submissions and a successful channel release. The display records
 * what the driver accepted. The listener decides whether that was audible.
 *
 * @return One if both clips reached the output and cleanup succeeded.
 */
static int play_clips(void) {
    /* Play 44.1 kHz first, then 48 kHz. A fresh channel selects each clock. */
    for (int i = 0; i < 2; ++i) {
        AudioOutput output = { .rate = rates[i] }; /* No channel yet. */
        pspDebugScreenSetXY(0, 23);
        REPORT("Playing %u Hz     %d of 2 complete     ", rates[i], i);
        /* Make our copied samples visible in memory before audio output
         * reads them. Each clip is 24,576 pairs times four bytes. */
        sceKernelDcacheWritebackRange(clips[i], sizeof(clips[i]));
        /* Move forward one block per write until every pair has played.
         * Two 16-bit numbers make one pair, so double the array offset. */
        for (int pos = 0; pos < PAIRS; pos += BLOCK) {
            /* A failed reservation or write must leave no channel behind.
             * Record the exact rate and block that stopped the test. */
            if (audio_output_write(&output, clips[i] + pos * 2, BLOCK) < 0) {
                audio_output_close(&output);
                pspDebugScreenSetXY(0, 23);
                REPORT("Output failed at %u Hz, block %d    ", rates[i], pos / BLOCK);
                return 0;
            }
        }
        /* Wait for the last queued samples before changing clocks. */
        if (audio_output_close(&output) < 0) {
            pspDebugScreenSetXY(0, 23);
            REPORT("Channel busy after %u Hz             ", rates[i]);
            return 0;
        }
        /* A quarter-second gap makes the equal pitches easier to compare. */
        if (i == 0) sceKernelDelayThread(250000);
    }
    pspDebugScreenSetXY(0, 23);
    REPORT("2 of 2 complete    X to replay           ");
    /* Both channels have been relinquished. Cross may replay the clips. */
    return 1;
}

/**
 * @brief Wait for a deliberate listening check or Select to return to PSPLink.
 *
 * Powering up the helper never starts sound. Cross plays both rates only
 * after the automatic checks passed. A held button counts once so a long
 * press cannot start a second round. The meter reads the real volume.
 *
 * @param ready Nonzero when both clips are complete and verified.
 */
static void listen_test(int ready) {
    REPORT("\n%s   SELECT exit\n", ready ? "X play both tones" : "No sound");
    unsigned int last = ~0u; /* Treat buttons already down at launch as old presses. */
    /* Match the player's standard digital controller sampling. A blocking
     * read waits for the next sample, avoiding gaps between repeated polls. */
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    /* Each pass consumes another sample until the listener presses Select. */
    for (;;) {
        show_volume();
        SceCtrlData pad;
        /* A failed read gives no new button information. Try next pass. */
        if (sceCtrlReadBufferPositive(&pad, 1) > 0) {
            unsigned int pressed = pad.Buttons & ~last; /* Down now, up last time. */
            last = pad.Buttons;
            /* Give exit priority over playback when both buttons arrive. */
            if (pressed & PSP_CTRL_SELECT) return;
            /* Keep unverified data silent. Stop replay after an output error. */
            if (ready && (pressed & PSP_CTRL_CROSS) && !play_clips()) {
                ready = 0;
                pspDebugScreenSetXY(0, 25);
                REPORT("Output failed. SELECT exits.");
            }
        }
    }
}

/**
 * @brief Check the WMA workspace after the helper has started.
 *
 * PSPLink supplies the system parser and host0:/wma/. The missing file
 * in PPSSPP exercises cleanup before any helper call. On real
 * hardware check the firmware too. A different driver version would make
 * our requested mode unreliable. The ordinary player stays separate.
 *
 * @param argc Number of startup words including the executable path.
 * @param argv Borrowed launcher strings. Select tones or album and optional silent checks.
 * @return Zero after a successful test or clean exit, one on failure.
 */
int main(int argc, char **argv) {
    /* No argument retains the original two-tone listening test. */
    const char *mode = argc > 1 ? argv[1] : "";
    int songs = !strcmp(mode, "album") || !strcmp(mode, "album-silent");
    int silent = !strcmp(mode, "silent") || !strcmp(mode, "album-silent");
    int ready = 0; /* A startup failure leaves either test silent. */
    int hardware = 0; /* Only the PSPLink run can use the helper and meter. */
    int status = 0; /* Firmware return value for the stage printed on failure. */
    int loaded = 0; /* Set only if we own the base audio module. */
    /* Keep early setup failures visible until the graphics chip takes over. */
    pspDebugScreenInit();
    REPORT("PSPlayer  WMA Standard v2\n");
    /* WMA uses the audio codec directly. Avoid starting an unrelated
     * ATRAC or video session while the PSPLink shell is active. */
    REPORT("Loading base audio codec...\n");
    status = sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC);
    /* A missing codec leaves no audio library for us to release. */
    if (status < 0) goto done;
    loaded = 1;
    SceIoStat info = {0}; /* Test the development drive before using its modules. */
    status = sceIoGetstat(songs ? "host0:/wma/album.txt" : "host0:/wma/44100.wma", &info);
    /* A missing input or a different firmware ends the test quietly. */
    if (status < 0 || sceKernelDevkitVersion() != 0x06060110) goto done;
    hardware = 1;
    status = psplayer_wma_boot_result();
    REPORT("Mode 3  %08x\n", status);
    /* A driver error ends the test before any decoder reservation. */
    if (status < 0) goto done;
    /* Keep the diagnostic excerpts out of the album listening path.
     * Allocate once from the existing heap, before opening a decoder.
     * A 96 KiB row is a multiple of 64, so both tones stay aligned. */
    if (!songs || silent) {
        size_t rows = songs ? 1 : 2;
        clips = memalign(64, rows * sizeof(*clips));
        /* Without the requested storage a later copy would have no
         * destination. Leave the speakers closed and report failure. */
        if (!clips) {
            REPORT("Cannot allocate test clips\n");
            goto done;
        }
    }
    /* Album mode handles its own controls while the file is open.
     * Return to the common cleanup even after a mid-song failure. */
    if (songs) {
        ready = test_album(silent);
        goto done;
    }
    REPORT("After   ");
    /* Each file opens and releases its own decoder reservation. Stop
     * on the first failure and keep both speakers silent in that case. */
    ready = workspace() && try_file(0, NULL, 0, 0) && try_file(1, NULL, 0, 0);
done:
    /* A listening run owns both framebuffers until the final file has
     * closed. Only return the display to the text console on failure. */
    if (graphical) {
        framebuffer_shutdown();
        /* A clean exit needs no debug screen between Classic and PSPLink. */
        if (!ready) {
            graphical = 0;
            pspDebugScreenInit();
        }
    }
    /* A zero loaded flag means setup stopped at the base audio library. */
    REPORT("\n%s   codec loaded %d   status %08x\n", ready ? "PASS" : "FAIL", loaded, status);
    /* The album takes longer to decode than the tones. Leave 45 seconds
     * for its result capture and the usual 15 seconds for the tones. */
    if (silent) sceKernelDelayThread(songs ? 45000000 : 15000000);
    /* Leave an album failure legible until Select. A successful album
     * exit has already handled controls and must never replay the tones. */
    else if (hardware && songs && !ready) listen_test(0);
    /* Only a hardware session with the helper has a real volume meter. */
    else if (hardware && !songs) listen_test(ready);
    /* Replay and the PC comparison have finished. free(NULL) is safe
     * after early failures and in the normal album listening run. */
    free(clips);
    /* Give back the base library only when this process loaded it. */
    if (loaded) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    sceKernelExitGame();
    /* Keep a meaningful result for launchers that return from ExitGame. */
    return ready ? 0 : 1;
}
