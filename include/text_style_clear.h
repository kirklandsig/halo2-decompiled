#ifndef TEXT_STYLE_CLEAR_H
#define TEXT_STYLE_CLEAR_H

/* Clearing the text style (g_text_draw_state, src/text_layout.cpp). Retail
   inlines it into 0x15e530 and calls the out-of-line copy (text_style_reset)
   elsewhere. */

#include "globals.h"
#include <string.h>

void text_set_color(color4f const *color);

/* clears the text style (font, tab stops, flags, justification) and selects the first global colour */
inline void text_style_clear()
{
	memset(&g_text_draw_state, 0, sizeof(g_text_draw_state));
	g_text_draw_state.font = 0;
	g_text_draw_state.tab_stop_count = 0;
	g_text_draw_state.flags = 0;
	g_text_draw_state.justification = 0;
	g_text_draw_state.first_line_indent = 0;
	g_text_draw_state.hanging_indent = 0;
	text_set_color(g_color_argb_white);
}

#endif
