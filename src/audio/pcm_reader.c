/**
 * @file pcm_reader.c
 * @brief Read WAV directly and load the selected hardware or software reader.
 *
 * Open an album and nothing loads here. Press Play on an ALAC recording and the audio
 * worker loads codecs/ffmpeg.prx beside the player. A PRX is a PSP module,
 * code the system can add to a running program and later remove from RAM.
 * AAC feeds the Media Engine or the dedicated software decoder one packet at
 * a time. Either decoder writes directly
 * into two 8 KiB banks inside the loaded module. A high-efficiency
 * packet takes twice the space of an ordinary 4 KiB AAC-LC block.
 * WMA and ATRAC lend their own output rows for one song. ATRAC3plus
 * fills 2,048 pairs at once, the same count as a full HE packet.
 * MiniDisc ATRAC1 lends 512 pairs from a separate software module.
 * The first WMA v2 selected on a Memory Stick starts Sony's file reader
 * and the player's audio mode helper. Those services last until sleep
 * or exit. Each song still returns its own decoder and two output rows.
 * Stereo 16-bit WAV goes straight into the output bank. For 16-bit
 * mono or 24-bit WAV, read_wave converts a small part at a time on the
 * audio thread. Its temporary storage lasts only for that call. For
 * unsigned 8-bit and float32 WAV the worker instead borrows ffmpeg.prx.
 * That module owns the conversion buffer until the player unloads it.
 * MP3 borrows the same loader. Its hardware adapter supplies its own rows.
 *
 * Closing the song and unloading the module are different operations.
 * Close releases the file after the last sound drains. AC-3 and ALAC
 * can reuse the same code. Switching modules or returning to idle gives the code
 * back too. Only one worker uses this state. Main may release it after
 * the kernel confirms that the worker is gone.
 */
#include "lib/package.h"
#include "pcm_reader.h"
#include "lib/psp_service.h"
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
static unsigned int wave_bytes; /* File bytes per instant of sound, valid only with an open WAV. */
static uint64_t remaining; /* WAV pairs before the end of its data section. */

/* Main resolves the application folder once. Never load code from the
 * selected music folder. Only a successful module start publishes entry. */
static char module_path[1024];
static char *module_name; /* Last component in module_path, room for aac_main.prx and zero. */
/* Three services outlive a single WMA decoder. Negative IDs mean this
 * player owns nothing, including when PSPLink supplies both services.
 *
 *    first WMA -> loader -> ASF reader -> mode helper -> decoder -> sound
 *    next WMA     reuse     reuse         reuse          new decoder and rows
 *    shutdown     last      third         second         drain and unload first
 */
static PspLoad card_load; /* Borrowed while the WMA loader stays active. */
static PspService loader_service = PSP_SERVICE_EMPTY;
static PspService asf_service = PSP_SERVICE_EMPTY, boot_service = PSP_SERVICE_EMPTY;
static WmaRead wma_read;  /* Borrowed from wma.prx until the audio channel drains. */
static int av_loaded;     /* We must return the base audio library after playback. */
static int mp3_loaded;    /* Sony streaming service, needed until mp3.prx unloads. */
static int atrac_loaded;  /* Release Sony's ATRAC service before the base library. */
static AtracLayout track; /* Packet size and remaining count for this recording. */
static AtracDecoder atrac; /* Owned by at1.prx or at3.prx, valid until a successful stop. */
static FILE *lengths, *music; /* Shared music cursor and additional M4A table cursor. */
/* Only the audio worker owns the first standalone header. Its rate
 * stays zero for M4A. Later ADTS packets must match it until Close. */
static AudioHeader adts;
static M4aStream stream;  /* Packet counts for the one song the worker owns. */
static AacDecoder aac;    /* Input, decoder and output addresses expire at module stop. */
static SceUID module_id = -1; /* Negative means the PSP owns no module for us. */
static int started;           /* A stopped module still needs an unload. */
static CodecEntry entry;      /* Valid only until the module is stopped. */

