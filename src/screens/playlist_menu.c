/**
 * @file playlist_menu.c
 * Control examples use the defaults. The renderer looks up the physical
 * key for each action at draw time, using the map loaded at startup.
 * @brief Add songs, create mixes and remove saved playlists while music continues.
 *
 * Song information describes the highlighted row. For two .at3 files
 * the worker may return LP4 for one and LP2 for the other. Keep the
 * verified format and bitrate together even when another song is playing.
 *
 * START on Now Playing or its shortcut offers Shuffle and Repeat.
 * Repeat begins on the current mode. Highlighting a different mode is
 * a preview until Cross applies it. Back keeps the original choice. Those edits affect only the current queue. On a saved list
 * Shuffle instead shows the filename and waits for confirmation.
 * Highlight an album and press START. Add to playlist sends its songs
 * to a destination. Create playlist opens the PSP keyboard directly. Leave it blank and finish for
 * Playlist 01, or type Jazz to save Jazz.m3u8. The keyboard prompt
 * shows the suggestion. When a saved mix is highlighted, Delete also appears. It starts
 * on Cancel so a second quick press of Cross cannot remove a file.
 *
 * On a song in Browse or Playlist, START shows actions first.
 * Choose Add to playlist to see a flat list of destinations.
 * Inside a saved list or the Now Playing shortcut, Remove drops one
 * occurrence from that view alone. Song information always concerns
 * the highlighted file. A Japanese title uses two letter spaces per
 * character. Wrapping it before drawing keeps the last character whole.
 * Main copies the worker's answer into scrollable
 * lines once, so drawing the next frame needs no Memory Stick access.
 * Choose Walk to write to its file. Choose Now Playing to extend only
 * the order in RAM. Save that order from its shortcut later if desired.
 *
 * The PSP keyboard starts over several frames. Protect the switch
 * while it opens and for 500 ms after it becomes available.
 * Main owns one menu and one keyboard field for the launch. The file
 * worker borrows a confirmed name until its reply. Only then can main
 * change the list of filenames. Playback already owns its song order.
 */
#include "playlist_menu.h"
#include "lib/init_subsystems/psp_callbacks.h"
#include "lib/psp_status.h"
#include "song_badges.h"
#include "audio/folder_queue.h"
#include "audio/mp3_player.h"
#include "file_browser_screen.h"
#include "state/session.h"
#include "state/app_state.h"
#include <pspkernel.h>
#include "files/collections.h"
#include "files/file_worker.h"
#include "input/controls.h"
#include "lib/graphics/framebuffer.h"
#include "lib/music_text.h"
#include "state/language.h"
#include <psputility.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* CLOSED is zero, so an ordinary launch owns no input. Only WRITING
 * lends a name to the file worker. Only TYPING lends buffers to Sony. */
static enum menu_page { CLOSED, EXIT_ONLY, CONFIRM_EXIT, ITEM_OPTIONS, OPTIONS, QUEUE_OPTIONS, REPEAT_OPTIONS, PICK, DESTINATION, REPLACE_LIST, SHUFFLE_LIST, DELETE_LIST, WAIT_RELEASE, TYPING, WRITING, READING_INFO, SONG_INFO, ERROR_MESSAGE } page;
/* Both queue menus begin with the same two actions. The Playlist
 * shortcut also offers explicit saves below them. */
enum { SHUFFLE_ROW, LOOP_ROW, SAVE_ROW, REPLACE_ROW };
static int queue_row; /* One extra destination when a queue existed at START. */
static int destinations; /* Number of writable M3U8 choices at menu open. */
static int export_new; /* A keyboard answer can name a whole queue or an empty mix. */
/* One step of history for Back. CLOSED returns directly to Settings. */
static enum menu_page exit_parent;
static int exit_choice;
static int choice; /* Absolute choice index, even when the panel scrolls. */
/* The selection is a single song unless Add targets an entire directory
 * or saved mix. Only an actual group submission reserves a temporary list. */
static char song[MUSIC_PATH_SIZE]; /* Selected path, empty for a plain creation. */
static FolderKind source_kind; /* BROWSE_FOLDER marks a single song here. */
static MusicFolder *group; /* Borrowed by the worker between submit and finish. */
static int root_item; /* Catalog index for a whole list or album, -1 for other rows. */
/* Only an open list supplies a removal index. Browse and albums
 * use -2, the queue uses -1, saved mixes use their catalog number. */
static int opened_list, occurrence;
static MusicEntry picked; /* Name and badges for any open copy of the destination. */
static PlaylistEdit operation; /* Tells the reply handler whether any catalog rows changed. */
static int target; /* Existing mix captured for append or deletion. Otherwise -1. */
static char *reserved; /* New path until success transfers it to the catalog. */
static const char *message; /* A label in the current dictionary, never freed. */

/* Limit the name to 30 letters so the full name fits a list row. The PSP keyboard
 * uses 16-bit characters even for plain Latin input. Keep a final zero
 * in every string. Its prompt holds a translated hint and the suggestion. */
enum { NAME_LIMIT = 30 };
static char suggestion[NAME_LIMIT + 1];
static unsigned short prompt[64], typed[NAME_LIMIT + 1], blank[1];
static SceUtilityOskData field;
static SceUtilityOskParams keyboard;
static int starting_keyboard; /* Main ends protection on the first usable frame. */
static int keyboard_done; /* The result belongs to main on the next frame. */

/**
 * @brief Find the next number from the saved filenames already in memory.
 *
 * With Playlist 01.m3u8 and Playlist 03.m3u, propose Playlist 04.
 * Counting the largest suffix keeps the suggestion independent of the
 * highlighted row and of the order in which the card returned the files.
 */
static void suggest_name(void) {
    unsigned int next = 1; /* Empty libraries start with two digits, 01. */
    /* Visit just the saved mixes. Album names cannot claim a number. */
    for (int i = 0; i < collections.mixes; ++i) {
        const char *file = strrchr(collections_path(i), '/') + 1;
        /* Playlist is the filename convention on disk in either language.
         * Require a digit before parsing so a sign never claims a number. */
        if (strncasecmp(file, "Playlist ", 9) || file[9] < '0' || file[9] > '9') continue;
        char *suffix;
        unsigned long value = strtoul(file + 9, &suffix, 10);
        /* Only a whole number followed immediately by the extension
         * counts. Keep the increment representable on the 32-bit PSP. */
        if (suffix == strrchr(file, '.') && value >= next && value < 4294967295UL)
            next = value + 1;
    }
    snprintf(suggestion, sizeof(suggestion), "Playlist %02u", next);
}

/**
 * @brief Put up a blank keyboard with the default name in the prompt.
 *
 * The PSP takes pointers to our field and strings and keeps using them
 * for several frames. The PSP has an initial string but no selection
 * range. Putting Playlist 02 in that string would append Jazz to it.
 * Keep the field empty and show Playlist 02 only in the prompt.
 */
