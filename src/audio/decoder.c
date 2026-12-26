/**
 * @file decoder.c
 * @brief Turn a file of compressed MP3 bytes into numbers the PSP can play.
 *
 * An MP3 stores sound in a compact form. The speakers need a steady sequence
 * of values instead. The PSP's built-in MP3 decoder does the conversion. It
 * calls the resulting values PCM samples. One left value and one right value
 * together describe one instant of stereo sound.
 *
 * Follow the trip from file to sound. decoder_open() finds where the music
 * begins. refill() reads part of the file into input. decoder_read() asks
 * the PSP to unpack some of it into pcm. The audio thread hands that memory
 * straight to audio_output.c, then asks for more. The whole song never has
 * to fit in RAM.
 *
 * There is one set of work areas for the player. The audio thread must
 * finish sending the last samples and call decoder_close() before another
 * song can use them.
 */
#include "decoder.h"

#include <pspkernel.h>
#include <pspmp3.h>
#include <psputility.h>
#include <stdio.h>
#include <string.h>

/* Some PSP versions of the decoder report this value when the song ends.
 * The u tells C to treat the number as unsigned. Check for this exact
 * code before treating a negative result as an error. */
#define MP3_END_OF_STREAM 0x80671402u

/* input holds up to 16 KiB of the MP3. The decoder wraps back to the
 * start when space becomes available. pcm has room for two blocks of
 * sound. Each has up to 1,152 pairs with two bytes per side, for 9,216
 * bytes in all. static keeps both arrays alive between calls. aligned(64)
 * asks the compiler to start each array at an address divisible by 64. */
static unsigned char input[16 * 1024] __attribute__((aligned(64)));
static unsigned char pcm[2 * 1152 * 2 * sizeof(int16_t)] __attribute__((aligned(64)));

/* C numbers the names in this enum starting at zero. Each successful
 * setup step moves stage up one place. When we close the song we can
 * compare stage to each name to find out which steps actually ran. */
static enum decoder_stage {
    CLOSED, FILE_OPEN, CODEC_LOADED, MP3_LOADED, POOL_READY, HANDLE_RESERVED
} stage;
/* stream_fd identifies the open file. stream_handle identifies the PSP
 * decoder reading that file. Both are integers, so take care to pass the
 * file number to the file calls and the decoder number to the MP3 calls. */
static int stream_fd;
static int stream_handle;

/**
 * @brief Find the first byte of music after the optional song information.
 *
 * Many MP3s begin with an ID3 tag, a section containing information such as
 * the title. The first ten bytes tell us how much to skip. For example, a
 * tag with 128 bytes of content and no footer occupies 138 bytes in all. We
 * can go straight there without reading every character or picture in the
 * tag.
 *
 * @param fd Open PSP file descriptor positioned at the beginning of the file.
 * @return Offset in bytes, zero without an ID3 header, or -1 on invalid size
 *         or a short read. The caller checks the offset against the file end.
 */
static int stream_start(int fd) {
    /* For tagged files, the first ten bytes hold the ID3 signature,
     * version, flags and size. A short read leaves the header incomplete. */
    unsigned char tag[10];
    /* A short read cannot distinguish a valid header from a truncated
     * file. Reject it before indexing tag. */
    if (sceIoRead(fd, tag, sizeof(tag)) != sizeof(tag)) return -1;
    /* memcmp returns zero when all three letters match. If the file does
     * not start with ID3, tell the decoder to start at byte zero.
     * refill() will move the file back there before reading. */
    if (memcmp(tag, "ID3", 3) != 0) return 0;
    /* ID3 uses only seven bits in each of its four size bytes. Start at
     * zero. Every time we append a byte we make room for seven more bits.
     * This is like reading digits from left to right, except the base is
     * 128. */
    int size = 0;
    /* Bytes 6 through 9 contribute seven bits each. After four iterations
     * the accumulated length excludes the ten header bytes. */
    for (int i = 6; i < 10; ++i) {
        /* The high bit must be clear in every group. A set bit would make
         * our seek destination unreliable. */
        if (tag[i] & 0x80) return -1;
        /* Shifting left seven places multiplies the old value by 128. The
         * vertical bar inserts the next seven bits. For the last two
         * groups 1 and 0 the answer is 1 times 128 plus 0. */
        size = (size << 7) | tag[i];
    }
    /* Add the ten header bytes that the stored length leaves out. In
     * version 4 the 0x10 bit announces ten more bytes at the end. The
     * question mark chooses between adding ten and adding zero. */
    return size + 10 + (tag[3] == 4 && (tag[5] & 0x10) ? 10 : 0);
}

