/**
 * @file controls.c
 * @brief Translate the PSP buttons into actions for one turn of the player.
 *
 * The file worker checks the saved map separately using a private
 * trial array. A conflict shows a filename in Settings. Only main can
 * put a map into effect, so a check never undoes a listener's changes.
 *
 * Main reads store/controls.ini once with controls_load(). For example,
 * set play_pause=SQUARE and stop=CROSS in [now_playing]. The two edits
 * are checked together. The blue button and the input reader then use
 * the same Square entry. In Settings, assigning Circle transfers Play's
 * old button to whichever player action used Circle. The menu bindings
 * keep their own meanings. Normal exit saves both lists together. A typo restores this section
 * alone. Nothing in the drawing or controller loop reopens the file.
 *
 * With the defaults, Square in Files pauses a song. Press Square on Now
 * Playing and it stops instead. Main calls controls_read() before acting on
 * either request, so the screen visible at the start decides the meaning.
 *
 * The PSP reports all buttons currently down. Keep the previous good
 * reading between calls to tell a new press from a held button. The caller
 * owns the result and decides which actions can run together. Reading the
 * controller here never starts a song, changes screens or allocates memory.
 * A held key keeps the idle timer from returning to Now Playing.
 * Hold Down to scroll through the songs. Only vertical list navigation
 * repeats, so holding Confirm still opens just one folder.
 * Right in Browse can enter an album. Only Now Playing gives that press
 * to the queue as Next, even if music continues beneath the folder list.
 * A loose HOLD contact can briefly read open while the PSP is in a
 * pocket. Block commands as soon as HOLD appears. Time a change before
 * reporting it to main, so one bad reading cannot wake a black screen.
 * Main keeps the confirmed position in the display phase across tabs.
 * START takes a whole reading on the player and both lists, even if Cross arrives with
 * it. A second press closes the menu without changing songs.
 * The system power switch is handled separately from game controls.
 */
#include "controls.h"
#include "files/collections.h"
#include "state/app_state.h"
#include <pspctrl.h>
#include <pspthreadman.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* Wait about two lit frames before dimming. On release allow about
 * two of the slower, 33 ms checks made while black. Both thresholds
 * are in microseconds so changing the frame rate cannot shorten them. */
#define HOLD_ENGAGE_US 30000u
#define HOLD_RELEASE_US 60000u

/* Relative to the EBOOT or development PRX, just like display.ini. */
#define CONTROLS_PATH "store/controls.ini"
/* A full replacement and the previous copy live beside the original.
 * Keeping them on one device lets the driver rename a closed file. */
#define CONTROLS_NEW "store/controls.new"
#define CONTROLS_OLD "store/controls.bak"

/* An INI value supplies one physical key. Its single PSP bit lets us
 * spot two actions sharing that button with a single mask comparison. */
static const struct {
    const char *name;
    unsigned int bit;
} buttons[CONTROL_BUTTON_COUNT] = {
    [BUTTON_CROSS] = {"CROSS", PSP_CTRL_CROSS},
    [BUTTON_CIRCLE] = {"CIRCLE", PSP_CTRL_CIRCLE},
    [BUTTON_SQUARE] = {"SQUARE", PSP_CTRL_SQUARE},
    [BUTTON_TRIANGLE] = {"TRIANGLE", PSP_CTRL_TRIANGLE},
    [BUTTON_UP] = {"UP", PSP_CTRL_UP},
    [BUTTON_DOWN] = {"DOWN", PSP_CTRL_DOWN},
    [BUTTON_LEFT] = {"LEFT", PSP_CTRL_LEFT},
    [BUTTON_RIGHT] = {"RIGHT", PSP_CTRL_RIGHT},
    [BUTTON_L] = {"L", PSP_CTRL_LTRIGGER},
    [BUTTON_R] = {"R", PSP_CTRL_RTRIGGER},
    [BUTTON_START] = {"START", PSP_CTRL_START},
    [BUTTON_SELECT] = {"SELECT", PSP_CTRL_SELECT},
};

/* The same defaults serve a missing key, a rejected section and the
 * first editable copy. Section boundaries are exclusive on the right.
 *
 *   [NAV_CONFIRM, PLAYER_PLAY_PAUSE)       lists, Settings and menus
 *   [PLAYER_PLAY_PAUSE, CONTROL_ROLE_COUNT)       player with no menu
 *   role -> assigned[role] -> button -> PSP bit or theme artwork
 */