/**
 * @brief Remember where the executable lives before creating audio threads.
 *
 * A new PSP thread does not inherit the starting directory. Main still
 * knows it. For instance, host0:/ becomes host0:/codecs/aac_main.prx while
 * a Memory Stick launch uses the same relative name below the game folder.
 * No file is opened here. An unavailable folder still leaves WAV usable.
 */
void pcm_init(void) {
    /* Leave room for a separator and the final zero even for a long path. */
    const char suffix[] = "codecs/aac_main.prx";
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
     * last twelve characters, choosing aac_main.prx or a shorter name. */
    module_name = module_path + length + sizeof("codecs/") - 1;
}

/**
 * @brief Remove a closed decoder before using a different format or idling.
 *
 * Stop lets the module give back its C heap. Unload returns its code.
 * If either step fails keep the ID so another cleanup can retry without
 * loading a second copy. Never call a function after its code has gone.
 * @return One if no module or firmware reservation remains, zero to retry cleanup.
 */
int pcm_release(void) {
    /* A failed start or an earlier successful stop leaves only unload. */
    if (started) {
        int status = 0; /* The module can refuse a stop while still busy. */
        /* Keep the module and its entry together on a failed stop. */
        if (sceKernelStopModule(module_id, 0, NULL, &status, NULL) < 0 || status != 0) return 0;
        started = 0;
        entry = NULL;
        wma_read = NULL;
        aac = (AacDecoder){0};
        atrac = (AtracDecoder){0}; /* Neither code nor data survives unload. */
    }
    /* Only forget the ID after the PSP accepted the unload. */
    if (module_id >= 0 && sceKernelUnloadModule(module_id) >= 0) module_id = -1;
    /* Sony's MP3 service must outlive its caller, mp3.prx. If the
     * firmware refuses to release it, keep its base library too. */
    if (module_id < 0 && mp3_loaded) {
        /* A later cleanup can retry the same service without guessing. */
        if (sceUtilityUnloadModule(PSP_MODULE_AV_MP3) < 0) return 0;
        mp3_loaded = 0;
    }
    /* Return Sony's ATRAC service once our last import has gone. On
     * failure retain both libraries so the next cleanup can retry. */
    if (module_id < 0 && atrac_loaded) {
        /* Unloading the base library now would strand a live decoder. */
        if (sceUtilityUnloadModule(PSP_MODULE_AV_ATRAC3PLUS) < 0) return 0;
        atrac_loaded = 0;
    }
    /* A failed native load can own the library even with no PRX. Never
     * unload the library first while the module can still call it. */
    if (module_id < 0 && av_loaded && sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC) >= 0)
        av_loaded = 0;
    /* Sleep and track changes both need to know if anything is left. */
    return module_id < 0 && !mp3_loaded && !atrac_loaded && !av_loaded;
}

/**
 * @brief Start the MP3 services and borrow the module's operations.
 *
 * The PSP resolves mp3.prx imports when loading the file. Start the
 * base audio library and then Sony's MP3 service first. For example,
 * if the card no longer has mp3.prx, cleanup still owes the PSP both
 * services. No file data or samples pass through this startup message.
 *
 * @param decoder Empty table owned by the audio worker until release.
 * @return One when ready, -1 on failure or DECODER_RELEASE_ERROR when
 *         cleanup itself failed and the player must avoid manual sleep.
 */
int pcm_load_mp3(Mp3Decoder *decoder) {
    /* Only one module can own the shared slot. Do not replace a live
     * one or search the music folder for an executable. */
    if (!module_path[0] || module_id >= 0 || av_loaded) return -1;
    /* A failed first load did not allocate anything for us. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) return -1;
    av_loaded = 1;
    /* Keep the base library available for the streaming service. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto failed;
    mp3_loaded = 1;
    strcpy(module_name, "mp3.prx"); /* Fits the space reserved by pcm_init. */
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A missing or damaged PRX cannot receive a startup message. */
    if (module_id < 0) goto failed;
    Mp3Link link = {MP3_LINK_VERSION, decoder}; /* PSP copies this pair. */
    int status = -1; /* Require a successful reply from module_start. */
    int result = sceKernelStartModule(module_id, sizeof(link), &link, &status, NULL);
    started = result >= 0 && status == 0;
    /* A partial table could leave us with no way to close the file. */
    if (started && decoder->open && decoder->read && decoder->close) return 1;
failed:
    *decoder = (Mp3Decoder){0};
    /* Return any services already loaded, even on a rejected start. */
    return pcm_release() ? -1 : DECODER_RELEASE_ERROR;
}