/**
 * @brief Read the piece of the MP3 that the PSP needs next.
 *
 * The decoder reuses a small area of memory as it plays. It tells us where
 * the free part begins, how much will fit and where to start reading the
 * file. Suppose it offers 4,096 bytes but there are only 200 left in the
 * file. We tell it we supplied 200. Reporting 4,096 would let it play stale
 * bytes from an earlier read.
 *
 * @param fd Number the PSP gave us when we opened this file.
 * @param handle Number the PSP gave this decoder when we set it up.
 * @return Bytes supplied, zero at EOF or when full, negative on failure.
 */
static int refill(int fd, int handle) {
    /* These three variables are answers from the PSP. The & signs below
     * give it the addresses where it can write the start of free space,
     * the number of bytes available and the position to read in the file. */
    SceUChar8 *buffer;
    SceInt32 capacity, offset;
    /* A failed query leaves the three output parameters unusable. Do not
     * read through an uninitialized buffer pointer. */
    if (sceMp3GetInfoToAddStreamData(handle, &buffer, &capacity, &offset) < 0) return -1;
    /* The decoder already has a full supply. Returning zero here saves a
     * file read. */
    if (capacity == 0) return 0;
    /* SEEK_SET counts bytes from the start of the file. Reject a negative
     * size, a negative position or a failed move before attempting to
     * fill the memory the PSP gave us. */
    if (capacity < 0 || offset < 0 || sceIoLseek32(fd, offset, SEEK_SET) < 0) return -1;
    /* A short read is legal. Pass zero at EOF or a negative I/O error back
     * to the caller without announcing any bytes to the decoder. */
    int count = sceIoRead(fd, buffer, capacity);
    /* Zero means no more bytes and a negative value reports failure.
     * Neither case gives the decoder new input. */
    if (count <= 0) return count;
    /* Reading the file changes the bytes in memory. A separate call tells
     * the PSP how many of those bytes are ready. If that call fails, we
     * cannot safely ask it to use the new data. */
    if (sceMp3NotifyAddStreamData(handle, count) < 0) return -1;
    /* Return how many bytes we actually gave the decoder. The caller can
     * use this count to check that we supplied audio. */
    return count;
}

/**
 * @brief Release the parts of the decoder that we managed to set up.
 *
 * For example, we might open a file and discover it contains only a title
 * and no sound. Then the file is the only thing to close. A fully playing
 * song also has decoder memory and PSP services to release. The stage
 * variable tells us how far we got in both cases.
 */
