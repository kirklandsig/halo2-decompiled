// @flags /O2 /arch:SSE /Gr
// A blast can reach several breakable surfaces. Each intact surface tests the
// hit against its material before it shatters.

#include "base_definitions.h"
#include "havok_bsp_references.h"
#include "globals.h"
#include "real_math_types.h"
#include "breakable_surface_destruction.h"
#include "impacts.h"
#include "havok_tree_shape.h"
#include "structure_geometry.h"
#include "havok_tree_agent_reuse.h"
#include "breakable_surface_state.h"
#include "breakable_surface_groups.h"
#include "material_impact_response.h"
#include "breakable_surface_effects.h"
#include "random_fraction.h"
#include "damage.h"
#include "simulation_event_senders.h"
#include "game_havok_world.h"

enum
{
	k_havok_array_memory_class = 0x12
};

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_breakable_surface_query_hit_capacity 0x200
#define k_tag_index_mask 0xffff
#define k_damage_event_collision_flag_bit 8
#define k_breakable_surface_collision_resistance_limit 10.0f
#define k_bits_per_dword_shift 5
#define k_bits_per_dword_mask 31

// Radius comes from the start of the tag. The damage range belongs to the
// same block that damage_apply_in_radius uses for hits on objects.
struct s_surface_hit_tag_view
{
	real minimum_radius;
	real maximum_radius;
	byte unknown08[8];
	s_damage_effect_definition damage;
};
CHECK_OFFSET(s_surface_hit_tag_view, damage, 0x10);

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
	long *bounds_indices;
	long size;
	dword capacity_and_flags;
	~s_breakable_surface_hit_list()
	{
		if (!(capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)bounds_indices,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(long), k_havok_array_memory_class);
		}
	}
};

// The hit list starts in this buffer and can grow onto the physics heap.
struct s_breakable_surface_query_buffer
{
	s_breakable_surface_hit_list hits;
	long bounds_indices[k_breakable_surface_query_hit_capacity];
};

/* One breakable surface: the instanced geometry it belongs to (NONE for the structure itself), its bit among
   the intact bits, its index in the collision bsp, and its world bounds. */
struct s_breakable_surface_bounds
{
	short instance_index;
	short intact_bit_index;
	long surface_index;
	real world_bounds[6];  // Low and high for each of x, y and z.
};

CHECK_SIZE(s_breakable_surface_bounds, 0x20);
CHECK_OFFSET(s_breakable_surface_bounds, world_bounds, 8);

struct s_breakable_surface_bounds_block
{
	long count;
	s_breakable_surface_bounds *elements;
};

struct s_breakable_surface_bounds_view
{
	byte unknown00[0x20c];
	s_breakable_surface_bounds_block bounds;
};

CHECK_OFFSET(s_breakable_surface_bounds_view, bounds, 0x20c);

void voice_fpu_enter(void);
void voice_fpu_leave(void);

// Test intact surfaces near a blast unless both ends of the damage range are zero.
// @retail 0x184250
void __stdcall breakable_surface_apply_area_damage(s_damage_event const *damage)
{
	if (!((s_breakable_surface_state *)g_breakable_surface_state)->breaking_enabled)
	{
		return;
	}
	s_surface_shatter_event const *blast_event = (s_surface_shatter_event const *)damage;
	s_surface_hit_tag_view const *blast_settings = (s_surface_hit_tag_view const *)
		g_tag_instances[blast_event->definition_index & k_tag_index_mask].bytes;
	if (blast_settings->damage.damage_lower == 0.0f && blast_settings->damage.damage_upper == 0.0f)
	{
		return;
	}

	// Search the level's breakable surface tree with a sphere centered on the blast.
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
			hit_list.bounds_indices = query_buffer.bounds_indices;
			hit_list.size = 0;
			hit_list.capacity_and_flags = k_havok_array_unowned_flag | k_breakable_surface_query_hit_capacity;

			// Mask floating point exceptions during the query and clear pending exceptions afterwards.
			voice_fpu_enter();
			real radius = blast_radius < 0.0f ? 0.0f : blast_radius;
			{
				s_breakable_surface_query_sphere query_sphere;
				query_sphere.quad = query_center.quad;
				query_sphere.radius = radius;
				((c_havok_tree_shape *)g_havok_bsp_surface_shape)->query_sphere(
					(__m128 const *)&query_sphere, (s_surface_key_array *)&hit_list);
			}
			voice_fpu_leave();

			// A hit names a bounds record, which supplies both the instance and the intact bit.
			if (hit_list.size > 0)
			{
				s_breakable_surface_bounds_block const *block =
					&((s_breakable_surface_bounds_view *)g_loaded_level_section)->bounds;
				for (long hit_index = 0; hit_index < hit_list.size; hit_index++)
				{
					s_breakable_surface_bounds *surface_bounds = &block->elements[hit_list.bounds_indices[hit_index]];
					long intact_bit = surface_bounds->intact_bit_index;
					long geometry_instance = surface_bounds->instance_index;
					if ((bool)(byte)breakable_surface_is_intact(geometry_instance, intact_bit))
					{
						breakable_surface_try_shatter(geometry_instance, intact_bit,
							(s_damage_event *)damage, surface_bounds->surface_index);
						any_surface_tried = true;
					}
				}
			}
		}

		// Physics must check the tree again even if the damage failed to break a surface.
		if (any_surface_tried)
		{
			havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
		}
	}
}

