/**
 * @file pcm_reader.c
 * @brief Read WAV directly and load a decoder for AAC, FLAC and WMA.
 *
 * Open an album and nothing loads here. Press Play on a FLAC and the audio
 * worker loads codecs/flac.prx beside the player. A PRX is a PSP module,
 * code the system can add to a running program and later remove from RAM.
 * AAC feeds a native decoder one packet at a time. It writes directly
 * into the same two output banks used for WAV and FLAC.
 * WMA loads codecs/wma.prx for one song and lends its own output rows.
 * WAV needs only a file. MP3 uses a separate firmware path in decoder.c.
 *
 * Closing the song and unloading the module are different operations.
 * Close releases the file after the last sound drains. A second FLAC can
 * use the same code. Switching formats or returning to idle gives the code
 * back too. Only one worker uses this state. Main may release it after
 * the kernel confirms that the worker is gone.
 */
#include "pcm_reader.h"
#include "codec.h"
#include "m4a.h"
#include <pspkernel.h>
#include <psputility.h>
#include <string.h>
#include <unistd.h>

/* Each bank holds 1,024 stereo pairs, four bytes per pair. Alternate
 * so the PSP can finish playing one while we prepare the other.
 *
 *     output[0]  [0,4096) bytes      output[1]  [0,4096) bytes
 *     PSP reads L R L R ...          worker writes L R L R ...
 *               next call swaps their roles
 */
static int16_t output[2][CODEC_PAIRS * 2] __attribute__((aligned(64)));
static unsigned int bank;  /* Index of the next writable bank, initially zero. */
static FILE *wave;         /* Owned only while reading a WAV. */
static uint64_t remaining; /* WAV pairs before the end of its data section. */

/* Main resolves the application folder once. Never load code from the
 * selected music folder. Only a successful module start publishes entry. */
static char module_path[1024];
static char *module_name; /* Last component in module_path, room for flac.prx and zero. */
static WmaRead wma_read;  /* Borrowed from wma.prx until the audio channel drains. */
static int av_loaded;     /* WMA or AAC keeps the firmware library until unload. */
static FILE *lengths, *music; /* AAC music cursor and additional M4A table cursor. */
static unsigned int adts_hz; /* Zero for M4A. Standalone AAC fixes this on open. */
static M4aStream stream;  /* Packet counts for the one song the worker owns. */
static AacDecoder aac;    /* Two borrowed addresses valid until module stop. */
static SceUID module_id = -1; /* Negative means the PSP owns no module for us. */
static int started;           /* A stopped module still needs an unload. */
static CodecEntry entry;      /* Valid only until the module is stopped. */

/**
 * @brief Remember where the executable lives before creating audio threads.
 *
 * A new PSP thread does not inherit the starting directory. Main still
 * knows it. For instance, host0:/ becomes host0:/codecs/flac.prx while
 * a Memory Stick launch uses the same relative name below the game folder.
 * No file is opened here. An unavailable folder leaves WAV and MP3 usable.
 */
void pcm_init(void) {
    /* Leave room for a separator and the final zero even for a long path. */
    const char suffix[] = "codecs/flac.prx";
    if (!getcwd(module_path, sizeof(module_path) - sizeof(suffix))) {
        /* Without the app folder, external decoders cannot load. */
        module_path[0] = 0;
        return;
    }
    size_t length = strlen(module_path);
    /* Keep an empty result unusable and avoid reading before the buffer. */
    if (!length) return;
    /* The device root already includes the slash. Other folders may not. */
    if (module_path[length - 1] != '/') module_path[length++] = '/';
    memcpy(module_path + length, suffix, sizeof(suffix));
    /* Keep the installation folder fixed. Only the worker changes the
     * final eight characters, choosing flac.prx or a shorter codec name. */
    module_name = module_path + length + sizeof("codecs/") - 1;
}

/**
 * @brief Remove a closed decoder before using a different format or idling.
 *
 * Stop lets the module give back its C heap. Unload returns its code.
 * If either step fails keep the ID so another cleanup can retry without
 * loading a second copy. Never call a function after its code has gone.
 */
