// @flags /O2 /Ob1 /arch:SSE /Gr
/* Scenario flocks manage groups of creatures in the current BSP. Members steer away from volume
   boundaries and disturbances, and scripts can find a flock by name. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "player_datum.h"
#include "object_lifecycle.h"
#include "ai_clumps.h"
#include <math.h>
#include "scenario_flocks.h"
#include "data_iterator.h"
#include "x87_round.h"
#include "ai.h"
#include "structure_point_cluster.h"
#include "record_pool.h"
#include "simulation_entity_create.h"
#include "object_deletion.h"
#include "trigger_volumes.h"
#include "render_light_setup.h"

#define k_flock_definition_clamp_to_volume_flag 1
#define k_flock_definition_spawning_disabled_flag 2
#define k_flock_disturbance_duration_seconds 3.0f
#define k_flock_default_boundary_distance 1.0f
#define k_flock_maximum_boundary_strength 3.0f
#define k_flock_default_proximity_radius 3.0f
#define k_flock_player_proximity_margin 0.2f
#define k_flock_event_proximity_margin 1.0f
#define k_flock_event_disturbance_scale 2.0f
#define k_flock_death_disturbance_scale 1.0f
#define k_wander_blend_angle 3.1415927410125732421875f
#define k_random_fraction_scale (1.f / 65535.f)

enum
{
	k_flock_horizontal_axis_count = 2,
	k_flock_volume_axis_count = 3
};

// Spawn bits follow the definition's source order. Player bits follow iteration order, including
// players without units. The spawning and avoidance code reads these masks as signed shorts.
struct s_flock
{
	short salt;
	short definition_index;
	long first_member_index;
	short member_count;
	short spawn_delay_ticks;
	bool has_activity;
	byte unknown0d;
	bool can_spawn;
	byte unknown0f;
	word active_spawn_mask;
	word nearby_player_mask;
	point3f disturbance_position;
	real disturbance_scale;
	short disturbance_ticks;
	byte unknown26[0x28 - 0x26];
};

CHECK_SIZE(s_flock, 0x28);
CHECK_OFFSET(s_flock, active_spawn_mask, 0x10);

struct s_flock_spawn_point
{
	point3f position;
	real yaw;
	byte unknown10[4];
	real axis_spread;
	real weight;
};

CHECK_SIZE(s_flock_spawn_point, 0x1c);

struct s_scenario_flock
{
	short bsp_index;
	byte unknown02[2];
	short trigger_volume_index;
	byte flags;
	byte unknown07;
	real boundary_distance;
	long source_count;
	s_flock_spawn_point *sources;
	byte unknown14[0x2c - 0x14];
	long creature_tag_index;
	byte unknown30[0x6c - 0x30];
	real proximity_radius;
	byte unknown70[0x80 - 0x70];
	long name;
};

CHECK_SIZE(s_scenario_flock, 0x84);
CHECK_OFFSET(s_scenario_flock, source_count, 0xc);
CHECK_OFFSET(s_scenario_flock, sources, 0x10);

struct s_flock_trigger_volume
{
	byte unknown00[0x30];
	real extents[k_flock_volume_axis_count];
	byte unknown3c[0x44 - 0x3c];
};

struct s_scenario_flocks_view
{
	byte unknown000[0x108];
	long trigger_volume_count;
	s_flock_trigger_volume *trigger_volumes;
	byte unknown110[0x350 - 0x110];
	long flock_count;
	s_scenario_flock *flocks;
};

CHECK_SIZE(s_flock_trigger_volume, 0x44);
CHECK_OFFSET(s_scenario_flocks_view, flocks, 0x354);

// The definition can disable spawning after the flock is allocated.
// @retail 0x293070
long flock_new(short definition_index)
{
	long flock_index = record_pool_allocate(g_ai_flock_pool);
	if (flock_index != NONE)
	{
		s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff];
		flock->first_member_index = NONE;
		flock->spawn_delay_ticks = NONE;
		flock->member_count = 0;
		flock->definition_index = definition_index;
		flock->disturbance_ticks = 0;
		flock->has_activity = false;
		flock->can_spawn = true;
	}
	return flock_index;
}

/* New members go at the head of the list. */
// @retail 0x2936b0
bool flock_add_member(long flock_index, long object_index)
{
	bool result = false;
	s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff];
	s_flock_object *object = ((s_flock_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_flock_member *member = flock_object_get_member(object);
	if (member)
	{
		member->next_object_index = flock->first_member_index;
		member->flock_index = flock_index;
		flock->member_count++;
		flock->first_member_index = object_index;
		result = true;
	}
	return result;
}

// @retail 0x293710
bool flock_remove_member(long flock_index, long object_index)
{
	bool result = false;
	s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff];
	long *link = &flock->first_member_index;
	while (*link != NONE)
	{
		long current_index = *link;
		s_flock_object *object = ((s_flock_object_header *)g_object_headers->data)[current_index & 0xffff].object;
		s_flock_member *member = flock_object_get_member(object);
		if (current_index == object_index)
		{
			*link = member->next_object_index;
			member->flock_index = NONE;
			flock->member_count--;
			result = true;
			break;
		}
		link = &member->next_object_index;
	}
	return result;
}

