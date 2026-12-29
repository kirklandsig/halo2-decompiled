// @flags /O2 /arch:SSE /Gr
/* Draws the sprites of particles and beams. Each sprite is a textured quadrilateral.
   Start at particle_sprite_bind_shader_pass to see how a pass
   sets up the vertex shader, its constants and its inputs. Then follow effect_sprite_draw_quad to see
   how one sprite's attributes and four corners reach the graphics device. */

#include "tag_groups.h"
#include "angles.h"
#include "vertex_inputs.h"
#include "shader_cache.h"
#include "geometry_materials.h"
#include "shader_pass_records.h"
#include "render_state_cache.h"
#include "base_definitions.h"
#include "frame_storage.h"
#include <xtl.h>
#include <math.h>
#include "globals.h"
#include "slot_handler.h"
#include "push_buffer_reserve.h"
#include "effect_sprite_drawing.h"
#include "render_device.h"
#include "effects.h"
#include "particle_tag_interface.h"
#include "device_push_words.h"

/* A new frame or an upload of node transforms marks the sprite vertex shader constants
   for upload again. */
byte g_effect_sprite_constants_stale;
/* the vertex inputs of the attributes of a sprite (effect_sprite_set_attribute_slots) */
long g_effect_sprite_direction_slot = NONE,
	g_effect_sprite_blend_slot = NONE,
	g_effect_sprite_primary_uv_slot = NONE,
	g_effect_sprite_position_slot = NONE,
	g_effect_sprite_size_angle_slot = NONE,
	g_effect_sprite_quad_bounds_slot = NONE,
	g_effect_sprite_secondary_uv_slot = NONE,
	g_effect_sprite_color_slot = NONE;
byte g_effect_sprite_draw_enabled = 1;

/* The sprite vertex shader reads the angle lookup settings from register 52, the angle table from
   registers 53 through 68 and the view rotation from registers 69 through 71. Registers 72 and 73
   hold two more rows of constants. The uses of 0.99 and 42 in those rows are unknown here. */
enum
{
	k_sprite_constants_register = 52,
	k_sprite_angle_row = 1,
	k_sprite_angle_count = 16,
	k_sprite_constant_row_count = 22
};

#define k_one_over_two_pi 0.15915494f
#define k_one_over_greatest_short 3.051851e-05f

// Refreshes the sprite vertex shader constants when marked stale. They hold the sine and cosine of an angle
// every 24 degrees from 0 to 360, each with the difference to the next, from which the shader works out the
// rotation of a sprite, and the rotation of the view.
// @retail 0x23e460
void effect_sprite_upload_shader_constants(void)
{
	if (g_effect_sprite_constants_stale)
	{
		real constants[k_sprite_constant_row_count][4] =
		{
			/* the register of the first angle, and the steps between the angles */
			{ 53.f, 15.f, 0.f, k_one_over_two_pi },
			{ (real)sin(0.f), (real)cos(0.f), 0.f, 0.f },
			{ (real)sin(0.41887903f), (real)cos(0.41887903f), 0.f, 0.f },
			{ (real)sin(0.83775806f), (real)cos(0.83775806f), 0.f, 0.f },
			{ (real)sin(1.2566371f), (real)cos(1.2566371f), 0.f, 0.f },
			{ (real)sin(1.6755161f), (real)cos(1.6755161f), 0.f, 0.f },
			{ (real)sin(2.0943952f), (real)cos(2.0943952f), 0.f, 0.f },
			{ (real)sin(2.5132742f), (real)cos(2.5132742f), 0.f, 0.f },
			{ (real)sin(2.9321532f), (real)cos(2.9321532f), 0.f, 0.f },
			{ (real)sin(3.3510323f), (real)cos(3.3510323f), 0.f, 0.f },
			{ (real)sin(3.7699113f), (real)cos(3.7699113f), 0.f, 0.f },
			{ (real)sin(4.1887903f), (real)cos(4.1887903f), 0.f, 0.f },
			{ (real)sin(4.6076694f), (real)cos(4.6076694f), 0.f, 0.f },
			{ (real)sin(5.0265484f), (real)cos(5.0265484f), 0.f, 0.f },
			{ (real)sin(5.4454274f), (real)cos(5.4454274f), 0.f, 0.f },
			{ (real)sin(5.8643064f), (real)cos(5.8643064f), 0.f, 0.f },
			{ (real)sin(k_radians_per_turn), (real)cos(k_radians_per_turn), 0.f, 0.f },
			{ g_frame_storage.rotation[0], g_frame_storage.rotation[3], g_frame_storage.rotation[6], 0.f },
			{ g_frame_storage.rotation[1], g_frame_storage.rotation[4], g_frame_storage.rotation[7], 0.f },
			{ g_frame_storage.rotation[2], g_frame_storage.rotation[5], g_frame_storage.rotation[8], 0.f },
			{ 1.f, 0.f, 0.99f, 42.f },
			{ 2.f, k_one_over_greatest_short, 1.f, 42.f }
		};

		for (long i = k_sprite_angle_row; i < k_sprite_angle_row + k_sprite_angle_count; i++)
		{
			long next = (i == k_sprite_angle_count) ? k_sprite_angle_row : i + 1;
			constants[i][2] = constants[next][0] - constants[i][0];
			constants[i][3] = constants[next][1] - constants[i][1];
		}

		D3DDevice_SetVertexShaderConstant(k_sprite_constants_register, constants, k_sprite_constant_row_count);
		g_effect_sprite_constants_stale = false;
	}
}

