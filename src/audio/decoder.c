/**
 * @file
 * @brief Stream one MP3 through the PSP firmware's native sceMp3 decoder.
 *
 * The worker supplies compressed bytes on request and borrows decoded PCM
 * from the firmware. This module owns the file, codec modules, handle and
 * aligned buffers. The player decides when to pause, stop or advance.
 */
#include "decoder.h"

#include <pspkernel.h>
#include <pspmp3.h>
#include <psputility.h>
#include <stdio.h>
#include <string.h>

/* Compare this bit pattern as unsigned. A signed decoder result with its
 * high bit set would otherwise fall through to the generic error path. */
#define MP3_END_OF_STREAM 0x80671402u

/* The input ring holds compressed bytes. The PCM buffer holds two
 * decoded blocks, each up to 1152 stereo frames of two 16-bit samples.
 * The buffers are static so their lifetime covers every decoder call.
 * Each array starts on a 64-byte boundary. The attribute sets alignment
 * independently of the number of bytes in the array. */
static unsigned char input[16 * 1024] __attribute__((aligned(64)));
static unsigned char pcm[2 * 1152 * 2 * sizeof(int16_t)] __attribute__((aligned(64)));

/* Each acquisition depends on the previous one. Recording the last
 * successful step lets both failed opens and normal closes unwind safely.
 * The zero-initialized stage means no resources are held at startup. */
static enum decoder_stage {
    CLOSED, FILE_OPEN, CODEC_LOADED, MP3_LOADED, POOL_READY, HANDLE_RESERVED
} stage;
/* These identifiers are valid only after their corresponding steps.
 * A handle of zero is valid, so the stage determines ownership. */
static int stream_fd;
static int stream_handle;

/**
 * @brief Find the start of compressed data without loading the tag body.
 * @param fd Open PSP file descriptor positioned at the beginning of the file.
 * @return Offset in bytes, zero without an ID3 header, or -1 on invalid size
 *         or a short read. The caller checks the offset against the file end.
 *
 * Display metadata is bounded to 4 KiB. Playback skips the entire declared
 * tag, including an optional ten-byte v2.4 footer, even for large artwork.
 */
static int stream_start(int fd) {
    /* For tagged files, the first ten bytes hold the ID3 signature,
     * version, flags and size. A short read leaves the header incomplete. */
    unsigned char tag[10];
    if (sceIoRead(fd, tag, sizeof(tag)) != sizeof(tag)) return -1;
    /* Without a tag the first compressed byte can be at offset zero. */
    if (memcmp(tag, "ID3", 3) != 0) return 0;
    /* ID3 stores the length in four seven-bit groups. Shift the accumulated
     * count before appending each group. A set high bit invalidates it. */
    int size = 0;
    for (int i = 6; i < 10; ++i) {
        if (tag[i] & 0x80) return -1;
        size = (size << 7) | tag[i];
    }
    /* Include the header itself and, for v2.4 flag bit 4, a ten-byte
     * footer. */
    return size + 10 + (tag[3] == 4 && (tag[5] & 0x10) ? 10 : 0);
}

/**
 * @brief Fill the free region of the decoder's compressed input ring.
 * @param fd Worker-owned PSP file descriptor.
 * @param handle Native MP3 handle that supplies the offset and capacity.
 * @return Bytes supplied, zero at EOF or when full, negative on failure.
 *
 * sceMp3GetInfoToAddStreamData lends a writable pointer inside input.
 * The codec can ask for a different offset after a wrap. Report exactly
 * the bytes read so a short last block never exposes stale data.
 */
static int refill(int fd, int handle) {
    /* The codec supplies a writable region in its ring, its capacity in
     * bytes and the absolute file offset it wants next. It owns the region. */
    SceUChar8 *buffer;
    SceInt32 capacity, offset;
    if (sceMp3GetInfoToAddStreamData(handle, &buffer, &capacity, &offset) < 0) return -1;
    /* No free space means no read is needed. Reject negative ranges before
     * seeking, and stop if the file cannot reach the requested position. */
    if (capacity == 0) return 0;
    if (capacity < 0 || offset < 0 || sceIoLseek32(fd, offset, SEEK_SET) < 0) return -1;
    /* A short read is legal. Pass zero at EOF or a negative I/O error back
     * to the caller without announcing any bytes to the decoder. */
    int count = sceIoRead(fd, buffer, capacity);
    if (count <= 0) return count;
    /* Commit only bytes actually read. A failed notification leaves the
     * stream unusable even though the file read succeeded. */
    if (sceMp3NotifyAddStreamData(handle, count) < 0) return -1;
    return count;
}

