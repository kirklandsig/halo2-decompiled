/* Prepares HUD widgets for drawing: the text and font of a text widget for the current layout size, and the
   rotation, offset and scale of a text or bitmap widget. Curves in the layout tag compute these three from
   HUD values. */

#ifndef NEW_HUD_WIDGET_LAYOUT_H
#define NEW_HUD_WIDGET_LAYOUT_H

#include "base_definitions.h"

struct s_text_widget;
struct s_hud_player_status;
struct color4f;
struct s_widget_transform_block;
struct point2f;

/* Writes a number, the name of status->recent_talker or a message to a buffer of
   k_hud_message_text_length UTF-16 units. A missing talker gives an empty name.
   An unknown font selector gives NONE. Without text or a shader neither output changes.
   widget_inputs holds the widget's four input numbers (e_hud_widget_input), not a color. A widget that
   shows a number can read them by name. */
void __fastcall new_hud_prepare_widget_text(
	s_text_widget const *widget, s_hud_player_status const *status, color4f const *widget_inputs, word *text,
	long *font);

/* Requests characters and returns true when all are ready, the font is unavailable or the widget lacks
   text or a shader. The request uses the current font even if the widget draws in another font. */
bool __fastcall new_hud_text_is_ready(
	s_text_widget const *widget, long unused_user_index, s_hud_player_status const *status,
	color4f const *widget_inputs);

/* Changes the widget's position and axes in place by the first transform of the block. An empty block
   leaves all three unchanged. The transform's flags independently enable rotation in radians, movement
   along the rotated axes and scaling of those axes, in that order. */
void __fastcall new_hud_apply_widget_transform(
	s_widget_transform_block const *block, point2f *position, point2f *axis_x, point2f *axis_y);

#endif
