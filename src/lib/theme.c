/**
 * @file theme.c
 * @brief Read only the useful part of each padded Home picture at startup.
 *
 * state/theme.c chooses the file and describes the two pages. Imagine
 * opening the 512-row background. Rows 0 through 255 go to the first
 * page. The next 16 rows complete the LCD. We can read them all at once
 * because the rows already follow one another in the file.
 *
 * Keep the unused columns on the right. They let the graphics chip find
 * each row at the same distance as in the file. No row copying, unpacking
 * or extra file access is needed when Home is drawn.
 *
 * Only the first page owns memory. A failed load leaves any previous
 * picture in place. On success both pages stay available until the theme
 * is freed or replaced after the last frame.
 */
#include "theme.h"

#include <malloc.h>
#include <pspkernel.h>
#include <stdio.h>
#include <stdlib.h>

/**
 * @brief Check the file, then load both pages with one allocation and read.
 *
 * The file on disk still has its original padded height. A background
 * cut short after 272 rows would contain every visible pixel but still be
 * a damaged file. Check its length before reserving RAM. This also avoids
 * allocating a background for each missing file in the startup search.
 *
 * @param path Borrowed filename tried by the theme search.
 * @param image Theme-owned dimensions and page addresses for one picture.
 * @return 1 after installing both pages, 0 if the old image was kept.
 */
int themeLoadTexture(const char *path, ThemeImage *image) {
	/* A missing name or layout leaves us with no file to try. */
	if (!path || !image) return 0;

	/* Stride counts stored colors per row, including the right margin.
	 * The two heights count rows in RAM. The original file height is
	 * twice the first height, so the first page can have at most 256 rows. */
	unsigned int stride = image->top.stride;
	unsigned int top = image->top.height;
	unsigned int bottom = image->bottom.height;
	/* Each page needs power-of-two dimensions. For example, 16 and 15
	 * have no set bits in common, so 16 & 15 gives zero. Check zero
	 * separately. A row must span whole 64-byte cache lines so the
	 * second page starts on the same alignment as the first. */
	if (stride < 32 || stride > 512 || (stride & (stride - 1)) ||
	    !top || top > 256 || (top & (top - 1)) ||
	    !bottom || bottom > top || (bottom & (bottom - 1))) {
		return 0;
	}
	/* The top is drawn in full. The last visible row must belong to the
	 * bottom page. Check before subtracting heights in the screen code. */
	if (!image->width || image->width > stride ||
	    image->height <= top || image->height > top + bottom) {
		return 0;
	}

	/* Each color takes two bytes in either theme format. A 512-column
	 * row takes 1,024 bytes. Keep the full file length separate from the
	 * smaller amount that will stay in memory. */
	size_t row_bytes = stride * 2;
	long file_bytes = 2 * top * row_bytes;
	size_t kept_bytes = (top + bottom) * row_bytes;
	FILE *file = fopen(path, "rb");
	/* A missing picture lets the caller try its next filename. */
	if (!file) return 0;

	/* Seeking to the end lets ftell measure the file without reading the
	 * unused tail. A failed ftell returns -1, also shorter than expected.
	 * Return to the beginning before reading the first pixel. */
	if (fseek(file, 0, SEEK_END) || ftell(file) < file_bytes || fseek(file, 0, SEEK_SET)) {
		fclose(file);
		return 0;
	}

	/* Request a 64-byte aligned start. Using a byte pointer below lets
	 * us add the exact byte count of the first page to reach the second. */
	unsigned char *pixels = memalign(64, kept_bytes);
	/* Close the stream even if memory is tight. The old image still works. */
	if (!pixels) {
		fclose(file);
		return 0;
	}

	size_t bytes_read = fread(pixels, 1, kept_bytes, file);
	fclose(file);
	/* A read can fail even after a successful length check. Discard the
	 * incomplete replacement before the graphics chip can see it. */
	if (bytes_read != kept_bytes) {
		free(pixels);
		return 0;
	}

	/* Flush both pages together so the graphics chip sees the new colors.
	 * For the background, the second address is 256 × 1,024 bytes past
	 * the first. Both pages use the same row length and color format. */
	sceKernelDcacheWritebackRange(pixels, kept_bytes);
	themeFreeTexture(image);
	image->top.pixels = pixels;
	image->bottom = (TexturePage){pixels + top * row_bytes, stride, bottom, image->top.format};
	/* The caller may now draw both pages without reopening the file. */
	return 1;
}

/**
 * @brief Release the one allocation behind both pages of a Home image.
 *
 * The bottom address points inside the top allocation. Passing it to free
 * would try to release a block that was never allocated separately. Clear
 * both addresses and leave the dimensions ready for the next load.
 *
 * @param image Theme-owned picture, already empty picture or NULL.
 */
void themeFreeTexture(ThemeImage *image) {
	/* No record means there are no addresses to clear. */
	if (!image) return;

	/* free(NULL) is safe, including after an earlier cleanup. */
	free(image->top.pixels);
	image->top.pixels = NULL;
	image->bottom.pixels = NULL;
}