// For positive resistance, the usual break chance is scaled damage times the armor multiplier divided by
// resistance. Pass the geometry instance or NONE for the structure. A break clears the bit, plays effects
// and wakes objects in the matching bounds if found. The host also reports the break to other machines.
// @retail 0x184060
void breakable_surface_try_shatter(long geometry_instance_index, long intact_bit, s_damage_event *damage_event, long surface_index)
{
	long bit_index = intact_bit;
	s_surface_shatter_event const *hit = (s_surface_shatter_event const *)damage_event;
	if (!((s_breakable_surface_state *)g_breakable_surface_state)->breaking_enabled || hit->definition_index == NONE ||
		!((bool)(byte)breakable_surface_is_intact(geometry_instance_index, bit_index)))
	{
		return;
	}

	// An instance shares its collision faces with the other copies of its definition.
	s_structure_bsp_tag *structure = g_loaded_level_section;
	s_bsp3d *collision_bsp = geometry_instance_index != NONE ?
		&structure->instance_definitions[structure->instances[geometry_instance_index].definition_index].bsp : structure->bsp;
	short material_index = collision_bsp->surfaces[surface_index].material_index;
	s_breakable_surface_material_view *material = (s_breakable_surface_material_view *)global_material_get_by_index(
		*(c_surface_material_index const *)&structure->entries[material_index].bsp_material_index);
	if (material->breakable_surface_tag_index == NONE)
	{
		return;
	}
	real const *resistance = &((s_breakable_surface_tag const *)
		g_tag_instances[material->breakable_surface_tag_index & k_tag_index_mask].bytes)->maximum_vitality;
	if (!(*resistance > 0.0f))
	{
		return;
	}

	// Scale the random damage about its minimum, then apply both armor groups.
	s_damage_effect_definition const *damage_parameters = &((s_surface_hit_tag_view const *)
		g_tag_instances[hit->definition_index & k_tag_index_mask].bytes)->damage;
	real scaled_damage = (random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
		damage_parameters->damage_lower, damage_parameters->damage_upper) - damage_parameters->minimum_damage) *
		hit->scale + damage_parameters->minimum_damage;
	real probability = damage_get_armor_multiplier(damage_parameters->damage_group, damage_parameters->damage_group_b,
		material->armor_group, material->armor_group_b);
	probability *= scaled_damage;
	probability /= *resistance;

	/* Collision damage replaces the random test with a fixed resistance limit. */
	if (TEST_FIELD_BIT((hit->flags >> k_damage_event_collision_flag_bit) & 1) ?
		k_breakable_surface_collision_resistance_limit >= *resistance :
		probability >= random_draw_fraction(&g_random_seeds->deterministic_seed))
	{
		// Clear the intact bit before playing the effects and reporting the break.
		dword *bits = (dword *)breakable_surface_intact_mask(geometry_instance_index);
		bits[bit_index >> k_bits_per_dword_shift] &= ~(1 << (bit_index & k_bits_per_dword_mask));
		breakable_surface_play_effects(geometry_instance_index, bit_index,
			(s_surface_shatter_event const *)damage_event, surface_index);
		havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
		simulation_event_send_surface_damage(geometry_instance_index, bit_index, surface_index, (byte const *)damage_event);
		breakable_surface_mark_changed(bit_index, geometry_instance_index);

		// Wake bodies resting on this surface so they can fall through.
		for (long i = 0; i < ((s_breakable_surface_bounds_view *)g_loaded_level_section)->bounds.count; ++i)
		{
			s_breakable_surface_bounds *bounds =
				&((s_breakable_surface_bounds_view *)g_loaded_level_section)->bounds.elements[i];
			if (bounds->instance_index == geometry_instance_index && bounds->intact_bit_index == bit_index)
			{
				havok_wake_objects_in_bounds(bounds->world_bounds);
				break;
			}
		}
	}
}
