# The volume bar from the PSP Game menu

Pause a song at system level 15. The bar should fill 30 of its 60 pixels.
Hold the sound button to mute. The screen should say **Muted**, even though
the PSP remembers level 15. A reported zero means an empty bar. A missing
or failed reading leaves the bar out. The application's gain stays at 100%.

## One reader for both launches

[Main](003-now-playing.md#main) connects the meter before the first
worker starts. The PSPLink listening launcher can load the kernel reader
before the app. When the PSP starts the EBOOT first, the app needs to
make that connection itself. Install the matching `codecs/` folder from
a trusted build. Only the reader needs kernel access for the meter.

```mermaid
flowchart TD
    A[Start YAPMP] --> B{PSPLink listening build?}
    B -->|Yes| C[Use the call linked by PSPLink]
    B -->|No| D[Use wml.prx to load volume-reader.prx on the card]
    D --> E[Link the user call in volume.prx]
    E --> F[Release wml.prx]
    C --> G[Read system mute and level]
    F -->|Ready| G
    F -->|Unavailable| H[Release partial setup and keep playing]
    G --> I[Update only when readings change]
```

The [reader](003-device-status.md#psplayer_system_volume) accepts no
arguments and returns one integer. The screen [collects that answer](003-device-status.md#psp_status_read)
along with HOLD and the headphone jack. The user module holds a function
the player can call with ordinary permissions. No kernel address is handed
to the screen. Changing songs, sleeping and waking do not remove the meter.
The WMA worker [uses the same loader code](wma-startup.md) with separate
records, so releasing the WMA decoder leaves the display working.

## Test results

**Automated.** The clean build verified that the release included the same
reader as the PSPLink listening build. PPSSPP passed the tab, bookmark,
WMA recovery and indicator checks. The three updated files on the Memory
Stick matched the build on readback.

**PSP-3000.** The listener confirmed the meter worked when launched
from the Game menu. The response did not describe the WMA to MP3
transition separately.

## Verify the installed build

The [clean package check](../tests/check-build.py) compares the installed
reader with the PSPLink binary, checks the user import and verifies
`wml.prx`. In PPSSPP, run `--tabs` with those files and `--resume`
without them. Both should reach playback. The indicator preview exercises
the drawing code with known readings. Only a PSP can verify the physical
volume buttons with this firmware.

**Hands-on check.** Start **Yet Another PSP Media Player** from Game →
TOOLS. In Now Playing, pause, change the level and try mute. Unmute
before resuming. Switch from WMA to MP3 and check the bar again.

### [`psp_status_init`](../src/lib/psp_status.c#L130)

In both launch modes the switch service starts protecting the app as
soon as the player can call it. Main can then connect the power callback
and release the system lock before loading Classic.

Try removing volume.prx from a test copy. Main can start the reader but must give it back if there is no user call. The separate [switch guard](hold-guard.md) stays active if both its modules started. They share the temporary loader with the meter only during startup.

<details>
<summary>Read the full function</summary>

```c
void psp_status_init(void) {
#ifdef PSPLAYER_VOLUME_READER
    /* The linked call stays valid for the whole PSPLink listening run. */
    read_volume = psplayer_system_volume;
    poll_sound = psplayer_guard_sound;
    atomic_store(&guard_call, psplayer_guard_switch);
    /* Match card startup as soon as the linked service is reachable. */
    psp_status_guard(0, GUARD_LAUNCH);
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
        /* Both kernel names fit the space reserved for volume-reader.
         * Keep the reply private until the PSP confirms a valid start.
         * A missing guard must still allow the meter to start below. */
        strcpy(suffix, "codecs/power-guard.prx");
        /* The user import needs a registered kernel handler first. */
        if (psp_service_start(&guard, path, load, NULL)) {
            GuardCalls calls = {0}; /* Own both replies until startup succeeds. */
            strcpy(suffix, "codecs/guard.prx");
            /* Publish only a successfully linked user call. */
            if (psp_service_start(&adapter, path, sceKernelLoadModule, &calls) && calls.power) {
                poll_sound = calls.sound;
                atomic_store(&guard_call, calls.power);
                /* Arm before loading even the volume reader. Main can
                 * then release the temporary launch lock on return. */
                psp_status_guard(0, GUARD_LAUNCH);
            }
        }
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
    /* Clean up the two pairs independently. Releasing a failed meter
     * must never disable a working guard, or the other way around. */
    if (!read_volume) {
        psp_service_release(&bridge);
        /* A resident user import still needs its kernel dependency. */
        if (bridge.id < 0) psp_service_release(&reader);
    }
    /* No callback could have borrowed an unpublished address. */
    if (!atomic_load(&guard_call)) {
        psp_service_release(&adapter);
        /* Only a successful unload leaves the kernel service unused. */
        if (adapter.id < 0) psp_service_release(&guard);
    }
#endif
}
```

</details>

### [`psp_status_shutdown`](../src/lib/psp_status.c#L87)

Main clears the guard address first. A power callback already using the adapter keeps its code available through game exit. Main also clears the volume call before unloading its adapter. If either adapter refuses to unload, keep the kernel code it imports. PSPLink owns its own services until reset.

<details>
<summary>Read the full function</summary>

```c
void psp_status_shutdown(void) {
    /* Prevent new calls. If the callback still uses this code, leave
     * the pair to game exit. Never unload a live call or delay shutdown. */
    /* Exiting during preparation must not leave a deferred switch with
     * a PSPLink-owned guard that outlives this player. */
    psp_status_guard(0, GUARD_CANCEL);
    /* A wake interrupted by exit may still have an unused switch report. */
    psp_status_guard(0, GUARD_END);
    psp_status_guard(0, GUARD_CLEAR); /* Discard all four startup clocks on exit. */
    poll_sound = NULL;
    atomic_store(&guard_call, NULL);
    /* Only a completely idle adapter can safely disappear now. */
    if (!atomic_load(&borrowers)) {
        psp_service_release(&adapter);
        /* Even a failed adapter unload can leave its import in memory. */
        if (adapter.id < 0) psp_service_release(&guard);
    }
    /* No later status read may follow an address we are about to free. */
    read_volume = NULL;
    psp_service_release(&bridge);
    /* If the PSP refused to remove the caller, retain its dependency too. */
    if (bridge.id < 0) psp_service_release(&reader);
    /* Retry a temporary loader that could not be unloaded at startup. */
    psp_service_release(&loader);
}
```

</details>

### [`psp_service_start`](../src/lib/psp_service.c#L58)

A second WMA can reuse a running service. A missing file gives a negative ID, so the player never attempts to start it. For the meter, a successful start also has to supply the requested user call.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`psp_service_release`](../src/lib/psp_service.c#L26)

Imagine stop succeeds but unload fails. The ID survives and running becomes zero. The next attempt skips stop and retries the unload. This protects both the volume and WMA services.

<details>
<summary>Read the full function</summary>

```c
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
```

</details>

### [`module_start`](../src/modules/system/volume.c#L32)

Main sends the address of its empty read_volume slot. Writing through the copied address fills the slot in main. An empty message causes the module to decline startup before touching any pointer.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    /* ReadVolume names a function pointer. One more star finds main's
     * slot, and the second finds the copy of that slot's address. */
    typedef int (*ReadVolume)(void);
    ReadVolume **message = argp;
    /* Check size and both addresses before writing into the player. */
    if (args != sizeof(*message) || !message || !*message) return 1;
    **message = psplayer_system_volume;
    /* Keep the linked call in memory for later volume changes. */
    return 0;
}
```

</details>

### [`module_stop`](../src/modules/system/volume.c#L54)

After the last screen update, main forgets its borrowed call. This adapter has no sound channel or worker of its own. The system can remove it before unloading the reader.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* No resources remain in this module. */
    return 0;
}
```

</details>