static void open_keyboard(void) {
    char hint[64]; /* 24 hint cells, a space, 30 name cells and a terminator fit. */
    snprintf(hint, sizeof(hint), "%s %s", ui.list_default, suggestion);
    /* Widen each ASCII prompt character for the PSP, including its final
     * zero. Unsupported custom prompt glyphs get a visible question mark. */
    for (size_t i = 0; i <= strlen(hint); ++i)
        prompt[i] = (unsigned char)hint[i] < 128 ? hint[i] : '?';
    typed[0] = 0; /* An unchanged field must not reuse the previous result. */
    field = (SceUtilityOskData){
        .language = PSP_UTILITY_OSK_LANGUAGE_ENGLISH,
        .inputtype = PSP_UTILITY_OSK_INPUTTYPE_LATIN_DIGIT | PSP_UTILITY_OSK_INPUTTYPE_LATIN_SYMBOL |
                     PSP_UTILITY_OSK_INPUTTYPE_LATIN_LOWERCASE | PSP_UTILITY_OSK_INPUTTYPE_LATIN_UPPERCASE,
        .lines = 1, .desc = prompt, .intext = blank, .outtext = typed,
        .outtextlength = NAME_LIMIT + 1, .outtextlimit = NAME_LIMIT
    };
    /* Use the SDK sample's four utility thread priorities. Only this
     * dialog gets them. Keep Cross as the player's confirmation key. */
    keyboard = (SceUtilityOskParams){
        .base = {.size = sizeof(keyboard), .buttonSwap = PSP_UTILITY_ACCEPT_CROSS,
                 .graphicsThread = 17, .accessThread = 19, .fontThread = 18, .soundThread = 16},
        .datacount = 1, .data = &field
    };
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &keyboard.base.language);
    /* Sony prepares its own threads. Leave other startup timers alone. */
    psp_status_guard(0, GUARD_KEYBOARD);
    /* A failed start has no dialog to poll and must never create a file. */
    if (sceUtilityOskInitStart(&keyboard) < 0) {
        psp_status_guard(0, GUARD_KEYBOARD_READY);
        page = ERROR_MESSAGE;
        message = ui.list_failed;
        return;
    }
    /* Successful submission still leaves setup work for later frames. */
    starting_keyboard = 1;
    page = TYPING;
}

/**
 * @brief Send one confirmed name to the card and keep it alive until the reply.
 *
 * A group takes one temporary MusicFolder until the worker replies.
 * The worker scans only that directory or the saved mix. For a single
 * song the name alone suffices and no extra listing is allocated.
 * A new playlist needs a place in the catalog before we create it.
 * Both Append and Delete use paths already owned by the catalog. Only the menu can
 * remove that row and it accepts no more actions until the reply arrives.
 * @param edit The exact command confirmed with Cross.
 * @param name Borrowed stem to copy for Create, NULL for an existing mix.
 */
static void submit_edit(PlaylistEdit edit, const char *name) {
    operation = edit;
    /* An existing mix uses the exact saved path. The new name, if any, is
     * copied before the temporary keyboard answer goes out of scope. */
    reserved = name ? collections_reserve(name) : NULL;
    /* An addition to Now Playing has a source but no destination file. */
    const char *path = name ? reserved : edit == PLAYLIST_EXTEND ? song : collections_path(target);
    int bulk = song[0] && source_kind != BROWSE_FOLDER;
    /* Defer allocation until the destination is confirmed. Even a
     * cancelled keyboard therefore costs no 128-song list. */
    if (bulk) {
        group = calloc(1, sizeof(*group));
        /* Keep this source independent of the destination filename. */
        if (group) {
            group->kind = source_kind;
            strcpy(group->path, song);
        }
    }
    /* If allocation failed or the worker is unavailable, nobody else
     * owns the new path. free(NULL) also handles the deletion case. */
    const MusicFolder *queue = edit == PLAYLIST_COPY || edit == PLAYLIST_REPLACE
                               ? folder_queue_current() : NULL;
    /* No list can be reused while this modal waits for the reply. */
    const char *single = song[0] && !bulk ? song : NULL;
    PlaylistRequest request = {.kind = edit, .path = path, .song = single,
                               .queue = queue, .group = group, .row = occurrence};
    /* Use the confirmation time for a fresh draw. No other worker
     * shares this seed, even if the user later shuffles the RAM queue. */
    if (edit == PLAYLIST_SHUFFLE) request.seed = sceKernelGetSystemTimeLow();
    /* A rejected command has no worker to release its storage. */
    if (!path || (bulk && !group) || !file_worker_edit(request)) {
        free(group); /* An unsubmitted group has no allocated parent paths. */
        group = NULL;
        free(reserved);
        reserved = NULL;
        message = ui.list_failed;
        page = ERROR_MESSAGE;
        return;
    }
    page = WRITING;
}

/**
 * @brief Save a valid keyboard answer or explain what prevented it.
 *
 * Finish with an empty field to use the suggestion. A nonempty answer
 * supplies the entire name. The native keyboard can enter a slash, but
 * Jazz/Live would point inside another directory. Refuse it before the
 * worker sees a path. Cancelling never creates even the suggested file.
 */
static void accept_name(void) {
    /* A failed or cancelled dialog can still contain partial text. */
    if (keyboard.base.result != 0 || field.result == PSP_UTILITY_OSK_RESULT_CANCELLED) {
        page = CLOSED;
        return;
    }
    char candidate[NAME_LIMIT + 1]; /* One byte per supported character plus zero. */
    int n = 0; /* Count the letters already checked and copied. */
    /* The PSP supplies 16-bit characters. Stop at the first zero or
     * the maximum width, and reject a bad character before narrowing. */
    while (n < NAME_LIMIT && typed[n]) {
        unsigned int c = typed[n];
        /* Explain the card's punctuation rules separately from our
         * current limit to printable ASCII characters. */
        if (c < 32 || c > 126 || strchr("/\\:*\"?<>|", c)) {
            message = c < 32 || c > 126 ? ui.list_name_error : ui.list_forbidden;
            page = ERROR_MESSAGE;
            return;
        }
        candidate[n++] = (char)c;
    }
    candidate[n] = 0;
    /* Only a truly empty answer takes the suggestion. A string of
     * spaces should produce a warning instead of an unexpected file. */
    if (!n) {
        submit_edit(export_new ? PLAYLIST_COPY : PLAYLIST_CREATE, suggestion);
        return;
    }
    char *dot = strrchr(candidate, '.');
    /* Remove a familiar extension once so Jazz.m3u becomes Jazz.m3u8.
     * The difference between the pointers counts the remaining letters. */
    if (dot && (!strcasecmp(dot, ".m3u8") || !strcasecmp(dot, ".m3u"))) {
        n = dot - candidate;
        candidate[n] = 0;
    }
    /* Check zero first. A bare extension has no last letter to read.
     * A leading dot hides a file from discovery, and spaces or dots
     * at the edges make names ambiguous on a shared card. */
    if (!n || candidate[0] == '.' || candidate[0] == ' ' ||
        candidate[n - 1] == '.' || candidate[n - 1] == ' ') {
        message = ui.list_edges;
        page = ERROR_MESSAGE;
        return;
    }
    submit_edit(export_new ? PLAYLIST_COPY : PLAYLIST_CREATE, candidate);
}

/**
 * @brief Let the system draw after the player finishes using the GPU.
 *
 * The phone-style keyboard needs a turn every frame. Quit requests
 * shutdown. Wait for NONE before reading the result or reusing the
 * buffers, even if the keyboard already disappeared from the display.
 */
void playlist_menu_overlay(void) {
    /* Ordinary screens never call the system dialog service. */
    if (page != TYPING) return;
    int status = sceUtilityOskGetStatus();
    /* Start grace once when the keyboard is visible. An early close
     * must also release protection if no visible frame ever arrived. */
    if (starting_keyboard && status != PSP_UTILITY_DIALOG_INIT) {
        psp_status_guard(0, GUARD_KEYBOARD_READY);
        starting_keyboard = 0;
    }
    /* During initialization and shutdown just keep swapping frames. */
    if (status == PSP_UTILITY_DIALOG_VISIBLE) sceUtilityOskUpdate(1);
    /* The firmware asks us to start closing after acceptance or cancel. */
    else if (status == PSP_UTILITY_DIALOG_QUIT) sceUtilityOskShutdownStart();
    /* NONE releases the borrowed buffers. Main can inspect the name next frame. */
    else if (status == PSP_UTILITY_DIALOG_NONE) keyboard_done = 1;
}

