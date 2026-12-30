/**
 * @file wma.c
 * @brief Play one WMA song chosen in Browse through the PSP Media Engine.
 *
 * Pressing Cross starts this user module on demand. The player has
 * already checked the file's ASF header. Sony's ASF reader locates the
 * compressed packets inside that file. The Media Engine turns each packet
 * into stereo samples. The audio worker asks for 1,024 pairs at a time
 * and sends those addresses straight to the same output used by MP3.
 *
 * The file, decoder memory and two output rows belong to this module.
 * If startup fails, close everything here without publishing a reader.
 * On a skip the worker drains the last block before stopping the module.
 * No folder scan, PC track list or graphics code runs here.
 */
#include "audio/codec.h"
#include "modules/system/wma_helper.h"
#include <pspkernel.h>
#include <pspaudiocodec.h>
#include <string.h>

/* User mode keeps song paths and music outside the temporary kernel helper. */
PSP_MODULE_INFO("PSPlayerWMA", PSP_MODULE_USER, 1, 0);

/* Sony's ASF imports use the same signatures as the PSPLink probe. The
 * reader calls our two file callbacks synchronously on the calling thread. */
extern int sceAsfCheckNeedMem(void *parser);
extern int sceAsfInitParser(void *parser, void *owner,
                            int (*read)(void *, void *, SceSize),
                            SceOff (*seek)(void *, void *, SceOff, int));
extern int sceAsfSeekTime(void *parser, int stream, int *milliseconds);
extern int sceAsfGetFrameData(void *parser, int stream, void *frame);

/* The firmware identifies Standard v2 with codec 0x1005. The parser
 * and decoder use 32-bit words and cache lines of 64 bytes.
 *
 * parser[0,4096)   [8] workspace bytes, [9] address, [3338,3346) frame
 * packet[0,8192)   compressed bytes -> codec[6] -> codec[8] -> pcm[row]
 * row A or B       [0,1024) [1024,2048) [2048,4096) stereo pairs
 *                   block 1   block 2    capacity for larger output
 */
enum { WMA_CODEC = 0x1005 };
#define ALIGNED __attribute__((aligned(64)))
static unsigned long parser[4096] ALIGNED;
static unsigned short scratch[16384] ALIGNED;
static unsigned long codec[65] ALIGNED;
static unsigned char packet[8192] ALIGNED;
static int16_t pcm[2][8192] ALIGNED;
static SceUID input = -1; /* Negative until the module owns a file. */
static int reserved;      /* Only release a successful EDRAM reservation. */
static unsigned int row, first, ready; /* Pairs [first,ready) in the current row. */
static uint64_t remaining; /* Expected pairs after the last block returned. */

/**
 * @brief Read the next part of the selected file for Sony's parser.
 *
 * Only one song is open here. A short final read must tell the parser
 * exactly how many bytes arrived, even if it requested a full packet.
 *
 * @param owner Unused callback context.
 * @param data Writable storage borrowed for this read.
 * @param bytes Maximum byte count allowed by the parser.
 * @return Actual bytes read, zero at end, or a negative I/O error.
 */
static int wma_bytes(void *owner, void *data, SceSize bytes) {
    (void)owner;
    /* The open file retains the new position for the following call. */
    return sceIoRead(input, data, bytes);
}

/**
 * @brief Let the ASF parser jump to the requested playback position.
 *
 * It may measure backwards from the end of the file. Keep the signed
 * 64-bit distance intact when passing it to the Memory Stick driver.
 *
 * @param owner Unused callback context.
 * @param unused Reserved firmware argument.
 * @param offset Distance in bytes from the specified origin.
 * @param origin Beginning, current position or end of the file.
 * @return New file position or a negative error.
 */
static SceOff wma_seek(void *owner, void *unused, SceOff offset, int origin) {
    (void)owner;
    (void)unused;
    /* Pass back the actual position so a failed seek remains visible. */
    return sceIoLseek(input, offset, origin);
}

/**
 * @brief Give back the firmware reservation and the open song.
 *
 * The audio worker has already drained its channel before module_stop.
 * During failed startup only some resources exist. A failed release
 * leaves the reservation marked so a later stop can retry it.
 *
 * @return Zero once the resources have gone, one if release failed.
 */
