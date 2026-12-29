// @flags /O2 /arch:SSE /Gr
// Handles damage to breakable surfaces from blasts, projectile hits, melee strikes and collisions.
// breakable_surface_apply_area_damage finds the surfaces within reach of a blast. breakable_surface_try_shatter
// decides for every kind of hit whether it shatters its surface, and carries out the break.

#include "base_definitions.h"
#include "physlib_bsp_references.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "real_math_types.h"
#include "breakable_surface_destruction.h"
#include "impacts.h"
#include "physlib_tree_shape.h"
#include "structure_geometry.h"
#include "physlib_tree_agent_reuse.h"
#include "breakable_surface_state.h"
#include "breakable_surface_groups.h"
#include "material_impact_response.h"
#include "breakable_surface_effects.h"
#include "random_fraction.h"
#include "damage.h"
#include "damage_event.h"
#include "simulation_event_senders.h"
#include "game_physlib_world.h"
#include "bit_vector.h"
#include "port_differences.h"
#include "breakable_surface_places.h"

#define k_breakable_surface_query_hit_capacity 0x200
#define k_damage_event_collision_flag_bit 8 // of k_damage_collision (damage.h)
#define k_breakable_surface_collision_resistance_limit 10.0f

// The parts of a damage effect tag that a blast on a surface needs: the two radii at the start of the tag, of which
// the search uses the larger, and the block that damage_apply_in_radius also uses for hits on objects.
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
		if (!(capacity_and_flags & k_physlib_array_unowned_flag))
		{
			g_physlib_memory_allocator->release_block((long)bounds_indices,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long), k_physlib_array_block_tag);
		}
	}
};

// The hit list starts in this buffer and can grow onto the physics heap.
// The tree sees its pointer and size as a surface key array.
struct s_breakable_surface_query_buffer
{
	s_breakable_surface_hit_list hits;
	long bounds_indices[k_breakable_surface_query_hit_capacity];
};

/* One breakable surface: the instanced geometry it belongs to (one placed copy of a piece that the level can use
   several times, NONE for the structure itself), its bit among the intact bits, its index in the collision bsp
   (the tree of planes that holds the level's collision faces), and its world bounds. */
struct s_breakable_surface_bounds
{
	short instance_index;
	short breakable_index;
	long surface_index;
	real world_bounds[6];  // Low and high for each of x, y and z.
};

CHECK_SIZE(s_breakable_surface_bounds, 0x20);
CHECK_OFFSET(s_breakable_surface_bounds, world_bounds, 8);

void fpu_mask_exceptions(void);
void fpu_clear_exceptions(void);