/**
 * @brief Remember a song or folder before showing its available actions.
 *
 * Walk.m3u may list Eve/B.mp3 and Live/B.mp3. In a mix, each row owns
 * its actual parent directory. Ordinary albums share one path. Copy the
 * full name now so a queue ending during the menu cannot change our song.
 * @param listing Borrowed list on the main thread, needed only here.
 * @param source Saved mix index, -1 inside Now Playing, -2 in Browse or albums.
 * @param row Highlighted index, already checked by the list screen.
 * @return One for a new panel or error, zero if no choice is available yet.
 */
int playlist_menu_song(const MusicFolder *listing, int row, int source) {
    const MusicEntry *entry = &listing->entries[row];
    /* During startup the worker may still
     * be moving the names that will become the destination choices. */
    if (!collections_ready()) return 0;
    const char *parent = listing->parents[row] ? listing->parents[row] : listing->path;
    int bytes = snprintf(song, sizeof(song), "%s/%s", parent, entry->name);
    /* Never let a shortened path add a different file. */
    if (bytes < 0 || (size_t)bytes >= sizeof(song)) {
        message = ui.list_failed;
        page = ERROR_MESSAGE;
        return 1;
    }
    opened_list = source;
    occurrence = row - listing->directories; /* A shortcut may hide directory rows. */
    root_item = -1; /* A Browse folder has no catalog actions. */
    source_kind = entry->folder ? ALBUM_FOLDER : BROWSE_FOLDER;
    export_new = 0;
    picked = *entry; /* A queue can finish while the menu is open. */
    choice = 0;
    target = -1;
    page = ITEM_OPTIONS;
    return 1;
}

/**
 * @brief Keep input and the idle timer with the menu until it closes.
 *
 * For example, a long pause on Cancel must never fade to Now Playing.
 * @return One for every visible menu page, including keyboard shutdown.
 */
int playlist_menu_active(void) {
    return page != CLOSED;
}

/**
 * @brief Let the keyboard read its own buttons until it finishes closing.
 *
 * After the last keyboard frame the menu is still on TYPING for one
 * controller sample. Let main take that sample and discard the key that
 * closed the dialog before returning to the list.
 *
 * @return One while the system needs another frame, zero for player input.
 */
int playlist_menu_typing(void) {
    return page == TYPING && !keyboard_done;
}

/**
 * @brief Count eligible saved files or find one by its picker position.
 *
 * If A.m3u comes before B.m3u8, B is replacement choice zero even
 * though it is catalog row one. Count or resolve directly from the
 * published names without a second array of paths.
 * @param wanted Negative to count all M3U8 files, otherwise a valid choice.
 * @return Number of eligible files or the corresponding catalog index.
 */
static int destination_index(int wanted) {
    int count = 0;
    /* Only real saved mixes occupy the first part of the catalog.
     * Test the actual suffix, including names in nested folders. */
    for (int i = 0; i < collections.mixes; ++i) {
        /* A legacy M3U still accepts individual songs but not replacement. */
        if (strcasecmp(strrchr(collections_path(i), '.'), ".m3u8")) continue;
        /* Count mode uses -1, so this early return is lookup only. */
        if (count == wanted) return i;
        ++count;
    }
    /* The menu uses this count to keep all later lookups in bounds. */
    return count;
}

/* The 328-pixel menu has room for 16 label cells and 26 value cells.
 * [90,202) label | 7 px | [209,391) value, seven pixels per cell.
 * Each step may need three UTF-8 bytes in memory. Seven rows appear at
 * once. Stop at 128 stored lines even for long paths and comments. */
enum { INFO_WIDTH = 26, INFO_VISIBLE = 7 };
static struct { const char *label; char value[3 * INFO_WIDTH + 1]; } lines[128];
static int line_count; /* First free slot. The scroll position lives in choice. */

/**
 * @brief Save one field as short lines that fit the menu.
 *
 * A single 30-letter word fills 26 cells and continues with four below.
 * Only the first line says Title. A NULL value makes a section heading,
 * while an empty string means the recording supplied no such credit.
 *
 * @param label Borrowed label in the application dictionary.
 * @param value Temporary text to copy, or NULL for a section heading.
 */
static void add_line(const char *label, const char *value) {
    /* Leave missing credits out so the next useful field moves up. */
    if (value && !*value) return;
    size_t left = value ? strlen(value) : 0;
    /* Write a heading once, or advance by the cells we just copied.
     * Stop after the last piece or before an unexpected excess field. */
    while (line_count < (int)(sizeof(lines) / sizeof(lines[0]))) {
        /* Thirteen Japanese characters fill 26 cells but take 39 bytes.
         * Start the continuation at the next character, never in its middle. */
        size_t take = value ? music_prefix(value, INFO_WIDTH) : 0;
        /* Prefer the familiar word wrap for lines of single-byte text. */
        if (left > take && take == INFO_WIDTH) {
            /* Search backwards through the final seven cells only.
             * A long, unbroken filename still uses the full width. */
            for (size_t i = INFO_WIDTH; i >= 20; --i) {
                /* Keep spaces inside a line and omit only the separator. */
                if (value[i] == ' ') {
                    take = i;
                    break;
                }
            }
        }
        lines[line_count].label = label;
        snprintf(lines[line_count].value, sizeof(lines[0].value), "%.*s", (int)take, value ? value : "");
        ++line_count;
        /* A heading or a complete final piece needs no continuation. */
        if (left == take) break;
        label = NULL;
        size_t used = take + (value[take] == ' ');
        value += used;
        left -= used;
    }
}

/**
 * @brief Turn a finished file read into a page the listener can scroll.
 *
 * Suppose the music is playing from A while B is highlighted in a mix.
 * Every row below comes from B's private answer or its saved path. No
 * line borrows a temporary number string and no decoder needs to open.
 *
 * @param details Completed, readable worker result, borrowed during this call.
 */
