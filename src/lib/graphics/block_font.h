#pragma once

/*
 * Draws a centered uppercase word using large rectangle-built letters.
 *
 * This is a temporary graphical text helper for early screens. It avoids font
 * assets while still drawing through the framebuffer instead of debug text.
 */
void block_font_draw_centered_word(const char *word, unsigned int color);
