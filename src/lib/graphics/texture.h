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
 * @verbatim
 *   Page          Where     Width × height   Stride   One row step
 *   Classic key   VRAM         32 × 256       512      1,024 bytes
 *   Background A  VRAM        512 × 256        512      1,024 bytes
 *   Background B  VRAM        512 × 64         512      1,024 bytes
 *   Cover         RAM         256 × 256       256        512 bytes
 *   Font          RAM         128 × 128       128        256 bytes
 * @endverbatim
 *
 * Follow the key sheet's first two rows. Starting at its first pixel,
 * read 32 colors. A further 480 colors belong to the visible part of
 * the next screen row. Skipping those brings you to the next key row.
 *
 * A region holds an address, so anyone using that region still needs the
 * original picture. Keep it in memory until the graphics chip has finished
 * drawing.
 */
#pragma once

/** Two formats fit a color into 16 bits. RGB565 assigns five bits to
 * red, six to green and five to blue. RGBA4444 gives four bits to each
 * and uses the last four for how much of the background shows through.
 * A value of 0 hides the icon pixel and 15 covers the background fully.
 *
 * @verbatim
 *   Bits in one stored value, most significant on the left
 *   RGB565       BBBBB GGGGGG RRRRR           2 bytes, opaque
 *   RGBA4444     AAAA BBBB GGGG RRRR          2 bytes, font and icons
 * @endverbatim
 *
 * The GE reads the source according to this field. The destination
 * format is set separately in framebuffer_init(). For example, the
 * GE reads a key as RGBA4444, blends its edges with the background
 * and writes the result into the visible RGB565 area. */
typedef enum texture_format {
	TEXTURE_RGB565,
	TEXTURE_RGBA4444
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