static void prepare_info(const SongDetails *details) {
    const TrackInfo *track = &details->track;
    const SongProperties *data = &details->properties;
    const SongCredits *tags = &data->credits;
    char number[40]; /* The longest value combines ten digits, a unit and a rate mode. */
    line_count = 0;
    add_line(ui.music, NULL);
    add_line(ui.info_title, track->title);
    add_line(ui.info_artist, track->artist[0] ? track->artist : ui.unknown_artist);
    add_line(ui.info_album, track->album);
    add_line(ui.info_band, tags->album_artist);
    add_line(ui.info_track, tags->track);
    add_line(ui.info_disc, tags->disc);
    add_line(ui.info_date, tags->date);
    add_line(ui.info_genre, tags->genre);
    add_line(ui.info_composer, tags->composer);
    add_line(ui.info_comment, tags->comment);
    /* A missing length does not mean a zero-second song. */
    if (track->duration) {
        snprintf(number, sizeof(number), "%02u:%02u", track->duration / 60, track->duration % 60);
        add_line(ui.info_duration, number);
    }
    add_line(ui.info_audio, NULL);
    /* An index names the actual codec, including profiles sharing a
     * suffix. For example both AAC-LC and HE-AAC can be stored in M4A. */
    static const char *const names[] = {
        [AUDIO_UNKNOWN] = ui.info_unknown, [AUDIO_CONTAINER] = ui.info_unknown,
        [AUDIO_MP3] = ui.info_mp3, [AUDIO_FLAC] = ui.info_flac, [AUDIO_WAV] = ui.info_wave,
        [AUDIO_WMA] = ui.info_wma, [AUDIO_AAC] = ui.info_aac, [AUDIO_ADTS] = ui.info_aac,
        [AUDIO_AAC_MAIN] = ui.info_main,
        [AUDIO_AAC_LTP] = ui.info_ltp, [AUDIO_AAC_LD] = ui.info_ld,
        [AUDIO_AAC_ELD] = ui.info_eld, [AUDIO_XHE] = ui.info_xhe,
        /* A shorter packet changes timing within the same profile. */
        [AUDIO_AAC_LD_480] = ui.info_ld, [AUDIO_AAC_ELD_480] = ui.info_eld,
        /* Song information has space to spell out the treble tool. */
        [AUDIO_AAC_ELD_SBR] = ui.info_eld_sbr, [AUDIO_AAC_ELD_SBR_480] = ui.info_eld_sbr,
        [AUDIO_AAC_ER_LTP] = ui.info_er_ltp, [AUDIO_AAC_ER_LTP_VCB] = ui.info_er_ltp,
        [AUDIO_AAC_SSR] = ui.info_ssr,
        [AUDIO_AAC_SCL] = ui.info_scl, [AUDIO_AAC_ER_SCL] = ui.info_er_scl,
        [AUDIO_AAC_ER_LC] = ui.info_er, [AUDIO_AAC_ER_VCB] = ui.info_er,
        [AUDIO_HE1] = ui.info_he1, [AUDIO_HE2] = ui.info_he2, [AUDIO_AT1] = ui.info_at1,
        [AUDIO_AT3] = ui.info_at3, [AUDIO_AT3PLUS] = ui.info_plus, [AUDIO_OPUS] = ui.info_opus,
        [AUDIO_AT3_LP4] = ui.info_lp4, [AUDIO_AT3_105] = ui.info_at3_105,
        [AUDIO_AT3_LP2] = ui.info_lp2,
        [AUDIO_VORBIS] = ui.info_vorbis, [AUDIO_AC3] = ui.info_ac3, [AUDIO_EAC3] = ui.info_eac3,
        [AUDIO_DTS] = ui.codec_dts, [AUDIO_ALAC] = ui.codec_alac, [AUDIO_TTA] = ui.codec_tta,
        [AUDIO_WV] = ui.info_wv, [AUDIO_MPC] = ui.info_mpc, [AUDIO_APE] = ui.codec_ape,
        [AUDIO_WMAPRO] = ui.info_wmap, [AUDIO_WMAVOICE] = ui.info_wmav, [AUDIO_WMA1] = ui.info_wma1,
        [AUDIO_MP1] = ui.codec_mp1, [AUDIO_MP2] = ui.codec_mp2, [AUDIO_MLP] = ui.codec_mlp,
        [AUDIO_TRUEHD] = ui.info_thd,
        /* Precision and decoder appear separately below the PCM label. */
        [AUDIO_WAV_FFMPEG] = ui.info_wave,
        /* Song information also works on a row we cannot play. */
        [AUDIO_UNSUPPORTED] = ui.unsupported
    };
    AudioFormat codec = track->format;
    /* A rejected 96 kHz FLAC is still a FLAC. Recover that name from
     * the path without opening the file again. For AIFF, which has no
     * reader at all, show its extension and leave the filename below. */
    if (codec == AUDIO_UNSUPPORTED) {
        AudioFormat type = audio_format(song);
        const char *dot = strrchr(song, '.'); /* Borrowed through add_line. */
        add_line(ui.info_codec, type == AUDIO_UNSUPPORTED && dot ? dot + 1 : names[type]);
        add_line(ui.info_decoder, ui.unsupported);
    } else {
        /* Supported AAC variants share extensions. Preserve the actual profile. */
        add_line(ui.info_codec, names[codec]);
    }
    /* A codec can have several wrappers. Prefer the parsed file marker
     * over the filename where the reader can distinguish them. */
    const char *container = NULL;
    /* Use one wrapper per codec family, with no default guess. */
    switch (codec) {
        case AUDIO_VORBIS: case AUDIO_OPUS: container = data->matroska ? ui.info_mkv : ui.info_ogg; break;
        /* The same Main, LTP and HE profiles can travel inside a standalone
         * ADTS file or an MP4. The profile alone cannot name the wrapper. */
        case AUDIO_AAC_MAIN: case AUDIO_AAC_LTP: case AUDIO_HE1: case AUDIO_HE2:
            container = audio_format(song) == AUDIO_ADTS ? ui.info_adts : ui.info_mp4;
            break;
        case AUDIO_AAC: case AUDIO_AAC_SSR:
        case AUDIO_AAC_ER_LC: case AUDIO_AAC_ER_VCB:
        case AUDIO_AAC_ER_LTP: case AUDIO_AAC_ER_LTP_VCB:
        case AUDIO_AAC_LD: case AUDIO_AAC_ELD: case AUDIO_XHE:
        /* FDK also handles the short packets in the same module. */
        case AUDIO_AAC_LD_480: case AUDIO_AAC_ELD_480:
        /* The extra instructions still live inside MPEG-4 audio. */
        case AUDIO_AAC_ELD_SBR: case AUDIO_AAC_ELD_SBR_480:
        case AUDIO_AAC_SCL: case AUDIO_AAC_ER_SCL: case AUDIO_ALAC: container = ui.info_mp4; break;
        case AUDIO_WMA: case AUDIO_WMAPRO: case AUDIO_WMAVOICE: case AUDIO_WMA1: container = ui.info_asf; break;
        case AUDIO_AT3: case AUDIO_AT3PLUS:
        case AUDIO_AT3_LP4: case AUDIO_AT3_105: case AUDIO_AT3_LP2:
            /* The file keeps its original extension in a playlist. */
            container = !strcasecmp(strrchr(song, '.'), ".at3") ? ui.info_riff : ui.info_oma;
            break;
        case AUDIO_AT1: container = ui.info_aea; break;
        case AUDIO_WAV: case AUDIO_WAV_FFMPEG: container = ui.info_riff; break;
        case AUDIO_ADTS: container = ui.info_adts; break;
        /* MP3 packets can live directly in a file. The codec already
         * names that stream. Unrecognized wrappers also stay blank. */
        default: break;
    }
    /* Spend a line only when the wrapper tells us something extra.
     * A Vorbis recording, for example, can use Ogg or Matroska. */
    if (container) add_line(ui.info_container, container);
    /* Opus stores its input rate separately from the playback clock. */
    if (track->rate) {
        snprintf(number, sizeof(number), "%u %s", track->rate, ui.info_hz);
        add_line(ui.info_rate, number);
    }
    /* Lossy audio has no stored PCM depth to display. */
    if (data->bits) {
        snprintf(number, sizeof(number), "%u %s", data->bits, ui.info_depth);
        add_line(ui.info_bits, number);
    }
    /* A mono output alone cannot prove the source has only one channel. */
    if (data->channels) {
        snprintf(number, sizeof(number), "%u", data->channels);
        add_line(ui.info_channels, number);
    }
    /* A tilde distinguishes a file-size or packet estimate from
     * an encoder's explicit constant or variable rate declaration. */
    if (data->kbps) {
        const char *mode = data->mode == RATE_CONSTANT ? ui.info_constant :
                           data->mode == RATE_VARIABLE ? ui.info_variable : "";
        /* LP4 has 66.15 kb/s. Keep the full 104.7375 for a 304-byte
         * packet too. The dictionary supplies the decimal separator. */
        if (data->kbps_fraction) {
            char fraction[5]; /* Four digits and the string terminator. */
            snprintf(fraction, sizeof(fraction), "%04u", data->kbps_fraction % 10000);
            /* Walk left over trailing zeroes only. Stop at the first
             * significant digit, so 1500 becomes 15 and 0001 stays 0001. */
            for (int i = 3; i > 0 && fraction[i] == '0'; --i) fraction[i] = '\0';
            snprintf(number, sizeof(number), "%u%s%s %s %s", data->kbps, ui.info_decimal,
                     fraction, ui.info_speed, mode);
        } else {
            /* Keep the original whole-number display and estimate mark
             * for files whose finer precision is unknown. */
            snprintf(number, sizeof(number), "%s%u %s %s", data->mode == RATE_ESTIMATE ? "~" : "",
                     data->kbps, ui.info_speed, mode);
        }
        add_line(ui.info_bitrate, number);
    }
    /* Use the same dispatch as the CPU and FFmpeg badges. PCM needs no decoder. */
    if (codec != AUDIO_UNKNOWN && codec != AUDIO_CONTAINER && codec != AUDIO_UNSUPPORTED)
        add_line(ui.info_decoder, codec == AUDIO_WAV ? ui.info_pcm :
                 audio_uses_ffmpeg(codec) ? ui.info_ffmpeg :
                 song_uses_cpu(codec) ? ui.info_software : ui.info_native);
    add_line(ui.info_file, NULL);
    /* An unsupported file size leaves the name and directory available. */
    if (data->bytes) {
        snprintf(number, sizeof(number), "%u %s", data->bytes, ui.info_bytes);
        add_line(ui.info_size, number);
    }
    /* The worker checked for a slash. Split the name from the path here. */
    char *slash = strrchr(song, '/');
    /* The longest two-byte filename may grow to three bytes per
     * character. Make a temporary display copy and leave song untouched. */
    char display[sizeof(song) * 2];
    music_filename(display, sizeof(display), slash + 1, strlen(slash + 1));
    add_line(ui.info_name, display);
    music_filename(display, sizeof(display), song, slash - song);
    add_line(ui.info_path, display);
}

