// @flags /O2 /Gr /arch:SSE
/* Makes a new member of a flock: chooses one of the flock's spawn points, creates the creature there and
   gives it a destination if one is available. */

#include "object_placement_data.h"
#include "layout_checks.h"
#include "globals.h"
#include "scenario_flocks.h"
#include <math.h>
#include "flock_spawning.h"
#include "ai.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_deletion.h"
#include "object_tag_definitions.h"
#include "tag_links.h"
#include "random_fraction.h"

#define k_creature_physics_flying_bit 4

// Rotate around a unit axis. Keep the products in this order for the original compiler.
__forceinline void vector3f_rotate_in_place(real angle, vector3f const *axis, vector3f *vector)
{
	real sine = (real)sin(angle);
	real cosine = (real)cos(angle);
	real vector_i = vector->i;
	real vector_j = vector->j;
	real vector_k = vector->k;
	real one_minus_cosine = 1.0f - cosine;
	real axis_scale = dot3f(axis, vector) * one_minus_cosine;
	real cross_i = axis->k * vector_j - vector_k * axis->j;
	real cross_j = vector_k * axis->i - axis->k * vector_i;
	real cross_k = vector_i * axis->j - axis->i * vector_j;
	real cosine_term_i = vector_i * cosine;
	real axis_term_i = axis->i * axis_scale;
	real cross_term_i = cross_i * sine;
	real projected_term_i = cosine_term_i + axis_term_i;
	vector->i = projected_term_i - cross_term_i;
	real cosine_term_j = vector_j * cosine;
	real axis_term_j = axis->j * axis_scale;
	real cross_term_j = cross_j * sine;
	real projected_term_j = cosine_term_j + axis_term_j;
	vector->j = projected_term_j - cross_term_j;
	real cosine_term_k = vector_k * cosine;
	real axis_term_k = axis->k * axis_scale;
	real cross_term_k = cross_k * sine;
	real projected_term_k = cosine_term_k + axis_term_k;
	vector->k = projected_term_k - cross_term_k;
}

