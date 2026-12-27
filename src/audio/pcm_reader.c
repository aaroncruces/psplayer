/**
 * @file pcm_reader.c
 * @brief Read WAV directly and load a decoder for ATRAC, AAC, FLAC and WMA.
 *
 * Open an album and nothing loads here. Press Play on a FLAC and the audio
 * worker loads codecs/flac.prx beside the player. A PRX is a PSP module,
 * code the system can add to a running program and later remove from RAM.
 * AAC feeds a native decoder one packet at a time. It writes directly
 * into the same two output banks used for WAV and FLAC.
 * WMA and ATRAC lend their own output rows for one song. ATRAC3plus
 * fills 2,048 pairs at once, twice the capacity of an AAC bank.
 * MiniDisc ATRAC1 lends 512 pairs from a separate software module.
 * The first WMA selected on a Memory Stick starts Sony's file reader
 * and the player's audio mode helper. Those services last until sleep
 * or exit. Each song still returns its own decoder and two output rows.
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
/* Three services outlive a single WMA decoder. Negative IDs mean this
 * player owns nothing, including when PSPLink supplies both services.
 *
 *    first WMA -> loader -> ASF reader -> mode helper -> decoder -> sound
 *    next WMA     reuse     reuse         reuse          new decoder and rows
 *    shutdown     last      third         second         drain and unload first
 */
typedef struct wma_service {
    SceUID id;    /* Handle assigned by the PSP loader. */
    int running;  /* A running module must stop before it can unload. */
} WmaService;
/* The two loaders have the same signature. Only wml.prx imports ARK's
 * entry point, so MP3 and other formats work without custom imports. */
typedef SceUID (*WmaLoad)(const char *, int, SceKernelLMOption *);
static WmaLoad card_load; /* Borrowed from the adapter until its stop. */
static WmaService loader_service = {-1, 0};
static WmaService asf_service = {-1, 0}, boot_service = {-1, 0};
static WmaRead wma_read;  /* Borrowed from wma.prx until the audio channel drains. */
static int av_loaded;     /* We must return the base audio library after playback. */
static int atrac_loaded;  /* Release Sony's ATRAC service before the base library. */
static AtracLayout track; /* Packet size and remaining count for this recording. */
static AtracDecoder atrac; /* Owned by at1.prx or at3.prx, valid until a successful stop. */
static FILE *lengths, *music; /* Shared music cursor and additional M4A table cursor. */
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
        atrac = (AtracDecoder){0}; /* Neither code nor data survives unload. */
    }
    /* Only forget the ID after the PSP accepted the unload. */
    if (module_id >= 0 && sceKernelUnloadModule(module_id) >= 0) module_id = -1;
    /* Return Sony's ATRAC service once our last import has gone. On
     * failure retain both libraries so the next cleanup can retry. */
    if (module_id < 0 && atrac_loaded) {
        /* Unloading the base library now would strand a live decoder. */
        if (sceUtilityUnloadModule(PSP_MODULE_AV_ATRAC3PLUS) < 0) return;
        atrac_loaded = 0;
    }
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
 * @brief Return one WMA service that this copy of the player started.
 *
 * Stopping lets the service finish. Unloading frees the memory holding
 * its code. If only the first step succeeds, remember that distinction
 * so cleanup can try again without calling a stopped service.
 *
 * @param service Player-owned record. A negative ID means nothing is loaded.
 */
static void release_service(WmaService *service) {
    /* A failed startup or a previous successful stop needs only unload. */
    if (service->running) {
        /* Sony's reader returns a successful stop without writing status.
         * Start at zero so a missing optional result means success. */
        int status = 0;
        /* A refusal means its code may still be in use. Keep both flags. */
        if (sceKernelStopModule(service->id, 0, NULL, &status, NULL) < 0 || status) return;
        service->running = 0;
        /* No future song may call a stopped module's import address. */
        if (service == &loader_service) card_load = NULL;
    }
    /* Forget our ID only when the PSP has taken back that allocation. */
    if (service->id >= 0 && sceKernelUnloadModule(service->id) >= 0) service->id = -1;
}

