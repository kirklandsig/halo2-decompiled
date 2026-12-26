/* What the renderer keeps of each object from frame to frame, in the pool g_object_lighting_cache_pool: the
   light sampled around the object, the inputs that its shaders are given, and the detail level and the
   permutations that the view of each player showed last. */

#ifndef OBJECT_DRAWING_STATE_H
#define OBJECT_DRAWING_STATE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The baked light at a point of a surface. direction leads toward the light. Its length, 1 at most, tells how
   far the light comes from that side only. The colors are packed: that of the surface itself and that of the
   light that falls on it. */
struct s_light_sample
{
	vector3f direction;
	dword surface_color;
	dword light_color;
};
CHECK_SIZE(s_light_sample, 0x14);

/* The light an object is drawn with (object_lighting_build_record): an ambient color and two lights, the
   second one roughly opposite the first. The directions are those in which light and shadow fall. */
struct s_lighting_record
{
	union { color3f ambient_color; vector3f ambient_color_vector; };
	vector3f shadow_direction;
	real direction_length;  /* of the sample */
	real shadow_intensity;
	union { color3f primary_color; vector3f primary_color_vector; };
	vector3f primary_direction;
	union { color3f secondary_color; vector3f secondary_color_vector; };
	vector3f secondary_direction;
	short unknown50;
	byte unknown52[2];
};
CHECK_SIZE(s_lighting_record, 0x54);
CHECK_OFFSET(s_lighting_record, shadow_direction, 0xc);
CHECK_OFFSET(s_lighting_record, primary_color, 0x20);
CHECK_OFFSET(s_lighting_record, secondary_color, 0x38);

/* Bit 24 of an object's flags: a script chose the scripted lighting for the object. All such objects share the
   record in the object globals (g_object_globals). */
#define OBJECT_IS_LIT_BY_SCRIPT(object) (((byte const *)(object))[7] & 1)
#define SCRIPTED_LIGHTING_GET() ((s_lighting_record *)((byte *)g_object_globals + 0x1c))

/* The frame and the view for which something was made */
union u_view_stamp
{
	struct
	{
		dword frame : 30;
		dword view : 2;
	};
	dword value;
};

enum { k_object_tint_limit = 4 };

/* Gives the value of a function by its name, a string handle. The source is the first word of the context. */
typedef real (__stdcall *t_shader_input_function)(long source, long name);

/* The object that a shader pass is drawn for (shader_inputs_set_context). For the interface and the
   particles, object_index and read_function_value belong to a source of their own. */
struct s_shader_input_context
{
	long object_index;  /* or the address of a particle system */
	t_shader_input_function read_function_value;
	long node_matrices_index;  /* a handle of the render memory, or NONE */
	u_view_stamp node_matrices_stamp;
	s_lighting_record lighting;
	dword tints[k_object_tint_limit];  /* packed colors */
	byte tint_count;
	byte unknown75;
	byte camouflage;  /* 0xff hides the object fully */
	byte overlay_opacity;
};
CHECK_SIZE(s_shader_input_context, 0x78);
CHECK_OFFSET(s_shader_input_context, node_matrices_index, 0x8);
CHECK_OFFSET(s_shader_input_context, lighting, 0x10);
CHECK_OFFSET(s_shader_input_context, tints, 0x64);
CHECK_OFFSET(s_shader_input_context, camouflage, 0x76);

enum
{
	k_render_view_limit = 4,  /* views of players */
	k_model_region_limit = 16,
};

/* light turns into inputs.lighting. It moves toward target_light, the last sample. The frames are values of
   g_render_frame_number, NONE at first. */
struct s_object_drawing_state
{
	short identifier;
	bool has_light;  /* light and target_light hold a sample */
	bool has_lighting;  /* inputs.lighting was built from it */
	long object_index;
	dword last_sample_frame;
	dword last_drawn_frame;
	point3f sample_position;
	s_light_sample light;
	s_light_sample target_light;
	s_shader_input_context inputs;
	signed char detail_levels[k_render_view_limit];  /* NONE where the view has not shown the object */
	signed char permutations[k_render_view_limit][k_model_region_limit];
};
CHECK_SIZE(s_object_drawing_state, 0x100);
CHECK_OFFSET(s_object_drawing_state, object_index, 0x4);
CHECK_OFFSET(s_object_drawing_state, light, 0x1c);
CHECK_OFFSET(s_object_drawing_state, inputs, 0x44);
CHECK_OFFSET(s_object_drawing_state, detail_levels, 0xbc);
CHECK_OFFSET(s_object_drawing_state, permutations, 0xc0);

/* Needs data_array.h and the pool from object_render_cache.h. */
#define OBJECT_RENDER_STATE_AT(cache_index) \
	((s_object_drawing_state *)(g_object_lighting_cache_pool->data + ((cache_index) & 0xffff) * (long)sizeof(s_object_drawing_state)))

#endif
