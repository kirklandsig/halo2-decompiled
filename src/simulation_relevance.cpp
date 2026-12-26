// @flags /O2 /arch:SSE /Gr
// The host sends the most urgent changes first. Nearby objects and units in a zoomed view get priority.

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

enum
{
	_first_zoom_level = 0,
	_second_zoom_level = 1
};

// The observer list starts at the first entity index, just past that player's index.
// The stride includes room for a player index between successive entries.
struct s_relevance_observer
{
	long entity_index;
	point3f position;
	vector3f forward;
	char desired_zoom_level;
	byte unknown1d[7];
};

CHECK_SIZE(s_relevance_observer, 0x24);

struct s_relevance_observers
{
	byte unknown00[0xc];
	long count;
	byte unknown10[4];
	s_relevance_observer observers[1];
};

/* The object an entity stands for, or NONE. The same as simulation_entity_get_object, written out here to
   match the original's code. */
static inline long simulation_entity_get_object_index(long entity_index)
{
	long object_index = NONE;
	if (entity_index != NONE)
	{
		s_simulation_world_view *world = (s_simulation_world_view *)g_simulation_shared_game;
		s_simulation_entity *entity = simulation_entity_try_get(&world->database->table, entity_index);
		if (entity)
		{
			if (((s_entity_definitions *)g_simulation_definition_registry)->definitions[entity->handler_index]->v7(
				(s_simulation_entity *)entity) &&
				entity->object_index != NONE)
				object_index = entity->object_index;
		}
	}
	return object_index;
}

static inline real distance_sq3f(point3f const *p0, point3f const *p1)
{
	vector3f displacement;
	vector3d_from_points3d(p0, p1, &displacement);
	return length_sq3f(&displacement);
}

// A matching observer entity scores 1 and sets exact. Otherwise the nearest object determines the
// distance score, which falls to zero at maximum_distance. Looking at a biped or vehicle through
// zoom can raise the score even beyond that distance.
// @retail 0xaa4d0
real simulation_entities_get_relevance(long count, long const *entity_indices, real maximum_distance,
	s_relevance_observers const *observers, bool *exact)
{
	real minimum_distance_squared = FLT_MAX;
	bool exact_match = false;
	bool facing = false;
	real facing_relevance = 0.0f;
	real relevance;

	// A player always gets full relevance for their own entity.
	for (long i = 0; i < count; i++)
	{
		for (long j = 0; j < observers->count; j++)
		{
			s_relevance_observer const *observer = &observers->observers[j];
			long entity_index = entity_indices[i];
			if (observer->entity_index == entity_index)
			{
				relevance = 1.0f;
				exact_match = true;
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

				// Zoom can raise the priority of a unit in the line of aim.
				s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & 0xffff];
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
						if (dot3f(&observer->forward, &direction) >= threshold)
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

	// Any passing direction test counts, but the last zoom setting examined supplies the minimum
	// score, even if that particular direction failed the test.
	if (facing && !(relevance > facing_relevance))
		relevance = facing_relevance;
done:
	if (exact)
		*exact = exact_match;
	return relevance;
}

// Keep the pointer at creation_weights[].update. Starting at the creation fields changes
// the generated code. Each priority pair gives the endpoints at relevance zero and one.
struct s_update_weight
{
	real fixed_update_priority;
	real update_maximum_distance;
	real relevance_thresholds[2];
	long update_times[2];
	real early_priority[2];
	long stale_update_time;
	real due_priority[2];
	real stale_update_priority;
	real observer_unit_priority;
	real death_update_priority;
	real driven_vehicle_bonus;
};
CHECK_SIZE(s_update_weight, 0x3c);

static inline dword network_time_now(void)
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

static inline long network_clock_elapsed(long time)
{
	return network_time_now() - time;
}

// A positive fixed priority leaves both outputs at -1. Otherwise relevance_out gets the distance
// and viewing score. For units, an exact match takes precedence over a death update.
// Both return special priorities and leave period_out at -1.
// @retail 0xabac0
real simulation_entity_get_update_relevance(real *relevance_out, s_creation_request const *request,
	s_update_state const *state, long *period_out)
{
	if (relevance_out)
		*relevance_out = -1.0f;
	if (period_out)
		*period_out = NONE;
	short type = request->definition_index;
	s_update_weight const *weight = (s_update_weight const *)g_network_configuration.creation_weights[type].update;
	if (weight->fixed_update_priority > 0.0f)
		return weight->fixed_update_priority;

	// Check for a unit with a special priority before calculating the interval.
	bool exact = false;
	dword flags = state->flags;
	real relevance = simulation_entities_get_relevance(1, &request->entity_index, weight->update_maximum_distance,
		state->observers, &exact);
	if (relevance_out)
		*relevance_out = relevance;
	if (type == _simulation_entity_unit)
	{
		if (exact)
			return weight->observer_unit_priority;
		if (flags & k_object_dead_flag)
			return weight->death_update_priority;
	}

	// Higher relevance shortens the interval between updates.
	real relevance_hi = weight->relevance_thresholds[1];
	long period_hi = weight->update_times[1];
	long period = weight->update_times[0];
	real relevance_lo = weight->relevance_thresholds[0];
	if (!(relevance >= relevance_hi))
	{
		if (relevance_lo >= relevance)
			period = period_hi;
		else
			period = (long)(period_hi - (relevance - relevance_lo) / (relevance_hi - relevance_lo) * (period_hi - period));
	}
	if (period_out)
		*period_out = period;

	// Once the update period expires, use the due weights until the update goes stale.
	long elapsed = network_clock_elapsed(state->time);
	real result;
	if (elapsed < period)
		result = (weight->early_priority[1] - weight->early_priority[0]) * relevance +
			weight->early_priority[0];
	else if (elapsed < weight->stale_update_time)
		result = (weight->due_priority[1] - weight->due_priority[0]) * relevance +
			weight->due_priority[0];
	else
		result = weight->stale_update_priority;

	// A vehicle with a driver gets a bonus even when its update is stale.
	if (type == _simulation_entity_vehicle && request->object_index != NONE)
	{
		s_unit_record *vehicle = (s_unit_record *)OBJECT_DATUM_AT(request->object_index);
		if (vehicle->driver_index != NONE)
			result = weight->driven_vehicle_bonus + result;
	}
	return result;
}

// Use the best score across observers. A nearby point or one straight ahead can score 1.
// Points outside the viewing cone still count at close range.
// @retail 0xaa7c0
real simulation_position_get_relevance(s_relevance_observers const *observers, point3f const *position, real maximum_distance)
{
	real result = 0.0f;
	for (long index = 0; index < observers->count; ++index)
	{
		s_relevance_observer const *observer = &observers->observers[index];
		vector3f direction;
		vector3d_from_points3d(&observer->position, position, &direction);
		real distance = normalize3d(&direction);
		if (distance < g_network_configuration.full_relevance_radius)
			return 1.0f;
		real facing = dot3f(&observer->forward, &direction);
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
