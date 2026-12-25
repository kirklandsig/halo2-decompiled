// @flags /O2 /Ob1 /Gr
/* The state and the simple controls of an actor: its timers, its requests to lower the weapon, jump, boost or
   throw a grenade, its alert state, whether it is active, and the orders of its squad. */

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "ai_actor.h"
#include "unit_requests.h"
#include <string.h>
#include "actor_props.h"
#include "object_queries.h"
#include "ai_clumps.h"
#include "actor_location_and_unit_state.h"
#include "firing_position_ownership.h"
#include "dynamic_firing_points.h"

/* The timers of an actor. The last vehicle and seat are remembered for vehicle_memory_ticks. */
struct s_actor_timers_x
{
	byte field_000[0x2e8];
	long last_vehicle_index;
	short last_seat_index;
	short vehicle_memory_ticks;
	bool was_vehicle_overturned;
	byte field_2f1;
	short seat_reentry_delay_ticks;
	short vehicle_exit_delay_ticks;
	byte field_2f6[0xa];
	long transition_object_index;
	short transition_memory_ticks;
	short combat_inactivity_ticks;
};

// Counts down the actor's timers, clears the references that expire and counts the ticks without combat up to
// 32767.
// @retail 0x1e36d0
void actor_update_timers(long actor_index)
{
	s_actor_timers_x *actor = (s_actor_timers_x *)actor_get(actor_index);
	if (actor->last_vehicle_index != NONE)
	{
		actor->vehicle_memory_ticks--;
		if (actor->vehicle_memory_ticks <= 0)
		{
			actor->last_vehicle_index = NONE;
			actor->last_seat_index = NONE;
			actor->vehicle_memory_ticks = NONE;
			actor->was_vehicle_overturned = false;
		}
	}
	if (actor->seat_reentry_delay_ticks > 0)
		actor->seat_reentry_delay_ticks--;
	if (actor->vehicle_exit_delay_ticks > 0)
		actor->vehicle_exit_delay_ticks--;
	if (actor->transition_memory_ticks > 0)
	{
		actor->transition_memory_ticks--;
		if (actor->transition_memory_ticks == 0)
			actor->transition_object_index = NONE;
	}
	if (actor->combat_inactivity_ticks >= 0 && actor->combat_inactivity_ticks < 32767)
		actor->combat_inactivity_ticks++;
}

// Sets whether to lower the weapon in both the combat state and the controls sent to the unit.
// @retail 0x1e4220
inline void actor_set_weapon_lowered(long actor_index, bool enabled)
{
	s_actor_view *actor = actor_get(actor_index);
	*((bool *)actor + 0x6d0) = enabled;
	if (enabled)
		actor->unit_action_requests |= 0x08000000;
	else
		actor->unit_action_requests &= ~0x08000000;
}

// Requests a jump through the unit controls for this tick.
// @retail 0x1e4260
inline void actor_request_jump(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	dword flags = actor->unit_action_requests;
	actor->unit_action_requests = flags | 2;
}

// Sets or clears the boost request. An actor in a vehicle that does not fly cannot ask for a boost while the
// vehicle is in the air; the request then stays as it is.
// @retail 0x1e4290
inline void actor_set_boost(long actor_index, bool value)
{
	bool *enable = &value;
	s_actor_view *actor = actor_get(actor_index);

	if (*enable)
	{
		byte is_flying = actor->is_flying;
		if (!is_flying)
			{
			long target_index = actor->vehicle_index;
			if (NONE != target_index)
			{
	   bool allowed = 0 >= *(byte *)&ai_object_get(target_index)->airborne_ticks;
	   *enable = allowed;
	   if (!(bool)allowed) return;
	  }
		}
		dword flags = actor->unit_action_requests;
		actor->unit_action_requests = flags | 0x800;
	}
	else
	{
		actor->unit_action_requests &= ~0x800;
	}
}