/**
 * @brief Start a WMA service once and keep its ID for shutdown.
 *
 * A second WMA on the same album needs the same service. Reuse a running
 * copy. If the last attempt left a stopped module behind, dispose of it
 * before asking for another ID. We never adopt a module loaded by someone
 * else. Each ID here comes from our own successful load.
 *
 * @param service Persistent record owned by the audio worker.
 * @param path Fixed firmware path or helper beside the installed player.
 * @param load The ordinary PSP loader for the adapter, then ARK for its two clients.
 * @return One when startup succeeded, zero with no callable service otherwise.
 */
static int start_service(WmaService *service, const char *path, WmaLoad load) {
    /* Changing songs must not issue another request for audio mode 3. */
    if (service->running) return 1;
    release_service(service);
    /* Keep a failed unload visible instead of losing its ID. */
    if (service->id >= 0) return 0;
    /* A missing import must never become a call through address zero. */
    if (!load) return 0;
    service->id = load(path, 0, NULL);
    /* A missing file or denied permission leaves all other codecs usable. */
    if (service->id < 0) return 0;
    /* Only the adapter needs a reply slot. The kernel copies its address
     * during startup. Sony's reader and the mode helper take no arguments. */
    WmaLoad *slot = service == &loader_service ? &card_load : NULL;
    int status = 0; /* Modules without a startup function can leave this alone. */
    int result = sceKernelStartModule(service->id, slot ? sizeof(slot) : 0,
                                      slot ? &slot : NULL, &status, NULL);
    /* A zero return means the PSP already removed a nonresident module.
     * A failed start can leave a loaded image for the caller to release. */
    if (!result) service->id = -1;
    service->running = result > 0 && status == 0;
    /* The WMA decoder still checks the helper's audio mode result. */
    return service->running;
}

/**
 * @brief Prepare the two imports that a standalone WMA song needs.
 *
 * Launching from the PSP menu gives us an installation on ms0: or ef0:.
 * Use the directory remembered at startup, never the path of a selected
 * album. In a host0: debug run PSPLink owns both services already. Only
 * that launcher may stop them.
 *
 * @return One to try the decoder, zero if standalone setup failed.
 */
static int prepare_wma(void) {
    /* The existing debugger launch supplies both imports before main. */
    if (!strncmp(module_path, "host0:", 6)) return 1;
    /* Restrict privileged loading to local installations. A music folder
     * cannot supply a helper through a track name or tag. */
    if (strncmp(module_path, "ms0:/", 5) && strncmp(module_path, "ef0:/", 5)) return 0;
    /* The regular loader can open the user adapter. On the PSP-3000
     * it refused the firmware file itself with 0x80020148. Ask ARK
     * for that file only after the adapter has published its address. */
    strcpy(module_name, "wml.prx");
    /* A failed start can leave a loaded image behind. Release it before
     * returning the error so even a failed first song has a clean retry. */
    if (!start_service(&loader_service, module_path, sceKernelLoadModule)) {
        release_service(&loader_service);
        return 0;
    }
    strcpy(module_name, "wmb.prx"); /* Fixed name beside the player. */
    /* If the reader is absent, skip the kernel request entirely. */
    if (start_service(&asf_service, "flash0:/kd/libasfparser.prx", card_load) &&
        start_service(&boot_service, module_path, card_load)) return 1;
    /* A partial launch cannot supply the two imports. Undo only our work. */
    release_service(&boot_service);
    release_service(&asf_service);
    release_service(&loader_service);
    return 0;
}

/**
 * @brief End the standalone WMA session before sleep or exit.
 *
 * Main calls this after collecting the audio thread. An ordinary song
 * change uses pcm_release instead, keeping the parser and mode request
 * available for another WMA. A wake can then start a fresh session.
 */
