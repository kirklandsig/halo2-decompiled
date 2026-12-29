/* Resets the text drawing style in g_text_draw_state to its defaults. Drawing a player name restores the
   default text style afterward, and text_style_reset uses the same defaults. */

#ifndef TEXT_STYLE_CLEAR_H
#define TEXT_STYLE_CLEAR_H

#include "globals.h"
#include <string.h>
#include "text_layout.h"

/* Selects the first font with left justification, no shadow and no tab stops. The brightness limit
   in text_set_color reduces white to 0.68 in each RGB channel. */
inline void text_style_clear()
{
	memset(&g_text_draw_state, 0, sizeof(g_text_draw_state));
	g_text_draw_state.font = 0;
	g_text_draw_state.tab_stop_count = 0;
	g_text_draw_state.flags = 0;
	g_text_draw_state.justification = _text_justification_left;
	g_text_draw_state.first_line_indent = 0;
	g_text_draw_state.hanging_indent = 0;
	text_set_color(g_color_argb_white);
}

#endif
