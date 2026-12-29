/* What the renderer keeps for each object from frame to frame. Start at s_object_drawing_state, one slot of
   the drawing cache that object_render_cache.h declares. It holds the light around the object, what its
   shaders read, and two choices for each player's view: a detail level for the whole model, and which
   version of each region (a part of the model) to draw. Such a version is called a permutation.
   Two of its parts also serve elsewhere. The HUD (the player's display) and particles fill in an
   s_shader_input_context of their own. The lighting that scripts set (SCRIPTED_LIGHTING_GET) is an
   s_lighting_record, and so is baked lighting, calculated when the level was made. */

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
	k_render_view_limit = 4,  /* one view for each player on a split screen */
	k_model_region_limit = 16,

	/* The damage_state and state_flags of a model region in its ordinary state (s_region_permutation_choice) */
	k_default_region_damage_state = 0,
	k_region_state_flags_clear = 0,

	k_sky_model_cache_bytes = 0x6a8,  /* size of g_sky_render_cache, which holds the sky model's node matrices */

	/* The two parts of u_view_stamp */
	k_view_stamp_frame_bits = 30,
	k_view_stamp_frame_mask = (1 << k_view_stamp_frame_bits) - 1,
	k_view_stamp_view_bits = 2,

	k_full_camouflage = 0xff,  /* the greatest camouflage in s_shader_input_context */

	/* The byte of object_flags that holds _object_uses_scripted_lighting_bit, and the bit's mask in that byte */
	k_scripted_lighting_flag_byte = _object_uses_scripted_lighting_bit >> 3,
	k_scripted_lighting_byte_mask = 1 << (_object_uses_scripted_lighting_bit & 7)
};

/* Light sampled from a level surface, an object's model or the sky. The renderer treats direction
   as pointing toward the light and uses its length to weight the directional lights. */
struct s_light_sample
{
	vector3f direction;
	/* Both colors use the RGB bytes of pack_color3f. Some fixed colors also set the high byte to 0xff. */
	dword surface_color;  /* of the surface itself, for the light it reflects onto the object */
	dword light_color;  /* of the light that falls on the surface */
};
CHECK_SIZE(s_light_sample, 0x14);

/* Gives the shader an ambient color, two lights and a shadow. Directions follow the incoming light.
   In a record built from a light sample, the secondary direction is the reverse of the primary, turned about
   the vertical axis. The angle comes from the entry for the kind of object in the lighting tag (the level's, or
   the game's if the level names none). Without an entry it is g_object_lighting_fill_turn_degrees, normally five. */
struct s_lighting_record
{
	union
	{
		color3f ambient_color;
		vector3f ambient_color_vector;
	};
	vector3f shadow_direction;
	/* In a record built from a sample, the length of the sample's direction. Without a tag entry, a direction
	   too short to normalize gives 0. The default lighting of render_context_initialize has 0.4 and the primary
	   light of a script 0.8. Nothing in the source reads the value back. */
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
	/* render_context_initialize and scripted_lighting_set_primary_light set this to NONE. Copies of the record
	   carry it along, but nothing uses its value. */
	short unused_lighting_value;
	byte unknown52[2];
};
CHECK_SIZE(s_lighting_record, 0x54);
CHECK_OFFSET(s_lighting_record, shadow_direction, 0xc);
CHECK_OFFSET(s_lighting_record, primary_color, 0x20);
CHECK_OFFSET(s_lighting_record, secondary_color, 0x38);

/* Identifies the frame and the player's view that a set of node matrices was built for. The renderer uses the set
   again only if both match. */
union u_view_stamp
{
	struct
	{
		dword frame : k_view_stamp_frame_bits;
		dword view : k_view_stamp_view_bits;
	};
	dword value;
};

/* Returns the value of a function, a named number that drives colors and effects in a shader.
   source is the context's object_index and name is a string handle. */
typedef real (__stdcall *t_shader_input_function)(long source, long name);

/* Holds what a shader pass can read about the thing it draws. object_index tells read_function_value whose
   values to look up: an object's index for a model, the address of the particle system for particles, and
   NONE for the HUD, whose callback ignores it. Beams lay s_beam_shader_inputs over this record, with the
   index of a queued beam in the same place. */