static int wma_close(void) {
    /* A failed file open never produced a handle to close. */
    if (input >= 0) sceIoClose(input);
    input = -1;
    /* Refuse a clean stop while the decoder still owns special memory. */
    if (reserved && sceAudiocodecReleaseEDRAM(codec) < 0) return 1;
    reserved = 0;
    /* Nothing borrows the decoder workspace now. */
    return 0;
}

/**
 * @brief Fill the free row until there is sound, an error or a real end.
 *
 * A first decode can succeed with zero pairs. Retry in the same row so
 * the speakers can still finish the previous one. On Kaizin the firmware
 * stopped three packets short of the duration estimate. A stop halfway
 * through a song must show a failure instead of skipping to the next.
 *
 * @return One for a filled row, zero for a normal end or -1 on failure.
 */
static int wma_fill(void) {
    unsigned long *frame = parser + 3338; /* Eight words owned by the ASF reader. */
    /* Each turn consumes one packet. Eight empty results in a row stop
     * a broken stream without trapping the audio worker in a busy loop. */
    for (int attempt = 0; attempt < 8; ++attempt) {
        frame[0] = (unsigned long)packet;
        int status = sceAsfGetFrameData(parser, 1, frame);
        /* The parser stop code is valid near the measured end only.
         * Allow four 2,048-pair packets for delay and rounded timing. */
        if ((unsigned int)status == 0x86400404u) return remaining <= 4 * 2048 ? 0 : -1;
        /* Never submit stale bytes after a failed card read. */
        if (status < 0) return -1;
        codec[6] = (unsigned long)packet;
        codec[8] = (unsigned long)pcm[row];
        codec[9] = sizeof(pcm[row]); /* Capacity on input, produced bytes afterwards. */
        /* Preserve the precise frame description tested on firmware 6.61.
         * The first-frame flag belongs in word 19, after the lengths. */
        codec[15] = frame[2];
        codec[16] = frame[3];
        codec[17] = frame[5];
        codec[18] = frame[6];
        codec[19] = frame[4];
        status = sceAudiocodecDecode(codec, WMA_CODEC);
        /* A channel write always takes 1,024 pairs of four bytes each.
         * Reject any incomplete block or output exceeding this row. */
        if (status < 0 || codec[9] > sizeof(pcm[row]) || codec[9] % (4 * CODEC_PAIRS)) return -1;
        /* Leave row unchanged during the decoder's initial delay. */
        if (!codec[9]) continue;
        sceKernelDcacheWritebackRange(pcm[row], codec[9]);
        first = 0;
        ready = codec[9] / 4;
        /* Return before another packet can overwrite these samples. */
        return 1;
    }
    /* Persistent silence from the decoder is a failure, never an automatic skip. */
    return -1;
}

/**
 * @brief Lend one 1,024-pair block to the player's audio worker.
 *
 * A typical packet yields two calls. The second starts 2,048 short values
 * into the same row. Only the following call can decode into the other row.
 * The player submits each block before asking again and closes on failure.
 *
 * @param[out] samples Address receiving one borrowed stereo block on success.
 * @return Stereo pairs, zero at the end, or -1 on a broken packet.
 */
