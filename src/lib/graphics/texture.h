/**
 * @file texture.h
 * @brief Describe which part of a stored picture to draw.
 *
 * Imagine a picture that holds a whole alphabet in a grid. That picture is a
 * texture page. The rectangle around one letter is a region. A single
 * picture shared this way is called a texture atlas. We can draw the same
 * letter in two places without storing it twice.
 *
 * The coordinates u and v say where to read inside the picture. The drawing
 * function's x and y say where to put it on the LCD. Both start at the top
 * left and increase to the right and down. A picture pixel is also called a
 * texel. The stride counts how many texels separate the starts of
 * consecutive rows. The visible width of a page can be much smaller.
 * A button page uses just 32 columns of a 512-pixel framebuffer row.
 *
 * A region holds an address, so anyone using that region still needs the
 * original picture. Keep it in memory until the graphics chip has finished
 * drawing.
 */
#pragma once

/** Two formats fit a color into 16 bits. RGB565 assigns five bits to
 * red, six to green and five to blue. RGBA4444 gives four bits to each
 * and uses the last four for how much of the background shows through.
 * RGBA8888 uses four bytes so each icon pixel fits one framebuffer slot. */
typedef enum texture_format {
	TEXTURE_RGB565,
	TEXTURE_RGBA4444,
	TEXTURE_RGBA8888
} TextureFormat;

/** For example, a 168-pixel cover sits in a 256-pixel row. To find its
 * second row, skip all 256 stored colors. Reading at 168 would put us in
 * the unused right margin of row one. */
typedef struct texture_page {
	void *pixels;           /**< 64-byte aligned storage, NULL until loaded. */
	unsigned short width;   /**< Columns the graphics chip may sample. */
	unsigned short height;  /**< Stored row count, including padding. */
	unsigned short stride;  /**< Distance in texels between the starts of two rows. */
	TextureFormat format;   /**< One pixel layout shared by every region. */
} TexturePage;

/** Select a rectangle without copying the image. Several regions can
 * point at the same page, so releasing that page affects every region
 * that refers to it. */
typedef struct texture_region {
	const TexturePage *page; /**< The page holding the colors. Keep it alive while using this region. */
	unsigned short u, v;     /**< First source column and row, both inclusive. */
	unsigned short width;    /**< Number of columns sampled at natural size. */
	unsigned short height;   /**< Number of rows sampled at natural size. */
} TextureRegion;