void pcm_release(void) {
    /* A failed start or an earlier successful stop leaves only unload. */
    if (started) {
        int status = 0; /* The module can refuse a stop while still busy. */
        /* Keep the module and its entry together on a failed stop. */
        if (sceKernelStopModule(module_id, 0, NULL, &status, NULL) < 0 || status != 0) return;
        started = 0;
        entry = NULL;
        wma_read = NULL;
        aac = (AacDecoder){0};
    }
    /* Only forget the ID after the PSP accepted the unload. */
    if (module_id >= 0 && sceKernelUnloadModule(module_id) >= 0) module_id = -1;
    /* A failed native load can own the library even with no PRX. Never
     * unload the library first while the module can still call it. */
    if (module_id < 0 && av_loaded && sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC) >= 0)
        av_loaded = 0;
}

/**
 * @brief Load the FLAC reader on first use or reuse it for the next song.
 *
 * The PSP copies a CodecLink into the startup thread. The entry pointer
 * in that copy tells the module where to put its function address. Check
 * both the PSP result and the returned function before trying to play.
 *
 * @return One for a callable decoder, zero for a missing or incompatible PRX.
 */
static int load_flac(void) {
    /* A second song in the same format avoids another Memory Stick read. */
    if (entry) return 1;
    /* Finish any pending cleanup before asking for another copy. */
    if (module_id >= 0) pcm_release();
    /* No safe file location or a module still waiting for disposal. */
    if (!module_path[0] || module_id >= 0) return 0;
    strcpy(module_name, "flac.prx"); /* A previous WMA may have changed it. */
    module_id = sceKernelLoadModule(module_path, 0, NULL);
    /* A missing file must leave the selection in Error, never Finished. */
    if (module_id < 0) return 0;
    CodecLink link = { CODEC_VERSION, &entry };
    int status = 0; /* The module reports zero when it agrees to stay. */
    int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
    started = result >= 0 && status == 0;
    /* A stale or incomplete module cannot be used. Drop its address even
     * if it wrote one before reporting a startup error. */
    if (!started || !entry) {
        entry = NULL;
        pcm_release();
        return 0;
    }
    /* The worker now owns one resident module and can open the file. */
    return 1;
}

/**
 * @brief Load the WMA decoder for the actual song selected in Browse.
 *
 * Open a separate file here to recheck the format and duration even if
 * the card changed after browsing. Close it before the module opens its
 * own file. The module passes back a function that lends stereo blocks.
 * If the firmware or PRX is unavailable, other formats can still play.
 *
 * @param path Absolute song filename borrowed until module startup returns.
 * @param second Whole seconds to skip on resume.
 * @return Verified sample rate, or -1 after cleaning up a failed launch.
 */
static int open_wma(const char *path, unsigned int second) {
    /* The temporary firmware helper and parser are verified on 6.61.
     * Never attempt a new load while a previous stop is still pending. */
    if (!module_path[0] || module_id >= 0 || av_loaded ||
        sceKernelDevkitVersion() != 0x06060110) return -1;
    FILE *file = fopen(path, "rb");
    /* Removing a file after Browse should leave its row in error. */
    if (!file) return -1;
    AudioHeader header = audio_wma(file, NULL);
    fclose(file);
    /* Reject an unsupported stream or a position beyond its last sample. */
    if (!header.rate || second > INT32_MAX / 1000 ||
        (uint64_t)second * header.rate >= header.frames) return -1;
    /* The user module imports Sony's audio functions. Keep the library
     * alive until after the decoder has returned its private memory. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) return -1;
    av_loaded = 1;
    strcpy(module_name, "wma.prx"); /* Fits the eight-character FLAC slot. */
    module_id = sceKernelLoadModule(module_path, 0, NULL);
    /* Loading can fail if the native ASF reader is absent. The common
     * cleanup below still releases the base audio library. */
    if (module_id >= 0) {
        WmaLink link = { CODEC_VERSION, &wma_read, path, header.rate, second, header.frames };
        int status = -1;
        int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
        started = result >= 0 && status == 0;
        /* Only a live module may supply an address to call on the worker. */
        if (started && wma_read) return header.rate;
    }
    wma_read = NULL;
    pcm_release();
    /* The player displays Cannot play and leaves the selection in place. */
    return -1;
}

/**
 * @brief Position an M4A or standalone AAC song and load the AAC module on demand.
 *
 * A resume at 10 seconds and 44,100 pairs per second starts at packet
 * 430. M4A has a size table. ADTS needs a sequential walk over 430
 * packets. Neither route sends earlier music to the speaker.
 *
 * @param path Borrowed full path from the audio worker.
 * @param format AUDIO_ADTS for a standalone stream, AUDIO_AAC for M4A.
 * @param second Saved playback position, or zero for the beginning.
 * @return Rate in Hz on success, -1 after closing partial resources.
 */
