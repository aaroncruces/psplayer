/**
 * @file music_folder.h
 * @brief Describe the rows you see when you open a music folder.
 *
 * Imagine a folder with one subfolder named Live and two songs named A.mp3
 * and B.mp3. Files shows three rows. In C we count from zero, so entries[0]
 * is Live, entries[1] is A and entries[2] is B. The count is 3 and
 * directories is 1. Because folders always come first, that 1 also tells the
 * player where the songs begin.
 *
 * A queue edited in RAM has a private copy. Saving that order to a
 * playlist never gives the file ownership of the playing rows.
 * The file thread fills one MusicFolder and then tells main that it is
 * ready. Choosing a song keeps the whole list available for Next and
 * Previous. While you browse elsewhere, the file thread fills a different
 * list so it cannot replace your playing order.
 */
#pragma once

/** Try the Memory Stick's MUSIC first. Some PSPs keep albums under PSP
 * instead. Browse uses the same two names to stop Circle at the music
 * folder, so it can never take the listener up to the game directories. */
#define MUSIC_ROOT "ms0:/MUSIC"
#define PSP_MUSIC_ROOT "ms0:/PSP/MUSIC"

/** Keep at most this many rows, including folders. Reserving the space up
 * front keeps a huge directory from using up memory. The first extra
 * matching item turns on the plus sign beside the count. */
#define FOLDER_CAPACITY 128
/** Bytes for one file or folder name. One byte has to hold the zero that
 * tells C where the name ends. */
#define TRACK_NAME_SIZE 256
/** Bytes for the directory path leading to a row. The song name and the
 * separating slash need their own space when we build a full filename. */
#define MUSIC_PATH_SIZE 1024

/** Save a copy of each name before the next directory read replaces it. */
typedef struct music_entry {
    char name[TRACK_NAME_SIZE]; /**< Name without the parent directory. */
    unsigned char format;       /**< Verified badge, one byte from the former folder flag. */
    /* A colon followed by 1 gives each flag one bit in the same byte.
     * Folder sorting and MONO can coexist without growing all 128 rows.
     * These fields live in memory only. No stored file depends on bit order. */
    unsigned char folder : 1;   /**< One for a directory, zero for a song. */
    unsigned char mono : 1;     /**< One when playback uses one channel in both ears. */
    unsigned short rate;        /**< 44100 or 48000 for a badge, zero otherwise. */
} MusicEntry;

/** The worker reports what happened. Browse chooses the words when it
 * draws, so switching languages also translates an existing error. */
typedef enum {
    FOLDER_OK, FOLDER_OPEN_ERROR, FOLDER_READ_ERROR, FOLDER_LONG_PATH
} FolderNotice;

/** The source decides whether to sort, hide directories or preserve file order. */
typedef enum folder_kind {
    BROWSE_FOLDER, /**< Include child directories before the songs. */
    ALBUM_FOLDER,  /**< List only this directory's songs. */
    CUSTOM_LIST,   /**< Read a local M3U or M3U8 when opening the list. */
    RAM_QUEUE      /**< Edited album order, saved only in the application session. */
} FolderKind;

typedef struct music_folder {
    FolderKind kind; /**< Identifies which tab requested the scan. */
    /* A mix can take song 1 from Jazz and song 2 from Piano. Only these
     * rows own strings. NULL means use the common folder path below. */
    char *parents[FOLDER_CAPACITY];
    char path[MUSIC_PATH_SIZE];         /**< Directory or full playlist filename. */
    MusicEntry entries[FOLDER_CAPACITY]; /**< Only the first count rows are live. */
    int count;                          /**< Rows retained, from 0 through 128. */
    int directories;                    /**< Index of the first song, or count. */
    int truncated;                      /**< Another matching entry existed. */
    FolderNotice notice;                /**< Zero on success, otherwise the failed step. */
} MusicFolder;