void decoder_close(void) {
    /* These are separate if statements. A song that reached
     * HANDLE_RESERVED needs all the cleanup steps below. An else-if chain
     * would run just the first one and leave the rest in use. */
    if (stage >= HANDLE_RESERVED) sceMp3ReleaseMp3Handle(stream_handle);
    /* Free the shared pool after releasing its last handle. */
    if (stage >= POOL_READY) sceMp3TermResource();
    /* MP3 must stay loaded until the pool's cleanup code has run. */
    if (stage >= MP3_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    /* Release the lower-level codec only after its MP3 user is gone. */
    if (stage >= CODEC_LOADED) sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    /* An invalid header can leave just the file open. Close it even
     * when none of the firmware setup steps succeeded. */
    if (stage >= FILE_OPEN) sceIoClose(stream_fd);
    /* A second close must never act on a stale file or codec handle. */
    stage = CLOSED;
}

/**
 * @brief Prepare one MP3 for the audio thread and find its playback speed.
 *
 * Two things have to agree. The decoder needs to know which bytes of the
 * file hold music and where it may put the sound it produces. We give it
 * both pieces of information in config, then read some compressed bytes so
 * it can recognize the recording's sample rate.
 *
 * A failure anywhere after the file opens jumps to failed at the bottom.
 * That label gives every error the same way to clean up. The stage field
 * keeps track of exactly what needs undoing.
 *
 * @param path Full path to the MP3. Needed only until this call returns.
 * @return Stereo frames per second on success, or -1 if the song could not
 *        be opened.
 */
int decoder_open(const char *path) {
    /* Protect a live stream from replacement. A failed file open owns
     * nothing, so neither early return should invoke cleanup. */
    if (!path || stage != CLOSED) return -1;
    stream_fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    /* No file was acquired. Returning here avoids passing an invalid
     * descriptor to the header reader. */
    if (stream_fd < 0) return -1;
    stage = FILE_OPEN;

    /* start counts the bytes before the audio. Seeking zero bytes from
     * SEEK_END puts us just past the last byte of the file and tells us
     * that position. refill() will move back to the right place to begin
     * reading. */
    int start = stream_start(stream_fd);
    int end = sceIoLseek32(stream_fd, 0, SEEK_END);
    /* No audio can follow an invalid or empty interval. The failure label
     * closes the descriptor already held. */
    if (start < 0 || end <= start) goto failed;

    /* Load the underlying audio codec first, then its MP3 streaming
     * interface. Each stage advances only after a successful SDK call. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC) < 0) goto failed;
    stage = CODEC_LOADED;
    /* The MP3 module needs the lower level codec module. Keep the earlier
     * stage if this second load fails. */
    if (sceUtilityLoadModule(PSP_MODULE_AV_MP3) < 0) goto failed;
    stage = MP3_LOADED;
    /* The PSP needs a shared area of memory for its MP3 service. A
     * failure here leaves the two services loaded, so jump down to close
     * them. */
    if (sceMp3InitResource() < 0) goto failed;
    stage = POOL_READY;

    /* Each name following a dot selects a field in the PSP's setup
     * record. The first two values are byte positions in the file.
     * The remaining pairs give the PSP addresses and capacities in RAM.
     *
     *   MP3 file     [optional ID3 tag][compressed stream ... )
     *                                  start                 end
     *                                    ↓ refill as requested
     *   input        [16 KiB of compressed bytes, reused in a ring]
     *                                    ↓ PSP decoder
     *   pcm          [4,608 bytes of sound][4,608 bytes of sound]
     *
     * The last line shows capacity for two full stereo blocks. A read
     * can return fewer frames. Always use the actual result. sizeof
     * gives the full capacity here because input and pcm are arrays. */
    SceMp3InitArg config = {
        .mp3StreamStart = start, .mp3StreamEnd = end,
        .mp3Buf = input, .mp3BufSize = sizeof(input),
        .pcmBuf = pcm, .pcmBufSize = sizeof(pcm)
    };
    stream_handle = sceMp3ReserveMp3Handle(&config);
    /* A negative identifier cannot be passed to the decoding calls.
     * Cleanup still owns the pool and the modules. */
    if (stream_handle < 0) goto failed;
    stage = HANDLE_RESERVED;

    /* The PSP reads the first part of the MP3 to learn how it was
     * recorded. If we could not supply even one byte, the left half of
     * the condition is true and C skips the call to sceMp3Init(). */
    if (refill(stream_fd, stream_handle) <= 0 || sceMp3Init(stream_handle) < 0) goto failed;
    /* The player divides the submitted frame count by this rate. Leave
     * repeat disabled so the folder queue decides what plays next. */
    int rate = sceMp3GetSamplingRate(stream_handle);
    /* A usable rate is required to time playback. Disable automatic codec
     * looping so the folder queue sees the end of this song. */
    if (rate <= 0 || sceMp3SetLoopNum(stream_handle, 0) < 0) goto failed;
    /* The worker can now interpret frame counts as seconds using this rate
     * in hertz. */
    return rate;

failed:
    /* Every goto failed above lands here. Even a partly opened song has
     * to release what it has already acquired. */
    decoder_close();
    /* The shared cleanup removed all resources acquired by this attempt.
     * No samples can be read. */
    return -1;
}

/**
 * @brief Get the next piece of sound and tell the caller where it is.
 *
 * This function has two answers. Its return value tells us how many stereo
 * frames we got. The argument samples lets us put the address of the sound
 * in the caller's variable. That is what the two stars in int16_t **samples
 * are for.
 *
 * For example, 4,608 bytes of decoded audio contain 1,152 frames. Each frame
 * has two 16-bit values, four bytes total. We divide the size by four and
 * send the address back without copying any audio.
 *
 * @param[out] samples Address of a pointer that will receive the start of
 *        the sound, or NULL if there is no sound.
 * @return Number of stereo frames available, 0 at the end, or -1 on failure.
 */
int decoder_read(int16_t **samples) {
    /* An unsuccessful read must never expose the previous block. */
    *samples = NULL;
    /* A closed or partially initialized stream has no usable handle. */
    if (stage != HANDLE_RESERVED) return -1;

    /* The firmware decides when free ring space needs more file data.
     * Zero bytes at the end still allow it to decode buffered frames. */
    int needed = sceMp3CheckStreamDataNeeded(stream_handle);
    /* Ask for file data only when the codec requests it. A failed query or
     * failed refill stops the worker from decoding stale input. */
    if (needed < 0 || (needed && refill(stream_fd, stream_handle) < 0)) return -1;

    /* Let the PSP write the sound address into a temporary pointer. Only
     * copy it to the caller after we know the returned byte count makes
     * sense. */
    SceShort16 *block = NULL;
    int bytes = sceMp3Decode(stream_handle, &block);
    /* Both end markers tell the queue that no new samples remain. Test
     * them before treating negative codes as failures. */
    if (bytes == 0 || (unsigned int)bytes == MP3_END_OF_STREAM) return 0;

    /* sizeof(*block) is the size of one sample, two bytes. Multiplying by
     * two allows one sample per side. The % below gives the remainder
     * after division. A remainder means the final left/right pair is
     * incomplete. */
    const int frame_bytes = 2 * sizeof(*block);
    /* A missing pointer or a fraction of a stereo frame cannot be
     * submitted safely. */
    if (bytes < 0 || !block || bytes % frame_bytes != 0) return -1;
    *samples = block;
    /* Only whole frames reach the output API. For stereo each one spans
     * two 16-bit samples. */
    return bytes / frame_bytes;
}