/**
 * @brief Load the requested software reader, reusing a matching module.
 *
 * The PSP copies a CodecLink into the startup thread. The entry pointer
 * in that copy tells the module where to put its function address. Check
 * both the PSP result and the returned function before trying to play.
 *
 * Switching from FLAC to Vorbis must release the first module before
 * changing its filename. Otherwise the old function could open the new song.
 *
 * @param format Software format from the audio worker.
 * @return One for a callable decoder, zero for a missing or incompatible PRX.
 */
static int load_software(AudioFormat format) {
    /* All module names fit the ten characters reserved by pcm_init.
     * Always replace the old module before using a different decoder. */
    const char *name = format == AUDIO_OPUS ? "opus.prx" :
                       format == AUDIO_VORBIS ? "ogg.prx" : "flac.prx";
    /* One library handles the whole fallback group. A change of format
     * inside that group keeps the module but starts a fresh decoder. */
    if (audio_uses_ffmpeg(format)) name = "ffmpeg.prx";
    /* A second song using the same reader avoids another Memory Stick read. */
    if (entry && !strcmp(module_name, name)) return 1;
    /* Finish any pending cleanup before asking for another copy. */
    if (module_id >= 0) pcm_release();
    /* No safe file location or a module still waiting for disposal. */
    if (!module_path[0] || module_id >= 0) return 0;
    strcpy(module_name, name);
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A missing or mismatched decoder leaves the selection in Error, never Finished. */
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
    if (!psp_service_start(&loader_service, module_path, sceKernelLoadModule, &card_load) || !card_load) {
        card_load = NULL; /* A rejected startup cannot lend a callable address. */
        psp_service_release(&loader_service);
        return 0;
    }
    strcpy(module_name, "wmb.prx"); /* Fixed name beside the player. */
    /* If the reader is absent, skip the kernel request entirely. */
    if (psp_service_start(&asf_service, "flash0:/kd/libasfparser.prx", card_load, NULL) &&
        psp_service_start(&boot_service, module_path, card_load, NULL)) return 1;
    /* A partial launch cannot supply the two imports. Undo only our work. */
    psp_service_release(&boot_service);
    psp_service_release(&asf_service);
    card_load = NULL; /* Nothing may call the adapter once it stops. */
    psp_service_release(&loader_service);
    return 0;
}

/**
 * @brief End the standalone WMA session before sleep or exit.
 *
 * Main calls this after collecting the audio thread. An ordinary song
 * change uses pcm_release instead, keeping the parser and mode request
 * available for another WMA. A wake can then start a fresh session.
 * @return One when all owned services are released, zero to skip manual sleep.
 */