/* Assigns each sprite attribute to a vertex input slot.
   The original calls this function and does not put it in line. */
__declspec(noinline) void effect_sprite_set_attribute_slots(void);

// Sets the vertex inputs that the attributes of sprites and beams go to.
// @retail 0x23ecd0
void effect_sprite_set_attribute_slots(void)
{
	g_effect_sprite_direction_slot = 1;
	g_effect_sprite_blend_slot = 2;
	g_effect_sprite_primary_uv_slot = 3;
	g_effect_sprite_position_slot = 4;
	g_effect_sprite_size_angle_slot = 5;
	g_effect_sprite_quad_bounds_slot = 6;
	g_effect_sprite_secondary_uv_slot = 7;
	g_effect_sprite_color_slot = 8;
}

/* set when binding a sprite pass, even if the vertex shader is missing */
byte g_particle_sprite_pass_active;
byte g_effect_sprite_immediate_format_enabled = 1;

enum
{
	/* Stream layout for sprites. Immediate drawing uses _vertex_layout_effect_sprite. */
	k_sprite_vertex_layout = 42,

	/* The placement matrix uses one row per world axis. */
	k_placement_matrix_row_count = 3
};

/* Sets up a sprite pass for a particle, particle model or shader tag and returns true if it loads
   the requested vertex shader variant. The matrix places the sprites. A missing entry or one without
   a complete instruction returns false and leaves the sprite pass marked active. */
// @retail 0x23ea80
bool particle_sprite_bind_shader_pass(long tag, transform4x3f const *matrix, long variant, long stage, long pass)
{
	bool result = false;
	dword kind = g_tag_instances[(short)tag].group_tag;
	long const *template_index_address;
	if (kind == _tag_code_particle_model || kind == _tag_code_particle)
		template_index_address = particle_get_tag_interface(tag)->shader_reference();
	else
		template_index_address = &((s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes)->data->template_index;
	s_shader_pass_tables *tables =
		((s_material_shader_template *)g_tag_instances[*template_index_address & k_tag_index_mask].bytes)->tables;
	long first_stage = SHADER_RANGE_FIRST(tables->groups->stage_range);
	long first_pass = SHADER_RANGE_FIRST(tables->stage_ranges[first_stage + stage]);
	// Read tables->passes[first_pass + pass].pass_tag by byte offset to match the original's code.
	long shader_tag = ((s_shader_pass_entry const *)((byte *)tables->passes +
		(first_pass + pass) * (long)sizeof(s_shader_pass_entry)))->pass_tag;
	s_shader_pass_variant *first_pass_variant =
		((s_shader_pass_tag *)g_tag_instances[shader_tag & k_tag_index_mask].bytes)->definition->variants;
	g_particle_sprite_pass_active = true;
	g_render_state_cache[_render_state_stipple_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);

	/* the matrix */
	real constants[k_placement_matrix_row_count * 4];
	constants[0] = matrix->forward.i;
	constants[1] = matrix->left.i;
	constants[2] = matrix->up.i;
	constants[3] = matrix->position.x;
	constants[4] = matrix->forward.j;
	constants[5] = matrix->left.j;
	constants[6] = matrix->up.j;
	constants[7] = matrix->position.y;
	constants[8] = matrix->forward.k;
	constants[9] = matrix->left.k;
	constants[10] = matrix->up.k;
	constants[11] = matrix->position.z;
	D3DDevice_SetVertexShaderConstant(_vertex_constant_shape_transform, constants, k_placement_matrix_row_count);
	shader_pass_set(tag, 0, stage, pass, 0, k_shader_scale_for_full_detail);
	texture_stages_apply();

	/* The variant needs a vertex shader with at least one complete instruction. */
	long entry = variant + _vertex_shader_variant_quad;
	long vertex_shader_tag = first_pass_variant->vertex_shader_tag;
	result = vertex_shader_tag != NONE &&
		(dword)entry < ((s_vertex_shader_tag *)g_tag_instances[vertex_shader_tag & k_tag_index_mask].bytes)->entry_count &&
		(dword)(((s_vertex_shader_tag *)g_tag_instances[vertex_shader_tag & k_tag_index_mask].bytes)->entries[entry].byte_count >>
			k_vertex_instruction_size_shift) > 0;
	if (result)
	{
		vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, vertex_shader_tag, entry);
		if (g_effect_sprite_draw_enabled && g_effect_sprite_immediate_format_enabled)
			vertex_format_select_immediate(_vertex_layout_effect_sprite);
		else
		{
			s_shader_cache *cache = (s_shader_cache *)g_shader_cache.binding_cache;
			vertex_streams_reset(g_shader_cache.binding_cache);
			cache->wanted[0] = g_vertex_stream_descriptor_table[k_sprite_vertex_layout];
			if (cache->current[0] != g_vertex_stream_descriptor_table[k_sprite_vertex_layout])
				cache->descriptors_changed = true;
			vertex_shader_apply(g_shader_cache.binding_cache);
		}
		vertex_shader_apply(g_shader_cache.binding_cache);
		effect_sprite_upload_shader_constants();
		effect_sprite_set_attribute_slots();
	}
	return result;
}

