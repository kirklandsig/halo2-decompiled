/* The drawing cache holds each object's light samples and shader inputs.
   Each player's view remembers its detail level and which version of each model region
   to draw. That version is the region's permutation. */

#ifndef OBJECT_DRAWING_STATE_H
#define OBJECT_DRAWING_STATE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "object_base_type.h"
#include "object_datum.h"

enum
{
	k_object_tint_limit = 4,
	k_render_view_limit = 4,
	k_model_region_limit = 16,
	k_default_region_damage_state = 0,
	k_region_state_flags_clear = 0,
	k_sky_model_cache_bytes = 0x6a8,
	k_view_stamp_frame_bits = 30,
	k_view_stamp_frame_mask = (1 << k_view_stamp_frame_bits) - 1,
	k_view_stamp_view_bits = 2,
	k_scripted_lighting_flag_byte = _object_uses_scripted_lighting_bit >> 3,
	k_scripted_lighting_byte_mask = 1 << (_object_uses_scripted_lighting_bit & 7)
};

/* Light sampled from a level surface, an object's model or the sky. The renderer treats direction
   as pointing toward the light and uses its length to weight the directional lights. */
struct s_light_sample
{
	vector3f direction;
	dword surface_color;  /* packed surface color */
	dword light_color;  /* packed incident light */
};
CHECK_SIZE(s_light_sample, 0x14);

/* Gives the shader an ambient color, two lights and a shadow. Directions follow the incoming light.
   The secondary light starts opposite the primary and turns about the vertical axis
   by the configured angle or five degrees in the fallback. */
struct s_lighting_record
{
	union
	{
		color3f ambient_color;
		vector3f ambient_color_vector;
	};
	vector3f shadow_direction;
	/* Length of the sampled direction, or a preset value for synthetic lighting. */
	real direction_length;
	real shadow_intensity;
	union
	{
		color3f primary_color;
		vector3f primary_color_vector;
	};
	vector3f primary_direction;
	union
	{
		color3f secondary_color;
		vector3f secondary_color_vector;
	};
	vector3f secondary_direction;
	/* Scripted lighting and shader context setup set this to NONE. The renderer copies it but never tests it. */
	short unused_lighting_value;
	byte unknown52[2];
};
CHECK_SIZE(s_lighting_record, 0x54);
CHECK_OFFSET(s_lighting_record, shadow_direction, 0xc);
CHECK_OFFSET(s_lighting_record, primary_color, 0x20);
CHECK_OFFSET(s_lighting_record, secondary_color, 0x38);

/* The renderer compares both fields before reusing a set of node matrices. */
union u_view_stamp
{
	struct
	{
		dword frame : k_view_stamp_frame_bits;
		dword view : k_view_stamp_view_bits;
	};
	dword value;
};

/* Gives the value of a function by its name, a string handle. source is the context's object_index. */
typedef real (__stdcall *t_shader_input_function)(long source, long name);

/* Holds the inputs for a shader pass. read_function_value takes an object index,
   NONE for the HUD or a particle system address.
   Beams use s_beam_shader_inputs with a queue index instead. */
struct s_shader_input_context
{
	long object_index;  /* or the address of a particle system */
	t_shader_input_function read_function_value;
	long node_matrices_index;  /* a handle of the render memory, or NONE */
	u_view_stamp node_matrices_stamp;  /* frame and view that own the matrices */
	s_lighting_record lighting;
	dword tints[k_object_tint_limit];  /* packed colors */
	byte tint_count;
	byte unknown75;
	/* Material overrides multiply the pass's strength by 256, truncate and clamp to [0, 255]. */
	byte camouflage;  /* 0xff selects the full camouflage draw stages */
	byte overlay_opacity;
};
CHECK_SIZE(s_shader_input_context, 0x78);
CHECK_OFFSET(s_shader_input_context, node_matrices_index, 0x8);
CHECK_OFFSET(s_shader_input_context, lighting, 0x10);
CHECK_OFFSET(s_shader_input_context, tints, 0x64);
CHECK_OFFSET(s_shader_input_context, camouflage, 0x76);

/* The renderer builds inputs.lighting from the root's current light, which can blend toward
   the sample in target_light. Scripted and baked lighting take precedence.
   A cached child sharing the root's record copies the root's current light into both light
   and target_light without changing either flag. */
struct s_object_drawing_state
{
	short identifier;  /* high half of the cache index */
	bool has_light;  /* sample usable by the cache */
	bool has_lighting;  /* update built a record, even if the sample is now invalid */
	long object_index;
	dword last_sample_frame;  /* g_render_frame_number at the last attempt, NONE initially */
	dword last_drawn_frame;  /* last frame a model entered the batch, initially NONE */
	/* Bounds center at the last successful sample, even if target_light stayed the same. */
	point3f sample_position;
	s_light_sample light;
	s_light_sample target_light;
	s_shader_input_context inputs;
	/* Each view stores the requested detail level or the previous one, or NONE initially or if neither can be drawn. */
	signed char detail_levels[k_render_view_limit];
	signed char permutations[k_render_view_limit][k_model_region_limit];  /* per region, NONE to omit it */
};
CHECK_SIZE(s_object_drawing_state, 0x100);
CHECK_OFFSET(s_object_drawing_state, object_index, 0x4);
CHECK_OFFSET(s_object_drawing_state, light, 0x1c);
CHECK_OFFSET(s_object_drawing_state, inputs, 0x44);
CHECK_OFFSET(s_object_drawing_state, detail_levels, 0xbc);
CHECK_OFFSET(s_object_drawing_state, permutations, 0xc0);

/* Returns a nonzero value if the object uses the shared scripted lights.
   Some callers have only an s_object pointer. The test reads one byte of the common object's flags. */
#define OBJECT_IS_LIT_BY_SCRIPT(object) \
	(((byte const *)&((s_object_common_datum const *)(object))->object_flags)[k_scripted_lighting_flag_byte] \
		& k_scripted_lighting_byte_mask)
/* Points to the shared record spanning ambient_color and scripted_lighting_tail. */
#define SCRIPTED_LIGHTING_GET() \
	((s_lighting_record *)&g_object_globals->ambient_color)

/* Returns a pointer to the drawing state at this cache index.
   The caller must supply a live slot in the drawing cache declared in object_render_cache.h. */
#define OBJECT_RENDER_STATE_AT(cache_index) \
	((s_object_drawing_state *)(g_object_lighting_cache_pool->data + \
		((cache_index) & k_object_pool_index_mask) * (long)sizeof(s_object_drawing_state)))

#endif