int pcm_shutdown(void) {
    /* A stuck decoder can still call both services. Leave them intact. */
    if (!pcm_release()) return 0;
    psp_service_release(&boot_service);
    psp_service_release(&asf_service);
    card_load = NULL; /* Nothing may call the adapter once it stops. */
    psp_service_release(&loader_service);
    /* A negative ID means the service was unused or has been returned.
     * A refused unload must keep us from asking for immediate sleep. */
    return boot_service.id < 0 && asf_service.id < 0 && loader_service.id < 0;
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
    if (audio_uses_ffmpeg(header.codec) || !header.rate || second > INT32_MAX / 1000 ||
        (uint64_t)second * header.rate >= header.frames) return -1;
    /* Browsing, unsupported files and invalid bookmarks stop before
     * this point. Only an actual WMA open can start the two services. */
    if (!prepare_wma()) return -1;
    /* The user module imports Sony's audio functions. Keep the library
     * alive until after the decoder has returned its private memory. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) return -1;
    av_loaded = 1;
    strcpy(module_name, "wma.prx"); /* Fits the space reserved by pcm_init. */
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A bad WMA module or absent ASF reader can prevent loading. The common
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
    module_id = package_load(module_path, sceKernelLoadModule);
    /* A rejected module still requires closing the file and any services. */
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
 * @brief Find the start or bookmark in M4A, audio MP4 or standalone AAC.
 *
 * A resume at 10 seconds and 44,100 pairs per second starts at packet
 * 430 for AAC-LC, Main, SSR or LTP, 215 for HE and 861 for LD or ELD. Each short
 * packet covers 480 or 512 pairs while HE covers 2,048. M4A and MP4 keep a size table. Standalone ADTS
 * uses 1,024 pairs for LC, Main and LTP and walks earlier headers in order.
 * A mono HE v1 song takes the same number of packets as a stereo one.
 * Pass the core count without changing that timing. HE v2 also
 * has a mono core, but its dedicated module rebuilds stereo. It uses
 * the same two-bank interface without loading the firmware library.
 *
 * @param path Borrowed full path from the audio worker.
 * @param format AUDIO_ADTS for a standalone stream, AUDIO_AAC for M4A or MP4.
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
    /* Keep one startup message on the stack. An empty tail tells
     * the loader to send only the original fields to ordinary AAC.
     * ELD with SBR and xHE need the original file settings. */
    AacFileLink startup = {0};
    unsigned int warmup = 0; /* Only a mid-song xHE start needs earlier audio. */
    int short_frame = 0; /* Only low-delay M4A or MP4 can request 480 pairs. */
    AudioFormat profile = AUDIO_AAC; /* LC uses the hardware adapter. */
    /* Standalone files carry one size in front of each packet. */
    if (format == AUDIO_ADTS) {
        header = audio_probe(music, format);
        /* Only a verified header leaves us at the first packet. */
        if (!header.rate) goto failed;
        adts = header;
        /* The ADTS wrapper disappears before decoding. Give each
         * module the same profile it would receive from the MP4 reader. */
        if (header.codec != AUDIO_ADTS) profile = header.codec;
        /* At 48 kHz a ten-second HE bookmark skips 234 packets.
         * Using the LC size would skip 468 and nearly double the time. */
        unsigned int pairs = profile == AUDIO_HE1 || profile == AUDIO_HE2 ? AAC_HE_PAIRS : CODEC_PAIRS;
        unsigned int skip = (uint64_t)second * header.rate / pairs;
        /* Advance one whole packet per iteration. Stop before the packet
         * containing the saved second. A new song needs no extra reads. */
        for (unsigned int i = 0; i < skip; ++i) {
            /* A short or damaged stream cannot satisfy this bookmark. */
            if (adts_packet(music, &adts, NULL) <= 0) goto failed;
        }
    } else {
        /* M4A and MP4 store sizes elsewhere. This second cursor
         * can read a length without losing our place in the music. */
        lengths = fopen(path, "rb");
        /* A failed second open still owes the first handle a close. */
        if (!lengths) goto failed;
        header = m4a_header(lengths, NULL, &stream, &startup.file_config);
        profile = header.codec;
        unsigned int pairs = profile == AUDIO_HE1 || profile == AUDIO_HE2 ? AAC_HE_PAIRS : CODEC_PAIRS;
        short_frame = profile == AUDIO_AAC_LD_480 || profile == AUDIO_AAC_ELD_480 ||
                      profile == AUDIO_AAC_ELD_SBR_480;
        /* Ten seconds into row 96 means 441,000 pairs. Skip 918
         * complete packets of 480. Using 512 would skip only 861
         * and the listener would hear part of the previous second. */
        if (short_frame) pairs = AAC_LD_SHORT_PAIRS;
        /* Ordinary LD and ELD still take two packets per LC block. */
        else if (profile == AUDIO_AAC_LD || profile == AUDIO_AAC_ELD ||
                 profile == AUDIO_AAC_ELD_SBR) pairs = AAC_LD_PAIRS;
        uint64_t skip = (uint64_t)second * header.rate;
        /* Count complete packets at the full rate. A near-end bookmark
         * would overshoot by a factor of two using the LC divisor for HE. */
        if (!header.rate || skip >= header.frames ||
            !m4a_position(lengths, music, &stream, skip / pairs,
                          profile == AUDIO_XHE ? &warmup : NULL)) goto failed;
    }
    /* Our PSP rejected the first predicted band in both Main and LTP.
     * ER LTP changes the packet layout but needs the same prediction.
     * Load FAAD2 only for these songs and skip firmware AAC allocation. */
    if (profile == AUDIO_AAC_MAIN || profile == AUDIO_AAC_LTP ||
        profile == AUDIO_AAC_ER_LTP || profile == AUDIO_AAC_ER_LTP_VCB) {
        strcpy(module_name, "aac_main.prx");
    } else if (profile == AUDIO_AAC_SSR) {
        /* Firmware rejects the first gain change. Load the four-band
         * worker only for SSR and release it on the usual close path. */
        strcpy(module_name, "ssr.prx");
    } else if (short_frame || startup.file_config.size || profile == AUDIO_HE2 || profile == AUDIO_AAC_LD || profile == AUDIO_AAC_ELD) {
        /* The PSP centers v2 and rejected the first low-delay packet.
         * xHE also failed on hardware. All four profiles share one FDK module. */
        strcpy(module_name, "he2.prx");
    } else {
        /* LC, HE v1, ER LC and Scalable need the firmware before their modules can
         * resolve its imports. On failure close both file handles. */
        if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
        av_loaded = 1;
        /* Only ER LC and Scalable need packet translation. Load one adapter
         * for this track. Its tables disappear on the same close path as LC. */
        if (profile == AUDIO_AAC_ER_LC || profile == AUDIO_AAC_ER_VCB)
            strcpy(module_name, "er_lc.prx");
        /* Both base layers can use Sony AAC once the adapter moves
         * the shared window and each channel's sound into LC order. */
        else if (profile == AUDIO_AAC_SCL || profile == AUDIO_AAC_ER_SCL)
            strcpy(module_name, "scalable.prx");
        /* Ordinary AAC and HE still load the smaller original module. */
        else strcpy(module_name, "aac.prx");
    }
    module_id = package_load(module_path, sceKernelLoadModule);
    /* Missing or damaged AAC code leaves the selected song visible in error. */
    if (module_id < 0) goto failed;
    /* The v2 badge describes stereo output. The decoder still needs
     * the single channel stored in its core. For LC and v1 the file
     * and the displayed channel count agree. */
    unsigned int channels = (profile == AUDIO_HE2 || header.mono) ? 1u : 2u;
    startup.base = (AacLink){AAC_LINK_VERSION, header.rate, &aac, profile, channels};
    /* The PSP copies exactly this many bytes. Sending the extended
     * size to LC, for example, would make its module reject startup. */
    unsigned int length = startup.file_config.size ? sizeof(startup) : sizeof(startup.base);
    int status = -1; /* Require the input, output and decoder addresses. */
    int result = sceKernelStartModule(module_id, length, &startup, &status, NULL);
    started = result >= 0 && status == 0;
    /* The first silent decode already needs a valid input and output bank. */
    if (!started || !aac.packet || !aac.decode || !aac.banks) goto failed;
    /* A bookmark inside an xHE chunk depends on earlier audio. Feed
     * one packet per iteration into the idle first bank, without a
     * speaker submission. Stop immediately on damage or lost history. */
    for (unsigned int i = 0; i < warmup; ++i) {
        int bytes = m4a_packet(lengths, music, &stream, aac.packet);
        /* Never play from a different time after a failed warm-up. */
        if (bytes <= 0 || aac.decode(aac.banks[0], bytes) != CODEC_PAIRS) goto failed;
    }
    /* The next packet contains the requested second. */
    return header.rate;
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
 * @param out One aligned 8 KiB bank borrowed from the loaded AAC module.
 * @return Stereo pairs for playback, zero at end or -1 on failure.
 */
static int read_aac(int16_t *out) {
    /* Each attempt consumes one packet. Eight silent packets in a row
     * indicate a bad stream. Return control instead of waiting forever. */
    for (int attempt = 0; attempt < 8; ++attempt) {
        /* Both readers supply one raw block. The module adds a fresh
         * seven-byte header only for the hardware HE v1 decoder. */
        int bytes = adts.rate ? adts_packet(music, &adts, aac.packet) :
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
 * @brief Close this song and retain a software reader for reuse.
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
    adts = (AudioHeader){0}; /* A following M4A must use its own size table. */
    /* Even a malformed WAV can have an open file. Release it before retrying. */
    if (wave) fclose(wave);
    wave = NULL;
    /* A module can close even a partially initialized decoder. */
    if (entry) entry(CODEC_CLOSE, NULL, 0, NULL);
    /* Drain first, then unload all one-song modules, including AT1.
     * Even a failed startup with no callback can leave a module ID.
     * A software module keeps its entry for reuse on the next track. */
    if (av_loaded || (module_id >= 0 && !entry)) pcm_release();
}

/**
 * @brief Open one recording at the listener's saved second.
 *
 * At 48 kHz a five-second bookmark skips 240,000 frames. A mono
 * 24-bit WAV uses three bytes per frame, so we move 720,000 bytes
 * past the data header. Its stereo equivalent needs twice that distance.
 * For a float or unsigned byte WAV, send the saved second to the shared
 * decoder. It owns its own file and performs its own seek.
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
    /* AAC loads one module per song. Main, LTP, SSR, LD, ELD and v2 own a CPU thread. */
    if (format == AUDIO_AAC || format == AUDIO_ADTS) return open_aac(path, format, second);
    /* Native WMA v2 delivers its own blocks, so it never uses the WAV/FLAC banks. */
    if (format == AUDIO_WMA) return open_wma(path, second);
    AudioHeader header = {0}; /* Only a direct WAV needs this for seeking below. */
    /* Inspect the selected file once, even if its badge has not loaded.
     * A normal 16-bit WAV keeps this handle at the first sample. */
    if (format == AUDIO_WAV) {
        wave = fopen(path, "rb");
        /* A missing file has no trustworthy fallback. */
        if (!wave) return -1;
        header = audio_wave(wave, &wave_bytes);
        /* An unsigned byte or float needs a different conversion. Hand
         * ownership back before FFmpeg opens its own stream, so a failed
         * module load leaves neither a file nor a direct reader behind. */
        if (header.codec == AUDIO_WAV_FFMPEG) {
            fclose(wave);
            wave = NULL;
            format = header.codec;
        }
    }
    int software = format == AUDIO_FLAC || format == AUDIO_VORBIS || format == AUDIO_OPUS;
    /* All fallback formats fill the same pair of speaker banks. */
    software = software || audio_uses_ffmpeg(format);
    /* Only software decoders expose the common Open, Read and Close calls. */
    if (software) {
        /* A missing module affects only this format. */
        if (!load_software(format)) return -1;
        int rate = entry(CODEC_OPEN, path, second, NULL);
        /* Only the two supported stereo rates may reach the PSP channel. */
        if (rate == 44100 || rate == 48000) return rate;
        /* A partial open may own a decoder and a file. Release both. */
        pcm_close();
        return -1;
    }
    /* Never interpret an unknown compressed format as raw samples. */
    if (format != AUDIO_WAV) return -1;
    /* Count time in frames first. Widen before multiplying so an
     * out-of-range bookmark cannot wrap to the start of the song. */
    uint64_t skip = (uint64_t)second * header.rate;
    /* Only a valid header sets wave_bytes. Check it first, then keep
     * the byte offset within the PSP's signed seek range. A failed
     * seek closes the file so the normal bookmark recovery can retry. */
    if (!header.rate || skip >= header.frames || skip > INT32_MAX / wave_bytes ||
        (skip && fseek(wave, (long)(skip * wave_bytes), SEEK_CUR))) {
        pcm_close();
        return -1;
    }
    remaining = header.frames - skip;
    return header.rate;
}

/**
 * @brief Fill a PSP bank from mono or packed 24-bit WAV samples.
 *
 * The caller reads 16-bit stereo directly. Every other accepted layout
 * needs a conversion. WAV stores its least significant byte first, so
 * the 24-bit bytes 80 00 20 become 00 20, or 8,192. Copying bytes
 * preserves the sign and avoids unaligned loads from three-byte samples.
 *
 * @param out Writable bank borrowed from pcm_read for this call.
 * @param count Whole source frames left in this request, at most 1,024.
 * @return One for a complete bank or final short block, zero on a short read.
 */
static int read_wave(int16_t *out, unsigned int count) {
    /* Reuse 1,536 bytes of audio thread stack for each group. Only
     * the finished bank survives this call. Byte ranges exclude the end.
     *
     * input [0,256 × wave_bytes)    output [0,256 × 4) per group
     * mono16   A B              -> A B A B
     * mono24   x A B            -> A B A B
     * stereo24 x A B y C D      -> A B C D
     */
    enum { GROUP = 256 };
    unsigned char input[GROUP * 6];
    unsigned char *dest = (unsigned char *)out;
    /* Skip the low byte only for 24-bit samples. Mono reads the same
     * two bytes twice. Stereo finds the second sample three bytes later. */
    unsigned int low = wave_bytes == 2 ? 0 : 1;
    unsigned int right = wave_bytes == 6 ? 3 : 0;
    /* Consume one group at a time, shortening the last read to stop
     * exactly before any pad byte or trailing album information. */
    while (count) {
        unsigned int take = count < GROUP ? count : GROUP;
        /* Reject the entire bank on damage. A partial frame must never
         * reach the speakers or trigger an automatic skip to the next song. */
        if (fread(input, wave_bytes, take, wave) != take) return 0;
        /* Each frame advances by its stored width. The destination
         * always advances by four bytes for one left/right pair. */
        for (unsigned int i = 0; i < take; ++i) {
            const unsigned char *p = input + i * wave_bytes + low;
            dest[0] = p[0];
            dest[1] = p[1];
            dest[2] = p[right];
            dest[3] = p[right + 1];
            dest += 4;
        }
        count -= take;
    }
    return 1;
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
     * smaller WAV banks, so hand the address straight to the channel. */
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
    /* Each row holds two values per instant. The same index picks
     * either the module's 8 KiB AAC bank or the player's 4 KiB row.
     * Only a successful read below swaps their roles. */
    int16_t *out = aac.decode ? aac.banks[bank] : output[bank];
    unsigned int count;
    /* Every supported WAV frame yields one pair, even for mono. */
    if (wave) {
        /* Do not play any tags following the data section. */
        if (!remaining) return 0;
        count = remaining < CODEC_PAIRS ? remaining : CODEC_PAIRS;
        /* Only 16-bit stereo has the PSP's exact four-byte layout.
         * Keep its single direct read and avoid the conversion buffer. */
        if (wave_bytes == 4) {
            /* The header promised this many complete pairs. */
            if (fread(out, 4, count, wave) != count) return -1;
        } else if (!read_wave(out, count)) {
            /* The conversion stopped early. Discard the incomplete bank. */
            return -1;
        }
        remaining -= count;
    } else {
        /* AAC fills its own larger bank on hardware or its private thread.
         * Other readers here use the smaller bank. Both need a live module. */
        if (!entry && !aac.decode) return -1;
        int pairs = aac.decode ? read_aac(out) : entry(CODEC_READ, NULL, 0, out);
        /* Preserve the distinction between a clean end and corruption. */
        if (pairs <= 0) return pairs;
        /* Never submit more than one bank to the PSP. */
        if (pairs > (aac.decode ? AAC_HE_PAIRS : CODEC_PAIRS)) return -1;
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