// Creates a new member at one of the flock's active spawn points and returns its object index, or NONE.
// The points are chosen by weight, with equal chances if their total weight is nonpositive. The member gets a
// random destination if any are available and a wander duration of NONE so it picks a direction on its first
// steering update.
// @retail 0x293130
long __stdcall flock_spawn_member(long flock_datum_index)
{
	s_object_placement_data placement;
	long flock_absolute_index = flock_datum_index & k_record_pool_index_mask;
	s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_absolute_index];
	s_scenario_flocks_view *scenario = (s_scenario_flocks_view *)g_scenario;
	short flock_definition_index = flock->definition_index;
	s_scenario_flock *flock_definition = &scenario->flocks[flock_definition_index];
	long object_index = NONE;
	if (flock_definition->creature.tag_index != NONE &&
		flock_definition->source_count > 0 && flock->signed_active_spawn_mask > 0)
	{
		// Only spawn points in active clusters (regions of the level visible to players, with awake
		// actors or visible from the scripted focus) enter the draw. The signed test above excludes
		// the whole flock when bit 15 is set, even if other points are active.
		real accumulated_weight = 0.0f;
		real total_weight = 0.0f;
		short active_source_count = 0;
		short spawn_point_index;
		short candidate_point_index;
		short chosen_point_index = NONE;
		for (spawn_point_index = 0; spawn_point_index < flock_definition->source_count; spawn_point_index++)
		{
			if (flock->signed_active_spawn_mask & (1 << spawn_point_index))
			{
				s_flock_spawn_point *spawn_source = &flock_definition->sources[spawn_point_index];
				total_weight += spawn_source->weight;
				active_source_count++;
			}
		}

		// Choose the first point whose cumulative weight reaches the draw.
		if (total_weight > 0.0f)
		{
			real random_fraction = _random(&g_random_seeds->deterministic_seed, NULL, 0) * (1.0f / k_random_word_maximum_real);
			real selection_weight = total_weight * random_fraction;
			for (spawn_point_index = 0; spawn_point_index < flock_definition->source_count; spawn_point_index++)
			{
				if (flock->signed_active_spawn_mask & (1 << spawn_point_index))
				{
					s_flock_spawn_point *spawn_source = &flock_definition->sources[spawn_point_index];
					accumulated_weight += spawn_source->weight;
					if (accumulated_weight >= selection_weight)
					{
						chosen_point_index = spawn_point_index;
						break;
					}
				}
			}
		}
		else if (active_source_count > 0)
		{
			// With no positive total, give each active point an equal chance.
			short chosen_ordinal = random_index(&g_random_seeds->deterministic_seed, active_source_count);
			short active_ordinal = 0;
			for (candidate_point_index = 0; candidate_point_index < flock_definition->source_count; candidate_point_index++)
			{
				if (flock->signed_active_spawn_mask & (1 << candidate_point_index))
				{
					if (chosen_ordinal == active_ordinal)
					{
						chosen_point_index = candidate_point_index;
						break;
					}
					active_ordinal++;
				}
			}
		}

		// The creature is created at the chosen point, with room in its controller data for its flock membership.
		if (chosen_point_index != NONE)
		{
			s_flock_spawn_point *spawn_point = &flock_definition->sources[chosen_point_index];
			long tag_absolute_index = flock_definition->creature.tag_index & k_tag_index_mask;
			s_creature_definition *creature_definition = (s_creature_definition *)g_tag_instances[tag_absolute_index].bytes;
			dword creature_physics_flags = creature_definition->physics.flags;
			bool is_ground_creature = !((creature_physics_flags >> k_creature_physics_flying_bit) & 1);
			object_placement_set_defaults(&placement, flock_definition->creature.tag_index, NONE, NULL);
			placement.controller_type = s_flock_object::_creature_controller_flock;
			placement.controller_size = sizeof(s_flock_member);
			if (flock_definition->minimum_scale > 0.0f && flock_definition->maximum_scale > 0.0f)
			{
				real scale = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
					flock_definition->minimum_scale, flock_definition->maximum_scale);
				placement.scale = scale;
			}

			// Ground creatures keep the spawn height. Flying creatures also scatter vertically.
			placement.position.x = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
				-spawn_point->axis_spread, spawn_point->axis_spread) + spawn_point->position.x;
			placement.position.y = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
				-spawn_point->axis_spread, spawn_point->axis_spread) + spawn_point->position.y;
			if (is_ground_creature)
				placement.position.z = spawn_point->position.z;
			else
				placement.position.z = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
					-spawn_point->axis_spread, spawn_point->axis_spread) + spawn_point->position.z;

			// Face along the spawn point's heading.
			real spawn_yaw = spawn_point->yaw;
			placement.forward = *g_real_math_forward3d;
			vector3f_rotate_in_place(spawn_yaw, g_real_math_up3d, &placement.forward);
			object_index = object_new_from_placement(&placement);
			if (object_index != NONE)
			{
				long object_absolute_index = object_index & k_record_pool_index_mask;
				s_flock_object_header *header = &((s_flock_object_header *)g_object_headers->data)[object_absolute_index];
				s_flock_object *object = header->object;
				s_flock_member *member = flock_object_get_member(object);
				if (member)
				{
					// Start with no destination and force a new wander direction on the first update.
					member->flock_index = NONE;
					member->destination_index = NONE;
					// Nothing reads these two.
					member->unused12 = NONE;
					member->unused14 = NONE;
					member->is_pending_deletion = false;
					member->is_moving = false;
					member->can_steer = true;
					member->inactive_ticks = 0;
					s_ai_wander_state *wander = &member->wander_state;
					wander->duration = NONE;
					wander->elapsed = 0;
					wander->previous.xyz = *g_real_math_origin3d;

					// Link the creature into the flock before choosing its destination.
					flock_add_member(flock_datum_index, object_index);
					if (flock_definition->destination_count > 0)
					{
						short drawn_index = random_index(&g_random_seeds->deterministic_seed,
							(short)flock_definition->destination_count);
						member->destination_index = drawn_index;
					}
				}
				else
				{
					// A creature without controller storage cannot join the flock.
					object_request_deletion(object_index);
					object_index = NONE;
				}
			}
		}
	}
	return object_index;
}
