// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "breakable_surface_destruction.h"
#include "impacts.h"
#include <xmmintrin.h>

struct s_damage_event;
class c_havok_reference_counted;
extern c_havok_reference_counted *g_havok_bsp_surface_shape;
extern byte *g_breakable_surface_state;

struct s_surface_blast_event
{
	long definition_index;
	byte field_4[0x30 - 4];
	point3f origin;
};

struct s_breakable_surface_blast_settings
{
	byte field_0[4];
	real maximum_radius;
	byte field_8[0x20 - 8];
	real minimum_damage;
	real maximum_damage;
};

/* a four-float vector with its SSE view */
union s_breakable_surface_query_sphere
{
	struct
	{
		real x;
		real y;
		real z;
		real radius;
	};
	__m128 quad;
};

struct s_breakable_surface_hit_list
{
	long *data;
	long size;
	dword capacity_and_flags;
	~s_breakable_surface_hit_list()
	{
		if (!(capacity_and_flags & 0x80000000))
			g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * 4, 0x12);
	}
};

struct s_breakable_surface_query_buffer
{
	s_breakable_surface_hit_list hits;
	long bounds_indices[0x200];
};

class c_breakable_surface_spatial_index
{
public:
	virtual void havok_tree_shape_destroy() {}
	virtual void havok_tree_shape_copy_name() {}
	virtual void havok_tree_shape_set_name() {}
	virtual void havok_tree_shape_get_descriptor() {}
	virtual void function_184255() {}
	virtual void havok_tree_shape_get_kind() {}
	virtual void havok_tree_shape_get_bounds() {}
	virtual void havok_tree_shape_get_reach() {}
	virtual void havok_tree_shape_raycast() {}
	virtual void havok_tree_report_ray_hits() {}
	virtual void breakable_surface_query_sphere(s_breakable_surface_query_sphere const *, s_breakable_surface_hit_list *) {}
};

struct s_breakable_surface_bounds
{
	short instance_index;
	short intact_bit_index;
	long surface_index;
	byte field_8[0x20 - 8];
};

/* a block of s_breakable_surface_bounds elements */
struct s_breakable_surface_bounds_block
{
	long count;
	s_breakable_surface_bounds *elements;
};

struct s_breakable_surface_bounds_view
{
	byte field_0[0x20c];
	s_breakable_surface_bounds_block bounds;
};

void voice_fpu_enter(void);
void voice_fpu_leave(void);
long breakable_surface_is_intact(long index, long bit);
void breakable_surface_try_shatter(long arg_0, long arg_1, s_damage_event *arg_2, long arg_3);

// Queries a sphere around the damage origin and applies damage to each intact surface it finds.
// @retail 0x184250
void __stdcall breakable_surface_apply_area_damage(s_damage_event const *arg_0)
{
	if (!*g_breakable_surface_state)
		return;
	s_surface_blast_event const *local_0 = (s_surface_blast_event const *)arg_0;
	s_breakable_surface_blast_settings const *local_1 = (s_breakable_surface_blast_settings const *)g_tag_instances[local_0->definition_index & 0xffff].bytes;
	if (local_1->minimum_damage == 0.0f && local_1->maximum_damage == 0.0f)
		return;
	real local_2 = local_1->maximum_radius;
	bool local_3 = false;
	if (g_havok_bsp_surface_shape)
	{
		s_breakable_surface_query_sphere local_4;
		local_4.x = local_0->origin.x;
		local_4.y = local_0->origin.y;
		local_4.z = local_0->origin.z;
		local_4.radius = 0.0f;
		{
			s_breakable_surface_query_buffer local_5;
			s_breakable_surface_hit_list &local_6 = local_5.hits;
			local_6.data = local_5.bounds_indices;
			local_6.size = 0;
			local_6.capacity_and_flags = 0x80000200;
			voice_fpu_enter();
			real radius = local_2 < 0.0f ? 0.0f : local_2;
			{
				s_breakable_surface_query_sphere local_7;
				local_7.quad = local_4.quad;
				local_7.radius = radius;
				((c_breakable_surface_spatial_index *)g_havok_bsp_surface_shape)->breakable_surface_query_sphere(&local_7, &local_6);
			}
			voice_fpu_leave();
			if (local_6.size > 0)
			{
				s_breakable_surface_bounds_block const *block = &((s_breakable_surface_bounds_view *)g_loaded_level_section)->bounds;
				for (long local_8 = 0; local_8 < local_6.size; local_8++)
				{
					s_breakable_surface_bounds *local_9 = &block->elements[local_6.data[local_8]];
					long local_11 = local_9->intact_bit_index;
					long local_10 = local_9->instance_index;
					if ((bool)(byte)breakable_surface_is_intact(local_10, local_11))
					{
						breakable_surface_try_shatter(local_10, local_11, (s_damage_event *)arg_0, local_9->surface_index);
						local_3 = true;
					}
				}
			}
		}
		if (local_3)
		{
			havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
		}
	}
}

struct s_surface_hit_parameters
{
	long definition_index;
	dword flags;
	byte unknown08[0x54 - 8];
	real scale;
};