static const struct {
    const char *name;
    ControlButton standard;
} roles[CONTROL_ROLE_COUNT] = {
    [NAV_CONFIRM] = {"confirm", BUTTON_CROSS},
    [NAV_BACK] = {"back", BUTTON_CIRCLE},
    [NAV_PLAY_PAUSE] = {"play_pause", BUTTON_SQUARE},
    [NAV_STOP] = {"stop", BUTTON_TRIANGLE},
    [NAV_UP] = {"up", BUTTON_UP},
    [NAV_DOWN] = {"down", BUTTON_DOWN},
    [NAV_PARENT] = {"parent", BUTTON_LEFT},
    [NAV_OPEN_FOLDER] = {"open_folder", BUTTON_RIGHT},
    [NAV_TAB_LEFT] = {"tab_left", BUTTON_L},
    [NAV_TAB_RIGHT] = {"tab_right", BUTTON_R},
    [NAV_CONTEXT] = {"context", BUTTON_START},
    [PLAYER_PLAY_PAUSE] = {"play_pause", BUTTON_CROSS},
    [PLAYER_BACK] = {"back", BUTTON_CIRCLE},
    [PLAYER_STOP] = {"stop", BUTTON_SQUARE},
    [PLAYER_PREVIOUS] = {"previous", BUTTON_LEFT},
    [PLAYER_NEXT] = {"next", BUTTON_RIGHT},
    [PLAYER_TAB_LEFT] = {"tab_left", BUTTON_L},
    [PLAYER_TAB_RIGHT] = {"tab_right", BUTTON_R},
    [PLAYER_CONTEXT] = {"context", BUTTON_START},
};
static unsigned char assigned[CONTROL_ROLE_COUNT]; /* One button number per role on main. */

/* Main keeps the accepted launch map for the exit comparison. A role
 * one past the last real row means ordinary gameplay owns the buttons. */
static unsigned char loaded[CONTROL_ROLE_COUNT];
static ControlRole listening = CONTROL_ROLE_COUNT;

/**
 * @brief Write the current mapping in the same order as the editable template.
 *
 * At first launch append to a missing file. On exit prepare a separate
 * replacement. For example, after a swap the player section now says
 * play_pause=SQUARE and stop=CIRCLE. Both lines use the live table.
 * @param path Application-relative filename, borrowed until close.
 * @param mode Append for first use or write for a fresh temporary copy.
 * @return One only when every line and the final flush succeeded.
 */
static int write_controls(const char *path, const char *mode) {
    mkdir("store", 0777); /* A directory created for other preferences is fine. */
    FILE *file = fopen(path, mode);
    /* A read-only card leaves the current assignments working in RAM. */
    if (!file) return 0;
    fprintf(file, "; Swap both assignments in a section, then restart YAPMP.\n;"
                  " CROSS CIRCLE SQUARE TRIANGLE UP DOWN LEFT RIGHT L R START SELECT\n");
    /* Each role contributes one line. Write a header at each group boundary. */
    for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) {
        /* List controls apply to the menu even when it covers Now Playing. */
        if (i == NAV_CONFIRM) fputs("\n[navigation]\n", file);
        /* Repeated names such as stop now belong to the second section. */
        if (i == PLAYER_PLAY_PAUSE) fputs("\n[now_playing]\n", file);
        fprintf(file, "%s=%s\n", roles[i].name, buttons[assigned[i]].name);
    }
    int failed = ferror(file); /* Closing can report a second, later error. */
    /* Always close the file before allowing a rename. */
    return fclose(file) == 0 && !failed;
}

/**
 * @brief Keep the original controls until a complete replacement is ready.
 *
 * Main runs this once on exit. A change followed by its inverse costs no
 * write. PSPLink needs an absolute destination, so reuse the cache writer's
 * path helper. If the second move fails, try to put the old file back.
 * @return One for a saved or unchanged map, zero on a storage error.
 */
