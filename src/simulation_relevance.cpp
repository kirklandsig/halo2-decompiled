// @flags /O2 /arch:SSE /Gr
/* How much a simulation entity or a position matters to the players of another machine, from their distance
   and where they look, and from that how urgent the next update of an entity is. The host uses this to
   choose what to send first. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "data_array.h"
#include "simulation_objects.h"
#include "simulation_world_entities.h"
#include "entity_relevance.h"
#include "network_configuration_records.h"
#include <float.h>
#include <xtl.h>

point3f *object_get_world_position(long object_index, point3f *result);

/* A player of the machine that is sent to: the entity of its unit, where that is and where it looks. type is
   the zoom level of the player, -1 without zoom. */
struct s_relevance_observer
{
	long entity_index;
	point3f position;
	vector3f forward;
	char type;
	byte unknown1d[7];
};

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
			if (((s_entity_definitions *)g_simulation_definition_registry)->definitions[entity->type]->v7((s_entity *)entity) && entity->object_index != NONE)
				object_index = entity->object_index;
		}
	}
	return object_index;
}

static inline real distance_sq3f(point3f const *p0, point3f const *p1)
{
	vector3f vector;
	vector3d_from_points3d(p0, p1, &vector);
	return length_sq3f(&vector);
}

struct s_object_header_view
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	void *object;
};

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
			long object_index = simulation_entity_get_object_index(entity_index);
			if (object_index != NONE)
			{
				point3f origin;
				object_get_world_position(object_index, &origin);
				real distance_squared = distance_sq3f(&origin, &observer->position);
				if (minimum_distance_squared > distance_squared)
					minimum_distance_squared = distance_squared;
				s_object_header_view *header = &((s_object_header_view *)g_object_headers->data)[object_index & 0xffff];
				if (((1 << header->type) & 3) && observer->type != NONE)
				{
					real threshold = 1.0f;
					vector3f direction;
					vector3d_from_points3d(&observer->position, &origin, &direction);
					if (normalize3d(&direction) != 0.0f)
					{
						switch (observer->type)
						{
						case 0:
							threshold = g_network_configuration.first_zoom_facing_cosine;
							facing_relevance = g_network_configuration.first_zoom_relevance;
							break;
						case 1:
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

/* The update weights of an entity type (+0x10 of its creation weights). A relevance from the lower to the
   upper of relevance_bounds gives a period from period_bounds[1] down to period_bounds[0], in milliseconds.
   Each pair of near and far weights is the priority at relevance 0 and at 1, before the period is over and
   after it. */
struct s_update_weight
{
	real fixed_relevance;
	real maximum_distance;
	real relevance_bounds[2];
	long period_bounds[2];
	real near_relevance[2];
	long far_time;
	real far_relevance[2];
	real stale_relevance;
	real exact_relevance;
	real flagged_relevance;
	real carried_bonus;
};

/* the parts of the entity that have changed, the time of its last update and the observers */
struct s_update_state
{
	dword flags;
	long time;
	s_relevance_observers const *observers;
};

/* a vehicle with its driver */
struct s_object_carried_view
{
	byte unknown000[0x248];
	long carrier;
};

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
// and viewing score. For units (type 9), an exact match takes precedence over a death update (bit 0).
// Both return special priorities and leave period_out at -1.
// @retail 0xabac0
real simulation_entity_get_update_relevance(real *relevance_out, s_creation_request const *request, s_update_state const *state, long *period_out)
{
	if (relevance_out)
		*relevance_out = -1.0f;
	if (period_out)
		*period_out = -1;
	short type = request->definition_index;
	s_update_weight const *weight = (s_update_weight const *)g_network_configuration.creation_weights[type].update;
	if (weight->fixed_relevance > 0.0f)
		return weight->fixed_relevance;
	bool exact = false;
	dword flags = state->flags;
	real relevance = simulation_entities_get_relevance(1, &request->entity_index, weight->maximum_distance, state->observers, &exact);
	if (relevance_out)
		*relevance_out = relevance;
	if (type == 9)
	{
		if (exact)
			return weight->exact_relevance;
		if (flags & 1)
			return weight->flagged_relevance;
	}
	real relevance_hi = weight->relevance_bounds[1];
	long period_hi = weight->period_bounds[1];
	long period = weight->period_bounds[0];
	real relevance_lo = weight->relevance_bounds[0];
	if (!(relevance >= relevance_hi))
	{
		if (relevance_lo >= relevance)
			period = period_hi;
		else
			period = (long)(period_hi - (relevance - relevance_lo) / (relevance_hi - relevance_lo) * (period_hi - period));
	}
	if (period_out)
		*period_out = period;
	// Once the update period expires, use the far weights until far_time, then the stale priority.
	long time = network_clock_elapsed(state->time);
	real result;
	if (time < period)
		result = (weight->near_relevance[1] - weight->near_relevance[0]) * relevance + weight->near_relevance[0];
	else if (time < weight->far_time)
		result = (weight->far_relevance[1] - weight->far_relevance[0]) * relevance + weight->far_relevance[0];
	else
		result = weight->stale_relevance;
	// A vehicle (type 12) with a driver gets a bonus even when its update is stale.
	if (type == 12 && request->object_index != NONE)
	{
		s_object_carried_view *object = (s_object_carried_view *)((s_object_header *)g_object_headers->data)[request->object_index & 0xffff].object;
		if (object->carrier != NONE)
			result = weight->carried_bonus + result;
	}
	return result;
}

/* Gives a vector the length 1 and returns its old length, or 0 for one too short. Nothing here uses it. */
static inline real z_relevance_normalize(vector3f *v)
{
	real m = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
	if (!(fabs(m) < 0.0001f))
	{
		real inv = 1.f / m;
		v->i = inv * v->i;
		v->j = inv * v->j;
		v->k = v->k * inv;
		return m;
	}
	return 0.f;
}

// Rates from 0 to 1 how relevant a position is to the observers. It is 1 within the distance full_relevance_radius of an
// observer or almost straight ahead of one. Otherwise it falls with the distance to 0 at maximum_distance,
// and a position too far to the side counts only within nearby_relevance_radius.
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
  if ((facing >= g_network_configuration.minimum_facing_cosine && distance < maximum_distance) || distance < g_network_configuration.nearby_relevance_radius)
  {
   real candidate = (maximum_distance - distance) / maximum_distance;
   result = result > candidate ? result : candidate;
  }
 }
 return result;
}
