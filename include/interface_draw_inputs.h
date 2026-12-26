/* HUD widgets share shader inputs. Each draw sets the marker values, colors or bitmap it needs.
   Each local player has a separate HUD opacity. */

#ifndef INTERFACE_DRAW_INPUTS_H
#define INTERFACE_DRAW_INPUTS_H

#include "real_math_types.h"
#include "hud_status.h"
#include "hud_widgets.h"
#include "layout_checks.h"

enum { k_player_icon_opacity_input = 3 };

enum
{
	k_widget_shader_stage = 1
};

#define k_widget_shader_scale 100.0f

/* new_hud_allocate_state clears these inputs at the start of a game. */
struct s_shader_player_values
{
	color3f marker_color;
	point3f secondary_marker_color;
	real marker_input;
	real marker_opacity;
	real icon_timer_fraction;
	real marker_fill_fraction;
	/* Both interface_render_textured_widget and new_hud_draw_overlay_widget select the bitmap
	   that texture_stage_set_engine_source binds for _engine_texture_interface_bitmap.
	   A tag of NONE or an index outside the tag selects the default bitmap. */
	long bitmap_tag;
	long bitmap_index;
	/* Widget selectors supply four numbers that the draw code copies together. */
	union
	{
		real widget_inputs[k_hud_widget_input_count];
		color4f packed_widget_inputs;
	};
	color3f primary_bitmap_color;
	color3f secondary_bitmap_color;
	color3f tertiary_bitmap_color;
	vector3f shader_vector_39; /* External vector 39 reads three reals here. */
	real user_values[k_hud_user_count]; /* HUD opacity by local user. */
};

CHECK_SIZE(s_shader_player_values, 0x80);
CHECK_OFFSET(s_shader_player_values, widget_inputs, 0x30);
CHECK_OFFSET(s_shader_player_values, tertiary_bitmap_color, 0x58);
CHECK_OFFSET(s_shader_player_values, shader_vector_39, 0x64);
CHECK_OFFSET(s_shader_player_values, user_values, 0x70);

extern s_shader_player_values g_interface_draw_inputs;

#endif