int controls_save(void) {
    /* A plain visit must preserve even a hand-edited file's comments. */
    if (!memcmp(loaded, assigned, sizeof(loaded))) return 1;
    /* Do not move the good file after a failed or partial write. */
    if (!write_controls(CONTROLS_NEW, "w")) return 0;
    /* Keep one recoverable copy during the switch. Read failure other
     * than a missing original must leave that original in place. */
    struct stat info;
    int exists = stat(CONTROLS_PATH, &info) == 0;
    /* If the original cannot be inspected, do not risk replacing it. */
    if (!exists && errno != ENOENT) return 0;
    /* A new installation might have no previous file to preserve. */
    if (exists) {
        remove(CONTROLS_OLD);
        /* Leave the original where it is if the backup cannot be made. */
        if (!cache_rename(CONTROLS_PATH, CONTROLS_OLD)) return 0;
    }
    /* If installation fails the backup remains useful even if restoring fails. */
    if (!cache_rename(CONTROLS_NEW, CONTROLS_PATH)) {
        /* A first save has nothing to restore. */
        if (exists) cache_rename(CONTROLS_OLD, CONTROLS_PATH);
        return 0;
    }
    /* With the new file in place we no longer need the old mapping. */
    if (exists) remove(CONTROLS_OLD);
    memcpy(loaded, assigned, sizeof(loaded));
    /* A second save without another edit now skips all file work. */
    return 1;
}

/**
 * @brief Remember the action chosen in Settings until a fresh press arrives.
 *
 * The previous sample already contains the button that opened the prompt.
 * Holding it therefore cannot immediately assign it to the chosen row.
 * @param role Valid action from the highlighted Settings row.
 */
void controls_listen(ControlRole role) {
    listening = role;
}

/**
 * @brief Tell the renderer whether game commands are temporarily suspended.
 *
 * Even when no button is down, Settings needs to draw the same dialog
 * until a single key closes it. The sentinel cannot name an actual action.
 * @return Nonzero while waiting for a button.
 */
int controls_listening(void) {
    return listening != CONTROL_ROLE_COUNT;
}

/**
 * @brief Assign a single fresh button and transfer the displaced binding.
 *
 * With Circle on Play and Square on Stop, choosing Square for Play gives
 * Circle to Stop. Navigation still owns its own Circle and Square. A key
 * unused in this group needs no exchange. Only main reads these arrays.
 * @param pressed Bits newly down since the last controller sample.
 * @param down All currently held buttons, including any earlier press.
 * @return Zero to wait, ACTION_KEPT to cancel or ACTION_REMAPPED after an edit.
 */
static unsigned int capture_button(unsigned int pressed, unsigned int down) {
    int key = -1; /* No game key found yet. Ignore system buttons. */
    /* Check all twelve keys so a chord cannot choose an arbitrary winner. */
    for (int i = 0; i < CONTROL_BUTTON_COUNT; ++i) {
        /* A released key has no claim on this assignment. */
        if (!(down & buttons[i].bit)) continue;
        /* Wait for a clean press after a chord or a held opening button. */
        if (key >= 0 || !(pressed & buttons[i].bit)) return 0;
        key = i;
    }
    /* A volume adjustment, for example, leaves the dialog open. */
    if (key < 0) return 0;
    int role = listening;
    listening = CONTROL_ROLE_COUNT; /* Consume this press even on cancellation. */
    int old = assigned[role];
    /* The existing key doubles as Cancel so Back can itself be remapped. */
    if (old == key) return ACTION_KEPT;
    int first = role < PLAYER_PLAY_PAUSE ? NAV_CONFIRM : PLAYER_PLAY_PAUSE;
    int end = first == NAV_CONFIRM ? PLAYER_PLAY_PAUSE : CONTROL_ROLE_COUNT;
    /* A validated group has at most one previous owner. Never search the
     * other group, where the same button is allowed to do another job. */
    for (int i = first; i < end; ++i) {
        /* Give the old key to the displaced action before leaving the loop. */
        if (assigned[i] == key) {
            assigned[i] = old;
            break;
        }
    }
    assigned[role] = key;
    /* The next frame and the next controller reading see the same map. */
    return ACTION_REMAPPED;
}

/**
 * @brief Accept a section only when all its actions can be reached.
 *
 * A listener swapping Cross and Square writes one line first. Checking
 * halfway through would reject the temporary duplicate. Check the finished
 * section instead, counting default keys for any lines left out.
 * @param map Caller-owned trial assignments. Invalid groups revert here only.
 * @param first First role belonging to the section.
 * @param end First role outside this section.
 * @param invalid Nonzero if a line in the section was not understood.
 * @return One for a usable group, zero after restoring its defaults.
 */
