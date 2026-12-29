/* The inputs that the shaders of the heads-up display (HUD) read while a widget, a marker or a text is drawn.
   There is one set, g_interface_draw_inputs. Each draw sets the colors, numbers or bitmap that its shader needs.
   The set also keeps the opacity of each local player's HUD. Some draws multiply it into their own opacity.
   Shaders can read it through shader_input_get_scalar. new_hud_function_evaluate and shader_external_vector_get
   supply other values to the shaders. */

#ifndef INTERFACE_DRAW_INPUTS_H
#define INTERFACE_DRAW_INPUTS_H

#include "real_math_types.h"
#include "hud_status.h"
#include "hud_widgets.h"
#include "layout_checks.h"

/* The index in widget_inputs of the opacity of a player icon. */
enum { k_player_icon_opacity_input = 3 };

/* What widgets and HUD text give to shader_pass_set (render_device.h): the shader's first stage group, stage 1 in
   that group, and the first pass of the stage in its first variant. The stage selects one of the lists of passes
   in the material's shader, by the number of an e_render_mode. The scale controls the detail of the textures.
   For models without a size on the screen it is 10000 (k_shader_scale_for_full_detail). */
enum
{
	k_widget_shader_stage_group = 0,
	k_widget_shader_stage = 1,
	k_widget_shader_pass = 0,
	k_widget_shader_variant = 0
};
#define k_widget_shader_scale 100.0f

/* The shader inputs of the current HUD draw, and the HUD opacity of each local player.
   new_hud_allocate_state clears them all once at program startup. */
struct s_interface_draw_inputs
{
	color3f marker_color;
	color3f secondary_marker_color;
	real marker_input; /* Every draw that sets it writes zero. A shader can read it by name. */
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
	vector3f shader_vector_39; /* External vector 39 reads three reals here. Nothing in src/ sets them, so they stay zero. */
	real hud_opacity[k_hud_user_count]; /* By local user. new_hud_set_opacity stores the value without clamping it. */
};

CHECK_SIZE(s_interface_draw_inputs, 0x80);
CHECK_OFFSET(s_interface_draw_inputs, widget_inputs, 0x30);
CHECK_OFFSET(s_interface_draw_inputs, tertiary_bitmap_color, 0x58);
CHECK_OFFSET(s_interface_draw_inputs, shader_vector_39, 0x64);
CHECK_OFFSET(s_interface_draw_inputs, hud_opacity, 0x70);

extern s_interface_draw_inputs g_interface_draw_inputs;

#endif