/**
 * @brief Build the first level of START commands for input and drawing.
 *
 * On a song in Browse the rows are Add, Information and Exit. A saved
 * list also permits Remove, moving Exit down one place. Using this same
 * list for the cursor and the picture prevents a hidden Exit command
 * from taking the place of an optional action.
 * @param[out] rows Six slots for borrowed dictionary strings. The longest
 *                   menu has Shuffle, Repeat, Save, Replace, Create, Exit.
 * @return Number of choices, or zero on a deeper page with its own rules.
 */
static int context_rows(const char **rows) {
    int count = 0; /* Next free slot in the caller's temporary array. */
    if (page == ITEM_OPTIONS || page == OPTIONS) {
        /* Even an empty library still offers creation on its root. */
        if (page == ITEM_OPTIONS || root_item >= 0) rows[count++] = ui.add_to_list;
        /* Membership comes from the open list, never a library search. */
        if (page == ITEM_OPTIONS && opened_list >= -1) rows[count++] = ui.remove_song;
        /* Folders offer bulk actions only. Song information reads one file. */
        if (page == ITEM_OPTIONS && !picked.folder) rows[count++] = ui.song_info;
        /* Only the root needs a separate empty Create command. */
        if (page == OPTIONS) rows[count++] = ui.create_list;
        /* Albums never offer an operation that changes their order. */
        if (target >= 0) {
            rows[count++] = ui.shuffle;
            rows[count++] = ui.delete_list;
        }
    } else if (page == QUEUE_OPTIONS) {
        /* The special shortcut saves its independent order instead of adding itself. */
        rows[SHUFFLE_ROW] = ui.shuffle;
        rows[LOOP_ROW] = ui.repeat;
        count = SAVE_ROW; /* Two actions on the player itself. */
        /* Explicit file commands stay on the Playlist shortcut. */
        if (app_state.active_screen == PLAYLIST) {
            rows[count++] = ui.save_new;
            /* Do not offer an empty replacement picker. */
            if (destinations) rows[count++] = ui.save_existing;
            rows[count++] = ui.create_list;
        }
    } else if (page != EXIT_ONLY) {
        /* A picker or confirmation must never acquire another Exit. */
        return 0;
    }
    rows[count++] = ui.exit;
    return count; /* The last valid index is one less than this number. */
}

/**
 * @brief Ask for one more press before saving and leaving YAPMP.
 *
 * Settings has no panel open, so Back restores CLOSED. From a START
 * menu remember its highlighted Exit row too. Nothing touches the song
 * or the Memory Stick until a fresh Confirm reaches the new page.
 */
void playlist_menu_exit(void) {
    exit_parent = page;
    exit_choice = choice;
    page = CONFIRM_EXIT;
    choice = 0; /* The only selectable row is Exit. */
}

/**
 * @brief Route a press to one choice, without applying it twice.
 *
 * START on a song shows Add to playlist. Cross opens the destinations.
 * A second Cross adds once. Circle from that picker goes back one level.
 * A saved list also offers Create, Shuffle and Delete. Both permanent
 * changes start on Cancel. Never use one key press for both selection and confirmation.
 * @param actions One controller reading, or zero between key presses.
 * @param active Nonzero while a button is held or just released.
 * @param row Root index, -1 for a queue, or MENU_NO_ITEM on a tab without a selection.
 * @return One when main should draw again, zero when nothing changed.
 */
