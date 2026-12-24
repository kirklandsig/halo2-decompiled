// @flags /O2 /Gr /arch:SSE
/* Makes a new member of a flock: chooses one of the flock's spawn points, creates the creature there and
   gives it a destination. */

#include "ai_object_iterators.h"
#include "globals.h"
#include "scenario_flocks.h"
#include <math.h>

/* A flock. active_source_mask has a bit for each spawn point that lies in an active cluster. */
struct s_flock_spawn_state
{
	short field_0;
	short definition_index;
	byte field_4[0xc];
	short active_source_mask;
	byte field_12[0x16];
};

/* A place where members appear: anywhere up to axis_spread from position along each axis, facing yaw. weight
   is its share in the random choice between the active points. */
struct s_flock_spawn_point
{
	point3f position;
	real yaw;
	byte field_10[4];
	real axis_spread;
	real weight;
};

/* the flock's definition in the scenario */
struct s_flock_spawn_definition
{
	byte field_0[0xc];
	long source_count;
	s_flock_spawn_point *sources;
	long destination_count;
	byte field_18[8];
	real minimum_scale;
	real maximum_scale;
	byte field_28[4];
	long creature_definition_index;
	byte field_30[0x54];
};

struct s_scenario_flock_spawn_view
{
	byte field_0[0x350];
	long field_350;
	s_flock_spawn_definition *flocks;
};

/* The placement of a new creature. controller_type 1 makes it a member of a flock, and controller_size is the
   size of the data that the flock keeps in it (s_flock_member_initial_state). */
struct s_flock_object_placement
{
	byte field_0[0x1c];
	point3f position;
	vector3f forward;
	byte field_34[0x24];
	real scale;
	byte field_5c[0x58];
	word controller_type;
	word controller_size;
	byte field_b8[0xc];
};

struct s_ai_wander_state
{
	short duration;
	short elapsed;
	vector3f current;
	vector3f previous;
};

struct s_flock_member_initial_state
{
	long flock_index;
	short destination_index;
	byte field_6[6];
	bool is_pending_deletion;
	bool is_moving;
	bool can_steer;
	byte field_f;
	short inactive_ticks;
	short field_12;
	long field_14;
	s_ai_wander_state wander_state;
};

struct s_effect_owner;
extern s_record_pool *g_ai_flock_pool;
void object_placement_set_defaults(void *placement, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *placement);
void __stdcall object_request_deletion(long object_index);
bool flock_add_member(long flock_index, long object_index);

// Rotates a vector about an axis of length 1 by an angle in radians.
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

