# Keep MP3 memory with the song

Open Format Battery row 48, Kotonoha. Browse can show the MP3 badge
without loading a decoder. Play loads Sony's codec and MP3 services and
then the checked `codecs/mp3.prx` beside YAPMP. The PSP still does the
decoding. This adapter supplies the compressed bytes, checks the replies
and lends the speaker an address. No software decoder, new stack or
private heap is needed.

| Step | What to follow |
| --- | --- |
| Choose a song | [decoder_open](playback-review.md#decoder_open) checks which module owns this recording. |
| Load | [pcm_load_mp3](playback-review.md#pcm_load_mp3) loads the firmware first so its functions exist when the adapter arrives. |
| Open | [mp3_open](playback-review.md#mp3_open) checks the tag, obtains a handle and reads ahead. A tag without audio returns the file and fails. |
| Play | [mp3_read](playback-review.md#mp3_read) turns a firmware reply of 4,608 bytes into 1,152 stereo pairs. The speaker reads the same memory. |
| Stop | [mp3_close](playback-review.md#mp3_close) gives back the handle, pool and file. [pcm_release](playback-review.md#pcm_release) unloads code before firmware. |

The 16 KiB compressed buffer and 9 KiB PCM buffer belong to mp3.prx.
They stay available while paused. After Stop or a change to AAC those
25 KiB go back with the module. This is buffer capacity, not a measurement
of total free RAM. Module bookkeeping and code also take space.
The player keeps three function pointers while the stream is open.
The adapter uses -G0. Its disassembly has no references to the global
pointer register, so the Stop callback can use the player's register
during a bookmark scan.

POWER protection still surrounds the player's open and first audio
submission, including module startup. Firmware controls the switch before
the application starts. A simulated 10-second start exercises the packet
scan and warm-up without triggering real sleep. Physical POWER, sleep and
a standalone installation remain unverified for this build.

## Checks

PPSSPP passed the mono and stereo MP3 checks. Each open loaded the
MP3 adapter, then Stop released the pool and unloaded that exact module
ID. The two following Opus files loaded no MP3 adapter. The five launch
and exit checks with constant-rate MP3 and all four AAC Main cases passed.
A separate simulated wake on row 48 submitted 444,672 pairs at 44.1 kHz
before the switch to row 49. Both build folders contain matching modules,
theme images, language files, notices and source archives.

The PSP-3000 accepted the same 444,672 pairs in 10.057 seconds from
the simulated wake. It then played all of row 49 and reached 50.
In a second test, PSPLink showed the adapter and both firmware services
while paused on row 14. After a screenshot and a change to 15, the player
showed Loading and the trace recorded no open of 15. That timing alone
does not identify the cause. Without transfers during playback, the repeat
run accepted 109,440 pairs on 14 and 276,480 on 15. After Square, the
screen showed Ready and all three modules were gone.

The listener confirmed clear sound through the transition but reported a
missing bar on both MP3s. See [duration without TLEN](003-now-playing.md#mp3-progress-without-tlen).

## Entry points

### [`module_start`](../src/modules/codecs/mp3.c#L656)

The kernel copies the small message. The module writes into the table it points to, so the player still has the three addresses after the startup call returns. An older version gets no addresses.

```c
int module_start(SceSize args, void *argp) {
    Mp3Link *link = argp;
    /* Never write through a pointer supplied by an older interface. */
    if (!link || args != sizeof(*link) || link->version != MP3_LINK_VERSION ||
        !link->decoder) return 1;
    *link->decoder = (Mp3Decoder){mp3_open, mp3_read, mp3_close};
    /* No file is open yet. The caller can now start the chosen song. */
    return 0;
}
```

### [`module_stop`](../src/modules/codecs/mp3.c#L676)

The last speaker submission may still point into the 9 KiB array. A live stream therefore refuses unload. The player normally drains output and closes the stream first.

```c
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* Only the closed stage has no live file or decoder handle. */
    return stage == CLOSED ? 0 : 1;
}
```
