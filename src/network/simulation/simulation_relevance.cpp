// @flags /O2 /arch:SSE /Gr
// Rates how much entities and positions matter to the players on another machine. There are two steps.
// Relevance is a score from 0 to 1, from the distance to those players and where they look:
// simulation_entities_get_relevance for entities, simulation_position_get_relevance for a point such as an explosion.
// Priority decides which entity updates the host sends first: simulation_entity_get_update_priority works it out from the
// relevance, the time since the last update and a few special cases.

#include "simulation_types.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "simulation_objects.h"
#include "simulation_world_entities.h"
#include "entity_relevance.h"
#include "network_configuration_records.h"
#include <float.h>
#include <xtl.h>
#include "simulation_relevance.h"
#include "simulation_entity_create.h"
#include "unit_record.h"
#include "vector_magnitudes.h"

// The zoom levels of a weapon that make a distant unit matter more.
enum
{
	_first_zoom_level = 0,
	_second_zoom_level = 1
};

// One player on the other machine: the player's own entity, the viewpoint, the direction of aim and the zoom level or NONE.
// This view of s_replication_observer starts just past player_index and reads zoom as signed.
// The stride includes the next player's index.
struct s_relevance_observer
{
	long replication_entity_index;
	point3f position;
	vector3f aim_goal;
	char desired_zoom_level;
	byte padding_and_next_player_index[3 + sizeof(long)];
};

CHECK_SIZE(s_relevance_observer, 0x24);

// The viewpoints of the players on the other machine, count of them. This view of s_replication_observer_set skips the
// owner, the synchronization flag and the player mask at its start and the first player's index after the count.
struct s_relevance_observers
{
	byte owner_flag_and_player_mask[0xc];
	long count;
	byte first_player_index[sizeof(long)];
	s_relevance_observer entries[1];
};

/* Returns the index of the object that an entity stands for here, or NONE. The identifier must still match the slot and the
   definition must say that the entity has a live object. Keep this lookup inline. */
static inline long simulation_entity_get_object_index(long entity_index)
{
	long object_index = NONE;
	if (entity_index != NONE)
	{
		c_simulation_world_state *world = (c_simulation_world_state *)g_simulation_shared_game;
		s_simulation_entity *entity = simulation_entity_try_get(&world->distribution->entity_store, entity_index);
		if (entity)
		{
			if (((s_entity_definitions *)g_simulation_definition_registry)->definitions[entity->entity_type]->has_live_object(
				(s_simulation_entity *)entity) &&
				entity->object_index != NONE)
				object_index = entity->object_index;
		}
	}
	return object_index;
}

/* the square of the distance between two points */
static inline real distance_sq3f(point3f const *p0, point3f const *p1)
{
	vector3f displacement;
	vector3d_from_points3d(p0, p1, &displacement);
	return length_sq3f(&displacement);
}

// Rates how much some entities matter to the observers, from 0 to 1. An observer's own entity scores 1. Otherwise the
// nearest object determines the distance score, which falls to zero at maximum_distance. Looking at a biped or vehicle
// through zoom can raise the score even beyond that distance. is_own_entity_out, which is optional, tells whether one of
// the entities is an observer's own.
// @retail 0xaa4d0
real simulation_entities_get_relevance(long count, long const *entity_indices, real maximum_distance,
	s_relevance_observers const *observers, bool *is_own_entity_out)
{
	real minimum_distance_squared = FLT_MAX;
	bool is_own_entity = false;
	bool facing = false;
	real facing_relevance = 0.0f;
	real relevance;

	// A player always gets full relevance for their own entity.
	for (long i = 0; i < count; i++)
	{
		for (long j = 0; j < observers->count; j++)
		{
			s_relevance_observer const *observer = &observers->entries[j];
			long entity_index = entity_indices[i];
			if (observer->replication_entity_index == entity_index)
			{
				relevance = 1.0f;
				is_own_entity = true;
				goto done;
			}

			// Keep the shortest distance across all entity and observer pairs.
			long object_index = simulation_entity_get_object_index(entity_index);
			if (object_index != NONE)
			{
				point3f origin;
				object_get_world_position(object_index, &origin);
				real distance_squared = distance_sq3f(&origin, &observer->position);
				if (minimum_distance_squared > distance_squared)
					minimum_distance_squared = distance_squared;

				// Zoom can raise the relevance of a unit in the line of aim.
				s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
				if (((1 << header->type) & k_object_unit_mask) && observer->desired_zoom_level != NONE)
				{
					real threshold = 1.0f;
					vector3f direction;
					vector3d_from_points3d(&observer->position, &origin, &direction);
					if (normalize3d(&direction) != 0.0f)
					{
						switch (observer->desired_zoom_level)
						{
						case _first_zoom_level:
							threshold = g_network_configuration.first_zoom_facing_cosine;
							facing_relevance = g_network_configuration.first_zoom_relevance;
							break;
						case _second_zoom_level:
							threshold = g_network_configuration.second_zoom_facing_cosine;
							facing_relevance = g_network_configuration.second_zoom_relevance;
							break;
						}
						if (dot3f(&observer->aim_goal, &direction) >= threshold)
							facing = true;
					}
				}
			}
		}
	}

	// Turn distance into a score before applying the zoom minimum.
	if (maximum_distance > 0.0f)
	{
		real distance_relevance = (maximum_distance - (real)sqrt(minimum_distance_squared)) / maximum_distance;
		relevance = 0.0f > distance_relevance ? 0.0f : distance_relevance;
	}
	else
		relevance = 0.0f;

	// Any passing direction test counts, but the last first or second zoom level tested supplies the minimum
	// score, even if that particular direction failed the test.
	if (facing && !(relevance > facing_relevance))
		relevance = facing_relevance;
done:
	if (is_own_entity_out)
		*is_own_entity_out = is_own_entity;
	return relevance;
}