static int open_aac(const char *path, AudioFormat format, unsigned int second) {
    /* A pending module stop must finish before its slots can be reused. */
    if (!module_path[0] || module_id >= 0 || av_loaded) return -1;
    music = fopen(path, "rb");
    /* Without compressed music there is no reason to load a module. */
    if (!music) return -1;
    AudioHeader header;
    /* Standalone files carry one size in front of each packet. */
    if (format == AUDIO_ADTS) {
        header = audio_probe(music, format);
        /* Only a verified header leaves us at the first packet. */
        if (!header.rate) goto failed;
        adts_hz = header.rate;
        unsigned int skip = (uint64_t)second * header.rate / CODEC_PAIRS;
        /* Advance one whole packet per iteration. Stop before the packet
         * containing the saved second. A new song needs no extra reads. */
        for (unsigned int i = 0; i < skip; ++i) {
            /* A short or damaged stream cannot satisfy this bookmark. */
            if (adts_packet(music, adts_hz, NULL) <= 0) goto failed;
        }
    } else {
        /* M4A stores sizes elsewhere, so it needs an independent cursor. */
        lengths = fopen(path, "rb");
        /* A failed second open still owes the first handle a close. */
        if (!lengths) goto failed;
        header = m4a_header(lengths, NULL, &stream);
        uint64_t skip = (uint64_t)second * header.rate;
        /* Check the bookmark against the declared duration and table. */
        if (!header.rate || skip >= header.frames ||
            !m4a_position(lengths, music, &stream, skip / CODEC_PAIRS)) goto failed;
    }
    /* The module imports the native decoder. Its library must load first. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
    av_loaded = 1;
    strcpy(module_name, "aac.prx");
    module_id = sceKernelLoadModule(module_path, 0, NULL);
    /* Missing decoder files leave the selected song visible in error. */
    if (module_id < 0) goto failed;
    AacLink link = {CODEC_VERSION, header.rate, &aac};
    int status = -1; /* Startup must succeed and publish both addresses. */
    int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
    started = result >= 0 && status == 0;
    /* The worker can now submit the first packet without another open. */
    if (started && aac.packet && aac.decode) return header.rate;
failed:
    /* Both files and any partial module reservation belong to this open.
     * No speaker block has been submitted, so immediate close is safe. */
    pcm_close();
    return -1;
}

/**
 * @brief Decode until the PSP returns sound or the packet table ends.
 *
 * Some firmware consumes the first two packets silently. Keep the
 * same output bank free during that warm-up. Only a positive result
 * lets pcm_read hand this address to the speaker.
 *
 * @param out One aligned output bank borrowed from pcm_read.
 * @return Stereo pairs for playback, zero at end or -1 on failure.
 */
static int read_aac(int16_t *out) {
    /* Each attempt consumes one packet. Eight silent packets in a row
     * indicate a bad stream. Return control instead of waiting forever. */
    for (int attempt = 0; attempt < 8; ++attempt) {
        /* Both layouts give the decoder one raw block, without headers. */
        int bytes = adts_hz ? adts_packet(music, adts_hz, aac.packet) :
                              m4a_packet(lengths, music, &stream, aac.packet);
        /* A clean end before any result on this call is normal. An
         * incomplete packet or a stream ending in warm-up is an error. */
        if (bytes <= 0) return attempt ? -1 : bytes;
        int pairs = aac.decode(out, bytes);
        /* Zero alone means warm-up. Pass a real block or an error back. */
        if (pairs) return pairs;
    }
    /* Do not mistake a failed decoder for a finished song. */
    return -1;
}

/**
 * @brief Close this song and keep only an idle FLAC reader for reuse.
 *
 * A WAV file belongs to us. For a FLAC the module owns both the decoder
 * and its file. A failed open follows the same path and can be retried.
 */
void pcm_close(void) {
    /* A failed AAC open may have just one cursor. Close each exactly
     * once before unloading the module that lent us its packet buffer. */
    if (lengths) fclose(lengths);
    /* The music cursor has its own independent file handle. */
    if (music) fclose(music);
    lengths = music = NULL;
    adts_hz = 0; /* A following M4A must use its own size table. */
    /* Only a successful WAV open gives us a file handle. */
    if (wave) fclose(wave);
    wave = NULL;
    /* A module can close even a partially initialized decoder. */
    if (entry) entry(CODEC_CLOSE, NULL, 0, NULL);
    /* AAC and WMA each own one reservation. Release it only after the
     * player has closed its channel, before starting the next decoder. */
    if (av_loaded) pcm_release();
}