/* Writes four components of one vertex input to the push buffer, the graphics device's command list.
   Each input slot follows the previous one by the size of its values in bytes. */
static inline void push_vertex_data4f(dword *&push, long slot, real x, real y, real z, real w)
{
	push[0] = D3DPUSH_ENCODE(k_push_four_reals + slot * (long)sizeof(real[4]), 4);
	((real *)push)[1] = x;
	((real *)push)[2] = y;
	((real *)push)[3] = z;
	((real *)push)[4] = w;
	push += 5;
}

// Writes two real components of one vertex input.
static inline void push_vertex_data2f(dword *&push, long slot, real x, real y)
{
	push[0] = D3DPUSH_ENCODE(k_push_two_reals + slot * (long)sizeof(real[2]), 2);
	((real *)push)[1] = x;
	((real *)push)[2] = y;
	push += 3;
}

// Writes the four color bytes as one word.
static inline void push_vertex_data4ub(dword *&push, long slot, dword value)
{
	push[0] = D3DPUSH_ENCODE(k_push_four_bytes + slot * (long)sizeof(dword), 1);
	push[1] = value;
	push += 2;
}

// Starts a primitive and announces how many words of vertex data follow.
static inline void push_begin(dword *&push, dword primitive, dword count)
{
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = primitive;
	push[2] = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY, count) | D3DPUSH_NOINCREMENT_FLAG;
	push += 3;
}

// Ends the current primitive.
static inline void push_end(dword *&push)
{
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = 0;
	push += 2;
}

/* what effect_sprite_draw_quad writes: five inputs of four numbers, two of two, a color and the list of corners */
enum
{
	k_sprite_corner_x = 1,
	k_sprite_corner_y = 1 << 16,
	k_sprite_corner_words = 4 * 2,
	k_sprite_quad_dword_count = 5 * 5 + 2 * 3 + 2 + 3 + k_sprite_corner_words + 2
};

// Draws one sprite. Its four corners share the sprite attributes but have distinct corner coordinates.
// direction is the velocity of a particle or the forward
// vector of a beam. size scales the quad and angle turns it, in radians. There are two sets of texture
// coordinates, one for each of two frames, and frame_blend between them.
// @retail 0x23ed30
void effect_sprite_draw_quad(point3f const *position, vector3f const *direction, real size, real angle, dword color,
	real frame_blend, real *primary_texture_bounds, real *secondary_texture_bounds, real *quad_bounds)
{
	dword *push;

	if (g_effect_sprite_draw_enabled && push_buffer_reserve(&push, k_sprite_quad_dword_count))
	{
		push_vertex_data4f(push, g_effect_sprite_direction_slot, direction->i, direction->j, direction->k, 1.f);
		push_vertex_data2f(push, g_effect_sprite_blend_slot, frame_blend, 0.f);
		push_vertex_data4f(push, g_effect_sprite_position_slot, position->x, position->y, position->z, 1.f);
		push_vertex_data2f(push, g_effect_sprite_size_angle_slot, size, angle);
		push_vertex_data4ub(push, g_effect_sprite_color_slot, color);
		push_vertex_data4f(push, g_effect_sprite_primary_uv_slot, primary_texture_bounds[0],
			primary_texture_bounds[1], primary_texture_bounds[2], primary_texture_bounds[3]);
		push_vertex_data4f(push, g_effect_sprite_quad_bounds_slot, quad_bounds[0],
			quad_bounds[1], quad_bounds[2], quad_bounds[3]);
		push_vertex_data4f(push, g_effect_sprite_secondary_uv_slot, secondary_texture_bounds[0],
			secondary_texture_bounds[1], secondary_texture_bounds[2], secondary_texture_bounds[3]);

		/* the corners, each as a pair of shorts from 0 to 1 and an unused word */
		push_begin(push, D3DPT_QUADLIST, k_sprite_corner_words);
		*push++ = 0;
		*push++ = 0;
		*push++ = k_sprite_corner_x;
		*push++ = 0;
		*push++ = k_sprite_corner_x | k_sprite_corner_y;
		*push++ = 0;
		*push++ = k_sprite_corner_y;
		*push++ = 0;
		push_end(push);
		D3DDevice_EndPush(push);
	}
}