struct s_shader_input_context
{
	long object_index;
	t_shader_input_function read_function_value;  /* NULL leaves named inputs and the range blend at zero. */
	long node_matrices_index;  /* a handle of the render memory, or NONE */
	u_view_stamp node_matrices_stamp;  /* frame and view that own the matrices */
	s_lighting_record lighting;
	dword tints[k_object_tint_limit];  /* packed colors */
	byte tint_count;  /* A shader reads white for a tint past the last. */
	byte unknown75;
	/* The strength of the last material override of each kind to get a visible entry, multiplied by 256,
	   truncated and clamped to [0, 255]. visible_geometry_add writes camouflage for a camouflage pass and
	   overlay_opacity for any other, and leaves the other byte alone. It does this even if the replacement
	   table is full. */
	byte camouflage;  /* k_full_camouflage selects the draw stages of a fully camouflaged object. */
	byte overlay_opacity;  /* Nothing in the source reads it back. */
};
CHECK_SIZE(s_shader_input_context, 0x78);
CHECK_OFFSET(s_shader_input_context, node_matrices_index, 0x8);
CHECK_OFFSET(s_shader_input_context, lighting, 0x10);
CHECK_OFFSET(s_shader_input_context, tints, 0x64);
CHECK_OFFSET(s_shader_input_context, camouflage, 0x76);

/* One slot of the drawing cache: the lighting, shader inputs and detail choices of one object. The functions
   of the object render state work on it and call it the object's render state.
   inputs.lighting is what the object is drawn with. For an object lit by a script it is a copy of the shared
   scripted record. Failing that, for one with baked lighting it is a copy of its record in the level.
   Any other object without a parent takes light samples, and the record is built from them.
   An attached object without scripted or baked lighting uses the record of its root, the topmost parent.
   If both have a slot, the child's gets copies of the root's record and, in both light and target_light,
   of the root's light. Its flags stay as they were. */
struct s_object_drawing_state
{
	short identifier;  /* high half of the cache index */
	/* The sampler has reported success, so light and target_light may be used. It can do so without writing
	   target_light. Clearing the flag asks for a new sample. */
	bool has_light;
	bool has_lighting;  /* inputs.lighting has been built from light. Stays set when has_light is cleared. */
	long object_index;
	dword last_sample_frame;  /* g_render_frame_number at the last attempt, NONE initially */
	/* Last frame in which object_render_batch_prepare got a model of the object ready to draw, initially NONE.
	   A full cache gives up the slot that was drawn longest ago. */
	dword last_drawn_frame;
	/* Bounds center at the last successful sample, even if target_light stayed the same. */
	point3f sample_position;
	/* light is what inputs.lighting is built from, and target_light is the last sample. The blend rate grows
	   with speed from zero at 0.15 to its maximum at 30. The change is immediate if the object was not drawn in
	   the frame before, if has_light or has_lighting was clear or if g_object_lighting_blend_enabled is off. */
	s_light_sample light;
	s_light_sample target_light;
	s_shader_input_context inputs;
	/* The detail level that each view chose last, from 0 (least) to 5 (most). It is the level asked for or, if
	   that one cannot be drawn, the previous one. NONE initially or if neither can be drawn. The choice is stored
	   before the model gets its matrices, so it can change in a frame that does not draw the object. */
	signed char detail_levels[k_render_view_limit];
	/* The permutation of each region that each view last found loaded, initially the object's own.
	   NONE leaves the region out. */
	signed char permutations[k_render_view_limit][k_model_region_limit];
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

/* Returns a pointer to the lighting that scripts set, one record shared by every object they light.
   It lies in g_object_globals and spans ambient_color and scripted_lighting_tail. */
#define SCRIPTED_LIGHTING_GET() \
	((s_lighting_record *)&g_object_globals->ambient_color)

/* Returns a pointer to the drawing state at this cache index. Functions that speak of a render state or
   a cached state mean this same record. The caller must supply a live slot in the drawing cache,
   g_object_lighting_cache_pool, declared in object_render_cache.h. */
#define OBJECT_RENDER_STATE_AT(cache_index) \
	((s_object_drawing_state *)(g_object_lighting_cache_pool->data + \
		((cache_index) & k_object_pool_index_mask) * (long)sizeof(s_object_drawing_state)))

#endif
