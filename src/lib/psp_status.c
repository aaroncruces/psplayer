/**
 * @file psp_status.c
 * @brief Keep the real volume and mute indicator available across songs.
 *
 * Turn the PSP down while paused. Now Playing checks for changes on the main thread
 * and can redraw the bar without starting the decoder. The volume number
 * comes from the same read-only kernel service on the card and in PSPLink.
 * Only the way we reach that service differs.
 *
 * Main connects once before the first album opens. The player borrows a
 * user function until the last screen update. The PSP routes that call
 * to the privileged reader. If startup fails, hide the unknown level and
 * still report the headphone jack and HOLD. Nothing here sets the volume.
 */
#include "psp_status.h"
#include "psp_service.h"
#include <psphprm.h>
#include <string.h>
#include <unistd.h>

/* The PSPLink listening launcher starts the reader before our executable,
 * so that build can link its user call directly. The card loads it later. */
#ifdef PSPLAYER_VOLUME_READER
#include "volume_reader.h"
#endif

/* Main alone calls this function. NULL means nobody can supply a reading.
 * These three records never own the reader supplied by PSPLink. */
static int (*read_volume)(void);
static PspService loader = PSP_SERVICE_EMPTY; /* Temporary access to ARK. */
static PspService reader = PSP_SERVICE_EMPTY; /* Reads system level and mute. */
static PspService bridge = PSP_SERVICE_EMPTY; /* Owns the user call we borrow. */

/**
 * @brief Disconnect the bar before returning the modules that support it.
 *
 * A missing user adapter can leave a live kernel reader behind. The same
 * cleanup handles that case and a normal exit. A PSPLink session owns its
 * own reader, so all three local records stay empty on that path.
 */
void psp_status_shutdown(void) {
    /* No later status read may follow an address we are about to free. */
    read_volume = NULL;
    psp_service_release(&bridge);
    /* If the PSP refused to remove the caller, retain its dependency too. */
    if (bridge.id < 0) psp_service_release(&reader);
    /* Retry a temporary loader that could not be unloaded at startup. */
    psp_service_release(&loader);
}

/**
 * @brief Find the volume reader once, before main starts the audio worker.
 *
 * A card launch has no PSPLink shell to start the reader. Borrow the
 * firmware loader already used for WMA, start the fixed reader beside
 * the executable, then let the PSP link a user call to it. Give the
 * loader back immediately. No music file supplies any part of a path.
 *
 * @verbatim
 * main -> wml.prx -> start volume-reader.prx -> release wml.prx
 * main -> volume.prx -> read system volume through volume-reader.prx
 * @endverbatim
 *
 * A missing service leaves read_volume empty. The player can still open
 * songs on systems that cannot provide this information.
 */
void psp_status_init(void) {
#ifdef PSPLAYER_VOLUME_READER
    /* The linked call stays valid for the whole PSPLink listening run. */
    read_volume = psplayer_system_volume;
#else
    /* This scratch space lives only until startup returns. Reserve enough
     * for the longest suffix, a possible slash and the final zero. */
    char path[1024];
    const char longest[] = "codecs/volume-reader.prx";
    /* A failed directory lookup must never fall back to a relative load. */
    if (!getcwd(path, sizeof(path) - sizeof(longest))) return;
    /* Only an installed game on a Memory Stick or internal PSP storage
     * may ask the custom firmware to start the kernel reader. */
    if (strncmp(path, "ms0:/", 5) && strncmp(path, "ef0:/", 5)) return;
    size_t length = strlen(path);
    /* A root directory already ends in a slash. Keep exactly one. */
    if (path[length - 1] != '/') path[length++] = '/';
    char *suffix = path + length; /* Reuse only the part after the game folder. */
    PspLoad load = NULL; /* Borrowed until the temporary loader stops. */
    strcpy(suffix, "codecs/wml.prx");
    /* A successful startup must also have filled the loader slot. */
    if (psp_service_start(&loader, path, sceKernelLoadModule, &load) && load) {
        strcpy(suffix, longest);
        /* The user call can link only after the kernel export exists. */
        if (psp_service_start(&reader, path, load, NULL)) {
            strcpy(suffix, "codecs/volume.prx");
            /* A failed startup can leave a partial reply. Discard it
             * even if the module filled the slot before returning an error. */
            if (!psp_service_start(&bridge, path, sceKernelLoadModule, &read_volume))
                read_volume = NULL;
        }
    }
    /* The meter never needs the loader again. WMA can load it separately
     * on its own thread after startup. */
    psp_service_release(&loader);
    /* A missing link means no useful meter. Release any partial setup. */
    if (!read_volume) psp_status_shutdown();
#endif
}

/**
 * @brief Collect the readings that belong on the Now Playing status line.
 *
 * The system reads the jack directly. Reuse the switch position from the
 * current controller sample. A muted system can remember level 15, so the
 * reader supplies a distinct mute value before we consider a bar width.
 *
 * @param hold Switch position from this turn, 1 for on or 0 for off.
 * @return Independent readings by value. An unknown volume hides only the bar.
 */
PspStatus psp_status_read(int hold) {
    /* A failed jack query must leave the output label unknown. */
    PspStatus status;
    status.headphones = sceHprmIsHeadphoneExist();
    status.hold = hold;
    /* No address means no reliable number. Zero is a real volume step. */
    status.volume = read_volume ? read_volume() : PSP_VOLUME_UNKNOWN;
    /* No module pointer escapes into the screen or the audio worker. */
    return status;
}