/* The time in milliseconds, or the fixed value while network time stands still. */
static inline dword network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

/* The milliseconds since a time from network_time_now. */
static inline long network_clock_elapsed(long time)
{
	return network_time_now() - time;
}

// Returns the priority of an entity update, from its relevance and the time since the last update. relevance_out and
// period_out, both optional, get the relevance and the time between updates in milliseconds.
// A positive fixed priority leaves both outputs at -1. Two updates of a unit have a priority of their own and leave
// period_out at -1: the update of an observer's own unit, and one that carries the unit's dead flag (a death update).
// If both apply, the observer's own unit wins.
// @retail 0xabac0
real simulation_entity_get_update_priority(real *relevance_out, s_entity_relevance_request const *request,
	s_pending_update const *pending_update, long *period_out)
{
	if (relevance_out)
		*relevance_out = -1.0f;
	if (period_out)
		*period_out = NONE;
	short type = request->entity_type;
	s_update_settings const *settings = (s_update_settings const *)g_network_configuration.creation_settings[type].update;
	if (settings->fixed_update_priority > 0.0f)
		return settings->fixed_update_priority;

	// Check for a unit with a special priority before calculating the interval.
	bool is_own_entity = false;
	dword flags = pending_update->flags;
	real relevance = simulation_entities_get_relevance(1, &request->entity_index, settings->update_maximum_distance,
		pending_update->observers, &is_own_entity);
	if (relevance_out)
		*relevance_out = relevance;
	if (type == _simulation_entity_unit)
	{
		if (is_own_entity)
			return settings->observer_unit_priority;
		if (flags & k_object_dead_flag)
			return settings->death_update_priority;
	}

	// High relevance uses update_times[0], the shortest period. Low relevance uses update_times[1].
	// Interpolate between the two thresholds.
	real relevance_hi = settings->relevance_thresholds[1];
	long max_period = settings->update_times[1];
	long period = settings->update_times[0];
	real relevance_lo = settings->relevance_thresholds[0];
	if (!(relevance >= relevance_hi))
	{
		if (relevance_lo >= relevance)
			period = max_period;
		else
			period = (long)(max_period - (relevance - relevance_lo) / (relevance_hi - relevance_lo) * (max_period - period));
	}
	if (period_out)
		*period_out = period;

	// Once the update period expires, use the due priorities until the update goes stale.
	long elapsed = network_clock_elapsed(pending_update->time);
	real result;
	if (elapsed < period)
		result = (settings->early_priority[1] - settings->early_priority[0]) * relevance +
			settings->early_priority[0];
	else if (elapsed < settings->stale_update_time)
		result = (settings->due_priority[1] - settings->due_priority[0]) * relevance +
			settings->due_priority[0];
	else
		result = settings->stale_update_priority;

	// A vehicle with a driver gets a bonus even when its update is stale.
	if (type == _simulation_entity_vehicle && request->object_index != NONE)
	{
		s_unit_record *vehicle = (s_unit_record *)OBJECT_DATUM_AT(request->object_index);
		if (vehicle->driver_index != NONE)
			result = settings->driven_vehicle_bonus + result;
	}
	return result;
}

// Rates a position by its distance and direction from each observer and returns the best score.
// A point straight ahead can get full relevance even beyond maximum_distance.
// Points outside the viewing cone still count at close range.
// @retail 0xaa7c0
real simulation_position_get_relevance(s_relevance_observers const *observers, point3f const *position, real maximum_distance)
{
	real result = 0.0f;
	for (long index = 0; index < observers->count; ++index)
	{
		s_relevance_observer const *observer = &observers->entries[index];
		vector3f direction;
		vector3d_from_points3d(&observer->position, position, &direction);
		real distance = normalize3d(&direction);
		if (distance < g_network_configuration.full_relevance_radius)
			return 1.0f;
		real facing = dot3f(&observer->aim_goal, &direction);
		if (facing > g_network_configuration.full_relevance_cosine)
			return 1.0f;
		if ((facing >= g_network_configuration.minimum_facing_cosine && distance < maximum_distance) ||
			distance < g_network_configuration.nearby_relevance_radius)
		{
			real candidate = (maximum_distance - distance) / maximum_distance;
			result = result > candidate ? result : candidate;
		}
	}
	return result;
}