static int validate_controls(unsigned char *map, int first, int end, int invalid) {
    unsigned int taken = 0; /* One bit for each button already claimed here. */
    /* Stop on the first conflict or when the last assignment has passed. */
    for (int i = first; !invalid && i < end; ++i) {
        unsigned int bit = buttons[map[i]].bit;
        invalid = (taken & bit) != 0;
        taken |= bit;
    }
    /* Undo every edit in just this section. Keep the user's file intact. */
    if (invalid) {
        /* Restore every role through the last one, including unedited keys. */
        for (int i = first; i < end; ++i) map[i] = roles[i].standard;
    }
    return !invalid; /* Report a conflict even after fixing the trial map. */
}

/**
 * @brief Turn the listener's two lists of assignments into small button numbers.
 *
 * Each value is a single word. Read the file once and remember each edited
 * role in a bit mask, so repeated lines cannot silently override one another.
 * The arrays of button names and defaults live for the whole application.
 * Only the small line buffer and validation flags live on the caller’s stack.
 * @param map Storage for all roles, private on the file worker.
 * @param seed One on startup to create missing defaults. Zero for inspection.
 * @return One for valid assignments, zero after any required fallback.
 */
static int read_controls(unsigned char *map, int seed) {
    /* A partial map inherits the unchanged assignments before validation. */
    for (int i = 0; i < CONTROL_ROLE_COUNT; ++i) map[i] = roles[i].standard;
    FILE *file = fopen(CONTROLS_PATH, "r");
    /* A cache check is read-only, even if the file disappeared. */
    if (!file) {
        /* Startup owns assigned and can save its defaults once. */
        if (seed && errno == ENOENT) write_controls(CONTROLS_PATH, "a");
        return 0; /* The caller still has working defaults in memory. */
    }
    int malformed = 0; /* Report unknown headers without disabling usable groups. */
    char line[128]; /* A normal assignment fits in 24 bytes. Allow extra spaces. */
    int section = -1; /* Ignore other sections and text before the first header. */
    int invalid[2] = {0}; /* Navigation and playback can fail independently. */
    unsigned int seen = 0; /* One bit for each of the 21 roles across both groups. */
    /* Read through the last line. Copy button numbers before reusing line. */
    while (fgets(line, sizeof(line), file)) {
        /* Discard a long line as a unit. A fragment must never become a key. */
        if (!strchr(line, '\n') && !feof(file)) {
            /* Reject only the group that contained the cut line. */
            if (section >= 0) invalid[section] = 1;
            /* Consume the rest until its newline or the end of the file. */
            while (fgets(line, sizeof(line), file) && !strchr(line, '\n')) {}
            continue;
        }
        /* A comment can follow a button. Strip it and the line ending first. */
        line[strcspn(line, ";#\r\n")] = 0;
        char *key = line + strspn(line, " \t");
        /* Empty lines and comments do not affect the current section. */
        if (!*key) continue;
        /* A header changes which set of action names we search. */
        if (*key == '[') {
            char *tail = key + strcspn(key, " \t");
            /* Preserve the original header interpretation but warn
             * about extra words after a complete section name. */
            if (tail[strspn(tail, " \t")]) malformed = 1;
            *tail = 0;
            section = !strcasecmp(key, "[navigation]") ? 0 :
                      !strcasecmp(key, "[now_playing]") ? 1 : -1;
            /* Preserve the old behavior of ignoring unfamiliar sections. */
            if (section < 0) malformed = 1;
            continue;
        }
        /* Leave an unknown future section alone until another header. */
        if (section < 0) {
            malformed = 1;
            continue; /* No group can claim this assignment. */
        }
        /* Separate the two words in place. For "back = CROSS" skip the
         * spaces after back to check for '=' before terminating the key.
         * Reject a missing separator or extra words like "CROSS CIRCLE". */
        char *end_name = key + strcspn(key, " \t=");
        char *equals = end_name + strspn(end_name, " \t");
        /* Anything but '=' here is a broken assignment. */
        if (*equals != '=') {
            invalid[section] = 1;
            continue;
        }
        *end_name = 0;
        char *value = equals + 1;
        value += strspn(value, " \t");
        char *end_value = value + strcspn(value, " \t");
        /* Trailing whitespace is harmless, another button is ambiguous. */
        if (end_value[strspn(end_value, " \t")]) {
            invalid[section] = 1;
            continue;
        }
        *end_value = 0;
        /* Older installations wrote exit=SELECT in both groups. Ignore
         * that retired row so a custom Confirm key survives the upgrade.
         * The next real edit writes only the actions that still exist. */
        if (!strcasecmp(key, "exit")) continue;
        int role = section ? PLAYER_PLAY_PAUSE : NAV_CONFIRM;
        int end = section ? CONTROL_ROLE_COUNT : PLAYER_PLAY_PAUSE;
        /* Stop at the named action or the first slot in the next group. */
        while (role < end && strcasecmp(key, roles[role].name)) ++role;
        int button = 0;
        /* A name absent from the twelve game buttons cannot claim HOLD or POWER. */
        while (button < CONTROL_BUTTON_COUNT && strcasecmp(value, buttons[button].name)) ++button;
        /* Only known, unique rows enter the live table. Short circuiting
         * keeps the shift within the 19 meaningful positions. */
        if (role == end || button == CONTROL_BUTTON_COUNT || (seen & (1u << role))) {
            invalid[section] = 1;
            continue;
        }
        seen |= 1u << role;
        map[role] = button;
    }
    /* A device error can hide an entire section, so trust neither half. */
    int failed = ferror(file);
    fclose(file);
    /* Run both checks. A broken navigation group must never skip the
     * independent conflict check for playback. */
    int navigation = validate_controls(map, NAV_CONFIRM, PLAYER_PLAY_PAUSE, failed || invalid[0]);
    int player = validate_controls(map, PLAYER_PLAY_PAUSE, CONTROL_ROLE_COUNT, failed || invalid[1]);
    return seen && !malformed && navigation && player;
}

