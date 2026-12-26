/**
 * @file
 * @brief Draw the fallback HOME label from rectangles in the current back
 *        buffer. No font file or heap storage is needed.
 */
#pragma once

/**
 * @brief Center the four fallback letters when Home has no background.
 * @param color Packed 8888 stroke color.
 */
void block_font_draw_home(unsigned int color);