int playlist_menu_update(unsigned int actions, int row, int active) {
    /* The PSP keyboard reads the physical buttons itself. Give it a
     * quiet first frame so the Cross that chose Create cannot also
     * type a digit. A held key has no new action but is still active. */
    if (page == WAIT_RELEASE) {
        /* Keep showing the selected command until the controller settles. */
        if (active) return 0;
        open_keyboard();
        return 1;
    }
    /* Main resumes input only after the firmware releases the field.
     * A finishing key must never also open a song on the list underneath. */
    if (page == TYPING && keyboard_done) {
        keyboard_done = 0;
        accept_name();
        return 1;
    }
    /* Information is read-only. Back works even while the file is
     * opening. START dismisses both levels. Neither action edits a list. */
    if (page == READING_INFO || page == SONG_INFO) {
        /* Return to the same item command after scrolling any distance. */
        if (actions & (ACTION_BACK | ACTION_CONTEXT)) {
            page = actions & ACTION_CONTEXT ? CLOSED : ITEM_OPTIONS;
            choice = 1 + (opened_list >= -1);
            return 1;
        }
        /* Check on quiet frames too. The listener need not press a key
         * to replace Loading with the finished page or a read error. */
        if (page == READING_INFO) {
            const SongDetails *answer = file_worker_information();
            /* Until DONE the worker may still be writing these fields. */
            if (!answer) return 0;
            /* Never present a failed open as the previous file's tags. */
            if (!answer->opened) {
                page = ERROR_MESSAGE;
                message = ui.info_error;
            } else {
                /* The first visible line is the Music heading. */
                prepare_info(answer);
                page = SONG_INFO;
                choice = 0;
            }
            return 1;
        }
        int before = choice;
        /* A panel with 17 lines and 7 visible has 11 possible starting
         * lines. Wrap between 0 and 10 to avoid a half-empty last page. */
        choice = controls_list_row(actions, choice, 0, line_count - INFO_VISIBLE + 1);
        return before != choice;
    }
    /* No action can release a borrowed filename early. */
    if (page == WRITING || !actions) return 0;
    /* Capture the actual saved row once. The shortcut and every album
     * deliberately use -1, so neither can ever reach the remove call. */
    if (page == CLOSED) {
        song[0] = 0; /* A root creation must never reuse the previous song. */
        root_item = row >= 0 && row < collections.count ? row : -1;
        target = root_item >= 0 && row < collections.mixes ? row : -1;
        export_new = 0;
        /* A shortcut has its own save actions. Keep ordinary creation
         * available even when no destination file exists yet. */
        /* An empty player has no playlist commands. An empty Playlist
         * tab still permits Create even if its cursor is also -1. */
        if (row == MENU_NO_ITEM || (app_state.active_screen == AUDIO_PLAYER && !folder_queue_current()))
            page = EXIT_ONLY;
        else {
            /* A queue can be opened from the player or its shortcut. */
            page = row == -1 && folder_queue_current() ? QUEUE_OPTIONS : OPTIONS;
        }
        /* Count once so each direction has a stable last choice. */
        if (page == QUEUE_OPTIONS && app_state.active_screen == PLAYLIST)
            destinations = destination_index(-1);
        choice = 0;
        return 1;
    }
    /* START dismisses the whole menu. Back goes up one level from
     * a destination picker, with the original action still highlighted. */
    if (actions & (ACTION_BACK | ACTION_CONTEXT)) {
        /* Only a fresh Back should return to an action, never execute it. */
        if ((actions & ACTION_BACK) && page == CONFIRM_EXIT) {
            page = exit_parent;
            choice = exit_choice;
        } else if ((actions & ACTION_BACK) && page == PICK) {
            /* Go back to Add on the original folder or song. */
            page = root_item >= 0 ? OPTIONS : ITEM_OPTIONS;
            choice = 0;
        } else if ((actions & ACTION_BACK) && page == REPEAT_OPTIONS) {
            /* The highlighted mode was only a preview. Return to Repeat
             * in the same menu, even when opened through Playlist. */
            page = QUEUE_OPTIONS;
            choice = LOOP_ROW;
        } else if ((actions & ACTION_BACK) && page == DESTINATION) {
            /* Return to the same command below Shuffle, Loop and Save As. */
            page = QUEUE_OPTIONS;
            choice = REPLACE_ROW;
        } else {
            /* A confirmation or an ordinary menu closes without a write. */
            page = CLOSED;
        }
        return 1;
    }
    /* Keep just six pointers on this turn's stack. On deeper pages
     * context_rows returns zero and their own input rules take over. */
    const char *commands[6];
    int count = context_rows(commands);
    /* Move within the rows on this page only. A simultaneous Cross
     * cannot also approve the action under the new highlight. */
    if (actions & (ACTION_UP | ACTION_DOWN)) {
        int before = choice;
        int last = 0; /* Single action or message. Choices count from zero. */
        /* The first page always ends with Exit. */
        if (count) last = count - 1;
        /* A queue adds a first choice before the files and Create. */
        else if (page == PICK) last = collections.mixes + queue_row;
        /* This picker lists existing M3U8 files only. */
        else if (page == DESTINATION) last = destinations - 1;
        /* The three cursor rows use the exact order in RepeatMode. */
        else if (page == REPEAT_OPTIONS) last = REPEAT_ONE;
        /* Every destructive operation offers Cancel and one action. */
        else if (page == REPLACE_LIST || page == DELETE_LIST || page == SHUFFLE_LIST) last = 1;
        /* The helper takes an exclusive end. A lone confirmation has
         * last equal to zero, so holding either arrow leaves it alone. */
        choice = controls_list_row(actions, choice, 0, last + 1);
        return choice != before;
    }
    /* Shoulders, transport keys and Right cannot confirm an edit. */
    if (actions != ACTION_CONFIRM) return 0;
    /* controls_read reports a new press only after release. Holding
     * Cross on the first Exit cannot also accept this confirmation. */
    if (page == CONFIRM_EXIT) {
        psp_request_exit();
        return 1; /* Main will leave its loop before drawing again. */
    }
    /* Handle Exit before any shorter menu interprets this index as
     * Remove, Delete or another command that happens to be absent. */
    if (count && choice == count - 1) {
        playlist_menu_exit();
        return 1;
    }
    /* Acknowledge an error without issuing the failed operation again. */
    if (page == ERROR_MESSAGE) {
        page = CLOSED;
        return 1;
    }
    /* Add comes first, then Remove only in editable lists. Information
     * precedes Exit on a song and is never offered for a whole directory. */
    if (page == ITEM_OPTIONS && !picked.folder && choice == 1 + (opened_list >= -1)) {
        page = file_worker_inspect(song) ? READING_INFO : ERROR_MESSAGE;
        message = ui.info_error;
        return 1;
    }
    /* Remove acts on this open list alone. In particular a shortcut
     * named Walk never writes to the saved file Walk.m3u8. */
    if (page == ITEM_OPTIONS && choice == 1) {
        /* A saved list must be reread by occurrence before replacement. */
        if (opened_list >= 0) {
            target = opened_list;
            submit_edit(PLAYLIST_REMOVE, NULL);
            return 1;
        }
        int result = folder_queue_remove(occurrence);
        /* A finished queue or low RAM leaves no safe change to make. */
        if (!result) {
            message = ui.list_failed;
            page = ERROR_MESSAGE;
            return 1;
        }
        /* No successor remains. Match the natural end of a queue. */
        if (result == 2) {
            mp3_stop();
            folder_queue_clear();
            file_browser_queue_ended();
        } else {
            /* The cursor must fit even if the last visible row vanished. */
            file_browser_sync_queue();
        }
        session_remember();
        page = CLOSED;
        return 1;
    }
    /* The first press chooses Add. A second deliberate press will
     * choose a destination. Freeze the optional queue row only now. */
    if (page == ITEM_OPTIONS || (page == OPTIONS && root_item >= 0 && !choice)) {
        /* A catalog row uses its published path. Browse already copied
         * the selected item when the listener opened its action menu. */
        if (page == OPTIONS) {
            strcpy(song, collections_path(root_item));
            source_kind = target >= 0 ? CUSTOM_LIST : ALBUM_FOLDER;
        }
        queue_row = folder_queue_current() != NULL;
        page = PICK;
        return 1;
    }
    /* Both entrances refer to the live queue. Keep the same guard on
     * the Repeat picker because the last song may end while it is open. */
    if (page == QUEUE_OPTIONS || page == REPEAT_OPTIONS) {
        /* A natural ending may have cleared the queue behind this panel.
         * Never pass a stale choice to an empty player or a keyboard. */
        if (!folder_queue_current()) {
            page = CLOSED;
            return 1;
        }
        /* No decoder command is needed. A repeat changes only the next
         * natural ending. A shuffle moves the current song to row one. */
        if (page == REPEAT_OPTIONS || choice <= LOOP_ROW) {
            /* Both menus start the cursor on the active mode. This press
             * opens the picker, so it must not also apply the selection. */
            if (page == QUEUE_OPTIONS && choice == LOOP_ROW) {
                page = REPEAT_OPTIONS;
                choice = app_state.repeat;
                return 1;
            }
            /* Cursor bounds above restrict the conversion to the three
             * modes. The current decoder keeps running through the edit. */
            if (page == REPEAT_OPTIONS) {
                app_state.repeat = (RepeatMode)choice;
            } else if (app_state.queue.count < 2 || !folder_queue_shuffle(sceKernelGetSystemTimeLow())) {
                /* A missing private copy leaves the old order in use. */
                message = app_state.queue.count < 2 ? ui.shuffle_short : ui.list_failed;
                page = ERROR_MESSAGE;
                return 1;
            } else {
                /* A shortcut open behind Now Playing must follow the new row. */
                file_browser_sync_queue();
            }
            /* Remember this edit even when the restored song is silent.
             * Only a normal application exit writes its bookmark. */
            session_remember();
            page = CLOSED;
            return 1;
        }
        /* Keep selection and destructive confirmation on separate presses. */
        if (destinations && choice == REPLACE_ROW) {
            choice = 0;
            page = DESTINATION;
            return 1;
        }
        export_new = choice == SAVE_ROW;
        suggest_name();
        page = WAIT_RELEASE;
        return 0;
    }
    /* Remember the exact file before resetting the highlight to Cancel. */
    if (page == DESTINATION) {
        target = destination_index(choice);
        choice = 0;
        page = REPLACE_LIST;
        return 1;
    }
    /* Cancel returns to the list without opening any file. */
    if (page == REPLACE_LIST || page == SHUFFLE_LIST) {
        /* Only moving off Cancel allows a write. Shuffle reads the named
         * file itself. Replace takes a copy of the independent queue. */
        if (choice) submit_edit(page == SHUFFLE_LIST ? PLAYLIST_SHUFFLE : PLAYLIST_REPLACE, NULL);
        else {
            /* Cancel closes the panel without reserving a name. */
            page = CLOSED;
        }
        return 1;
    }
    /* This choice always edits the playing copy, even if the songs
     * originally came from one of the saved files shown just below. */
    if (page == PICK && queue_row && !choice) {
        /* The worker must first collect a group's songs. A single song
         * already has everything needed for the immediate RAM edit. */
        if (source_kind != BROWSE_FOLDER) {
            submit_edit(PLAYLIST_EXTEND, NULL);
            return 1;
        }
        int result = folder_queue_add_local(song, &picked);
        /* Remember the edited order even on a silent startup. The
         * session will write only when the listener exits normally. */
        if (result == 1) {
            file_browser_sync_queue();
            session_remember();
            page = CLOSED;
        } else {
            /* The queue may have ended or run out of room. */
            message = result == -3 ? ui.list_full : ui.list_failed;
            page = ERROR_MESSAGE;
        }
        return 1;
    }
    /* Subtracting the optional shortcut maps display row 1 back to
     * mix zero. Only the last row falls through to the keyboard. */
    if (page == PICK && choice - queue_row < collections.mixes) {
        target = choice - queue_row;
        submit_edit(PLAYLIST_APPEND, NULL);
        return 1;
    }
    /* The last destination creates a populated mix. A root Create
     * always starts empty, even after backing out of a group picker. */
    if (page == OPTIONS || page == PICK) {
        /* Only saved files have a third or fourth action. Clear any
         * previous Add source and start the confirmation on Cancel. */
        if (page == OPTIONS && target >= 0 && choice >= 2) {
            song[0] = 0;
            page = choice == 2 ? SHUFFLE_LIST : DELETE_LIST;
            choice = 0;
            return 1;
        }
        /* Clear a previous source for empty creation. Otherwise retain
         * its name, but release the old destination index. */
        if (page == OPTIONS) song[0] = 0;
        target = -1;
        suggest_name();
        page = WAIT_RELEASE;
        return 0;
    }
    /* A second Cross on Cancel does nothing to the card. Only a
     * deliberate move to Delete allows us to submit the captured row. */
    if (page == DELETE_LIST && choice) submit_edit(PLAYLIST_DELETE, NULL);
    else {
        /* This also releases the input lock on an ordinary cancellation. */
        page = CLOSED;
    }
    return 1;
}

