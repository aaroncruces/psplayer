/**
 * @file
 * @brief Describe a GPU texture and the elements that share it.
 *
 * Pages live with their owner (theme, font or current cover). Regions
 * borrow a page and specify a crop in texels. The screen supplies the LCD
 * position separately, so one element can appear in several places.
 */
#pragma once

/** Both layouts store two bytes per texel. Only RGBA4444 carries opacity. */
typedef enum texture_format {
	TEXTURE_RGB565,
	TEXTURE_RGBA4444
} TextureFormat;

/**
 * One linear, power-of-two texture. Its full width is also its row stride.
 * Keep this record and the aligned pixels stable until the GE finishes.
 */
typedef struct texture_page {
	void *pixels;           /**< 64-byte aligned storage, NULL until loaded. */
	unsigned short stride;  /**< Stored width in texels, including padding. */
	unsigned short height;  /**< Stored row count, including padding. */
	TextureFormat format;   /**< One pixel layout shared by every region. */
} TexturePage;

/** A rectangle measured from the top left of an existing texture page. */
typedef struct texture_region {
	const TexturePage *page; /**< Borrowed page. Regions own no pixel data. */
	unsigned short u, v;     /**< First source column and row, both inclusive. */
	unsigned short width;    /**< Number of columns sampled at natural size. */
	unsigned short height;   /**< Number of rows sampled at natural size. */
} TextureRegion;
