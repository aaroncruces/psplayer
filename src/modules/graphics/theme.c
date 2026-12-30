/**
 * @file theme.c
 * @brief Turn editable PNGs into one sheet of buttons or background strips.
 *
 * The file worker loads this module only for a sheet that needs building.
 * It lends us the sheet, already cleared to transparent black. We unpack
 * one PNG at a time. For example, Circle starts 20 rows below Cross.
 * A wrong size or unreadable image rejects the entire new sheet. Main
 * can keep drawing the previous one. Stopping the module releases libpng
 * and the temporary image, while the worker keeps the finished pixels.
 */
#include "lib/graphics/theme_cache.h"
#include <pspkernel.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The largest Classic strip takes 480 x 219 x 4 = 420,480 bytes.
 * The remaining heap covers PNG tables, decompression and file buffers. */
PSP_MODULE_INFO("YAPMPTheme", PSP_MODULE_USER, 1, 0);
PSP_HEAP_SIZE_KB(1024);
/* A PRX has no main. Pair the SDK's C library setup and teardown explicitly. */
extern void __libcglue_init(int argc, char *argv[]);
extern void __libcglue_deinit(void);

/**
 * @brief Place a decoded rectangle at its fixed position in the output sheet.
 *
 * A fully red background becomes 31 in the low five bits. A red key
 * instead needs four bits for opacity. Keep its edge rule identical
 * to the PC packer, including rounding down for negative differences.
 * @param job Borrowed sheet and layout, checked by the player.
 * @param piece Rectangle corresponding to this decoded image.
 * @param rgba Four bytes per pixel, left to right and top to bottom.
 * @return Zero for a translucent background or cancellation, one otherwise.
 */
static int place_pixels(const ThemeJob *job, const ThemePiece *piece, const unsigned char *rgba) {
    int sharp = !strcmp(job->edges, "sharp"); /* Half coverage chooses solid or clear. */
    int crisp = !strcmp(job->edges, "crisp"); /* Increase contrast around half coverage. */
    /* Each row starts at the same x. Advance by a whole sheet row,
     * leaving room for neighboring drawings and invisible padding. */
    for (int y = 0; y < piece->height; ++y) {
        /* Give playback priority without publishing part of this picture. */
        if (atomic_load(job->cancelled)) return 0;
        unsigned short *row = job->pixels + (piece->y + y) * job->stride + piece->x;
        /* Each step consumes R,G,B,A and writes one 16-bit color. */
        for (int x = 0; x < piece->width; ++x, rgba += 4) {
            int r = rgba[0], g = rgba[1], b = rgba[2], a = rgba[3];
            /* Only background rows span the full framebuffer stride. */
            if (job->stride == 512) {
                /* RGB565 has no alpha channel to preserve this transparency. */
                if (a != 255) return 0;
                row[x] = (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11);
            } else {
                /* An icon keeps the top four bits of each channel.
                 * For crisp, 95 becomes 78. The positive numerator
                 * avoids C rounding -33 / 2 toward zero instead of -17. */
                if (sharp) a = a >= 128 ? 255 : 0;
                /* Smooth leaves alpha unchanged. Clamp crisp before packing. */
                else if (crisp) {
                    a = 3 * a / 2 - 64;
                    a = a < 0 ? 0 : a > 255 ? 255 : a;
                }
                row[x] = (r >> 4) | (g & 240) | ((b >> 4) << 8) | ((a >> 4) << 12);
            }
        }
    }
    /* Every source pixel now has a destination in this sheet. */
    return 1;
}

/**
 * @brief Decode one PNG only after its dimensions match the theme layout.
 *
 * A maliciously large header must never determine our allocation. Ask
 * libpng for the dimensions first. A valid icon fits its declared rectangle
 * even if its file uses a palette or a transparent grayscale image.
 * @param job Worker-owned destination and absolute directory.
 * @param piece Single rectangle and its relative filename.
 * @return One for a complete rectangle. Zero leaves the sheet unpublished.
 */
static int decode_piece(const ThemeJob *job, const ThemePiece *piece) {
    char path[1280]; /* Room for the device, application folder and image. */
    int n = snprintf(path, sizeof(path), "%s%s", job->base, piece->path);
    /* Never read an unintended shorter path. */
    if (n < 0 || (size_t)n >= sizeof(path)) return 0;
    png_image image = {0}; /* No libpng allocations yet. */
    image.version = PNG_IMAGE_VERSION;
    int ok = 0; /* Even a header error must release the reader below. */
    /* Do not ask the library for pixels until both dimensions match. */
    if (png_image_begin_read_from_file(&image, path) &&
        image.width == piece->width && image.height == piece->height) {
        image.format = PNG_FORMAT_RGBA;
        unsigned char *rgba = malloc(PNG_IMAGE_SIZE(image));
        /* A failed allocation or a truncated PNG must leave no partial row. */
        if (rgba && png_image_finish_read(&image, NULL, rgba, 0, NULL))
            ok = place_pixels(job, piece, rgba);
        free(rgba);
    }
    png_image_free(&image);
    /* The caller can discard the sheet without releasing any libpng memory. */
    return ok;
}

/**
 * @brief Convert all images for the worker's one requested page.
 *
 * The PSP uses register gp to find module variables. Select this module
 * before using its C library and restore the player's register on every
 * exit. No function in the module runs while the GPU is using these rows.
 * @param job Player-owned paths, dimensions and destination for this call.
 * @return One for the whole page, zero to leave the displayed version alone.
 */
static int build_sheet(const ThemeJob *job) {
    void *previous; /* The player still needs its own data after our call. */
    __asm__ volatile("move %0, $gp\n\tla $gp, _gp" : "=r"(previous) : : "memory");
    int ok = 1;
    /* Each pass adds one rectangle. The first failure ends the loop
     * because an incomplete row of buttons would hide a control. */
    for (int i = 0; ok && i < job->count; ++i) {
        ok = decode_piece(job, &job->pieces[i]);
        /* The path lives in the worker's request. Copy its address before
         * unloading this reader so Settings can identify the bad image. */
        if (!ok) *job->failed = job->pieces[i].path;
    }
    __asm__ volatile("move $gp, %0" : : "r"(previous) : "memory");
    return ok; /* The worker owns the only copy that outlives this call. */
}

/**
 * @brief Give the file worker an entry point for this module's lifetime.
 *
 * The PSP copies the startup message. Its one pointer still leads back to
 * the variable where the worker expects to find the converter's address.
 * @param args Size in bytes of that pointer.
 * @param argp PSP's temporary copy of the pointer.
 * @return Zero when ready, one to refuse an incomplete request.
 */
int module_start(SceSize args, void *argp) {
    ThemeReader **slot = argp;
    /* A missing destination would leave the worker without an entry. */
    if (args != sizeof(*slot) || !slot || !*slot) return 1;
    char *argv[] = {"theme.prx", NULL}; /* The C library expects a program name. */
    __libcglue_init(1, argv);
    **slot = build_sheet;
    return 0; /* The worker can now call the reader on its own thread. */
}

/**
 * @brief Release PNG decoder memory after the file worker has finished.
 *
 * At this point all pictures have closed. The completed sheet belongs
 * to the player, so removing this module cannot invalidate the result.
 * @param args Unused message length in bytes.
 * @param argp Unused shutdown message.
 * @return Zero to allow unloading.
 */
int module_stop(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    __libcglue_deinit();
    return 0; /* No code in this reader is needed for rendering. */
}
