/**
 * @file audio_format.h
 * @brief Give each song its own format and speed badges.
 *
 * A folder can contain an AIFF alongside a WAV. Keep the AIFF row
 * with AUDIO_UNSUPPORTED. Only AUDIO_UNKNOWN hides a non-music file.
 * Later a WAV header can also identify an unsupported layout.
 * Browse can recognize Walk.flac by name before the file opens. Read its
 * header with audio_probe() to learn whether one second takes 44,100 or
 * 48,000 pairs of samples. For the label call audio_badge_rate(). An Opus
 * song can say 44.1k on screen while delivering 48,000 pairs each second.
 * A mono recording still uses the two speaker outputs. Keep the mono
 * flag from the header so both tabs can explain what you will hear.
 * Each caller owns its file and its small result,
 * so looking at another album cannot change the playing song's position.
 */
#pragma once

#include <stdio.h>

/** Zero describes a cleared folder row. AUDIO_AAC checks the packet
 * table shared by M4A and music-only MP4 before accepting the song.
 * AUDIO_ADTS reads inline headers. LC keeps that identifier. A verified
 * Main, LTP or HE stream gets the same badge as its M4A counterpart.
 * AUDIO_AT3 marks a candidate filename. A successful probe distinguishes
 * LP4, 105 kb/s and LP2 from ATRAC3plus before either tab paints the row.
 * AUDIO_CONTAINER admits Ogg, Matroska and WebM names to Browse.
 * Only a successful header check chooses AUDIO_OPUS or AUDIO_VORBIS.
 * HE1 and HE2 describe the profile found inside an AAC file. The
 * reader selects aac.prx for HE1 and he2.prx for HE2 stereo.
 * Main and LTP share a module but need different prediction instructions.
 * SSR loads its own module to combine four bands into one signal.
 * The group from AC3 through TRUEHD shares ffmpeg.prx. Keep its two endpoints in sync
 * with audio_uses_ffmpeg when adding a new fallback. */
typedef enum audio_format {
    AUDIO_UNKNOWN, AUDIO_MP3, AUDIO_FLAC, AUDIO_WAV, AUDIO_WMA, AUDIO_AAC,
    AUDIO_ADTS, AUDIO_AT3, AUDIO_AT3PLUS, AUDIO_AT1, AUDIO_VORBIS,
    AUDIO_OPUS, AUDIO_CONTAINER, AUDIO_HE1, AUDIO_HE2, AUDIO_AAC_MAIN,
    AUDIO_AC3, AUDIO_EAC3, AUDIO_DTS, AUDIO_ALAC, AUDIO_TTA, AUDIO_WV,
    AUDIO_MPC, AUDIO_APE, AUDIO_WMAPRO, AUDIO_WMAVOICE, AUDIO_WMA1,
    AUDIO_MP1, AUDIO_MP2, AUDIO_MLP, AUDIO_TRUEHD,
    AUDIO_AAC_LTP, /**< A type 4 song predicts sound using a delay into earlier samples. */
    AUDIO_AAC_SSR, /**< Four quarter-rate bands reassembled by ssr.prx. */
    AUDIO_AAC_SCL, /**< Independent AAC Scalable base layer, repacked for Sony AAC. */
    AUDIO_AAC_ER_LC, /**< Type 17 with ordinary section descriptions. */
    AUDIO_AAC_ER_VCB, /**< Same audio with bounded escape values in five-bit sections. */
    AUDIO_AAC_ER_LTP, /**< Type 19 keeps prediction history and uses ER packet boundaries. */
    AUDIO_AAC_ER_LTP_VCB, /**< Type 19 with five-bit section books. FAAD2 needs this flag for every ear. */
    AUDIO_AAC_LD, /**< Low-delay AAC carries 512 samples per channel in each accepted packet. */
    AUDIO_AAC_ELD, /**< Enhanced low delay uses a longer description than LD, even at the same clock. */
    /* Keep the packet length in the existing format field. For
     * example, row 96 needs the LD picture but a different bookmark
     * divisor. No extra field is needed for every song in the list. */
    AUDIO_AAC_LD_480, /**< Type 23 with 480 samples per channel. */
    AUDIO_AAC_ELD_480, /**< Type 39 with 480 samples per channel. */
    AUDIO_AAC_ELD_SBR, /**< Same-rate treble reconstruction with 512 pairs per packet. */
    AUDIO_AAC_ELD_SBR_480, /**< Same treble tool, 480 pairs per packet for a shorter delay. */
    AUDIO_WAV_FFMPEG, /**< Verified unsigned 8-bit or floating 32-bit WAV. Keep the WAV picture. */
    AUDIO_AAC_ER_SCL, /**< Type 20 base layer. Each ear carries its own tool flags before its gain. */
    AUDIO_XHE, /**< Extended HE-AAC. FDK reads the original USAC settings and produces 1,024 pairs. */
    AUDIO_UNSUPPORTED, /**< Known music with no playback route. Keep outside the FFmpeg range. */
    /* Keep these three in packet-size order for the three pairs of
     * theme images. They replace the candidate in the same row field. */
    AUDIO_AT3_LP4, /**< ATRAC3 with 192 bytes per 1,024 stereo pairs. */
    AUDIO_AT3_105, /**< ATRAC3 with 304 bytes per 1,024 stereo pairs. */
    AUDIO_AT3_LP2  /**< ATRAC3 with 384 bytes per 1,024 stereo pairs. */
} AudioFormat;

