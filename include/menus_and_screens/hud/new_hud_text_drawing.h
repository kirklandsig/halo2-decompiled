/* Draws the text widgets of the HUD layouts: numbers, player names and messages. */

#ifndef NEW_HUD_TEXT_DRAWING_H
#define NEW_HUD_TEXT_DRAWING_H

#include "base_definitions.h"

/* Draws a text widget relative to its anchor. status_data points to an s_hud_player_status and widget_bytes
   to an s_text_widget. input_values holds the four numbers the widget selects by e_hud_widget_input.
   The current view supplies the screen coordinates. user_index is unused.
   Skips the draw if the text or shader is missing or the chosen font still needs characters. */
void __stdcall new_hud_draw_text_widget(
	long user_index, byte const *status_data, byte const *widget_bytes, real const *input_values);

#endif