/**
 * @brief Give main the correct highlight once a card operation finishes.
 *
 * An addition leaves all names in place. A failed creation releases
 * only the proposed path. The existing catalog still owns all its names.
 * A successful creation transfers
 * that allocation to the catalog, so no new allocation can fail here.
 * @param result One for success or the worker's negative error.
 * @param row Highlight to keep on failure.
 * @return New visible item or -1 after removing the final row.
 */
int playlist_menu_finish(int result, int row) {
    /* The worker has released the group. A successful RAM addition
     * takes ownership only of the transferred parent strings. */
    if (operation == PLAYLIST_EXTEND && result == 1) {
        result = folder_queue_extend(group);
        /* Remember only a complete transfer, never a half-filled queue. */
        if (result == 1) {
            file_browser_sync_queue();
            session_remember();
        }
    }
    /* Release temporary rows after both successful and failed scans. */
    if (group) {
        /* Every owned directory is freed once. Transferred slots are NULL. */
        for (int i = 0; i < group->count; ++i) free(group->parents[i]);
        free(group);
        group = NULL;
    }
    /* No catalog name changed when the destination was Now Playing. */
    if (operation == PLAYLIST_EXTEND && result == 1) {
        page = CLOSED;
        return row;
    }
    /* The worker closed the file before handing the path back to us. */
    if (result == 1) {
        /* Reopen only a matching saved list. Its scan uses a different
         * slot if the original rows still supply Now Playing. */
        if (operation == PLAYLIST_APPEND || operation == PLAYLIST_REPLACE ||
            operation == PLAYLIST_REMOVE || operation == PLAYLIST_SHUFFLE) {
            file_browser_refresh_mix(collections_path(target));
        } else {
            /* Creation or deletion moves names. Inserting at 0 moves
             * album 2 to 3. Preserve the shortcut's special index -1. */
            int changed = collections_commit(reserved, target);
            row = song[0] ? row + (changed <= row) : changed;
        }
        page = CLOSED;
    } else {
        /* A collision deserves a more useful message than a card failure. */
        free(reserved);
        message = result == -5 ? ui.shuffle_short : result == -4 ? ui.empty_folder : result == -3 ? ui.list_full :
                  result == -2 ? ui.list_duplicate : ui.list_failed;
        page = ERROR_MESSAGE;
    }
    reserved = NULL;
    return row;
}

/**
 * @brief Draw the current menu over the player or a list using the theme strips.
 *
 * The listener should still recognize the highlighted album behind the
 * panel. The theme chooses how much to dim it. The GPU then draws
 * a header, optional details, up to six choices and a footer from one
 * permanent sheet. If it is missing, use the original solid colors.
 * A seventh choice scrolls into the sixth slot when selected.
 * A queue menu has two commands on the player itself. On the shortcut
 * its save commands follow in the same panel, without moving the icons.
 * Draw the filename from the original path even when its extension was
 * hidden on the list. Shortening the caption never changes a file operation.
 */
