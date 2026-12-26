// @flags /O2 /Gr /arch:SSE
/* Makes a new member of a flock: chooses one of the flock's spawn points, creates the creature there and
   gives it a destination. */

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

enum e_creature_controller_type
{
	_creature_controller_flock = 1
};

#define k_datum_index_mask 0xffff
#define k_random_maximum_value 65535.0f
#define k_creature_physics_flying_bit 4

/* A flock. active_spawn_mask has a bit for each spawn point that lies in an active cluster. */
struct s_flock_spawn_state
{
	short salt;
	short definition_index;
	byte unknown04[0xc];
	short active_spawn_mask;
	byte unknown12[0x16];
};

// axis_spread is the maximum displacement either way along each randomized axis.
struct s_flock_spawn_point
{
	point3f position;
	real yaw;
	byte unknown10[4];
	real axis_spread;
	real weight;
};

struct s_flock_spawn_definition
{
	byte unknown00[0xc];
	long source_count;
	s_flock_spawn_point *sources;
	long destination_count;
	byte unknown18[8];
	real minimum_scale;
	real maximum_scale;
	s_tag_reference creature;
	byte unknown30[0x54];
};

struct s_scenario_flock_spawn_view
{
	byte unknown00[0x350];
	long flock_count;
	s_flock_spawn_definition *flocks;
};

struct s_ai_wander_state
{
	short duration;
	short elapsed;
	vector3f current;
	vector3f previous;
};

/* The flock data stored inside a creature placed with _creature_controller_flock. */
struct s_flock_member_initial_state
{
	long flock_index;
	short destination_index;
	byte unknown06[2];
	long next_object_index;
	bool is_pending_deletion;
	bool is_moving;
	bool can_steer;
	byte unknown0f;
	short inactive_ticks;
	short field_12;
	long field_14;
	s_ai_wander_state wander_state;
};

CHECK_SIZE(s_flock_spawn_state, 0x28);
CHECK_SIZE(s_flock_spawn_point, 0x1c);
CHECK_SIZE(s_flock_spawn_definition, 0x84);
CHECK_OFFSET(s_flock_spawn_definition, creature.tag_index, 0x2c);
CHECK_OFFSET(s_scenario_flock_spawn_view, flocks, 0x354);
CHECK_OFFSET(s_flock_member_initial_state, wander_state, 0x18);
CHECK_SIZE(s_flock_member_initial_state, 0x34);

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

// Returns the new member's object index or NONE. Active spawn points are chosen by weight, with
// equal chances if their total weight is nonpositive. The member gets a random destination if any
// are available and a wander duration of NONE so it picks a direction on its first steering update.
// @retail 0x293130
long __stdcall flock_spawn_member(long flock_datum_index)
{
	s_object_placement_data placement;
	long flock_absolute_index = flock_datum_index & k_datum_index_mask;
	s_flock_spawn_state *flock = &((s_flock_spawn_state *)g_ai_flock_pool->data)[flock_absolute_index];
	s_scenario_flock_spawn_view *scenario = (s_scenario_flock_spawn_view *)g_scenario;
	short flock_definition_index = flock->definition_index;
	s_flock_spawn_definition *flock_definition = &scenario->flocks[flock_definition_index];
	long object_index = NONE;
	if (flock_definition->creature.tag_index != NONE &&
		flock_definition->source_count > 0 && flock->active_spawn_mask > 0)
	{
		// Only spawn points in active clusters enter the draw. The signed test above excludes
		// the whole flock when bit 15 is set, even if other points are active.
		real accumulated_weight = 0.0f;
		real total_weight = 0.0f;
		short active_source_count = 0;
		short spawn_point_index;
		short candidate_point_index;
		short chosen_point_index = NONE;
		for (spawn_point_index = 0; spawn_point_index < flock_definition->source_count; spawn_point_index++)
		{
			if (flock->active_spawn_mask & (1 << spawn_point_index))
			{
				s_flock_spawn_point *spawn_source = &flock_definition->sources[spawn_point_index];
				total_weight += spawn_source->weight;
				active_source_count++;
			}
		}

		// Choose the first point whose cumulative weight reaches the draw.
		if (total_weight > 0.0f)
		{
			real random_fraction = _random(&g_random_seeds->deterministic_seed, NULL, 0) * (1.0f / k_random_maximum_value);
			real selection_weight = total_weight * random_fraction;
			for (spawn_point_index = 0; spawn_point_index < flock_definition->source_count; spawn_point_index++)
			{
				if (flock->active_spawn_mask & (1 << spawn_point_index))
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
				if (flock->active_spawn_mask & (1 << candidate_point_index))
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

		// Reserve space in the new creature for its flock membership.
		if (chosen_point_index != NONE)
		{
			s_flock_spawn_point *spawn_point = &flock_definition->sources[chosen_point_index];
			long tag_absolute_index = flock_definition->creature.tag_index & k_datum_index_mask;
			s_creature_definition *creature_definition = (s_creature_definition *)g_tag_instances[tag_absolute_index].bytes;
			dword creature_physics_flags = creature_definition->physics_flags;
			bool is_ground_creature = !((creature_physics_flags >> k_creature_physics_flying_bit) & 1);
			object_placement_set_defaults(&placement, flock_definition->creature.tag_index, NONE, NULL);
			placement.controller_type = _creature_controller_flock;
			placement.controller_size = sizeof(s_flock_member_initial_state);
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
				long object_absolute_index = object_index & k_datum_index_mask;
				s_flock_object_header *header = &((s_flock_object_header *)g_object_headers->data)[object_absolute_index];
				s_flock_object *object = header->object;
				s_flock_member_initial_state *member = (s_flock_member_initial_state *)flock_object_get_member(object);
				if (member)
				{
					// Start with no destination and force a new wander direction on the first update.
					member->flock_index = NONE;
					member->destination_index = NONE;
					member->field_12 = NONE;
					member->field_14 = NONE;
					member->is_pending_deletion = false;
					member->is_moving = false;
					member->can_steer = true;
					member->inactive_ticks = 0;
					s_ai_wander_state *wander = &member->wander_state;
					wander->duration = NONE;
					wander->elapsed = 0;
					wander->previous = *(vector3f *)g_real_math_origin3d;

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