// Resets the alert timer and sets the state unless mode exceeds 3. At 0 or 1 the actor forgets props
// it only remembers. At 2 it ends the searches for them.
// @retail 0x1e4500
void actor_set_alert_state(long actor_index, short mode)
{
	if (mode <= 3)
	{
		s_actor_view *actor = actor_get(actor_index);
		switch (mode)
		{
		case 0:
		case 1:
			actor_forget_remembered_props(actor_index);
			break;
		case 2:
			actor_end_prop_searches(actor_index);
			break;
		}
		actor->alert_state = mode;
		actor->alert_decay_ticks = 0;
	}
}

/* sends the unit a request without arguments */
static __forceinline bool unit_request_simple(long type, long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = type;
	return unit_request_dispatch(unit_index, &request);
}

// Requests a grenade throw and saves the time of it if the unit accepts.
// @retail 0x1e4310
bool actor_request_grenade_throw(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (unit_request_simple(_unit_request_throw_grenade, actor->unit_index))
	{
		actor->last_throw_time = g_game_time_globals->game_time;
		result = true;
	}
	return result;
}

// Clears a removed support ally and notifies running behaviors, passing slots to the first four levels.
// @retail 0x1e1740
void actor_on_actor_removed(long actor_index, long removed_actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	const long *removed_actor_reference = &removed_actor_index;
	if (actor->support_ally_index == *removed_actor_reference)
		actor->support_ally_index = NONE;
	for (short i = 0; i <= actor->current; i++)
	{
		s_slot *slot = &actor->slots[i];
		t_slot_release callback = g_actor_behavior_handler_table[slot->type]->on_actor_removed;
		if (callback)
			callback(actor_index, i < 4 ? &actor->slots[i] : NULL, *removed_actor_reference);
	}
}

#include "ai_object_iterators.h"

/* the object fields that the tests for activation read */
struct s_actor_object_query
{
	long definition_index;
	dword flags;
	byte field_8[0x14 - 8];
	long parent_index;
	byte field_18[0x28 - 0x18];
	dword location[2];
	byte field_30[0x70 - 0x30];
	vector3f direction;
	byte field_7c[0xaa - 0x7c];
	byte type;
	byte field_ab[0x134 - 0xab];
	dword controller_type;
	byte field_138[2];
	short link_offset;
};

PRIVATE inline s_actor_object_query *actor_query_object(long index)
{
	return (s_actor_object_query *)ai_object_get(index);
}

/* the outermost parent of an object */
PRIVATE inline long actor_query_root(long index)
{
	long result = NONE;
	while (index != NONE)
	{
		result = index;
		index = actor_query_object(index)->parent_index;
	}
	return result;
}

/* whether bits 7 and 18 of the object's flags are both clear */
PRIVATE inline bool actor_query_enabled(long index)
{
	s_actor_object_query *object = actor_query_object(index);
	return !((bool)((object->flags >> 18) & 1)) && !((bool)((object->flags >> 7) & 1));
}

// Checks whether the unit or at least one swarm member has an enabled root object.
// @retail 0x1e13f0
bool actor_can_activate(long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->unit_index != NONE)
	{
		if (actor_query_enabled(object_get_root(actor->unit_index)))
			result = true;
	}
	else
	{
		long swarm_index = actor->swarm_index;
		if (swarm_index != NONE)
		{
			long object_index = swarm_get(swarm_index)->first_creature_index;
			while (!result && object_index != NONE)
			{
				s_actor_object_query *object = actor_query_object(object_index);
				long current = object_index;
				byte *links = object->controller_type == 0 ? (byte *)object + object->link_offset : NULL;
				object_index = links ? *(long *)(links + 0xc) : NONE;
				if (actor_query_enabled(actor_query_root(current)))
					result = true;
			}
		}
	}
	return result;
}

