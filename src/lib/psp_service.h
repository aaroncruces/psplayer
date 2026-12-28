/**
 * @file psp_service.h
 * @brief Keep a PSP module available for as long as the player uses it.
 *
 * A listener can change volume through a whole album. The screen needs
 * the same reader for every press. Give that reader one PspService and
 * keep it until the last poll. Give the WMA file reader its own record
 * so stopping a WMA song never takes away the volume bar.
 *
 * Main owns the meter. The audio worker owns WMA until main collects it.
 * This interface has no background work or shared list of modules. Only
 * the owner may touch its record and any function address it received.
 */
#pragma once

#include <pspkernel.h>

/** A PSP module is a file of code with its own ID in memory. A stopped
 * module still takes space until the PSP accepts an unload request. */
typedef struct psp_service {
    SceUID id;   /**< Negative until a load succeeds. Keep it through stop. */
    int running; /**< One between a successful start and a successful stop. */
} PspService;

/** Initialize each record before first use. Zero alone could look like an ID. */
#define PSP_SERVICE_EMPTY { -1, 0 }

/** Both the ordinary PSP loader and the custom firmware loader take a
 * filename, flags and optional settings. The second loader is borrowed
 * from wml.prx and can only be called while that module is running. */
typedef SceUID (*PspLoad)(const char *, int, SceKernelLMOption *);

/**
 * @brief Load a fixed service once and reuse it on subsequent calls.
 *
 * Start the user module first with sceKernelLoadModule. If it supplies a
 * firmware loader, use that for the stock ASF reader or our kernel helpers.
 * Only pass trusted installation paths. Never take a module name from music.
 *
 * @param service Owner's persistent record initialized with PSP_SERVICE_EMPTY.
 * @param path Complete path, borrowed for the load.
 * @param load Function to use for this load. A missing loader fails safely.
 * @param reply Address of an empty function pointer for startup to fill,
 *        or NULL for a service that needs no message. Check it after success.
 * @return One if running. On zero discard any reply and release the record.
 */
int psp_service_start(PspService *service, const char *path, PspLoad load, void *reply);

/**
 * @brief Stop a service and give its code back to the PSP.
 *
 * Discard borrowed addresses before releasing their owner. If a user module
 * imports a kernel reader, release the user module first. An ID still held
 * afterwards means it is too early to remove the reader.
 *
 * @param service Owner's record. Call again to retry incomplete cleanup.
 */
void psp_service_release(PspService *service);
