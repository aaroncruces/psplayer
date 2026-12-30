/**
 * @file codec.h
 * @brief Let a song borrow a decoder without keeping it in RAM at startup.
 *
 * Browse can read a FLAC title from its header. Only Play needs the code
 * that turns the compressed song into sound. The audio worker loads a PRX
 * (a PSP program module) from the application folder and asks it for one
 * function. It can call that function until the module is stopped.
 *
 * Opus, Vorbis and FLAC fill the player's next bank on request. WMA instead lends the
 * address of a block already decoded by the Media Engine. Its startup
 * message opens one song and the stop operation closes it.
 * For ATRAC and AAC the worker owns the file and fills a module-owned
 * packet. Both lend their output rows to the player until the speaker
 * drains. Only the loaded AAC module needs room for double-length HE audio.
 */
#pragma once

#include <stdint.h>

/* A new layout or different units require a new version. Version 1 uses
 * 1,024 pairs per full block, or 4,096 bytes at four bytes per pair. */
enum { CODEC_VERSION = 1, CODEC_PAIRS = 1024 };

/** A single worker performs these in order. Pause leaves the song open. */
typedef enum codec_command {
    CODEC_OPEN,  /**< Borrow path and whole seconds. Return Hz or -1. */
    CODEC_READ,  /**< Fill output. Return pair count, zero at end, -1 on error. */
    CODEC_CLOSE  /**< Drop the song and return zero. Safe after a failed open. */
} CodecCommand;

/* Pass NULL for unused pointers and zero for an unused second. The path
 * must include the device, for example ms0:/MUSIC/Album/01.flac. */
typedef int (*CodecEntry)(CodecCommand command, const char *path,
                          unsigned int second, int16_t *output);

/**
 * @brief Pass the address of the player's empty function slot at startup.
 *
 * @verbatim
 *  audio worker          PSP copies these fields      module_start
 *  empty slot <--------- address of that slot <------ write entry here
 *                         version 1 ----------------> check before writing
 * @endverbatim
 *
 * Only the address survives copying. A function stored directly in the
 * copy would disappear when the PSP discarded the startup arguments.
 */
typedef struct codec_link {
    unsigned int version; /**< Require a matching contract before calling. */
    CodecEntry *entry;    /**< Player-owned slot, borrowed only during start. */
} CodecLink;

/**
 * A WMA packet can contain two output blocks. Borrow each half straight
 * from the Media Engine's destination. The next successful submission
 * retires the previous half. Close the channel before stopping this PRX.
 *
 * @param[out] samples Borrowed block of interleaved 16-bit stereo values.
 * @return 1,024 pairs, zero at the expected end, or -1 on a read failure.
 */
typedef int (*WmaRead)(int16_t **samples);

/**
 * Open one song when starting the native WMA module. Only read survives
 * startup. The player must close the speaker channel before stopping it.
 *
 * @verbatim
 *   worker -> startup copy -> module opens path, seeks to second
 *   worker <- *read        <- module publishes a pointer on success
 * @endverbatim
 */
typedef struct wma_link {
    unsigned int version;   /**< Shared CODEC_VERSION, checked before using pointers. */
    WmaRead *read;          /**< Address of the player's empty function slot. */
    const char *path;       /**< Absolute filename borrowed until startup returns. */
    unsigned int rate;      /**< Verified ASF stream rate in pairs per second. */
    unsigned int second;    /**< Whole seconds to resume from, zero for a new song. */
    uint64_t frames;        /**< Approximate total stereo pairs from the ASF duration. */
} WmaLink;

/* Version 3 passes the core channel count so a stereo-only v1 module
 * cannot misread mono packets. An HE packet still takes two LC blocks. */
enum { AAC_LINK_VERSION = 3, AAC_HE_PAIRS = 2 * CODEC_PAIRS,
       AAC_LD_SHORT_PAIRS = 480, /**< At 48 kHz, exactly 100 short LD or ELD packets last one second. */
       AAC_LD_PAIRS = 512 /**< LD and ELD with frameLengthFlag clear. Two packets last as long as one LC packet. */ };