// Activates or deactivates the actor, which wakes a sleeping clump or saves the time, and keeps the count of
// active actors. Returns false only for an actor that cannot be activated.
// @retail 0x1e11b0
bool actor_change_activation(long actor_index, bool active)
{
 s_actor_view *actor = actor_get(actor_index);
 bool result = true;
 if (actor->is_awake != active)
 {
  if (active)
  {
   if (actor_can_activate(actor_index))
   {
    long clump_index = actor->clump_index;
    if (clump_index != NONE && !*(bool *)(g_clumps->data + (clump_index & 0xffff) * 0x50 + 0x1c))
     clump_wake(clump_index);
    actor->is_awake = true;
    ++*(short *)((byte *)g_ai_shared_state + 0x36a);
   }
   else result = false;
  }
  else
  {
   actor->is_awake = false;
   actor->deactivation_time = g_game_time_globals->game_time;
   --*(short *)((byte *)g_ai_shared_state + 0x36a);
  }
 }
 return result;
}

// Checks whether an actor that can be activated has its unit, or a creature of its swarm, in one of the
// clusters whose bits are set.
// @retail 0x1e12b0
bool actor_is_in_active_clusters(long actor_index, const dword *clusters)
{
 s_actor_view *actor = actor_get(actor_index);
 bool result = false;
 if (actor_can_activate(actor_index))
 {
  if (actor->is_swarm)
  {
   long swarm_index = actor->swarm_index;
   if (swarm_index != NONE)
   {
    long object_index = swarm_get(swarm_index)->first_creature_index;
    while (object_index != NONE)
    {
     s_actor_object_query *object = actor_query_object(object_index);
     long current = object_index;
     byte *links = object->controller_type == 0 ? (byte *)object + object->link_offset : NULL;
     object_index = links ? *(long *)(links + 0xc) : NONE;
     long cluster = ((s_object_common_datum *)actor_query_object(actor_query_root(current)))->location.cluster_index;
     if (cluster == NONE)
      continue;
     result = (clusters[cluster >> 5] & (1 << (cluster & 31))) != 0;
     if (!result)
      continue;
     break;
    }
   }
  }
  else
  {
   long cluster = ((s_object_common_datum *)actor_query_object(object_get_root(actor->unit_index)))->location.cluster_index;
   if (cluster != NONE)
    result = (clusters[cluster >> 5] & (1 << (cluster & 31))) != 0;
  }
 }
 return result;
}

/* An order of the scenario, as far as a single actor carries it out. mode is an alert state plus one, or 0.
   */
struct s_actor_options
{
 byte field_0[0x24];
 dword flags;
 short mode;
};

// The actor gives up its firing position and dynamic firing points. Order bits 6, 7 and 8 request
// camouflage, close approach and vehicle avoidance. With bit 8 the actor asks to exit unless running
// a command script. Null options clear all three settings and leave the alert state alone.
// @retail 0x1e4570
void actor_apply_squad_orders(long actor_index, const s_actor_options *options)
{
 const long *index_reference = &actor_index;
 s_actor_view *actor = actor_get(*index_reference);
 bool enables_close_approach = false;
 bool requests_camouflage = enables_close_approach;
 bool avoids_vehicles = enables_close_approach;
 actor_claim_firing_position(*index_reference, g_firing_position_none);
 *((bool *)actor + 0x227) = false;
 if (options)
 {
  requests_camouflage = (bool)((options->flags >> 6) & 1);
  enables_close_approach = (bool)((options->flags >> 7) & 1);
  avoids_vehicles = (bool)((options->flags >> 8) & 1);
  if (options->mode > 0)
   actor_set_alert_state(*index_reference, options->mode - 1);
 }
 *((bool *)actor + 0x224) = avoids_vehicles;
 *((bool *)actor + 0x223) = enables_close_approach;
 actor_toggle_unit_cloaking(*index_reference, requests_camouflage);
 if (*((bool *)actor + 0x224) && actor->vehicle_index != NONE &&
  actor->unit_index != NONE && actor->first_command_script_index == NONE)
  unit_request_by_type(actor->unit_index, _unit_request_vehicle_exit);
 if (actor->location_record_index != NONE)
  dynamic_firing_points_set_owner(*index_reference, NONE);
}