/**
 * @brief Check whether a song needs the shared FFmpeg module.
 *
 * Use the verified stream type for shared extensions. An M4A containing
 * ALAC returns one. AAC in the same wrapper uses a profile-specific module.
 *
 * @param format Candidate or verified codec for one track.
 * @return One for the shared reader, zero for dedicated readers and unknown files.
 */
int audio_uses_ffmpeg(AudioFormat format);

/** Numbers read from the file. A stereo frame is one left and one right sample. */
typedef struct audio_header {
    unsigned int rate;           /**< Clock for frames and playback, in Hz. Zero on failure. */
    unsigned long long frames;   /**< Total stereo pairs, zero if unknown. */
    AudioFormat codec;           /**< Verified codec or AUDIO_UNSUPPORTED. Zero keeps the file type. */
    unsigned int opus_input_rate; /**< Original Hz in OpusHead. Zero means unspecified. */
    unsigned int mono;           /**< One for mono output. Reconstructed HE v2 stereo and unknown layouts use zero. */
} AudioHeader;

/**
 * @brief Choose the sample rate the file reports for Browse and Now Playing.
 *
 * Call after probing a song. An Opus encoder can leave the original rate
 * unknown. In that case keep the codec label and leave the rate blank.
 * Continue to divide frames by header.rate when calculating duration.
 *
 * @param header Value returned by a header reader, safe after closing the file.
 * @return Source rate in Hz or zero if the file supplies none.
 */
unsigned int audio_badge_rate(AudioHeader header);

/**
 * @brief Check a WAV and leave the file at the start of its PCM samples.
 *
 * Browse passes NULL for frame_bytes. Playback keeps that number for
 * seeking. A 24-bit mono source takes three bytes per frame on disk
 * even though the PSP will play each frame through two speakers.
 * Both standard and extended integer PCM can use 16 or 24 bits.
 * Check codec before using the direct reader. AUDIO_WAV_FFMPEG tells
 * the worker to close this stream and let ffmpeg.prx convert the song.
 * For example, four bytes can hold one float or two 16-bit integers.
 * The channel count and sample type in the header settle which it is.
 *
 * @param file Caller-owned binary stream at byte zero. Close it on failure.
 * @param frame_bytes Optional output for stored bytes per frame, set only on success.
 * @return Hz and frame count on success. On failure both are zero.
 *         A rejected format section sets codec to AUDIO_UNSUPPORTED.
 */
AudioHeader audio_wave(FILE *file, unsigned int *frame_bytes);

/** All three Sony formats use constant-size packets. A row is only a
 * candidate until the header tells us which decoder to request. */
typedef struct atrac_layout {
    AudioFormat format;   /**< ATRAC1, a verified ATRAC3 variant or ATRAC3plus. */
    unsigned int bytes;   /**< Compressed bytes to read in one call. */
    unsigned int pairs;   /**< 512 pairs for AT1, 1,024 for AT3 or 2,048 for AT3+. */
    unsigned int packets; /**< Complete packets left from the first byte of music. */
} AtracLayout;

/**
 * @brief Identify 44.1 kHz ATRAC1 in AEA or stereo ATRAC3 and ATRAC3plus.
 *
 * Pass an open file at byte zero. Browse reads layout.format only on
 * success. Playback can then read layout.bytes at a time from that same
 * stream. For example a 384-byte packet gives AUDIO_AT3_LP2 and 1,024
 * stereo pairs. An incomplete last packet leaves layout untouched.
 *
 * @param file Caller-owned binary stream. Rewind before retrying a failure.
 * @param layout Receives the packet sizes and count only on success.
 * @return Rate and total stereo pairs, or zeroes for unsupported or damaged input.
 */
AudioHeader audio_atrac(FILE *file, AtracLayout *layout);

/** Allow up to 0x600 raw AAC bytes per packet. HE leaves space for a
 * seven-byte prefix before the payload in the aligned input row.
 * A length from the file must fit before any bytes are copied. */
enum { AAC_PACKET_BYTES = 1536 };