/**
 * @brief Verify the saved assignments without changing any physical buttons.
 *
 * A listener may have just swapped two buttons in RAM. Rebuilding the
 * cache must not undo that change or alter what gets saved on exit.
 * @return One if the saved groups work, zero for a missing or broken file.
 */
int controls_check(void) {
    unsigned char trial[CONTROL_ROLE_COUNT]; /* This map expires on return. */
    return read_controls(trial, 0); /* The worker never writes a control file. */
}

/**
 * @brief Install the listener's assignments before the first button reading.
 *
 * Keep the resolved defaults for any broken group. Saving a copy here
 * allows the exit path to distinguish a user edit from a startup fallback.
 */
void controls_load(void) {
    read_controls(assigned, 1);
    /* Compare future edits to the working map, including any fallback. */
    memcpy(loaded, assigned, sizeof(loaded));
}

/**
 * @brief Return the picture choice for a key prompt without reading the card.
 *
 * The menu always asks for NAV_CONFIRM. That keeps its prompt independent
 * of a different play button visible behind it in Now Playing.
 * @param role Valid slot from the screen drawing this prompt.
 * @return Physical button number shared with the input reader until exit.
 */
ControlButton controls_button(ControlRole role) {
    return assigned[role];
}

/**
 * @brief Find the bit that signals this action on a fresh controller reading.
 *
 * For example, if NAV_CONFIRM maps to Circle, return the PSP's Circle bit.
 * The caller tests only the buttons that just went down, even across tabs.
 * @param role Valid slot belonging to the current screen or menu.
 * @return One physical button mask. Several masks can be combined with OR.
 */
static unsigned int key_mask(ControlRole role) {
    return buttons[assigned[role]].bit;
}

/**
 * @brief Start a fresh ten-second countdown each time HOLD engages.
 *
 * One second of the PSP clock is a million ticks. Subtracting two
 * unsigned readings still gives the elapsed time if the counter rolls
 * through zero during these ten seconds. Once dark, stop comparing
 * times so another wrap cannot light the screen during a long album.
 *
 * @param previous Phase retained by main after the last reading.
 * @param locked Confirmed switch position, nonzero for HOLD.
 * @param now System time in microseconds, truncated to 32 bits.
 * @return Normal on unlock, otherwise dim until the deadline, then dark.
 */
