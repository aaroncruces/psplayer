/**
 * @file psp_service.c
 * @brief Start the services behind the volume bar and WMA playback.
 *
 * Loading a module places code in memory. Starting it lets that code
 * supply a function, such as the one Now Playing calls to read volume.
 * Each owner keeps its own ID. If startup fails halfway, that ID tells
 * us what still needs to be returned. A failed meter cannot stop a song.
 *
 * Main does this work at startup and exit for the meter. The audio worker
 * prepares separate records on the first WMA. Main releases those only
 * after that worker finishes. No module is loaded while drawing a frame.
 */
#include "lib/package.h"
#include "psp_service.h"

/**
 * @brief Stop a running module before freeing the memory it occupies.
 *
 * Suppose stop succeeds but unload fails. Keep the ID with running set
 * to zero. The next cleanup then retries only the unload.
 * This also handles a module that loaded but failed to start.
 *
 * @param service Owned record. A negative ID means nothing remains to free.
 */
void psp_service_release(PspService *service) {
    /* Only a successful start needs a matching stop. */
    if (service->running) {
        /* Some firmware modules leave this optional result untouched.
         * Start at zero so silence from a successful stop means success. */
        int status = 0;
        /* Either the system or the module can refuse. Its code may
         * still be in use, so leave both fields intact for a retry. */
        if (sceKernelStopModule(service->id, 0, NULL, &status, NULL) < 0 || status) return;
        service->running = 0;
    }
    /* Never unload someone else's module or forget a failed unload. */
    if (service->id >= 0 && sceKernelUnloadModule(service->id) >= 0) service->id = -1;
}

/**
 * @brief Start a module and optionally let it publish a callable address.
 *
 * The PSP copies the startup message into a different thread. Sending a
 * copy of the empty slot itself would lose the answer. Send its address
 * instead. The module fills the original slot before startup returns.
 *
 * @verbatim
 * copied message -> player's pointer slot -> function inside the module
 * @endverbatim
 *
 * @param service Persistent record belonging to this caller.
 * @param path Trusted module filename, used only during the load.
 * @param load Ordinary PSP loader or a live custom firmware import.
 * @param reply Pointer to the caller's slot, or NULL for no startup message.
 * @return One when running. Zero leaves cleanup to the owner.
 */
int psp_service_start(PspService *service, const char *path, PspLoad load, void *reply) {
    /* Two WMA songs can share the same file reader and audio mode. */
    if (service->running) return 1;
    psp_service_release(service);
    /* Keep a failed unload visible and never call an absent loader. */
    if (service->id >= 0 || !load) return 0;
    service->id = package_load(path, load);
    /* A damaged reader or denied load leaves no module to start. */
    if (service->id < 0) return 0;
    /* Modules without a reply receive zero bytes and a null address.
     * Initialize status for modules which leave their exit code untouched. */
    int status = 0;
    int result = sceKernelStartModule(service->id, reply ? sizeof(reply) : 0,
                                      reply ? &reply : NULL, &status, NULL);
    /* Zero means the PSP already removed a nonresident module. A negative
     * error can leave a loaded image behind, so keep its ID for cleanup. */
    if (!result) service->id = -1;
    service->running = result > 0 && status == 0;
    /* The owner must also check any reply before trying to call it. */
    return service->running;
}