/**
 * @brief Decode one AAC packet already placed in the borrowed input row.
 *
 * The audio worker fills the row before every call. During initial
 * warm-up a successful call can consume input without producing sound.
 *
 * @param output One free module bank with room for 2,048 stereo pairs.
 * @param bytes Valid bytes in the module's input row.
 * @return Stereo pairs, zero during warm-up or -1 on failure.
 */
typedef int (*AacDecode)(int16_t *output, unsigned int bytes);

/** The module owns all three addresses. Drain the last speaker
 * submission before stopping it and discard every pointer on unload. */
typedef struct aac_decoder {
    unsigned char *packet; /**< One writable AAC_PACKET_BYTES row. */
    AacDecode decode;      /**< Synchronous call on the audio worker. */
    int16_t (*banks)[AAC_HE_PAIRS * 2]; /**< Two rows. Each pair contains left and right. */
} AacDecoder;

/** The kernel copies this message. The address inside it still points
 * to the player's result slot. The module publishes the slot on success.
 *
 * @verbatim
 * player -> startup copy [version, rate, address, profile, channels] -> module_start
 * player <- decoder slot [packet, decode, banks] <- ready module
 * @endverbatim
 */
typedef struct aac_link {
    unsigned int version; /**< Both modules agree about the layout. */
    unsigned int rate;    /**< Verified stereo pairs per second. */
    AacDecoder *decoder;  /**< Player-owned result, borrowed during startup. */
    unsigned int profile; /**< Verified AudioFormat including the section layout for ER profiles. */
    unsigned int channels; /**< One or two in the compressed core. Output always has two slots. */
} AacLink;

/** Some songs need settings beyond the rate and channel count.
 * Keep all six or seven bytes for ELD with SBR and all 17 for the
 * supported xHE layout. The reader checks each length before copying. */
typedef struct aac_file_config {
    unsigned char size;      /**< Valid prefix of bytes. Zero means no extra settings. */
    unsigned char bytes[17]; /**< Full description borrowed by FDK during startup. */
} AacFileConfig;

/** Pass this longer message only when FDK needs the original description.
 * For example, New me on row 118 carries instructions for grouping its
 * left and right channels. Reconstructing them from the file rate alone
 * could change the sound. The audio worker fills one message on its
 * stack. The kernel copies it and module_start consumes it before
 * returning. Neither Browse nor any playlist row keeps a copy. */
typedef struct aac_file_link {
    AacLink base;              /**< First so the module can check the common fields. */
    AacFileConfig file_config; /**< Exact settings from the song's MPEG-4 description. */
} AacFileLink;

/**
 * @brief Turn the current ATRAC packet into one speaker block.
 *
 * The worker fills packet first. Each success alternates two rows inside
 * the module so the previous row can finish playing in the meantime.
 *
 * @param[out] samples Receives a borrowed stereo row on success only.
 * @return 512, 1,024 or 2,048 pairs, zero for the first silent plus packet only,
 *         or -1 for a failed or incomplete decode.
 */
typedef int (*AtracDecode)(int16_t **samples);

/** Both addresses expire at module stop. The worker drains sound first. */
typedef struct atrac_decoder {
    unsigned char *packet; /**< Writable row for one packet, at most 2,048 bytes. */
    AtracDecode decode;    /**< Call once after each successful file read. */
} AtracDecoder;

/** Starting at1.prx or at3.prx passes numbers by value and one address for the reply.
 * @verbatim
 * player -> [version, bytes, pairs, address] -> module
 * player <- [input row, decode function]     <- reply at address
 * @endverbatim
 */
typedef struct atrac_link {
    unsigned int version;  /**< Must match CODEC_VERSION in the player. */
    unsigned int bytes;    /**< Fixed compressed size from the song header. */
    unsigned int pairs;    /**< 512 selects AT1, 1,024 AT3 and 2,048 AT3+. */
    AtracDecoder *decoder; /**< Borrowed output slot for startup only. */
} AtracLink;