HoldPhase controls_hold_phase(HoldPhase previous, int locked, unsigned int now) {
    /* Only main calls here. This timestamp belongs to one lock interval. */
    static unsigned int began;
    /* Unlock wins even if the timer expired during this same turn. */
    if (!locked) return HOLD_OPEN;
    /* Stay dark until the listener releases the switch. */
    if (previous == HOLD_DARK) return HOLD_DARK;
    /* Saving this on every turn would restart the countdown forever. */
    if (previous == HOLD_OPEN) began = now;
    /* At exactly ten seconds the last dim frame has run its course. */
    return now - began >= 10000000u ? HOLD_DARK : HOLD_DIM;
}

/**
 * @brief Move one row and let the screen decide how far to scroll.
 *
 * A 71-song album uses positions 0 through 70. Up at 0 selects 70
 * immediately. If a queue starts after two hidden folders, the trip
 * back from 70 lands at 2. No path, heading or file needs to be read.
 *
 * @param actions Main's input bits for this turn.
 * @param current Highlighted index in the list.
 * @param first Lowest selectable index, including -1 for a queue shortcut.
 * @param end Index just after the last choice, even in a scrolled list.
 * @return Wrapped index, or the same index if movement is impossible.
 */
int controls_list_row(unsigned int actions, int current, int first, int end) {
    /* Never manufacture a row for an empty list or move a lone item. */
    if (end - first <= 1) return current;
    unsigned int direction = actions & (ACTION_UP | ACTION_DOWN);
    /* Jump directly to the other end instead of stepping into a heading. */
    if (direction == ACTION_UP) return current == first ? end - 1 : current - 1;
    /* The final visible index is one less than the exclusive limit. */
    if (direction == ACTION_DOWN) return current == end - 1 ? first : current + 1;
    /* Neither direction, or both at once, leaves the selection intact. */
    return current;
}

/**
 * @brief Pick out new presses and translate them using the current screen.
 *
 * Hold Cross and then press Right. Both bits are present in the new reading,
 * but Cross was already down, so only Right requests an action. HOLD works
 * differently. One locked reading protects the controls immediately,
 * but the padlock, shade and timer all follow the confirmed position.
 * For example, an open reading followed by HOLD 17 ms later cancels
 * the release. The same ten-second countdown continues uninterrupted.
 * On a real release, remember keys already down so a pocket press of
 * Right cannot skip a song when the screen comes back.
 *
 * A single Down reading moves one row immediately. Continue to sample
 * the physical key, including any remapped button. At 400 ms the same
 * action goes through the normal menu code again. A busy frame can
 * delay that step but never causes a burst of skipped rows.
 *
 * @param menu Nonzero when a context menu owns Cross and the arrows.
 * @param[out] sample Main's storage for the actions and switch position.
 * @return 1 when all fields are ready, 0 if the PSP supplied no reading.
 */