/**
 * @brief Open one recording at the listener's saved second.
 *
 * A WAV stores four bytes per stereo pair. At 48 kHz a five-second
 * bookmark skips 240,000 pairs, or 960,000 bytes after the data header.
 * A compressed file needs its own reader to find that same pair.
 *
 * @param path Full filename borrowed only while opening.
 * @param format Reader selected by decoder_open.
 * @param second Whole seconds from the beginning.
 * @return Rate in Hz or -1 with no open song.
 */
int pcm_open(const char *path, AudioFormat format, unsigned int second) {
    /* A new song has no samples still queued from the previous song. */
    bank = 0;
    /* AAC and WMA own the hardware for one recording at a time. */
    if (format == AUDIO_AAC || format == AUDIO_ADTS) return open_aac(path, format, second);
    /* WMA delivers its own blocks, so it never uses the WAV/FLAC banks. */
    if (format == AUDIO_WMA) return open_wma(path, second);
    /* A following FLAC may reuse the previous FLAC reader. */
    if (format == AUDIO_FLAC) {
        /* A missing module affects only this format. */
        if (!load_flac()) return -1;
        int rate = entry(CODEC_OPEN, path, second, NULL);
        /* Only the two supported stereo rates may reach the PSP channel. */
        if (rate == 44100 || rate == 48000) return rate;
        /* A partial open may own a decoder and a file. Release both. */
        pcm_close();
        return -1;
    }
    /* Never interpret an unknown compressed format as raw samples. */
    if (format != AUDIO_WAV) return -1;
    wave = fopen(path, "rb");
    /* No handle means there is nothing to close. */
    if (!wave) return -1;
    AudioHeader header = audio_probe(wave, format);
    uint64_t skip = (uint64_t)second * header.rate;
    /* Reject invalid headers, positions beyond the end, offsets too big
     * for fseek and failed seeks. Leave no open file on any of them. */
    if ((header.rate != 44100 && header.rate != 48000) || skip >= header.frames ||
        skip > INT32_MAX / 4 || (skip && fseek(wave, (long)(skip * 4), SEEK_CUR))) {
        pcm_close();
        return -1;
    }
    remaining = header.frames - skip;
    return header.rate;
}

/**
 * @brief Fill the next stereo bank without overwriting the previous one.
 *
 * The reader stops at the song boundary. For example, a final 10 pairs
 * need seven silent pairs to meet the PSP channel minimum. Clear only
 * those seven so old music from this bank cannot play again.
 *
 * @param[out] samples Borrowed stereo block, NULL at end or error.
 * @return Pairs to submit, zero at end or -1 when decoding failed.
 */
int pcm_read(int16_t **samples) {
    *samples = NULL;
    /* Borrow a direct Media Engine block. Copying into the smaller banks
     * would undo the two-buffer handoff verified in the WMA test. */
    if (wma_read) return wma_read(samples);
    int16_t *out = output[bank];
    unsigned int count;
    /* WAV stores the same left/right layout that the PSP expects. */
    if (wave) {
        /* Do not play any tags following the data section. */
        if (!remaining) return 0;
        count = remaining < CODEC_PAIRS ? remaining : CODEC_PAIRS;
        /* A short read before the promised end means the WAV is damaged. */
        if (fread(out, 4, count, wave) != count) return -1;
        remaining -= count;
    } else {
        /* AAC fills this bank through the Media Engine. FLAC fills
         * the same bank in software. Both require a live module. */
        if (!entry && !aac.decode) return -1;
        int pairs = aac.decode ? read_aac(out) : entry(CODEC_READ, NULL, 0, out);
        /* Preserve the distinction between a clean end and corruption. */
        if (pairs <= 0) return pairs;
        /* Never submit more than one bank to the PSP. */
        if (pairs > CODEC_PAIRS) return -1;
        count = pairs;
    }
    /* A tiny last block needs at least 17 stereo pairs for the PSP. */
    if (count < 17) {
        memset(out + count * 2, 0, (17 - count) * 4);
        count = 17;
    }
    bank ^= 1; /* Alternate banks until the channel drains. */
    *samples = out;
    return count;
}