// Removes a dead member and marks its position for avoidance if no other disturbance is active.
// @retail 0x295210
void flock_on_member_death(long object_index)
{
	s_flock_object *object = ((s_flock_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_flock_member *member = flock_object_get_member(object);
	if (member && member->flock_index != NONE)
	{
		long flock_index = member->flock_index;
		point3f position;
		object_get_world_position(object_index, &position);
		if (flock_remove_member(flock_index, object_index))
		{
			s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff];
			if (flock->disturbance_ticks <= 0)
			{
				flock->disturbance_ticks = (short)real_to_long(
					(real)g_game_time_globals->ticks_per_second * k_flock_disturbance_duration_seconds);
				flock->disturbance_position = position;
				flock->disturbance_scale = k_flock_death_disturbance_scale;
			}
		}
	}
}

// Removes a deleted object from its flock if it still belongs to one.
// @retail 0x2952e0
void flock_on_object_deleted(long object_index)
{
	s_flock_object *object = ((s_flock_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_flock_member *member = flock_object_get_member(object);
	if (member && member->flock_index != NONE)
		flock_remove_member(member->flock_index, object_index);
}

/* The iterator saves the next index before the caller can remove the current member. */
// @retail 0x2955b0
s_flock_object *flock_member_iterator_next(s_flock_member_iterator *iterator)
{
	long object_index = iterator->next_object_index;
	s_flock_object *result = NULL;
	iterator->object_index = object_index;
	if (object_index != NONE)
	{
		result = ((s_flock_object_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_flock_member *member = flock_object_get_member(result);
		if (member)
			iterator->next_object_index = member->next_object_index;
		else
			iterator->next_object_index = NONE;
	}
	return result;
}

/* Clear each member's link to the flock before requesting deletion of its object. */
// @retail 0x2937a0
void flock_destroy_with_members(long flock_index)
{
	s_flock_member_iterator iterator;
	iterator.next_object_index = ((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff].first_member_index;
	iterator.object_index = NONE;
	s_flock_object *object;
	while ((object = flock_member_iterator_next_inlined(&iterator)) != NULL)
	{
		s_flock_member *member = flock_object_get_member(object);
		if (member)
			member->flock_index = NONE;
		object_request_deletion(iterator.object_index);
	}
	record_pool_release(g_ai_flock_pool, flock_index);
}

// Only definitions with a creature tag can create a flock.
// @retail 0x2930c0
bool flock_create_from_definition(long definition_index)
{
	bool result = false;
	s_scenario_flocks_view *scenario = (s_scenario_flocks_view *)g_scenario;

	if (definition_index >= 0 && definition_index < scenario->flock_count)
	{
		s_scenario_flock *definition = &scenario->flocks[definition_index];
		if (definition->creature_tag_index != NONE)
		{
			long flock_index = flock_new((short)definition_index);
			if (flock_index != NONE)
			{
				if (definition->flags & k_flock_definition_spawning_disabled_flag)
					((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff].can_spawn = false;
				result = true;
			}
		}
	}
	return result;
}

// @retail 0x292f10
void flock_create_for_current_bsp(void)
{
	s_scenario_flocks_view *scenario = (s_scenario_flocks_view *)g_scenario;
	for (short i = 0; i < scenario->flock_count; i++)
	{
		if (scenario->flocks[i].bsp_index == g_scenario_loaded_structure)
			flock_create_from_definition(i);
	}
}

/* Test the point in volume coordinates, allowing a margin of radius beyond each face. */
// @retail 0x295490
bool flock_point_is_in_volume(long flock_index, point3f const *point, real radius)
{
	s_scenario_flocks_view *scenario = (s_scenario_flocks_view *)g_scenario;
	s_scenario_flock *definition = &scenario->flocks[((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff].definition_index];
	bool result = false;

	if (definition->trigger_volume_index >= 0 && definition->trigger_volume_index < scenario->trigger_volume_count)
	{
		transform4x3f matrix;

		if (trigger_volume_get_matrix(definition->trigger_volume_index, &matrix))
		{
			real const *extents = scenario->trigger_volumes[definition->trigger_volume_index].extents;
			vector3f offset;

			vector3d_from_points3d(&matrix.position, point, &offset);
			result = true;
			for (short i = 0; i < k_flock_volume_axis_count; i++)
			{
				real distance = dot3f(&offset, &(&matrix.forward)[i]);
				if (-radius > distance || distance > extents[i] + radius)
				{
					result = false;
					break;
				}
			}
		}
	}
	return result;
}

inline real flock_boundary_clip(real distance, real maximum)
{
	return distance < 0.0f ? 0.0f : distance > maximum ? maximum : distance;
}

inline void flock_add_direction(vector3f const *axis, real scale, vector3f *direction)
{
	direction->i += axis->i * scale;
	direction->j += axis->j * scale;
	direction->k += axis->k * scale;
}

inline void flock_move_point(point3f *point, vector3f const *axis, real distance)
{
	point->x += axis->i * distance;
	point->y += axis->j * distance;
	point->z += axis->k * distance;
}

// Steer away from nearby faces and optionally move a stray member back inside the volume.
// @retail 0x293d30
void flock_compute_boundary_steering(s_scenario_flock const *definition, point3f *point, real *strength,
	vector3f *direction, bool horizontal_only, bool *moved)
{
	// The axis count uses an indirect read of horizontal_only to match the original's code.
	bool const *horizontal_reference = &horizontal_only;
	real boundary_range = k_flock_default_boundary_distance;
	s_scenario_flocks_view *scenario = (s_scenario_flocks_view *)g_scenario;
	bool clamp_position = (definition->flags & k_flock_definition_clamp_to_volume_flag) != 0;
	*strength = 0.0f;
	*direction = *g_real_math_zero_vector3d;
	*moved = false;
	if (definition->boundary_distance > 0.0f)
		boundary_range = definition->boundary_distance;
	if (definition->trigger_volume_index >= 0 && definition->trigger_volume_index < scenario->trigger_volume_count)
	{
		transform4x3f matrix;
		if (trigger_volume_get_matrix(definition->trigger_volume_index, &matrix))
		{
			s_flock_trigger_volume *volume = &scenario->trigger_volumes[definition->trigger_volume_index];
			real const *extents = volume->extents;
			real maximum_strength = 0.0f;
			vector3f relative;
			vector3d_from_points3d(&matrix.position, point, &relative);
			long axis_index = 0;
			long axis_count = *horizontal_reference ? k_flock_horizontal_axis_count : k_flock_volume_axis_count;
			for (; (short)axis_index < axis_count; axis_index++)
			{
				vector3f const *axis = &(&matrix.forward)[(short)axis_index];
				// Each face pushes inward along its axis. Opposite faces can both contribute.
				real distance = vector3d_dot_product_zyx(axis, &relative);
				if (boundary_range >= distance)
				{
					real push_strength = flock_boundary_clip(boundary_range - distance, boundary_range) /
						boundary_range * k_flock_maximum_boundary_strength;
					flock_add_direction(axis, push_strength, direction);
					if (push_strength > maximum_strength)
						maximum_strength = push_strength;
					if (clamp_position && distance < 0.0f)
					{
						flock_move_point(point, axis, 0.0f - distance);
						*moved = true;
					}
				}
				if (distance >= extents[(short)axis_index] - boundary_range)
				{
					real push_strength = (1.0f - flock_boundary_clip(extents[(short)axis_index] - distance,
						boundary_range) / boundary_range) * k_flock_maximum_boundary_strength;
					flock_add_direction(axis, 0.0f - push_strength, direction);
					if (push_strength > maximum_strength)
						maximum_strength = push_strength;
					if (clamp_position && distance > extents[(short)axis_index])
					{
						flock_move_point(point, axis, extents[(short)axis_index] - distance);
						*moved = true;
					}
				}
			}

			// Combine the directions but use the strongest single push for the magnitude.
			vector3f_normalize_get_length(direction);
			*strength = maximum_strength;
		}
	}
}

/* Return the scenario definition index or NONE if the name is absent. */
// @retail 0x295860
short flock_definition_find(long name)
{
	s_scenario_flocks_view *scenario = (s_scenario_flocks_view *)g_scenario;
	short result = NONE;

	for (short i = 0; i < scenario->flock_count; i++)
	{
		s_scenario_flock *flock = &scenario->flocks[i];
		if (flock->name == name)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Marks players near the flock volume and counts down the remaining disturbance time.
// @retail 0x293a20
void flock_update_nearby_players(long flock_index)
{
	s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff];
	s_scenario_flocks_view *scenario = (s_scenario_flocks_view *)g_scenario;
	if (flock->definition_index >= 0 && flock->definition_index < scenario->flock_count)
	{
		s_scenario_flock *definition = &scenario->flocks[flock->definition_index];
		long player_number = 0;
		real radius = k_flock_default_proximity_radius;
		if (definition->proximity_radius > 0.0f)
			radius = definition->proximity_radius + k_flock_player_proximity_margin;
		flock->nearby_player_mask = 0;
		s_record_pool_iterator iterator;
		iterator.data = g_player_records;
		iterator.index = NONE;
		s_player_datum *player;
		while ((player = (s_player_datum *)data_iterator_next_calling(&iterator)) != NULL)
		{
			if (player->unit_index != NONE)
			{
				point3f position;
				object_get_world_position(player->unit_index, &position);
				if (flock_point_is_in_volume(flock_index, &position, radius))
					flock->nearby_player_mask |= 1 << (byte)player_number;
			}
			player_number++;
		}
		if (flock->disturbance_ticks > 0)
			flock->disturbance_ticks--;
	}
}

struct s_flock_datum_walk
{
	s_data_datum_iterator iterator;
	long flock_index;
};

static inline void flock_datum_walk_new(s_flock_datum_walk *walk)
{
	if (g_ai_shared_state->active)
	{
		walk->iterator.data = g_ai_flock_pool;
		walk->iterator.index = NONE;
		walk->iterator.datum_index = NONE;
	}
}

/* The walk ends immediately when the AI is inactive. */
PRIVATE __forceinline s_flock *flock_datum_walk_next(s_flock_datum_walk *walk, bool active)
{
	s_flock *flock = NULL;

	if (active)
	{
		s_data_datum_iterator *iterator = &walk->iterator;

		if (data_datum_iterator_next_inlined(iterator))
			flock = (s_flock *)iterator->datum;
		walk->flock_index = iterator->datum_index;
	}
	return flock;
}

// A nearby event replaces any current disturbance and restarts the three-second timer.
// A member's death can start a disturbance only when this timer has expired.
// @retail 0x295320
void flock_on_nearby_event(point3f const *point)
{
	s_flock_datum_walk flocks;
	flock_datum_walk_new(&flocks);
	s_flock *flock;
	while ((flock = flock_datum_walk_next(&flocks, g_ai_shared_state->active)) != NULL)
	{
		if (flock->has_activity && flock->definition_index >= 0 &&
			flock->definition_index < ((s_scenario_flocks_view *)g_scenario)->flock_count)
		{
			s_scenario_flock *definition = &((s_scenario_flocks_view *)g_scenario)->flocks[flock->definition_index];
			real radius = k_flock_default_proximity_radius;
			if (definition->proximity_radius > 0.0f)
				radius = definition->proximity_radius;
			if (flock_point_is_in_volume(flocks.flock_index, point, radius + k_flock_event_proximity_margin))
			{
				long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * k_flock_disturbance_duration_seconds);
				flock->disturbance_ticks = (short)ticks;
				flock->disturbance_position = *point;
				flock->disturbance_scale = k_flock_event_disturbance_scale;
			}
		}
	}
}

/* Returns the live flock's pool index. Scripts get NONE if the AI is inactive or no live flock
   has this name. The iterator is passed by pointer to match the original's code. */
// @retail 0x2958a0
long flock_find_by_name(long name)
{
	long result = NONE;
	s_flock_datum_walk flocks;
	flock_datum_walk_new(&flocks);
	s_flock *flock;
	while ((flock = flock_datum_walk_next(&flocks, g_ai_shared_state->active)) != NULL)
	{
		if (((s_scenario_flocks_view *)g_scenario)->flocks[flock->definition_index].name == name)
		{
			result = flocks.flock_index;
			break;
		}
	}
	return result;
}

struct s_ai_wander_state
{
	short duration;
	short elapsed;
	vector3f current;
	vector3f previous;
};

__forceinline real ai_wander_random_real(real lower, real upper)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	*seed = k_random_multiplier * *seed + k_random_increment;
	real fraction = (real)(*seed >> (long)k_random_result_shift) * k_random_fraction_scale;
	return fraction * (upper - lower) + lower;
}

// The time limits are in seconds. The wander state counts ticks. A new member starts with
// duration NONE so it picks its first direction immediately.
// @retail 0x295600
void ai_update_wander_direction(s_ai_wander_state *state, bool planar, real magnitude,
	real minimum_time, real maximum_time, vector3f *result)
{
	real blend = 0.0f;
	state->elapsed++;
	if (state->elapsed > state->duration)
	{
		state->previous = state->current;
		state->current.i = ai_wander_random_real(-magnitude, magnitude);
		state->current.j = ai_wander_random_real(-magnitude, magnitude);
		if (planar)
			state->current.k = 0.0f;
		else
			state->current.k = ai_wander_random_real(-magnitude, magnitude);
		real time = ai_wander_random_real(minimum_time, maximum_time);
		state->duration = (short)(real_to_long(g_game_time_globals->ticks_per_second * time) < 1 ? 1 :
			real_to_long(g_game_time_globals->ticks_per_second * time));
		state->elapsed = 0;
	}

	// A half cosine eases the change of direction at both ends.
	if (state->duration > 0)
	{
		blend = (real)(cos((real)state->elapsed / state->duration * k_wander_blend_angle) * 0.5f) + 0.5f;
	}
	else
		blend = 0.0f;
	real delta_j = state->current.j - state->previous.j;
	real fraction = 1.0f - blend;
	result->i = fraction * (state->current.i - state->previous.i) + state->previous.i;
	result->j = fraction * delta_j + state->previous.j;
	if (planar)
		result->k = 0.0f;
	else
		result->k = state->previous.k + fraction * (state->current.k - state->previous.k);
}

// The spawn loop uses byte offsets for the mask and the definition's sources to match the original's code.
#define FLOCK_FIELD(type, base, record, field) (*(type *)((byte *)(base) + (long)offsetof(record, field)))

// An active member or an enabled spawn point in an active cluster keeps the flock active.
// @retail 0x2938c0
bool flock_update_activity(long flock_index)
{
	s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_index & 0xffff];
	bool active = false;
	s_flock_member_iterator iterator;
	iterator.next_object_index = flock->first_member_index;
	iterator.object_index = NONE;
	s_flock_object *object;
	while ((object = flock_member_iterator_next_inlined(&iterator)) != NULL)
	{
		s_flock_object_header *header = &((s_flock_object_header *)g_object_headers->data)[iterator.object_index & 0xffff];
		s_flock_member *member = flock_object_get_member(object);
		bool member_active = (header->flags & k_object_header_active) != 0;
		active |= member_active;
		if (member)
			member->can_steer = member_active;
	}

	// A flock with no active members can still spawn in an active cluster.
	if (flock->can_spawn)
	{
		FLOCK_FIELD(word, flock, s_flock, active_spawn_mask) = 0;
		if (flock->definition_index >= 0 && flock->definition_index < ((s_scenario_flocks_view *)g_scenario)->flock_count)
		{
			s_scenario_flock *definition = &((s_scenario_flocks_view *)g_scenario)->flocks[flock->definition_index];
			byte *game = (byte *)g_current_game;
			for (short spawn_index = 0;
				spawn_index < FLOCK_FIELD(long, definition, s_scenario_flock, source_count); spawn_index++)
			{
				point3f const *spawn_point = (point3f const *)(FLOCK_FIELD(byte *, definition, s_scenario_flock, sources) +
					spawn_index * (long)sizeof(s_flock_spawn_point));
				short cluster_index = structure_find_cluster_above_point(g_loaded_level_section, spawn_point);
				if (((dword *)(game + (long)offsetof(s_current_game, active_clusters)))
					[cluster_index >> (long)k_cluster_word_shift] &
					(1 << (cluster_index & (long)k_cluster_bit_mask)))
				{
					active = true;
					FLOCK_FIELD(word, flock, s_flock, active_spawn_mask) |= 1 << spawn_index;
				}
			}
		}
	}
	flock->has_activity = active;
	return active;
}
