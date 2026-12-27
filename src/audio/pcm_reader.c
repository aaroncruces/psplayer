/**
 * @file pcm_reader.c
 * @brief Feed WAV or FLAC to the speakers a small piece at a time.
 *
 * decoder.c calls this on the audio thread for one selected song. A WAV
 * already stores left and right samples side by side. For FLAC the CPU
 * unpacks compressed sound using libFLAC, which hands us one array per
 * ear. Join them before returning the same layout as WAV. Only the FLAC
 * path allocates space for an unpacked frame. Closing frees it even after
 * a bad seek. No sample buffer crosses into the drawing thread.
 */
#include "pcm_reader.h"

#include <FLAC/stream_decoder.h>
#include <malloc.h>
#include <string.h>

/* At most 4,608 stereo pairs per compressed frame for this first reader.
 * The output channel keeps one size even across different FLAC frames.
 *
 * decoded [0,4608) pairs       output bank 0 or 1 [0,1024) pairs
 *          L R L R ...    -->  L R L R ...  (4 KiB per bank)
 *          first..ready        only the final submission can be short
 */
enum { MAX_PAIRS = 4608, OUTPUT_PAIRS = 1024 };
static int16_t output[2][OUTPUT_PAIRS * 2] __attribute__((aligned(64)));
static unsigned int bank;             /* Alternate banks while the PSP drains one. */
static FILE *wave;                    /* Only a WAV is read directly by us. */
static FLAC__StreamDecoder *flac;     /* Owns the FLAC file until deletion. */
static int16_t *decoded;              /* 18 KiB for one interleaved FLAC frame. */
static unsigned int first, ready;     /* Unread pairs occupy [first, ready). */
static unsigned int rate;             /* Validated frames per second. */
static uint64_t remaining;            /* Pairs left from a known total. */
static int known_length, failed;      /* Unknown FLAC length needs a real end marker. */

/**
 * @brief Check the recording before accepting any decompressed samples.
 *
 * The first metadata record describes the largest frame. Refuse a recording
 * that would exceed our scratch space or need a different sample conversion.
 *
 * @param decoder Library handle for this call, owned by pcm_open.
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
    /* Leaving rate at zero makes pcm_open reject unsupported recordings. */
    if (info->channels != 2 || info->bits_per_sample != 16 ||
        info->max_blocksize > MAX_PAIRS) return;
    rate = info->sample_rate;
    remaining = info->total_samples;
    known_length = remaining != 0;
}

/**
 * @brief Copy one unpacked frame while libFLAC still owns both channels.
 *
 * Pair 3 needs slots 6 and 7. The 16-bit check ensures narrowing each
 * library value loses no bits. Seeking can deliver a shorter first frame.
 *
 * @param decoder Borrowed library handle.
 * @param frame Description of the sound delivered this time.
 * @param channels Temporary arrays of left and right values.
 * @param context Unused per-reader pointer.
 * @return Continue after copying, or abort on a changed or oversized frame.
 */
