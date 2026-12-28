# Starting WMA from the PSP menu

From **Game → TOOLS → PSPlayer WMA**, select a WMA song. Browse and
Now Playing use the same controls as MP3. The first WMA starts Sony's
ASF reader, which finds the compressed packets, and a temporary helper,
which asks the Media Engine for audio mode 3. Neither is needed to browse.

For this comparison we use a PSP-3000 on 6.61 with ARK and Categories.
The player lives in `ms0:/PSP/GAME/TOOLS/PSPlayerWMA`. Keep EBOOT.PBP,
codecs and themes together. Only use a trusted player package. The
helper runs with kernel privileges. It disappears when the player
shuts down and does not write to flash or install a system plugin.

## What gets loaded

| File | Job | Lifetime |
| --- | --- | --- |
| `codecs/wml.prx` | Import the custom firmware loader as an ordinary user module | Briefly at meter startup, then again from the first valid WMA to shutdown |
| `flash0:/kd/libasfparser.prx` | Read Sony's ASF file layout from the console's built-in library | Same session |
| `codecs/wmb.prx` | Request mode 3 once in kernel mode and expose the result | Same session |
| `codecs/wma.prx` | Decode the selected track, including its two sound rows | One song |

The [ARK loader](https://github.com/PSP-Archive/ARK-4/blob/main/core/systemctrl/src/kubridge.c)
is an optional dependency. Only the small adapter below imports it. The [volume meter](volume-startup.md) borrows a separate copy at startup. On
a system without that facility a WMA can fail while MP3 remains usable.
The existing PSPLink volume launcher supplies the reader and helper
itself. A host0: run borrows them without taking ownership.

```mermaid
sequenceDiagram
    participant UI as Main
    participant A as Audio worker
    participant F as Firmware services
    UI->>A: Play WMA
    A->>A: Validate header and bookmark
    A->>F: Load adapter, ASF reader and mode helper
    A->>A: Open wma.prx and play song 1
    A->>A: Drain and close song 1
    A->>A: Reuse services, open song 2
    UI->>A: Stop for sleep or exit
    A->>A: Drain and close song 2
    A-->>UI: Worker finished
    UI->>F: Release helper, reader and adapter
```

Follow [prepare_wma](playback-review.md#prepare_wma) to see where a
missing service stops the request. [psp_service_start](volume-startup.md#psp_service_start)
keeps each module ID separate from its running state. On the second
song the same IDs remain valid. [pcm_shutdown](playback-review.md#pcm_shutdown)
calls [psp_service_release](volume-startup.md#psp_service_release) in reverse
order. If the worker hasn't stopped, main leaves cleanup to a later
attempt or application exit. No song filename becomes a module path.

## How we checked it

- A clean build compared the helper on the card with the one used by
  PSPLink. The EBOOT, eight modules and seven theme files were read
  back from the PSP and compared with the PC copies.
- In PPSSPP the player runs from umd0: without the Sony services. Both
  WMA rows remained selected on failure and a subsequent MP3 played.
  This covers error handling, not the card loader or sound quality.
- In a separate silent PSPLink check the player used the card's codecs
  without preloading the two services. The ordinary module loader returned
  0x80020148 for the firmware reader. With the ARK adapter, both tracks
  returned 32 blocks of 1,024 pairs at 44,100 Hz. The two positive peaks
  were 12,493 and 17,599. The service IDs stayed the same while the
  decoder ID changed. The reader left the optional stop status untouched,
  so initialize it to zero and check the stop call itself. All four IDs
  were clear at shutdown.
- Sleep and wake with a standalone WMA, other custom firmware and a
  standalone 48 kHz recording still need separate checks.

**Listener report from the PSP menu** — WMA sounded clean on the PSP-3000,
including switching to MP3 and back to WMA without PSPLink. SELECT felt
too abrupt for a release. It remains a development shortcut until the
[planned release exit](controls.md#first-release-plan).

## Functions in wml.c

### [`module_start`](../src/codecs/wml.c#L37)

Read the two stars from the inside out. The first follows the copied address to the player’s empty slot. The second lets the module put its loader address there. Only that slot survives the return.

<details>
<summary>Read the full function</summary>

```c
int module_start(SceSize args, void *argp) {
    /* Use the SDK's function type so the returned address takes exactly
     * the same arguments as kuKernelLoadModule. One star names a function
     * pointer, two name its slot and three point at the copied slot address. */
    typedef __typeof__(kuKernelLoadModule) *WmaLoad;
    WmaLoad **message = argp;
    /* A bad startup message must not direct a write through a null pointer. */
    if (args != sizeof(*message) || !message || !*message) return 1;
    **message = kuKernelLoadModule;
    /* The owner can now call the import from its own thread. */
    return 0;
}
```

</details>

### [`module_stop`](../src/codecs/wml.c#L60)

The adapter owns no music or speaker rows. Once the player stops it, the player must discard the borrowed loader address.

<details>
<summary>Read the full function</summary>

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* The owner has finished using the loader. */
    return 0;
}
```

</details>
