# Controller and screen selection

[Function index](README.md)

When PSPlayer starts, [main](../003-now-playing.md#main) tells the
PSP how to read its buttons. It also chooses which screen to show.
Follow `app_state.active_screen` as you press Cross on Home. It changes
from `HOME` to `FILE_BROWSER`. The next drawing call uses that value
to choose the list of folders, and the next button press goes to Files.

## Button sampling

[Main](../003-now-playing.md#main) asks the PSP to record buttons at its
usual interval. Pressing Down sets a bit in `pad.Buttons`.
[controls_read](controls.md#controls_read) turns that bit into a request
to move the highlight when Files is visible. Moving the stick
would change a separate coordinate, which none of these screens reads.
Digital mode keeps the button bits, including HOLD, and skips the stick.

## Shared application state

Open [app_state.h](../../src/state/app_state.h) to see the whole record.
The [definition](../../src/state/app_state.c) reserves its storage once.
Each file including the header sees an `extern` declaration. That gives it
the name and type of the same object without reserving another copy.
At a debugger breakpoint, `print app_state` shows the current selection,
screen and labels together.

```c
/** The three screens. Main uses this choice for both buttons and drawing. */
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

/** A struct groups related values. app_state.track.title means "look in
 * app_state, then in its track, then read that track's title". */
typedef struct app_state {
    ActiveScreen active_screen; /**< Which screen should handle the next button and draw the next picture? */
    QueueSelection queue;       /**< Preserved across Stop and browsing. */
    TrackInfo track;            /**< Title, artist and album text plus the address of the cover. */
    /* Keep the playback label and the number of seconds from the same
     * trip through main's loop. A change to either tells main to draw
     * again. */
    PlaybackState playback;     /**< Status used for the last screen update. */
    unsigned int elapsed;       /**< Displayed whole seconds, zero when hidden. */
} AppState;

/** extern lets any file that includes this header refer to the same
 * variable. The line in app_state.c is what allocates the memory. */
extern AppState app_state;
```

The definition uses a designated initializer. C zero-initializes all
omitted fields before main runs. Before a selection, both queue numbers
are zero and the borrowed cover pointer is null.

```c
/* The .active_screen part chooses Home at startup. C initializes the omitted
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