static FLAC__StreamDecoderWriteStatus flac_frame(const FLAC__StreamDecoder *decoder,
        const FLAC__Frame *frame, const FLAC__int32 * const channels[], void *context) {
    (void)decoder;
    (void)context;
    const FLAC__FrameHeader *h = &frame->header;
    /* Check each actual frame too. A bad file could contradict its header. */
    if (h->channels != 2 || h->bits_per_sample != 16 || h->sample_rate != rate ||
        !h->blocksize || h->blocksize > MAX_PAIRS) return FLAC__STREAM_DECODER_WRITE_STATUS_ABORT;
    /* Advance one pair at a time and stop before the first missing sample. */
    for (unsigned int i = 0; i < h->blocksize; ++i) {
        decoded[2 * i] = channels[0][i];
        decoded[2 * i + 1] = channels[1][i];
    }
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
 * @brief Close only the resources acquired for this recording.
 *
 * The library closes its own file. A WAV belongs to us directly. Clear
 * both pointers so even a failed first open can be followed by another.
 */
void pcm_close(void) {
    /* The WAV open may have failed before a file was acquired. */
    if (wave) fclose(wave);
    /* Deleting the decoder also finishes an initialized FLAC stream. */
    if (flac) FLAC__stream_decoder_delete(flac);
    free(decoded);
    decoded = NULL;
    flac = NULL;
    wave = NULL;
}

/**
 * @brief Open the chosen reader and move to the listener's bookmark.
 *
 * Use a wide count before multiplying the time by the sample rate. WAV
 * seeks relative to the first sample. FLAC seeks by pair number and can
 * already fill decoded during that call, so clear the counters beforehand.
 *
 * @param path Borrowed full filename.
 * @param format Reader chosen by decoder_open.
 * @param second Whole seconds from the start.
 * @return Validated sample rate, or -1 after cleanup.
 */
int pcm_open(const char *path, AudioFormat format, unsigned int second) {
    first = ready = rate = 0;
    failed = known_length = 0;
    remaining = 0;
    /* A WAV needs only an ordinary file and a count of its sample pairs. */
    if (format == AUDIO_WAV) {
        wave = fopen(path, "rb");
        /* With no handle there is nothing to clean up. */
        if (!wave) return -1;
        AudioHeader header = audio_probe(wave, format);
        rate = header.rate;
        remaining = header.frames;
        known_length = 1;
    } else {
        /* Keep the larger scratch buffer off the worker's 32 KiB stack. */
        decoded = malloc(MAX_PAIRS * 2 * sizeof(*decoded));
        flac = FLAC__stream_decoder_new();
        /* Stop at the first failed step. Successful metadata processing
         * calls flac_header before we use rate or remaining. */
        if (!decoded || !flac || FLAC__stream_decoder_init_file(flac, path, flac_frame,
            flac_header, flac_error, NULL) != FLAC__STREAM_DECODER_INIT_STATUS_OK ||
            !FLAC__stream_decoder_process_until_end_of_metadata(flac) || failed) goto error;
    }
    uint64_t skip = (uint64_t)second * rate;
    /* Reject a missing header, unsupported speed or bookmark past the end. */
    if ((rate != 44100 && rate != 48000) || (known_length && skip >= remaining)) goto error;
    /* At time zero both files already point at the first sound. */
    if (skip) {
        /* Four bytes per pair must fit a signed PSP file offset. */
        if (wave) {
            /* A failed seek must never start a bookmarked song at zero. */
            if (skip > INT32_MAX / 4 || fseek(wave, (long)(skip * 4), SEEK_CUR)) goto error;
        } else {
            /* libFLAC finds the compressed frame and discards the unwanted prefix. */
            if (!FLAC__stream_decoder_seek_absolute(flac, skip) || failed) goto error;
        }
        /* Unknown totals use the decoder's end marker instead of subtraction. */
        if (known_length) remaining -= skip;
    }
    return rate;

error:
    /* The caller can now retry without leaking the file or the scratch buffer. */
    pcm_close();
    return -1;
}

/**
 * @brief Return a regular output block even when FLAC frames span two calls.
 *
 * For example, 4,608 pairs fill four blocks and leave 512 pairs. Start
 * the next block with those 512 and take the other 512 from the next
 * frame. Changing the channel length every frame would interrupt sound.
 *
 * @param[out] samples Borrowed block until the next read, NULL if no output.
 * @return Pairs to submit, zero at end, or -1 on corruption or a short read.
 */
int pcm_read(int16_t **samples) {
    *samples = NULL;
    /* Stop at the end of the sound, even if WAV tags follow the samples. */
    if (known_length && !remaining) return 0;
    unsigned int want = known_length && remaining < OUTPUT_PAIRS ? remaining : OUTPUT_PAIRS;
    int16_t *out = output[bank];
    unsigned int count = 0;
    /* Little-endian WAV already matches the PSP's left/right memory layout. */
    if (wave) {
        count = fread(out, 4, want, wave);
        /* A missing pair before the declared end is a truncated file. */
        if (count != want) return -1;
    } else {
        /* Each pass copies more pairs or asks for the next frame. End of
         * stream stops even a recording with no total in its header. */
        while (count < want) {
            /* Leave any tail from the previous frame in place until used. */
            if (first == ready) {
                /* End before a promised pair means a damaged recording. */
                if (FLAC__stream_decoder_get_state(flac) == FLAC__STREAM_DECODER_END_OF_STREAM) {
                    /* An unknown total can still have a final partial block. */
                    if (known_length) return -1;
                    break;
                }
                /* A successful callback supplies new pairs. Recheck end on
                 * the next pass because the final read may supply none. */
                if (!FLAC__stream_decoder_process_single(flac) || failed) return -1;
                continue;
            }
            unsigned int take = ready - first;
            /* Keep the unused tail for the next submission. */
            if (take > want - count) take = want - count;
            memcpy(out + count * 2, decoded + first * 2, take * 4);
            first += take;
            count += take;
        }
    }
    /* An unknown-length FLAC can run out exactly on a block boundary. */
    if (!count) return 0;
    /* Count real pairs before adding any silence at the very end. */
    if (known_length) remaining -= count;
    /* The PSP SRC channel needs at least 17 pairs. Zero-fill just the
     * missing tail so a tiny last block cannot replay stale samples. */
    if (count < 17) {
        memset(out + count * 2, 0, (17 - count) * 4);
        count = 17;
    }
    bank ^= 1; /* Toggle between 0 and 1, leaving this block untouched. */
    *samples = out;
    return count;
}
