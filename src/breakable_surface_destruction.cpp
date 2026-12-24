// @flags /O2 /arch:SSE /Gr
/* Breaks the breakable surfaces of a level: finds the ones within reach of a damage event, decides from
   damage and resistance whether a surface breaks, and carries out what follows from it. */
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

/* the parts of a damage event that the area damage reads */
struct s_surface_blast_event
{
	long definition_index;
	byte field_4[0x30 - 4];
	point3f origin;
};

/* the parts of the damage's tag that the area damage reads */
struct s_breakable_surface_blast_settings
{
	byte field_0[4];
	real maximum_radius;
	byte field_8[0x20 - 8];
	real minimum_damage;
	real maximum_damage;
};

/* a sphere, also as one four-part vector */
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

/* The indices of the bounds that a query found. The highest bit of capacity_and_flags means that the list
   does not own its memory. */
struct s_breakable_surface_hit_list
{
	long *data;
	long size;
	dword capacity_and_flags;
	~s_breakable_surface_hit_list()
	{
		if (!(capacity_and_flags & 0x80000000))
			/* the slot that is named allocate releases a block in this allocator */
			g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * 4, 0x12);
	}
};

/* a hit list with room for 0x200 hits of its own */
struct s_breakable_surface_query_buffer
{
	s_breakable_surface_hit_list hits;
	long bounds_indices[0x200];
};

/* The level's surface shape (g_havok_bsp_surface_shape) as this file uses it: only the last function is
   called, the others keep its place in the table. */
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

/* One breakable surface: the instanced geometry it belongs to (NONE for the structure itself), its bit among
   the intact bits, its index in the collision bsp, and from field_8 on the box around it. */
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
void breakable_surface_try_shatter(long index, long bit, s_damage_event *input_data, long surface_index);

// Tries to break every intact breakable surface within the maximum radius of a damage event's origin. The
// first byte of g_breakable_surface_state turns breakable surfaces on; damage whose tag has a damage of 0
// breaks nothing.
// @retail 0x184250
void __stdcall breakable_surface_apply_area_damage(s_damage_event const *damage)
{
	if (!*g_breakable_surface_state)
		return;
	s_surface_blast_event const *blast_event = (s_surface_blast_event const *)damage;
	s_breakable_surface_blast_settings const *blast_settings = (s_breakable_surface_blast_settings const *)g_tag_instances[blast_event->definition_index & 0xffff].bytes;
	if (blast_settings->minimum_damage == 0.0f && blast_settings->maximum_damage == 0.0f)
		return;
	real blast_radius = blast_settings->maximum_radius;
	bool any_surface_tried = false;
	if (g_havok_bsp_surface_shape)
	{
		s_breakable_surface_query_sphere query_center;
		query_center.x = blast_event->origin.x;
		query_center.y = blast_event->origin.y;
		query_center.z = blast_event->origin.z;
		query_center.radius = 0.0f;
		{
			s_breakable_surface_query_buffer query_buffer;
			s_breakable_surface_hit_list &hit_list = query_buffer.hits;
			hit_list.data = query_buffer.bounds_indices;
			hit_list.size = 0;
			hit_list.capacity_and_flags = 0x80000200;
			voice_fpu_enter();
			real radius = blast_radius < 0.0f ? 0.0f : blast_radius;
			{
				s_breakable_surface_query_sphere query_sphere;
				query_sphere.quad = query_center.quad;
				query_sphere.radius = radius;
				((c_breakable_surface_spatial_index *)g_havok_bsp_surface_shape)->breakable_surface_query_sphere(&query_sphere, &hit_list);
			}
			voice_fpu_leave();
			if (hit_list.size > 0)
			{
				s_breakable_surface_bounds_block const *block = &((s_breakable_surface_bounds_view *)g_loaded_level_section)->bounds;
				for (long hit_index = 0; hit_index < hit_list.size; hit_index++)
				{
					s_breakable_surface_bounds *surface_bounds = &block->elements[hit_list.data[hit_index]];
					long intact_bit = surface_bounds->intact_bit_index;
					long geometry_instance = surface_bounds->instance_index;
					if ((bool)(byte)breakable_surface_is_intact(geometry_instance, intact_bit))
					{
						breakable_surface_try_shatter(geometry_instance, intact_bit, (s_damage_event *)damage, surface_bounds->surface_index);
						any_surface_tried = true;
					}
				}
			}
		}
		if (any_surface_tried)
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

// Breaks an intact breakable surface with a chance of damage over resistance. index is the instanced
// geometry, or NONE for the structure itself. A surface that breaks loses its bit, plays its effects, is
// reported to the other machines and wakes the objects at its place.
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
	/* Damage with the flag 0x100 breaks any surface with a resistance of up to 10, and none above it. */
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