static int wma_read(int16_t **samples) {
    /* The caller belongs to another PRX. Restore its global pointer on
     * every exit, including parser errors. Compile this wrapper with -G0. */
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    *samples = NULL;
    /* An unread second half must be delivered before asking for more. */
    int result = first == ready ? wma_fill() : 1;
    /* Negative and zero results leave the caller with no output address. */
    if (result > 0) {
        *samples = pcm[row] + first * 2;
        first += CODEC_PAIRS;
        remaining = remaining > CODEC_PAIRS ? remaining - CODEC_PAIRS : 0;
        /* Flip only on the last block. A pause retains the borrowed row. */
        if (first == ready) row = 1 - row;
        result = CODEC_PAIRS;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    /* A failure asks the worker to drain the last successful submission. */
    return result;
}

/**
 * @brief Open the verified song and seek to the listener's saved second.
 *
 * Use the bytes per second and block size supplied by the actual song.
 * In a 128 kbit/s file, 16,000 bytes arrive each second. Compare the
 * parser's speed with the header the player just read before reserving
 * the special memory used by the Media Engine.
 *
 * @param song Borrowed startup copy with the file and header measurements.
 * @return One when ready for reads, zero for cleanup by module_start.
 */
static int wma_open(const WmaLink *song) {
    /* This module imports a fixed firmware service. Check its startup
     * result before asking the decoder for workspace. */
    if (psplayer_wma_boot_result() < 0) return 0;
    input = sceIoOpen(song->path, PSP_O_RDONLY, 0);
    /* A missing file must not leave a callable reader behind. */
    if (input < 0) return 0;
    parser[0] = 1; /* Stream one, the single audio stream checked at open. */
    parser[2] = 0x000cc003; /* Firmware ASF parser configuration used in the probe. */
    /* The firmware must fit its private tables inside our 32 KiB array. */
    if (sceAsfCheckNeedMem(parser) < 0 || !parser[8] || parser[8] > sizeof(scratch)) return 0;
    parser[9] = (unsigned long)scratch;
    /* The two callbacks remain valid until the module is stopped. */
    if (sceAsfInitParser(parser, NULL, wma_bytes, wma_seek) < 0) return 0;
    /* The parser uses 16-bit fields. Assemble both halves of each word. */
    unsigned int rate = scratch[2] | (unsigned int)scratch[3] << 16;
    unsigned int bytes = scratch[4] | (unsigned int)scratch[5] << 16;
    unsigned int block = scratch[6];
    /* A mismatched or oversized frame cannot use the verified layout. */
    if (scratch[0] != 2 || rate != song->rate || !bytes || !block || block > sizeof(packet)) return 0;
    codec[5] = 1; /* WMA workspace query flag. Reject error values in word 4. */
    if (sceAudiocodecCheckNeedMem(codec, WMA_CODEC) < 0 || !codec[4] ||
        codec[4] > 2 * 1024 * 1024 || sceAudiocodecGetEDRAM(codec, WMA_CODEC) < 0) return 0;
    reserved = 1;
    /* High half holds two channels or 16 bits. Low half holds the format
     * tag 0x0161 or the compressed frame size, respectively. */
    codec[10] = (2u << 16) | 0x0161;
    codec[11] = rate;
    codec[12] = bytes;
    codec[13] = (16u << 16) | block;
    codec[14] = scratch[7];
    /* Even an unsuccessful initialization must return reserved memory. */
    if (sceAudiocodecInit(codec, WMA_CODEC) < 0) return 0;
    int ms = song->second * 1000; /* The caller checked signed millisecond range. */
    /* A failed resume must not quietly play the beginning with a later clock. */
    if (sceAsfSeekTime(parser, 1, &ms) < 0) return 0;
    remaining = song->frames - (uint64_t)song->second * rate;
    /* The new module's zero-initialized first and ready trigger a decode. */
    return 1;
}

/**
 * @brief Publish the reader only after the selected song can be opened.
 *
 * The PSP copies the request but its read field still points into the
 * player. Failure leaves that slot empty and gives back partial resources.
 *
 * @param args Size of the copied startup message in bytes.
 * @param argp WmaLink borrowed until startup returns.
 * @return Zero to remain loaded, one to refuse the song.
 */
int module_start(SceSize args, void *argp) {
    WmaLink *song = argp;
    /* Reject unrelated launchers before following any pointer. */
    if (!song || args != sizeof(*song) || song->version != CODEC_VERSION ||
        !song->read || !song->path) return 1;
    /* On error no function address escapes the failed module. */
    if (!wma_open(song)) {
        wma_close();
        return 1;
    }
    *song->read = wma_read;
    /* The player can call the reader until the channel has drained. */
    return 0;
}

/**
 * @brief Release the current recording before another decoder starts.
 *
 * The player calls this only after closing its output channel. Releasing
 * the module also returns both 16 KiB output rows to the system.
 *
 * @param args Unused stop message size.
 * @param argp Unused stop message address.
 * @return Zero for a clean stop, one if the firmware still owns memory.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A failed release keeps the module loaded for another cleanup attempt. */
    return wma_close();
}