/**
 * @brief Get the next raw AAC packet from an open .aac file.
 *
 * First call audio_probe with AUDIO_ADTS. A successful probe positions
 * the file just before the first audio header, past any ID3 credits.
 * Each packet describes 1,024 instants of LC, Main or LTP audio.
 * Confirmed HE doubles this to 2,048. Its header still carries the
 * half-rate core and, for v2, a single channel even though playback is stereo.
 * Pass the first probe result unchanged while playing or skipping packets.
 * For example, an LTP frame after an LC frame would ask a running
 * hardware decoder to handle prediction it was never set up to decode.
 *
 * @param file Borrowed stream at the next seven-byte header.
 * @param expected Borrowed first header with the rate, profile and mono flag.
 * @param packet Writable AAC_PACKET_BYTES row, or NULL to skip one packet.
 * @return Positive payload size, zero between frames at end, -1 on damage.
 */
int adts_packet(FILE *file, const AudioHeader *expected, unsigned char *packet);

/** The details panel can show the album artist separately from the
 * performer. Each field uses 95 font cells and a final zero. A missing
 * field starts empty so the screen can omit it. Track and disc stay as
 * text to preserve values such as 03/12. */
typedef struct song_credits {
    char album_artist[96], composer[96], genre[96], date[96];
    char track[96], disc[96], comment[96];
} SongCredits;

/** WMA, M4A and Matroska fill this temporary record when reading tags.
 * Keep album browsing cheap by passing NULL for tags on header probes.
 * Only the file worker keeps the additional credits for inspection. */
typedef struct audio_tags {
    char title[96], artist[96], album[96];
    SongCredits *credits; /**< Initialize to NULL for playback or lend a zeroed record for this call. */
} AudioTags;

/**
 * @brief Check a WMA recording and optionally read its credits.
 *
 * Browse needs only the speed. Pass NULL there so a folder scan can
 * skip all the strings. Now Playing supplies a private AudioTags record.
 * A file with no author leaves the artist empty for the usual fallback.
 *
 * @param file Borrowed file at byte zero. Close or rewind after the call.
 * @param tags Optional destination for text, usable only on success.
 *        Initialize tags->credits to NULL or lend a cleared SongCredits for this call.
 * @return Rate, duration in pairs and any fallback type, or zeroes on failure.
 */
AudioHeader audio_wma(FILE *file, AudioTags *tags);

/**
 * @brief Choose a reader by the last extension of a filename.
 *
 * Pass a full path or one row name. Live.01.WAV and live.wav choose the
 * same reader. A match only identifies a candidate, so still check the data.
 *
 * @param path Borrowed, terminated filename.
 * @return Format to try, AUDIO_UNSUPPORTED for recognized music without
 *         a reader, or AUDIO_UNKNOWN to leave a non-music item out.
 */
AudioFormat audio_format(const char *path);

/** The clues needed for Now Playing. The stream number ties the
 * clock to the music even when a video page ends the file. The byte
 * count limits text reads to the start of one comment packet. */
typedef struct ogg_comments {
    unsigned int serial; /**< Ogg stream number, including zero as a valid number. */
    unsigned int bytes;  /**< Bytes here including the signature, zero if unavailable. */
    unsigned int skip;   /**< Opus decoder lead-in in 48 kHz pairs, zero for Vorbis. */
} OggComments;

/**
 * @brief Find Opus or Vorbis music among the opening pages of an Ogg file.
 *
 * For a Browse row pass NULL and use audio_badge_rate(). For Now Playing
 * pass a local OggComments. If bytes is positive, read up to that many
 * bytes at the current position. For example, Theora video can occupy
 * pages one and three while the music starts on two with credits on four.
 *
 * @param file Caller-owned binary file at byte zero, advanced by this call.
 * @param comments Optional output, valid only when the returned rate is nonzero.
 * @return Codec, playback clock and Opus input rate, or zeroes without a supported header.
 */
AudioHeader audio_ogg(FILE *file, OggComments *comments);

/**
 * @brief Inspect a newly opened song without decoding the sound.
 *
 * Start at byte zero. Close the file after reading, or rewind before
 * reading ID3 tags. A valid ADTS probe leaves the next header ready
 * to read. For a supported WAV a successful call leaves the file
 * at the first sample. Use audio_wave directly for the stored width.
 * For FLAC and WAV, a zero rate also means the channel count,
 * precision or block size may be unsupported. A successful FLAC
 * check ends after STREAMINFO. For Ogg
 * the reader stops after the identification page. Matroska and WebM
 * use the track list. Only the selected song needs text in either case.
 *
 * @param file Borrowed binary stream, private to this caller.
 * @param format Reader chosen from the filename.
 * @return Rate and available frame count. If the rate is zero, only
 *         codec == AUDIO_UNSUPPORTED proves a known limitation. A failed
 *         read by itself must never blacklist a recording.
 */
AudioHeader audio_probe(FILE *file, AudioFormat format);

/**
 * @brief Turn four low-byte-first bytes into a size or sample rate.
 *
 * WAV sections and FLAC comments both store lengths this way. Read
 * four bytes first, even when the size you expect would fit in one.
 *
 * @param p Four readable bytes borrowed from a header.
 * @return Unsigned number represented by the bytes.
 */
unsigned int audio_little_word(const unsigned char *p);
