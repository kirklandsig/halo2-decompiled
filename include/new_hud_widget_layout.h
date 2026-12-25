/* Prepares HUD widgets for drawing: the text of a text widget and its font, and the rotation, offset and
   scale that a widget's functions give it. */

#ifndef NEW_HUD_WIDGET_LAYOUT_H
#define NEW_HUD_WIDGET_LAYOUT_H

#include "base_definitions.h"

struct s_text_widget;
struct s_hud_player_status;
struct color4f;
struct s_widget_transform_block;
struct point2f;

/* Gives the text of a widget (k_hud_message_text_length units) and its font for the layout size. */
void __fastcall new_hud_prepare_widget_text(
	s_text_widget const *widget, s_hud_player_status const *state, color4f const *widget_inputs, word *text,
	long *font);

/* Requests the characters of a text widget and reports whether all are ready. It asks for them in the font
   that is set at the time, not in the one selected for the widget. */
bool __fastcall new_hud_text_is_ready(
	s_text_widget const *widget, long unused, s_hud_player_status const *state, color4f const *widget_inputs);

/* Evaluates the widget's functions to rotate its axes, move its position along the rotated axes and scale
   them. */
void __fastcall new_hud_apply_widget_transform(
	s_widget_transform_block const *block, point2f *position, point2f *axis_x, point2f *axis_y);

#endif