struct s_breakable_surface_material_reference
{
	byte unknown00[6];
	short material_index;
};

struct s_breakable_surface_collision_bsp
{
	byte unknown00[0x2c];
	s_breakable_surface_material_reference *references;
};

struct s_breakable_surface_geometry_definition
{
	byte unknown00[0x70];
	s_breakable_surface_collision_bsp surfaces;
	byte unknowna0[0xc8 - 0xa0];
};

struct s_breakable_surface_instance_view
{
	byte unknown00[0x34];
	short owner_index;
	byte unknown36[0x58 - 0x36];
};

struct s_breakable_surface_material_entry
{
	byte unknown00[8];
	c_surface_material_index material_index;
	byte unknown0a[0x14 - 0xa];
};

struct s_breakable_surface_structure_view
{
	byte unknown00[0x10];
	s_breakable_surface_material_entry *materials;
	byte unknown14[4];
	s_breakable_surface_collision_bsp *surfaces;
	byte unknown1c[0x13c - 0x1c];
	s_breakable_surface_geometry_definition *owners;
	byte unknown140[4];
	s_breakable_surface_instance_view *references;
	byte unknown148[0x20c - 0x148];
	long bounds_count;
	s_breakable_surface_bounds *bounds;
};

struct s_breakable_surface_material_view
{
	byte unknown00[0x10];
	long group0;
	long group1;
	byte unknown18[0x34 - 0x18];
	long definition_index;
};

struct s_surface_damage_parameters
{
	byte unknown00[0xc];
	real base_scale;
	real minimum;
	real maximum;
	byte unknown18[0x40 - 0x18];
	long group0;
	long group1;
};
struct s_surface_hit_tag_view
{
	byte unknown00[0x10];
	s_surface_damage_parameters block;
};

struct s_globals_element;
struct s_surface_shatter_event;
s_globals_element *global_material_get_by_index(c_surface_material_index index);
byte *breakable_surface_intact_mask(long index);
void __stdcall breakable_surface_play_effects(long index, long bit_index, s_surface_shatter_event const *input, long surface_index);
real random_draw_fraction(dword *seed);
real damage_get_armor_multiplier(long group0, long group1, long group2, long group3);
void simulation_event_send_surface_damage(long first, long second, long third, byte const *input);
void breakable_surface_mark_changed(long first, long second);
void havok_wake_objects_in_bounds(real const *bounds);

// Tests damage against resistance and, if the surface breaks, clears its bit, plays effects and reports it.
// @retail 0x184060
void breakable_surface_try_shatter(long index, long bit, s_damage_event *input_data, long surface_index)
{
	long bit_index = bit;
	s_surface_hit_parameters const *input = (s_surface_hit_parameters const *)input_data;
	if (!*g_breakable_surface_state || input->definition_index == NONE || !((bool)(byte)breakable_surface_is_intact(index, bit_index)))
		return;

	s_breakable_surface_structure_view *globals = (s_breakable_surface_structure_view *)g_loaded_level_section;
	s_breakable_surface_collision_bsp *surfaces = index != NONE ? &globals->owners[globals->references[index].owner_index].surfaces : globals->surfaces;
	short material_index = surfaces->references[surface_index].material_index;
	s_breakable_surface_material_view *material = (s_breakable_surface_material_view *)global_material_get_by_index(globals->materials[material_index].material_index);
	if (material->definition_index == NONE)
		return;
	real const *resistance = (real const *)g_tag_instances[material->definition_index & 0xffff].bytes;
	if (!(*resistance > 0.0f))
		return;

	s_surface_damage_parameters const *definition = &((s_surface_hit_tag_view const *)g_tag_instances[input->definition_index & 0xffff].bytes)->block;
	real scale = (random_real_between((dword *)g_random_seeds, NULL, 0, definition->minimum, definition->maximum) - definition->base_scale) * input->scale + definition->base_scale;
	real probability = damage_get_armor_multiplier(definition->group0, definition->group1, material->group0, material->group1);
	probability *= scale;
	probability /= *resistance;
	if (TEST_FIELD_BIT((input->flags >> 8) & 1) ? 10.0f >= *resistance : probability >= random_draw_fraction((dword *)g_random_seeds))
	{
		dword *bits = (dword *)breakable_surface_intact_mask(index);
		bits[bit_index >> 5] &= ~(1 << (bit_index & 31));
		breakable_surface_play_effects(index, bit_index, (s_surface_shatter_event const *)input_data, surface_index);
		havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
		simulation_event_send_surface_damage(index, bit_index, surface_index, (byte const *)input_data);
		breakable_surface_mark_changed(bit_index, index);

		for (long i = 0; i < ((s_breakable_surface_structure_view *)g_loaded_level_section)->bounds_count; ++i)
		{
			s_breakable_surface_bounds *bounds = &((s_breakable_surface_structure_view *)g_loaded_level_section)->bounds[i];
			if (bounds->instance_index == index && bounds->intact_bit_index == bit_index)
			{
				havok_wake_objects_in_bounds((real const *)((byte *)bounds + 8));
				break;
			}
		}
	}
}
