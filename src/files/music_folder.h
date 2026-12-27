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
    unsigned char folder;       /**< One for a directory, zero for a song. */
    unsigned short rate;        /**< 44100 or 48000 for a badge, zero otherwise. */
} MusicEntry;

/** After sorting, directories is the first possible song index. The last
 * row is count minus one. */
typedef struct music_folder {
    char path[MUSIC_PATH_SIZE];         /**< Actual directory, including fallback. */
    MusicEntry entries[FOLDER_CAPACITY]; /**< Only the first count rows are live. */
    int count;                          /**< Rows retained, from 0 through 128. */
    int directories;                    /**< Index of the first song, or count. */
    int truncated;                      /**< Another matching entry existed. */
    const char *notice;                 /**< Borrowed error literal or NULL. */
} MusicFolder;
