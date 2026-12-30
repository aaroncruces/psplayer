/**
 * @file track_info.h
 * @brief Describe the information Now Playing can display about one song.
 *
 * A TrackInfo contains its own letters for the title, artist and album. Copy
 * it and you get another copy of those letters. The cover field holds only
 * an address. Two copies of TrackInfo still point at the same picture.
 *
 * On entering another album, use track_info_defaults() to retire the old
 * picture. Within one album leave the visible record alone while the file
 * thread calls track_info_load() on a separate record. Main accepts that
 * record only if the listener is still on that song.
 * MP3 playback prefers the TLEN tag. Without it, the file worker reads
 * a frame count from Info, Xing or VBRI. A file with neither keeps
 * duration zero so the player can show elapsed time without guessing.
 *
 * To inspect another song, use a separate TrackInfo and pass a writable
 * SongProperties as the last argument. This skips all artwork work.
 * Opening the details of song B cannot evict the cover of playing song A.
 * Show kbps_fraction as four decimal places after kbps, trimming trailing
 * zeroes. For example 66 and 1500 together mean 66.15 kilobits per second.
 */
#pragma once

#include "cover.h"
#include "audio_format.h"

/** Only the highlighted song being inspected has this extra record.
 * Numbers are zero when unknown. A lossy codec such as MP3 has no
 * stored PCM bit depth, even if the decoder outputs 16-bit samples. */
typedef struct song_properties {
    SongCredits credits; /**< Optional text from the file, independent of playback. */
    unsigned int bytes; /**< Whole file including pictures and tags. */
    unsigned int kbps; /**< Thousands of bits per second, excluding tags when known. */
    unsigned int kbps_fraction; /**< Ten-thousandths of a kb/s for exact ATRAC3 rates. */
    unsigned int bits; /**< Stored bits per sample for integer PCM or lossless audio. */
    unsigned int channels; /**< Verified file channels, before PSP output conversion. */
    enum { RATE_UNKNOWN, RATE_CONSTANT, RATE_VARIABLE, RATE_ESTIMATE } mode;
    int matroska; /**< Distinguish Matroska from Ogg carrying the same codec. */
} SongProperties;

/** Text fields have room for 95 bytes plus a terminating zero. */
typedef struct track_info {
    char title[96];              /**< TIT2, falling back to the filename. */
    char artist[96];             /**< Track artist, then TPE2, otherwise empty. */
    char album[96];              /**< TALB, falling back to the folder name. */
    AudioFormat format;          /**< Chooses the format badge and software decoder warning. */
    unsigned int rate;           /**< Source Hz for the badge, zero if unspecified. */
    unsigned int mono;           /**< One requests MONO even after leaving the song's folder. */
    unsigned int duration;       /**< Seconds from ID3 TLEN or a sample count, zero if unknown. */
    const TextureRegion *cover;  /**< Borrowed folder or MP3 picture. NULL while waiting or if no image loaded. */
} TrackInfo;

/**
 * @brief Show a useful name immediately, even before opening the song.
 *
 * Call when changing folders, after the graphics chip has finished using the
 * old picture. The new record has a filename, a folder name, an empty
 * artist, zero duration and no cover. The file thread also starts every
 * private reply this way so a missing tag cannot inherit an old value.
 *
 * @param[out] info Track record to fill, either on screen or in the file thread.
 * @param folder Directory containing the track.
 * @param path Path including the filename.
 */
void track_info_defaults(TrackInfo *info, const char *folder, const char *path);

/**
 * @brief Read a song for playback or for the separate information menu.
 *
 * Read ID3v2.3 and v2.4 on MP3, OMA and standalone AAC, WAV LIST/INFO,
 * M4A credits, WMA ASF or the comment lists in Ogg and FLAC. The current
 * font shows a question mark for letters outside printable ASCII.
 * Run on the file thread. Keep the folder, path and cancellation flag alive
 * until the call returns. Check the return value to see whether the song
 * opened and info->cover to see whether a picture loaded. Discard cancelled
 * answers even if the file opened. A missing cached picture can arrive
 * separately from startup while the song is already playing.
 *
 * @param[out] info Record the file thread fills before telling main it is
 *        ready.
 * @param folder Directory searched for cover.jpg, cover.jpeg and cover.png.
 * @param path Song path, including the directory.
 * @param cancelled Address of the number main sets to 1 when it no longer
 *        needs this song.
 * @param[out] extra Pass NULL for playback. A private record requests more
 *        tags and technical data instead of looking up a cover.
 * @return 1 if the song opened, 0 when only fallback text is available.
 */
int track_info_load(TrackInfo *info, const char *folder, const char *path,
                    const atomic_uint *cancelled, SongProperties *extra);