void playlist_menu_render(void) {
    /* The native keyboard supplies its own foreground. */
    if (page == CLOSED || page == TYPING) return;
    unsigned int ink = theme_colors[COLOR_BROWSE_INK];
    unsigned int muted = theme_colors[COLOR_BROWSE_MUTED];
    unsigned int blue = theme_colors[COLOR_BROWSE_ACCENT];
    unsigned int paper = theme_colors[COLOR_PLAYER_EMPTY];
    unsigned int selected = theme_colors[COLOR_BROWSE_SELECTED];
    const char *title = page == ERROR_MESSAGE && message == ui.info_error ? ui.song_info : ui.options;
    enum { VISIBLE = 6 }; /* 56 + 6 x 24 = 200 of 272 pixels. */
    const char *rows[VISIBLE] = {ui.create_list, ui.delete_list};
    char labels[VISIBLE][41]; /* 40 cells x 7 pixels fit the 288-pixel text area. */
    int first = 0; /* Absolute index of the first visible choice. */
    int count = target < 0 ? 1 : 2;
    char caption[44] = ""; /* 43 seven-pixel cells fit inside the 328-pixel panel. */
    const char *note = NULL;
    /* Use exactly the choices that the cursor can reach. Even an
     * empty player can open a one-line menu without a queue. */
    int commands = context_rows(rows);
    /* A positive count identifies a first-level menu. */
    if (commands) {
        count = commands;
        /* Use the title of the screen that supplied these commands. */
        if (page == ITEM_OPTIONS && !picked.folder) title = ui.song_options;
        /* Both queue shortcuts use the Now Playing title. */
        else if (page == QUEUE_OPTIONS) title = ui.now_playing;
        /* Exit alone needs a title that also works in Settings. */
        else if (page == EXIT_ONLY) title = ui.menu;
    } else if (page == CONFIRM_EXIT) {
        /* The footer already shows Back. Only Exit needs a row. */
        title = ui.exit_question;
        rows[0] = ui.exit;
        count = 1;
    } else if (page == REPEAT_OPTIONS) {
        /* Using the mode as the row index keeps the two menus identical.
         * For example, the third line at index 2 always repeats one song. */
        title = ui.repeat;
        rows[REPEAT_OFF] = ui.loop_off;
        rows[REPEAT_PLAYLIST] = ui.loop_on;
        rows[REPEAT_ONE] = ui.loop_one;
        count = REPEAT_ONE + 1;
    } else if (page == PICK || page == DESTINATION) {
        /* Both pickers share the scrolling panel, but only one adds a song. */
        title = page == PICK ? ui.add_to_list : ui.save_existing;
        count = page == PICK ? queue_row + collections.mixes + 1 : destinations;
        /* The last visible choice has offset five. Choice six needs first one. */
        if (count > VISIBLE) count = VISIBLE;
        /* Only scroll once the selection would fall below the last slot. */
        if (choice >= VISIBLE) first = choice - VISIBLE + 1;
        /* Borrow only the names visible in this frame. No reads from the card. */
        for (int i = 0; i < count; ++i) {
            int index = page == PICK ? first + i - queue_row : destination_index(first + i);
            /* A negative index is the single shortcut above all names. */
            if (index < 0) {
                rows[i] = ui.now_playing;
                continue;
            }
            /* Create has no path to look up in the catalog. */
            if (index == collections.mixes) {
                rows[i] = ui.create_list;
                continue;
            }
            const char *file = strrchr(collections_path(index), '/') + 1;
            size_t length = strlen(file);
            /* Keep the suffix even when a long stem needs shortening. */
            if (length > 40) snprintf(labels[i], sizeof(labels[i]), "%.18s...%s", file, file + length - 19);
            else {
                /* The full name and the final zero fit this row. */
                strcpy(labels[i], file);
            }
            rows[i] = labels[i];
        }
    } else if (page == DELETE_LIST || page == REPLACE_LIST || page == SHUFFLE_LIST) {
        /* Show the real suffix so Mix.m3u and Mix.m3u8 remain distinct. */
        title = page == REPLACE_LIST ? ui.replace_list : ui.delete_list;
        const char *file = strrchr(collections_path(target), '/') + 1;
        size_t length = strlen(file);
        /* Preserve both ends when a long filename exceeds the panel. */
        if (length > 43) snprintf(caption, sizeof(caption), "%.20s...%s", file, file + length - 20);
        else {
            /* The length check above also leaves room for the terminator. */
            strcpy(caption, file);
        }
        rows[0] = ui.cancel;
        rows[1] = page == REPLACE_LIST ? ui.replace_action : ui.delete_file;
        note = page == REPLACE_LIST ? ui.replace_note : ui.list_safe;
        /* A saved shuffle is permanent. Show the file and state that
         * the current playback order stays independent. */
        if (page == SHUFFLE_LIST) {
            title = ui.shuffle_list;
            rows[1] = ui.shuffle;
            note = ui.shuffle_note;
        }
    } else if (page == SONG_INFO || page == READING_INFO) {
        /* The information body has its own rows, independent of the six
         * choice pointers above. Loading uses one ordinary message strip. */
        title = ui.song_info;
        count = line_count < INFO_VISIBLE ? line_count : INFO_VISIBLE;
        /* A pending answer has no visible fields yet. */
        if (page == READING_INFO) {
            /* Never show stale lines while the worker is still busy. */
            count = 0;
            note = ui.loading;
        }
    } else if (page == ERROR_MESSAGE || page == WRITING) {
        /* There are no selectable rows while the worker owns the path. */
        count = 0;
        note = page == WRITING ? ui.list_busy : message;
    }
    /* Center at (240,136). The title uses 28 pixels, each optional
     * detail 24, each choice 24 and the key legend another 28.
     *
     *   x 76           90                       388        404
     *     +------------------------------------------------+
     *     | title                                          |
     *     | optional filename, then a separate note if any |
     *     | up to six choices or seven information lines                     |
     *     |   Cross choose              Circle back        |
     *     +------------------------------------------------+
     */
    int height = 56 + (caption[0] ? 24 : 0) + (note ? 24 : 0) + 24 * count;
    int top = (272 - height) / 2;
    /* The whole tab dims first. The smaller shadow starts two pixels
     * to the right and three below the panel. Each theme supplies both
     * the color and opacity for these two layers in its palette. */
    framebuffer_fill_rect(0, 0, 480, 272, theme_colors[COLOR_MENU_DIM]);
    framebuffer_fill_rect(78, top + 3, 328, height, theme_colors[COLOR_MENU_SHADOW]);
    /* The 328-pixel strips meet edge to edge. Only a missing menu
     * sheet needs a solid panel under the labels and a two-pixel rule. */
    int themed = framebuffer_background(BACKGROUND_MENU_HEADER, 76, top);
    if (!themed) {
        /* Keep the menu readable even with a missing or truncated sheet. */
        framebuffer_fill_rect(76, top, 328, height, paper);
        framebuffer_fill_rect(76, top, 328, 2, blue);
    }
    framebuffer_text(90, top + 11, title, ink);
    /* The range at the right tells the listener when more text follows. */
    if (page == SONG_INFO) {
        char range[24];
        snprintf(range, sizeof(range), "%d-%d/%d", choice + 1, choice + count, line_count);
        framebuffer_text(390 - 7 * (int)strlen(range), top + 11, range, muted);
    }
    int y = top + 28;
    /* Each optional line moves the next element down one line. */
    if (caption[0]) {
        /* Detail lines share a strip but keep their own text colors. */
        if (themed) framebuffer_background(BACKGROUND_MENU_DETAIL, 76, y);
        framebuffer_text(90, y + 5, caption, ink);
        y += 24;
    }
    /* This line reassures the listener about songs or reports an error. */
    if (note) {
        /* Detail lines share a strip but keep their own text colors. */
        if (themed) framebuffer_background(BACKGROUND_MENU_DETAIL, 76, y);
        framebuffer_text(90, y + 5, note, muted);
        y += 24;
    }
    /* Each choice occupies the same width. Highlight only the row
     * that a fresh Cross would activate on this page. */
    for (int i = 0; i < count; ++i) {
        /* A heading borrows the theme's detail strip. Each ordinary
         * line has a muted label and an ink value, with no highlight. */
        if (page == SONG_INFO) {
            int index = choice + i;
            int heading = !lines[index].value[0];
            /* With no theme sheet, keep the panel's paper underneath. */
            if (themed) framebuffer_background(heading ? BACKGROUND_MENU_DETAIL : BACKGROUND_MENU_NORMAL, 76, y);
            /* A wrapped value has its label only on the first line. */
            if (lines[index].label) framebuffer_text(90, y + 8, lines[index].label, heading ? blue : muted);
            framebuffer_music(209, y + 8, lines[index].value, INFO_WIDTH, ink, 0);
            y += 24;
            /* Do not index the six choice slots with the seventh line. */
            continue;
        }
        /* The normal and selected images can differ in every pixel. */
        if (themed) {
            ThemeBackground row = choice == first + i ? BACKGROUND_MENU_SELECTED : BACKGROUND_MENU_NORMAL;
            framebuffer_background(row, 76, y);
        } else if (choice == first + i) {
            /* The fallback panel already supplies all the unselected white rows. */
            framebuffer_fill_rect(84, y, 312, 24, blue);
        }
        framebuffer_text(90, y + 8, rows[i], choice == first + i ? selected : ink);
        y += 24;
    }
    /* The last 28 pixels sit behind the buttons even while saving. */
    if (themed) framebuffer_background(BACKGROUND_MENU_FOOTER, 76, y);
    /* Only advertise actions that can be taken immediately. */
    if (page == SONG_INFO) {
        framebuffer_button(NAV_UP, 100, y + 14);
        framebuffer_button(NAV_DOWN, 120, y + 14);
        framebuffer_text(137, y + 10, ui.info_scroll, muted);
    } else if (count) {
        /* Other pages offer Confirm when they have a choice. */
        framebuffer_button(NAV_CONFIRM, 102, y + 14);
        framebuffer_text(117, y + 10, ui.list_choose, muted);
    }
    /* The pending file operation cannot be cancelled halfway through. */
    if (page != WRITING) {
        framebuffer_button(NAV_BACK, 286, y + 14);
        framebuffer_text(301, y + 10, ui.back, muted);
    }
}