void pcm_shutdown(void) {
    pcm_release();
    /* A stuck decoder can still call both services. Leave them intact. */
    if (module_id >= 0) return;
    release_service(&boot_service);
    release_service(&asf_service);
    release_service(&loader_service);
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
    /* Browsing, unsupported files and invalid bookmarks stop before
     * this point. Only an actual WMA open can start the two services. */
    if (!prepare_wma()) return -1;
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
 * @brief Start an ATRAC song at the packet containing its saved second.
 *
 * The reader leaves the file at packet zero. For LP2, one second is
 * 44,100 pairs. Divide by 1,024 and round down to packet 43. Skip
 * 43 × 384 bytes and let the firmware hear that whole packet. This
 * places resume within one packet of the requested second.
 *
 * @param path Borrowed filename, opened independently of the file worker.
 * @param second Whole seconds from the start, zero for a fresh selection.
 * @return 44,100 pairs per second or -1 after unwinding partial startup.
 */
static int open_atrac(const char *path, unsigned int second) {
    /* Never replace a live callback or load code from the music folder. */
    if (!module_path[0] || module_id >= 0 || av_loaded) return -1;
    music = fopen(path, "rb");
    /* Nothing has been reserved if the song disappeared from the card. */
    if (!music) return -1;
    AudioHeader header = audio_atrac(music, &track);
    uint64_t position = (uint64_t)second * header.rate; /* Stereo pairs. */
    /* Reject bad input and stale positions before dividing by packet size. */
    if (!header.rate || position >= header.frames) goto failed;
    unsigned int skip = position / track.pairs;
    /* The reader bounded the entire payload to the range of a signed seek. */
    if (skip && fseek(music, skip * track.bytes, SEEK_CUR)) goto failed;
    track.packets -= skip;
    /* Original MiniDisc is a CPU codec and needs neither Sony service.
     * The packet layout determines which module owns the input row. */
    if (track.format == AUDIO_AT1) {
        strcpy(module_name, "at1.prx");
    } else {
        /* Each flag records one reservation for cleanup in reverse order. */
        if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
        av_loaded = 1;
        /* A failed second reservation still owes the first one back. */
        if (sceUtilityLoadModule(PSP_MODULE_AV_ATRAC3PLUS) < 0) goto failed;
        atrac_loaded = 1;
        strcpy(module_name, "at3.prx");
    }
    module_id = sceKernelLoadModule(module_path, 0, NULL);
    /* A missing module still requires closing the file and any services. */
    if (module_id < 0) goto failed;
    AtracLink link = {CODEC_VERSION, track.bytes, track.pairs, &atrac};
    int status = -1; /* A successful kernel call alone cannot promise sound. */
    int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
    started = result >= 0 && status == 0;
    /* Only a complete reply lets pcm_read fill and decode the next row. */
    if (started && atrac.packet && atrac.decode) return header.rate;
failed:
    /* Close the stream and return each successful reservation in reverse
     * order. A failed open keeps the current song selected for retry. */
    pcm_close();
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
    /* Drain first, then unload all one-song modules, including AT1.
     * Even a failed startup with no callback can leave a module ID.
     * Only FLAC keeps its entry for reuse on the next track. */
    if (av_loaded || (module_id >= 0 && !entry)) pcm_release();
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
    /* One Sony reader handles all three generations. The file contents
     * determine which one gets requested from the firmware. */
    if (format == AUDIO_AT1 || format == AUDIO_AT3 || format == AUDIO_AT3PLUS) return open_atrac(path, second);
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
    /* Both ATRAC modules lend their own rows. A plus block would overrun the
     * smaller AAC banks, so hand the address straight to the channel. */
    if (atrac.decode) {
        /* Only reaching the declared end between blocks advances the queue. */
        if (!track.packets) return 0;
        /* Consume one packet per pass. Only the very first plus packet
         * can produce no row. Then try the next packet in this same call
         * so the queue never sees a false end of song. */
        while (track.packets) {
            /* A missing packet after a card removal is a read error. */
            if (fread(atrac.packet, 1, track.bytes, music) != track.bytes) return -1;
            --track.packets;
            int pairs = atrac.decode(samples);
            /* A complete row or a decoder error ends this request. */
            if (pairs) return pairs;
        }
        /* A file containing only a warm-up packet never played. */
        return -1;
    }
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
