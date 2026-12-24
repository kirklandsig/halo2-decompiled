/* Clears the style of the text drawing (g_text_draw_state, src/text_layout.cpp). player_name_draw_label has
   this code in place, and the rest of the game calls text_style_reset. */
#ifndef TEXT_STYLE_CLEAR_H
#define TEXT_STYLE_CLEAR_H

#include "globals.h"
#include <string.h>

void text_set_color(color4f const *color);

/* The text becomes left justified and white, in the first font, without a shadow and tab stops. */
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
