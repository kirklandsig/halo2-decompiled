/* What the renderer and the shader passes share, all in g_shader_input_state: the light being drawn and its
   projection, the state of the current pass with its inputs (s_shader_pass_state in shader_pass_state.h), and the
   stipple patterns, which fade objects by drawing only some of their pixels. */

#ifndef SHADER_INPUT_STATE_H
#define SHADER_INPUT_STATE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "render_pass_states.h"

enum
{
	k_light_screen_bound_count = 6,
	k_light_projection_reals = 36,
	k_unshifted_projection_reals = 8,
	k_shader_pass_state_bytes = 0x1fc0,
	k_changed_input_mask_words = 5,
	k_stipple_pattern_count = 17,
	k_stipple_pattern_rows = 32,
};

/* Indices in input_masks. Each low word covers keys 0 through 31. */
enum
{
	_shader_input_mask_scalar_low = 0,
	_shader_input_mask_scalar_high = 1,
	_shader_input_mask_vector_low = 2,
	_shader_input_mask_vector_high = 3,
	_shader_input_mask_switches = 4,
};

/* The two colors light_begin_rendering prepares for the light passes. A light from the game has a record
   in g_lights. The light of an object shadow has none. */
struct s_light_color_pair
{
	/* For a light from the game, the primary color uses the distance fade times the light strength.
	   The secondary color uses the smaller of the fade and its limit. */
	vector3f primary_color;
	/* Black skips passes that require a second color. */
	vector3f secondary_color;
};

/* light_begin_rendering fills the light fields. The shader passes share the state in data. The unknown parts are
   named and sized by their addresses in the original executable, where the record begins at 0x4858c4. */
struct s_shader_input_state
{
	/* The definition of the light being drawn, from its tag or from the shadow light of objects.
	   light_begin_rendering sets it. The pointer and the input masks lie in the same record, so
	   light_apply_shader_constants reads the pointer again after shader_inputs_set_context
	   changes the masks. It still names the same light definition. */
	s_light_projection_definition *light_projection_tag;
	/* An e_light_kind. A spherical light has no projected bitmap or cone. */
	short light_kind;
	byte unknown_4858ca[0x4858cc - 0x4858ca];
	/* The object index is NONE when the light has no marker attachment. */
	long attached_object_index;
	/* Only lights from the game supply the sphere center and radius below. */
	bool has_bounding_sphere;
	byte unknown_4858d1[0x485934 - 0x4858d1];
	point3f bounding_center;
	real light_radius;
	s_light_color_pair colors;
	/* The shader constants use both colors multiplied by this intensity. */
	real intensity;
	/* Each light clears this value and nothing reads it. */
	real unused_light_value;
	/* Left, right, top and bottom in pixels, then the far and near limits in camera z. */
	real light_screen_bounds[k_light_screen_bound_count];
	/* The device takes the light's origin, texture projection, falloff and colors as nine rows
	   of four numbers. The named fields end at the second color's blue. */
	union
	{
		real projection_constants[k_light_projection_reals];
		s_light_projection_constants projection;
	};
	/* During light_begin_rendering, light_build_projection_constants saves two projection rows
	   before the texture offset is added. */
	real unshifted_projection_rows[k_unshifted_projection_reals];
	/* Both colors are halved once if the brightest component exceeds 1 and twice if it exceeds 2. */
	long color_halvings;
	real shadow_opacity;
	real shadow_resolution_scale;
	real primary_color_fade;
	real secondary_color_fade;
	real shadow_filter_fade;
	/* The caller sets this flag when it enables shadows for the light. */
	byte casts_shadow;
	byte unknown_485a45[2];  /* the second byte is g_object_shadows_rendering */
	byte shadow_border_mode;  /* e_shadow_border_mode, set by light_shadow_set_constants */
	/* g_shader_input_context and g_render_model_transform_table lie in this range. */
	byte shader_context_and_transform_storage[0x485a60 - 0x485a48];
	long bitmap_index;  /* bitmap within the current lightmap's bitmap tag, or NONE */
	/* shader_pass_set copies the next four from the material's shader tag, or sets them to zero for any other tag.
	   The first two select parts of the pixel program (shader_external_index_get). */
	long secondary_color_mode;
	long shader_switch_5;
	real primary_light_scale;
	real ambient_light_boost;
	/* The render flags, display setup, clip distances and texture stage dimensions have their own globals. */
	byte unknown_485a74[0x485b14 - 0x485a74];
	vector3f last_view_forward;  /* draw_all_views saves the camera direction after each player view */
	/* Includes g_game_loop_frame_seconds and g_material_detail_scales. */
	byte unknown_485b20[0x485b48 - 0x485b20];
	union
	{
		byte data[k_shader_pass_state_bytes];  /* s_shader_pass_state in shader_pass_state.h */
		struct
		{
			byte pass_selection_and_scale[0x30];  /* material_tag to scale_bias in s_shader_pass_state */
			/* The dirty masks of s_shader_pass_state. A set bit means the next pass that uses the input must read it
			   again. Words 0 and 1 cover scalars, 2 and 3 cover vectors, and 4 covers switches. */
			dword input_masks[k_changed_input_mask_words];
			/* scalar_mask to changed_constants there, and eight bytes more */
			byte inputs_and_program_state[0x1740 - 0x44];
			/* Stipple patterns from empty to fully opaque. Each word holds one row of pixels. */
			dword stipple_patterns[k_stipple_pattern_count][k_stipple_pattern_rows];
		};
	};
};
CHECK_SIZE(s_shader_input_state, k_shader_pass_state_bytes + 0x284);

CHECK_LAYOUT(offsetof(s_shader_input_state, unshifted_projection_rows) == 0x485a0c - 0x4858c4 &&
	offsetof(s_shader_input_state, casts_shadow) == 0x485a44 - 0x4858c4 &&
	offsetof(s_shader_input_state, attached_object_index) == 0x4858cc - 0x4858c4 &&
	offsetof(s_shader_input_state, projection_constants) == 0x48597c - 0x4858c4);
CHECK_OFFSET(s_shader_input_state, projection, offsetof(s_shader_input_state, projection_constants));
CHECK_OFFSET(s_shader_input_state, last_view_forward, 0x485b14 - 0x4858c4);
CHECK_LAYOUT(offsetof(s_shader_input_state, input_masks) == 0x284 + 0x30);
CHECK_LAYOUT(offsetof(s_shader_input_state, stipple_patterns) == 0x284 + 0x1740);

extern s_shader_input_state g_shader_input_state;

#endif
