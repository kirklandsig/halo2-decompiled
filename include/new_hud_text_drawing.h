/* Draws the text widgets of the HUD layouts: numbers, player names and messages. */

#ifndef NEW_HUD_TEXT_DRAWING_H
#define NEW_HUD_TEXT_DRAWING_H

#include "base_definitions.h"

/* Draws a text widget at its anchor, moved by the offset for the layout size and by the widget's
   functions. */
void __stdcall new_hud_draw_text_widget(
	long user_index, byte const *status_data, byte const *widget_data, real const *input_values);

#endif