// Creates a member of a flock near one of its active spawn points and returns its object index, or NONE. The
// point is chosen at random by weight, or with equal chances when no active point has a weight. Only a flying
// creature (flag bit 4 of its physics) also gets a random height. The member heads for a random destination
// of the flock if there are any. A wander duration of NONE makes it choose a new wander direction at once.
// @retail 0x293130
long __stdcall flock_spawn_member(long flock_datum_index)
{
	s_flock_object_placement placement;
	long flock_absolute_index = flock_datum_index & 0xffff;
	s_flock_spawn_state *flock = &((s_flock_spawn_state *)g_ai_flock_pool->data)[flock_absolute_index];
	s_scenario_flock_spawn_view *definition = (s_scenario_flock_spawn_view *)g_scenario;
	short source_index = flock->definition_index;
	s_flock_spawn_definition *flock_definition = &definition->flocks[source_index];
	long object_index = NONE;
	if (flock_definition->creature_definition_index != NONE && flock_definition->source_count > 0 && flock->active_source_mask > 0)
	{
		real accumulated_weight = 0.0f;
		real total_weight = 0.0f;
		short active_source_count = 0;
		short spawn_point_index;
		short active_point_index;
		short chosen_point_index = NONE;
		for (spawn_point_index = 0; spawn_point_index < flock_definition->source_count; spawn_point_index++)
		{
			if (flock->active_source_mask & (1 << spawn_point_index))
			{
				s_flock_spawn_point *entry = &flock_definition->sources[spawn_point_index];
				total_weight += entry->weight;
				active_source_count++;
			}
		}
		if (total_weight > 0.0f)
		{
			real random_fraction = _random(&g_random_seeds->deterministic_seed, NULL, 0) * (1.0f / 65535.0f);
			real selection_weight = total_weight * random_fraction;
			for (spawn_point_index = 0; spawn_point_index < flock_definition->source_count; spawn_point_index++)
			{
				if (flock->active_source_mask & (1 << spawn_point_index))
				{
					s_flock_spawn_point *entry = &flock_definition->sources[spawn_point_index];
					accumulated_weight += entry->weight;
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
			short chosen_ordinal = random_index(&g_random_seeds->deterministic_seed, active_source_count);
			short active_ordinal = 0;
			for (active_point_index = 0; active_point_index < flock_definition->source_count; active_point_index++)
			{
				if (flock->active_source_mask & (1 << active_point_index))
				{
					if (chosen_ordinal == active_ordinal)
					{
						chosen_point_index = active_point_index;
						break;
					}
					active_ordinal++;
				}
			}
		}
		if (chosen_point_index != NONE)
		{
			s_flock_spawn_point *spawn_point = &flock_definition->sources[chosen_point_index];
			long tag_absolute_index = flock_definition->creature_definition_index & 0xffff;
			byte *tag = g_tag_instances[tag_absolute_index].bytes;
			dword tag_flags = *(dword *)(tag + 0xd4);
			bool is_ground_creature = !((tag_flags >> 4) & 1);
			object_placement_set_defaults(&placement, flock_definition->creature_definition_index, NONE, NULL);
			placement.controller_type = 1;
			placement.controller_size = 0x34;
			if (flock_definition->minimum_scale > 0.0f && flock_definition->maximum_scale > 0.0f)
			{
				real scale = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, flock_definition->minimum_scale, flock_definition->maximum_scale);
				placement.scale = scale;
			}
			placement.position.x = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -spawn_point->axis_spread, spawn_point->axis_spread) + spawn_point->position.x;
			placement.position.y = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -spawn_point->axis_spread, spawn_point->axis_spread) + spawn_point->position.y;
			if (is_ground_creature)
				placement.position.z = spawn_point->position.z;
			else
				placement.position.z = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, -spawn_point->axis_spread, spawn_point->axis_spread) + spawn_point->position.z;
			real spawn_yaw = spawn_point->yaw;
			placement.forward = *g_real_math_forward3d;
			vector3f_rotate_in_place(spawn_yaw, g_real_math_up3d, &placement.forward);
			object_index = object_new_from_placement(&placement);
			if (object_index != NONE)
			{
				long object_absolute_index = object_index & 0xffff;
				s_flock_object_header *header = &((s_flock_object_header *)g_object_headers->data)[object_absolute_index];
				s_flock_object *object = header->object;
				s_flock_member_initial_state *member = (s_flock_member_initial_state *)flock_object_get_member(object);
				if (member)
				{
					member->flock_index = NONE;
					member->destination_index = NONE;
					member->field_12 = NONE;
					member->field_14 = NONE;
					member->is_pending_deletion = false;
					member->is_moving = false;
					member->can_steer = true;
					member->inactive_ticks = 0;
					s_ai_wander_state *state = &member->wander_state;
					state->duration = NONE;
					state->elapsed = 0;
					state->previous = *(vector3f *)g_real_math_origin3d;
					flock_add_member(flock_datum_index, object_index);
					if (flock_definition->destination_count > 0)
					{
						short drawn_index = random_index(&g_random_seeds->deterministic_seed, (short)flock_definition->destination_count);
						member->destination_index = drawn_index;
					}
				}
				else
				{
					object_request_deletion(object_index);
					object_index = NONE;
				}
			}
		}
	}
	return object_index;
}