int controls_read(InputSample *sample, int menu) {
    /* Static storage starts at zero and survives a screen change. The
     * temporary pad belongs to this call and receives one PSP reading. */
    static unsigned int previous;
    /* Only the main thread reads these. Zero means no key is repeating.
     * A new direction gets a longer pause than later steps so a normal
     * tap can be released comfortably. The clock and delays use microseconds. */
    enum { FIRST_WAIT = 400000, NEXT_WAIT = 80000 };
    static unsigned int repeat_key, last_step, wait_us;
    /* Only the main thread reads the pad. While checking a change,
     * began holds the first contrary reading's time in microseconds.
     * A separate flag lets zero be a valid time when the clock wraps. */
    static unsigned int began;
    static int checking;
    SceCtrlData pad;
    /* A gap breaks the run of matching readings. Keep the last good
     * buttons and the confirmed phase, so a failed read cannot unlock. */
    if (sceCtrlReadBufferPositive(&pad, 1) <= 0) {
        /* A missing sample breaks continuity. Wait for a fresh press
         * rather than moving a cursor after an uncertain release. */
        repeat_key = 0;
        checking = 0;
        return 0;
    }

    /* Dim and black both mean locked. With only two switch positions,
     * every reading different from the confirmed one proposes its opposite. */
    int locked = app_state.hold != HOLD_OPEN;
    int raw = (pad.Buttons & PSP_CTRL_HOLD) != 0;
    sample->hold = locked;
    /* An unchanged switch or a bounce back cancels any pending change.
     * Ordinary button presses take this path without reading the clock. */
    if (raw == locked) {
        checking = 0;
    } else {
        /* Read elapsed time without sleeping or delaying audio updates. */
        unsigned int now = sceKernelGetSystemTimeLow();
        unsigned int wait = raw ? HOLD_ENGAGE_US : HOLD_RELEASE_US;
        /* The first different reading only starts the observation. */
        if (!checking) {
            began = now;
            checking = 1;
        /* Unsigned subtraction also works across zero. Until the wait
         * expires, main keeps the previous picture and its deadline. */
        } else if (now - began >= wait) {
            sample->hold = raw;
            checking = 0;
        }
    }

    /* Suppress commands from the first hint of HOLD through the turn
     * that confirms release. Even a brief false lock can hide a held
     * key, so ignore the first raw open sample after it too. */
    int blocked = locked || raw || (previous & PSP_CTRL_HOLD);
    /* ~ flips each old bit. The & keeps a button only if it is down now
     * and was up last time. Remember releases too, even on a quiet turn. */
    unsigned int pressed = pad.Buttons & ~previous;
    /* Include the release sample so the idle wait starts when the
     * listener lifts a finger. Keep the digital controls in the low
     * 16 bits and the listed system keys when firmware reports them.
     * A Memory Stick or WLAN status bit can stay on all day and must
     * never keep Browse open. HOLD also restarts the wait on unlock. */
    const unsigned int keys = 0xffffu | PSP_CTRL_HOLD | PSP_CTRL_HOME |
        PSP_CTRL_NOTE | PSP_CTRL_SCREEN | PSP_CTRL_VOLUP | PSP_CTRL_VOLDOWN;
    sample->active = locked || ((pad.Buttons | previous) & keys) != 0;
    previous = pad.Buttons;
    sample->actions = 0;
    /* A START panel uses list bindings even over Now Playing. Outside
     * the panel the same physical key may be Next, which must never repeat. */
    int player = app_state.active_screen == AUDIO_PLAYER && !menu;
    unsigned int down = pad.Buttons & 0xffffu; /* Only assignable game buttons. */
    /* Cancel on release, a second button, HOLD or a remapping prompt.
     * The key still down after a tab change cannot start a new timer. */
    if (blocked || player || controls_listening() || down != repeat_key) repeat_key = 0;
    /* Stop before any action can pass through the physical lock. */
    if (blocked) return 1;
    /* Arm only a newly pressed, solitary navigation key. Comparing
     * the full mask excludes Down plus Confirm on the same reading. */
    if (!player && !controls_listening() && (pressed & down) &&
        (down == key_mask(NAV_UP) || down == key_mask(NAV_DOWN))) {
        repeat_key = down;
        last_step = sceKernelGetSystemTimeLow();
        wait_us = FIRST_WAIT;
    } else if (repeat_key) {
        /* Subtract unsigned times so a press across the clock's rollover
         * still measures the interval correctly. Never sleep in this loop. */
        unsigned int now = sceKernelGetSystemTimeLow();
        /* Add one press only when due. Starting the next interval here
         * prevents a slow disk read from causing several steps at once. */
        if (now - last_step >= wait_us) {
            pressed |= repeat_key;
            last_step = now;
            wait_us = NEXT_WAIT;
        }
    }
    /* Most turns have no new press. Main can still update the indicators. */
    if (!pressed) return 1;

    /* Capture before Exit, tab changes or ordinary commands. Assigning
     * SELECT must leave the player open and assigning L must keep Settings. */
    if (controls_listening()) {
        sample->actions = capture_button(pressed, pad.Buttons);
        return 1;
    }

    /* Consume the context key before a simultaneous press changes rows. */
    if (pressed & key_mask(player ? PLAYER_CONTEXT : NAV_CONTEXT)) {
        sample->actions = ACTION_CONTEXT;
        return 1;
    }

    /* Compare only the two tab keys. They may no longer be the shoulders. */
    unsigned int left = key_mask(player ? PLAYER_TAB_LEFT : NAV_TAB_LEFT);
    unsigned int right = key_mask(player ? PLAYER_TAB_RIGHT : NAV_TAB_RIGHT);
    unsigned int tabs = pressed & (left | right);
    /* Consume both directions together without turning a page. */
    if (tabs) {
        /* A single direction wins over an unrelated simultaneous press. */
        if (tabs == left) sample->actions = ACTION_TAB_LEFT;
        /* Checking for equality excludes a second direction here too. */
        else if (tabs == right) sample->actions = ACTION_TAB_RIGHT;
        return 1;
    }
    /* Settings uses arrows and face buttons without changing the song.
     * Back wins over Confirm so opposite directions cannot apply a
     * pending choice. Limit each reading to a single menu action. */
    if (app_state.active_screen == SETTINGS && !menu) {
        /* Both Parent and Back cancel the current preview. */
        if (pressed & (key_mask(NAV_BACK) | key_mask(NAV_PARENT))) sample->actions = ACTION_BACK;
        /* Open Folder and Confirm both choose the highlighted row here. */
        else if (pressed & (key_mask(NAV_CONFIRM) | key_mask(NAV_OPEN_FOLDER))) sample->actions = ACTION_CONFIRM;
        /* Prefer the previous row if both vertical directions arrive. */
        else if (pressed & key_mask(NAV_UP)) sample->actions = ACTION_UP;
        /* Down advances only when no other command won. */
        else if (pressed & key_mask(NAV_DOWN)) sample->actions = ACTION_DOWN;
        /* Even unused buttons must never reach the playback bindings. */
        return 1;
    }

    /* On Now Playing, one command wins. Leaving takes priority over
     * Stop, then Play/Pause, then Previous and finally Next. */
    /* A modal over the player needs the same Up, Down, Cross and Back
     * actions as Playlist. Let it use the list bindings below. Otherwise
     * pressing Cross on Shuffle would pause the song instead. */
    if (player) {
        /* Back is a shortcut to the existing browser. */
        if (pressed & key_mask(PLAYER_BACK)) sample->actions = ACTION_BACK;
        /* Stopping must win over replay when both face buttons go down. */
        else if (pressed & key_mask(PLAYER_STOP)) sample->actions = ACTION_STOP;
        /* The screen knows whether Play means start, pause or resume. */
        else if (pressed & key_mask(PLAYER_PLAY_PAUSE)) sample->actions = ACTION_PLAY_PAUSE;
        /* Opposite directions together choose the preceding song. */
        else if (pressed & key_mask(PLAYER_PREVIOUS)) sample->actions = ACTION_PREVIOUS;
        /* Only a remaining Right press can advance the queue. */
        else if (pressed & key_mask(PLAYER_NEXT)) sample->actions = ACTION_NEXT;
        /* Even an unassigned button ends here. Never apply the browser
         * meaning of Square or Cross to this same press. */
        return 1;
    }

    /* In Browse and Playlist a playback command can accompany navigation.
     * |= adds a request without erasing earlier ones from this reading. */
    if (pressed & key_mask(NAV_PLAY_PAUSE)) sample->actions |= ACTION_PLAY_PAUSE;
    /* Stop blocks a folder change too. For example, when the thumb
     * brushes Right while pressing Triangle, the folder stays put. */
    if (pressed & key_mask(NAV_STOP)) sample->actions |= ACTION_STOP;

    /* Parent and Back both return one level. Back wins over Open Folder
     * so opposite directions cannot immediately reopen the folder. */
    if (pressed & (key_mask(NAV_BACK) | key_mask(NAV_PARENT))) sample->actions |= ACTION_BACK;
    /* Open Folder grants permission to descend only. A song still needs
     * an explicit Confirm press, even if it is already playing. */
    else if ((pressed & key_mask(NAV_OPEN_FOLDER)) && !(pressed & key_mask(NAV_STOP)))
        sample->actions |= ACTION_OPEN_FOLDER;
    /* Keep both directions so Browse can apply the bounds of its list. */
    if (pressed & key_mask(NAV_UP)) sample->actions |= ACTION_UP;
    /* Down may move the highlight before a simultaneous Confirm. */
    if (pressed & key_mask(NAV_DOWN)) sample->actions |= ACTION_DOWN;
    /* Confirm chooses the row under the highlight. */
    if (pressed & key_mask(NAV_CONFIRM)) sample->actions |= ACTION_CONFIRM;
    /* Unassigned buttons leave the action bits clear. The switch reading
     * is still valid, just as on a turn with no button down. */
    return 1;
}
