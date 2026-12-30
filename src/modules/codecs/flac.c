/**
 * @file flac.c
 * @brief Unpack a FLAC song only while the listener needs FLAC playback.
 *
 * The PSP starts this user module when the audio worker opens a FLAC.
 * module_start gives the worker one function, flac_command. Each read
 * fills the player's next output buffer. libFLAC lends one array per
 * channel. flac_frame copies mono into both ears, preserves stereo and
 * keeps the high 16 bits of a 24-bit sample for the PSP speaker channel.
 * A layout rejected by the folder scanner fails the same check here.
 *
 * Closing a song deletes the decoder and its file. Another FLAC can reuse
 * the loaded code. Stopping the module also releases its private C heap.
 * No callback points at the player and no decoding thread survives close.
 */
#include "audio/codec.h"
#include "audio/flac_format.h"
#include <pspkernel.h>
#include <FLAC/stream_decoder.h>
#include <string.h>

/* A user module has the same privileges as the player. Its private heap
 * limits library allocations to 512 KiB while this module is resident. */
PSP_MODULE_INFO("PSPlayerFLAC", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(512);

/* This library has no main(). Use the same C runtime hooks as the PSP
 * startup code to give fopen and malloc their own files and locks. */
extern void __libcglue_init(int argc, char *argv[]);
extern void __libcglue_deinit(void);

/* An 18 KiB frame belongs to this module, so unloading also frees it.
 * A 4,608-pair frame feeds four full blocks and half of the next one.
 *
 *  decoded pairs [0,4608)     player output pairs [0,1024)
 *  L R L R ...            --> L R L R ...
 *       first..ready          each stereo pair uses four bytes
 */
static int16_t decoded[FLAC_MAX_PAIRS * 2];
static FLAC__StreamDecoder *flac;  /* One file at a time on the audio worker. */
static unsigned int first, ready;  /* Unread pairs occupy [first, ready). */
static unsigned int rate;          /* Zero until the header passes the checks. */
static unsigned int channel_count, depth; /* Source layout for this open song only. */
static uint64_t remaining;         /* Known pairs still owed to the listener. */
static int known_length, failed;   /* Unknown totals need the decoder's end marker. */

/**
 * @brief Check the recording before accepting any decompressed samples.
 *
 * The first metadata record describes the largest frame, the number of
 * channels and how many bits each sample uses. Save these values before
 * seeking, because seeking can immediately hand a frame to flac_frame.
 *
 * @param decoder Library handle for this call, owned by flac_open.
 * @param block Borrowed metadata valid during the callback.
 * @param context Unused because the audio thread has just one active reader.
 */
static void flac_header(const FLAC__StreamDecoder *decoder, const FLAC__StreamMetadata *block,
                        void *context) {
    (void)decoder;
    (void)context;
    /* Other tags, including pictures, cannot change the playback format. */
    if (block->type != FLAC__METADATA_TYPE_STREAMINFO) return;
    const FLAC__StreamMetadata_StreamInfo *info = &block->data.stream_info;
    /* Cross can arrive before the badge scan. Check the file ourselves.
     * Leaving rate at zero makes flac_open reject an unsupported song. */
    if (!flac_format_supported(info->sample_rate, info->channels, info->bits_per_sample,
                               info->min_blocksize, info->max_blocksize)) return;
    rate = info->sample_rate;
    channel_count = info->channels;
    depth = info->bits_per_sample;
    /* FLAC counts samples per channel. A mono sample also makes one
     * stereo pair, so duplicating it does not change the song length. */
    remaining = info->total_samples;
    known_length = remaining != 0;
}

/**
 * @brief Convert a borrowed FLAC frame to the PSP's signed 16-bit stereo pairs.
 *
 * libFLAC puts a signed value in each 32-bit slot, with its lowest
 * bit at the right. Copying a 24-bit value straight to a 16-bit slot
 * would discard the loudest bits and cause distortion. Keep the top
 * 16 instead. A 16-bit source already has exactly the range we need.
 *
 * @param decoder Borrowed library handle.
 * @param frame Description of the sound delivered this time.
 * @param channels One or two arrays valid only until this callback returns.
 * @param context Unused per-reader pointer.
 * @return Continue after copying, or abort on a changed or oversized frame.
 */
static FLAC__StreamDecoderWriteStatus flac_frame(const FLAC__StreamDecoder *decoder,
        const FLAC__Frame *frame, const FLAC__int32 * const channels[], void *context) {
    (void)decoder;
    (void)context;
    const FLAC__FrameHeader *h = &frame->header;
    /* Reject a changed layout before taking a channel address. A short
     * frame after seeking or at the end is safe if it fits our buffer. */
    if (!rate || h->channels != channel_count || h->bits_per_sample != depth ||
        h->sample_rate != rate || !h->blocksize || h->blocksize > FLAC_MAX_PAIRS)
        return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
    /* Mono has only array 0, so both pointers read it. For stereo the
     * last array is 1. Neither pointer survives this callback.
     *
     * mono    [A B C]         -> [A A B B C C]
     * stereo  [A B C] [a b c] -> [A a B b C c]
     */
    const FLAC__int32 *left = channels[0];
    const FLAC__int32 *right = channels[channel_count - 1];
    /* PSP GCC preserves the sign on a signed right shift. Dropping
     * eight bits maps -8,388,608 to -32,768 and 8,388,607 to 32,767.
     * A shift of zero preserves every bit of 16-bit input. */
    unsigned int shift = depth - 16;
    /* Each instant fills two slots, up to the last sample of this frame.
     * Pair 3 occupies slots 6 and 7, even when the source is mono. */
    for (unsigned int i = 0; i < h->blocksize; ++i) {
        decoded[2 * i] = (int16_t)(left[i] >> shift);
        decoded[2 * i + 1] = (int16_t)(right[i] >> shift);
    }
    /* Give flac_read the whole converted range, starting at pair zero. */
    first = 0;
    ready = h->blocksize;
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

/**
 * @brief Remember a damaged FLAC even if the library finds another frame.
 *
 * This callback cannot return an error code. Set a flag that the caller
 * checks before handing samples to the PSP, including after a seek.
 *
 * @param decoder Borrowed decoder reporting damage.
 * @param error Library reason, all errors stop this test reader.
 * @param context Unused per-reader pointer.
 */
static void flac_error(const FLAC__StreamDecoder *decoder, FLAC__StreamDecoderErrorStatus error,
                       void *context) {
    (void)decoder;
    (void)error;
    (void)context;
    failed = 1;
}

/**
 * @brief Open the selected file and find the first pair to play.
 *
 * A five-second bookmark at 48 kHz starts at pair 240,000. Seeking can
 * immediately deliver part of a frame into decoded. Clear first and ready
 * before opening so we keep that first part. The caller closes on failure.
 *
 * @param path Borrowed full filename for this call.
 * @param second Whole seconds from the beginning.
 * @return Sample rate in Hz or -1 for a bad file, allocation or seek.
 */
static int flac_open(const char *path, unsigned int second) {
    /* A second FLAC reuses the module. Until its own header succeeds
     * it must have no samples, channel pointers or settings to reuse. */
    first = ready = rate = channel_count = depth = 0;
    failed = known_length = 0;
    remaining = 0;
    flac = FLAC__stream_decoder_new();
    /* Stop at the first failure. A successful metadata read calls
     * flac_header and supplies the rate used to interpret the bookmark. */
    if (!flac || FLAC__stream_decoder_init_file(flac, path, flac_frame,
            flac_header, flac_error, NULL) != FLAC__STREAM_DECODER_INIT_STATUS_OK ||
        !FLAC__stream_decoder_process_until_end_of_metadata(flac) || failed) return -1;
    /* Widen before multiplying so a long recording cannot wrap to zero. */
    uint64_t skip = (uint64_t)second * rate;
    /* The shared format check publishes a nonzero rate only on success.
     * A bookmark at or beyond the end also leaves nothing playable. */
    if (!rate || (known_length && skip >= remaining)) return -1;
    /* At zero we are already at the start. An unsuccessful seek must
     * reach the player's normal bookmark recovery instead of restarting. */
    if (skip && (!FLAC__stream_decoder_seek_absolute(flac, skip) || failed)) return -1;
    /* Unknown totals cannot be decremented. Read until the real end. */
    if (known_length) remaining -= skip;
    return rate;
}

/**
 * @brief Assemble a single block from as many FLAC frames as necessary.
 *
 * A frame can leave 512 unused pairs. Start the next block with those
 * pairs and copy another 512 from the following frame. The audio worker
 * can then keep its output channel at one size until the final block.
 *
 * @param out Player buffer borrowed for this read, space for 1,024 pairs.
 * @return Pairs copied, zero for a clean end or -1 for a damaged stream.
 */
static int flac_read(int16_t *out) {
    /* Only the last block of a recording with a known length can need
     * fewer pairs. With none remaining the loop makes no further calls. */
    unsigned int want = known_length && remaining < CODEC_PAIRS ? remaining : CODEC_PAIRS;
    unsigned int count = 0;
    /* Each turn consumes available pairs or requests another frame.
     * Stop when the block is full or the library reports an end. */
    while (count < want) {
        /* Ask for a new frame only after using every pair from the last. */
        if (first == ready) {
            /* An early end with a known total means a truncated file.
             * For an unknown total return the final partial block. */
            if (FLAC__stream_decoder_get_state(flac) == FLAC__STREAM_DECODER_END_OF_STREAM) {
                /* With pairs still owed, do not advance to the next track. */
                if (known_length) return -1;
                /* Without a promised total, play the last pairs already copied. */
                break;
            }
            /* Damage must not sound like a normal end and skip to Next. */
            if (!FLAC__stream_decoder_process_single(flac) || failed) return -1;
            /* Recheck the end marker even if the library supplied no pairs. */
            continue;
        }
        unsigned int take = ready - first;
        /* Stop at the output boundary, retaining any tail for next time. */
        if (take > want - count) take = want - count;
        memcpy(out + count * 2, decoded + first * 2, take * 4);
        first += take;
        count += take;
    }
    /* Count real samples before the player pads a very short final block. */
    if (known_length) remaining -= count;
    return count;
}

/**
 * @brief Run one audio operation using this module's global data.
 *
 * The PSP uses a register called gp to find nearby variables. A direct
 * call from the player arrives with the player's gp. libFLAC needs the
 * module's gp. Save the old address for this call and restore it on every
 * path, including errors. Compile this wrapper with -G0 so the wrapper
 * itself does not depend on either set of small variables.
 *
 * @param command Open, read or close on the single audio worker.
 * @param path Full filename borrowed only for Open.
 * @param second Whole seconds to skip on Open.
 * @param output Borrowed stereo block used only for Read.
 * @return Hz for Open, pairs for Read, zero for Close or -1 on error.
 */
static int flac_command(CodecCommand command, const char *path,
                        unsigned int second, int16_t *output) {
    void *previous;
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int result = -1; /* Unknown commands and reads without a file fail. */
    /* The caller closes even a partially opened stream on failure. */
    if (command == CODEC_OPEN && !flac) {
        result = flac_open(path, second);
    } else if (command == CODEC_READ && flac) {
        /* Only a live decoder has any samples to lend. */
        result = flac_read(output);
    } else if (command == CODEC_CLOSE) {
        /* Deletion also closes the file. An allocation failure leaves
         * no decoder, so a second Close is safe. */
        if (flac) FLAC__stream_decoder_delete(flac);
        flac = NULL;
        result = 0;
    }
    /* Return to the player's data before giving control back to it. */
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return result;
}

/**
 * @brief Publish the decoder entry only for a compatible player.
 *
 * The PSP copies the startup argument. Its entry field still points to
 * the player's slot. Fill that slot once. A standalone launch from a
 * shell lacks the required handshake and must not start a music player.
 *
 * @param args Size of the copied CodecLink in bytes.
 * @param argp Borrowed startup copy, valid only until this call returns.
 * @return Zero to stay loaded or one to reject an incompatible request.
 */
int module_start(SceSize args, void *argp) {
    CodecLink *link = argp;
    /* Check size before reading the version or following any pointer. */
    if (args != sizeof(*link) || !link || link->version != CODEC_VERSION || !link->entry) return 1;
    /* The C runtime expects a program name. Every song uses an absolute
     * path so the module never relies on its startup directory. */
    char *argv[] = {"flac.prx", NULL};
    __libcglue_init(1, argv);
    *link->entry = flac_command;
    return 0;
}

/**
 * @brief Return the module's private heap and locks before unloading.
 *
 * The audio worker closes the file first. Refusing an early stop avoids
 * deleting memory from under a decoder that still owns a file.
 *
 * @param args Unused stop argument size in bytes.
 * @param argp Unused stop argument copy.
 * @return Zero when safe to unload, one while a file is still open.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    /* A busy decoder still needs its heap. Leave the module resident. */
    if (flac) return 1;
    __libcglue_deinit();
    return 0;
}