// Tries to shatter intact surfaces within reach of a blast. The search centers on the damage origin,
// which can differ from the blast position, and is skipped if both ends of the damage range are zero.
// @retail 0x184250
void __stdcall breakable_surface_apply_area_damage(s_damage_event const *damage)
{
	if (!g_breakable_surface_state->breaking_enabled)
	{
		return;
	}
	s_damage_event const *blast_event = damage;
	s_surface_hit_tag_view const *blast_settings = (s_surface_hit_tag_view const *)
		g_tag_instances[blast_event->definition_index & k_tag_index_mask].bytes;
	if (blast_settings->damage.damage_lower == 0.0f && blast_settings->damage.damage_upper == 0.0f)
	{
		return;
	}

	// Search the level's breakable surface tree with a sphere centered on the damage origin.
	real blast_radius = blast_settings->maximum_radius;
	bool any_surface_tried = false;
	if (g_physlib_bsp_surface_shape)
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
			hit_list.capacity_and_flags = k_physlib_array_unowned_flag | k_breakable_surface_query_hit_capacity;

			// Mask floating point exceptions during the query and clear pending exceptions afterwards.
			// The two functions come from network_voice.cpp but only change floating point state.
			fpu_mask_exceptions();
			real radius = blast_radius < 0.0f ? 0.0f : blast_radius;
			{
				s_breakable_surface_query_sphere query_sphere;
				query_sphere.quad = query_center.quad;
				query_sphere.radius = radius;
				((c_physlib_tree_shape *)g_physlib_bsp_surface_shape)->query_sphere(
					&query_sphere.quad, (s_surface_key_array *)&hit_list);
			}
			fpu_clear_exceptions();

			// A hit names a bounds record, which supplies both the instance and the intact bit.
			if (hit_list.size > 0)
			{
				s_breakable_surface_bounds_block const *block = &g_loaded_level_section->breakable_surface_bounds;
				for (long hit_index = 0; hit_index < hit_list.size; hit_index++)
				{
					s_breakable_surface_bounds *surface_bounds = &block->elements[hit_list.bounds_indices[hit_index]];
					long intact_bit = surface_bounds->breakable_index;
					long geometry_instance = surface_bounds->instance_index;
					// The function returns a long, of which only the low byte counts.
					if ((bool)(byte)breakable_surface_is_intact(geometry_instance, intact_bit))
					{
						// The shatter call takes a mutable event but only reads it.
						breakable_surface_try_shatter(geometry_instance, intact_bit,
							(s_damage_event *)damage, surface_bounds->surface_index);
						any_surface_tried = true;
					}
				}
			}
		}

		// A break can change which children overlap without moving the search bounds.
		// Disable reuse of overlap searches for all trees even if the attempt fails.
		if (any_surface_tried)
		{
			physlib_set_tree_agent_reuse(s_physlib_tree_reuse_flag(false));
		}
	}
}

// Shatters an intact surface if the hit overcomes its material's resistance. A geometry instance of NONE selects the
// structure itself.
// The usual break chance is scaled damage times the armor multiplier divided by positive resistance.
// Collision damage uses a fixed resistance limit instead. In distributed games the host reports the break.
// @retail 0x184060
void breakable_surface_try_shatter(long geometry_instance_index, long intact_bit, s_damage_event *damage_event, long surface_index)
{
	long bit_index = intact_bit;
	s_damage_event const *hit = damage_event;
	if (!g_breakable_surface_state->breaking_enabled || hit->definition_index == NONE ||
		!((bool)(byte)breakable_surface_is_intact(geometry_instance_index, bit_index)))
	{
		return;
	}

	PORT_LEAVE_IF(!breakable_surface_has_place(geometry_instance_index, bit_index)); // the console can write out of bounds

	// An instance shares its collision faces with the other copies of its definition.
	s_structure_bsp_tag *structure = g_loaded_level_section;
	s_bsp3d *collision_tree = geometry_instance_index != NONE ?
		&structure->instance_definitions[structure->instances[geometry_instance_index].definition_index].bsp : structure->bsp;
	short material_index = collision_tree->surfaces[surface_index].material_index;
	// The material lookup takes the stored index as a c_surface_material_index.
	s_global_material *material = (s_global_material *)global_material_get_by_index(
		*(c_surface_material_index const *)&structure->collision_materials[material_index].bsp_material_index);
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
		bits[bit_index >> k_bit_vector_dword_shift] &= ~(1 << (bit_index & k_bit_vector_dword_mask));
		// The effects use just the start of the damage event, through scale.
		breakable_surface_play_effects(geometry_instance_index, bit_index,
			(s_surface_shatter_event const *)damage_event, surface_index);
		physlib_set_tree_agent_reuse(s_physlib_tree_reuse_flag(false));
		simulation_event_send_surface_damage(geometry_instance_index, bit_index, surface_index, damage_event);
		breakable_surface_mark_changed(bit_index, geometry_instance_index);

		// Objects resting on the broken surface can now fall.
		for (long i = 0; i < g_loaded_level_section->breakable_surface_bounds.count; ++i)
		{
			s_breakable_surface_bounds *bounds = &g_loaded_level_section->breakable_surface_bounds.elements[i];
			if (bounds->instance_index == geometry_instance_index && bounds->breakable_index == bit_index)
			{
				physlib_wake_objects_in_bounds(bounds->world_bounds);
				break;
			}
		}
	}
}