/**
 * @brief Undo only successful setup steps, in reverse acquisition order.
 */
void decoder_close(void) {
    /* Each test is independent. A reserved handle also implies that the
     * pool, both firmware modules and the underlying file are ours. */
    if (stage >= HANDLE_RESERVED) sceMp3ReleaseMp3Handle(stream_handle);
    if (stage >= POOL_READY) sceMp3TermResource();
    if (stage >= MP3_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    if (stage >= CODEC_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    if (stage >= FILE_OPEN) sceIoClose(stream_fd);
    /* A second close must never act on a stale file or codec handle. */
    stage = CLOSED;
}

/**
 * @brief Open one file and initialize the firmware decoder without looping.
 * @param path Resolved device path borrowed from the player for this call.
 * @return Positive PCM sample rate in Hz, or -1 on setup failure.
 */
int decoder_open(const char *path) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    stream_fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (stream_fd < 0) return -1;
    stage = FILE_OPEN;

    /* Exclude the ID3 prefix. Reject an invalid offset, a failed seek
     * or an empty audio range before loading any firmware modules. */
    int start = stream_start(stream_fd);
    int end = sceIoLseek32(stream_fd, 0, SEEK_END);
    if (start < 0 || end <= start) goto failed;

    /* Load the underlying audio codec first, then its MP3 streaming
     * interface. Each stage advances only after a successful SDK call. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
    stage = CODEC_LOADED;
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto failed;
    stage = MP3_LOADED;
    if (sceMp3InitResource() < 0) goto failed;
    stage = POOL_READY;

    /* Byte offsets describe the file. The two sizes describe the static
     * buffers that must remain alive through the last decoder call. */
    SceMp3InitArg config = {
        .mp3StreamStart = start, .mp3StreamEnd = end,
        .mp3Buf = input, .mp3BufSize = sizeof(input),
        .pcmBuf = pcm, .pcmBufSize = sizeof(pcm)
    };
    stream_handle = sceMp3ReserveMp3Handle(&config);
    if (stream_handle < 0) goto failed;
    stage = HANDLE_RESERVED;

    /* The codec needs compressed bytes before it can inspect the header.
     * A short-circuit skips initialization if the initial read failed. */
    if (refill(stream_fd, stream_handle) <= 0 || sceMp3Init(stream_handle) < 0) goto failed;
    /* The player divides the submitted frame count by this rate. Leave
     * repeat disabled so the folder queue decides what plays next. */
    int rate = sceMp3GetSamplingRate(stream_handle);
    if (rate <= 0 || sceMp3SetLoopNum(stream_handle, 0) < 0) goto failed;
    return rate;

failed:
    /* A single rollback also handles an error after handle reservation. */
    decoder_close();
    return -1;
}

/**
 * @brief Refill on demand and decode one native PCM block without copying.
 * @param[out] samples Receives the borrowed PCM address only on success.
 * @return Stereo frames decoded, zero at natural end, or -1 on error.
 */
int decoder_read(int16_t **samples) {
    /* An unsuccessful read must never expose the previous block. */
    *samples = NULL;
    if (stage != HANDLE_RESERVED) return -1;

    /* The firmware decides when free ring space needs more file data.
     * Zero bytes at the end still allow it to decode buffered frames. */
    int needed = sceMp3CheckStreamDataNeeded(stream_handle);
    if (needed < 0 || (needed && refill(stream_fd, stream_handle) < 0)) return -1;

    /* Keep the returned address private until the byte count is valid.
     * The PSP can signal end with either zero bytes or a special code. */
    SceShort16 *block = NULL;
    int bytes = sceMp3Decode(stream_handle, &block);
    if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) return 0;

    /* One stereo frame contains two signed 16-bit samples. A partial
     * pair or missing address cannot be submitted to the audio channel. */
    const int frame_bytes = 2 * sizeof(*block);
    if (bytes < 0 || !block || bytes % frame_bytes != 0) return -1;
    *samples = block;
    return bytes / frame_bytes;
}
