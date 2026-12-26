# Controller and screen selection

[Function index](README.md)

At boot, main configures the controller and picks a screen. On each update the UI
can switch screens by storing a different enum. See [the main
loop](../003-now-playing.md#main) for the order of these calls.

## `src/lib/init_subsystems/init_sampling_analog.c`

### [`init_sampling_analog`](../../src/lib/init_subsystems/init_sampling_analog.c#L14)

The zero passed to sceCtrlSetSamplingCycle selects the default interval. Enabling
analog sampling also leaves the digital buttons available to the main loop.

<details>
<summary>Read the full function</summary>

```c
void init_sampling_analog(void) {
	/* Use the SDK default sampling cycle. */
	sceCtrlSetSamplingCycle(0);

	/* Enable analog stick data while keeping normal button reads available. */
	sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
}
```

</details>

## Shared application state

Open [app_state.h](../../src/state/app_state.h) to see the whole record.
The [definition](../../src/state/app_state.c) reserves its storage once.
Each file including the header sees an `extern` declaration. That gives it
the name and type of the same object without reserving another copy.
At a debugger breakpoint, `print app_state` shows the current selection,
screen and labels together.

```c
/** UI destinations. Each value has an input handler and a renderer. */
typedef enum active_screen {
    HOME,         /**< Initial screen when there is no demo. */
    FILE_BROWSER, /**< Its cursor can move independently of playback. */
    AUDIO_PLAYER  /**< Now Playing, including the silent Ready state. */
} ActiveScreen;

/** Zero in both fields means empty. Otherwise 1 <= position <= count. */
typedef struct queue_selection {
    int position; /**< Song number shown to the listener, starting at one. */
    int count;    /**< Number of saved MP3 names, at most FOLDER_CAPACITY. */
} QueueSelection;

/** Small shared values have one home. Large buffers stay with their owners. */
typedef struct app_state {
    ActiveScreen active_screen; /**< Destination for the next UI dispatch. */
    QueueSelection queue;       /**< Preserved across Stop and browsing. */
    TrackInfo track;            /**< Selected song's labels and borrowed cover. */
    /* Main samples these once for drawing. They replace its old comparison
     * variables and keep all labels in a frame on the same reading. */
    PlaybackState playback;     /**< Status used for the last UI update. */
    unsigned int elapsed;       /**< Displayed whole seconds, zero when hidden. */
} AppState;

/** A declaration in each translation unit refers to one definition in app_state.c. */
extern AppState app_state;
```

The definition uses a designated initializer. C zero-initializes all
omitted fields before main runs. Before a selection, both queue numbers
are zero and the borrowed cover pointer is null.

```c
/* Static storage lasts for the whole process. C initializes the omitted
 * fields to zero, so the queue starts empty and the cover pointer is NULL.
 * The optional demo can replace this initial screen before the first draw. */
AppState app_state = {.active_screen = HOME};
```

For example, opening Files while song two of five plays changes
`app_state.active_screen` to `FILE_BROWSER`. The queue still reports
position 2 and count 5. Moving the highlight has no effect on the queue.
When the song ends, [folder_queue_skip](../002-folder-playback.md#folder_queue_skip)
moves playback to position 3 without moving the highlight.

Main keeps the playback status and displayed second in this record.
Those two values replace the loop's previous local comparison variables.
A screen reads them once per draw. Only input and update code consult
the live audio worker. Home sets the displayed second to zero because
its summary has no clock.

The main thread is the only thread that touches this record. Its fields
are writable in C. The [ownership table](../architecture.md#application-state)
sets the convention for which code may change each one. The
[C regression test](app-state-test.md) exercises the real queue.
