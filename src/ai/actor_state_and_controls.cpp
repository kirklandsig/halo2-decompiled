// @flags /O2 /Ob1 /Gr
// Manage an actor's timers, requests to its unit, alert state, activation and squad orders.
// Start at actor_update_timers for the tick counters, actor_can_activate for the placement
// checks in the loaded part of the level and actor_apply_squad_orders for changes of orders.
// See actor_on_actor_removed for how running behaviors learn that another actor is gone.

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

#include "actor_state_and_controls.h"
#include "swarm.h"
#include "scenario_squads.h"
#include "simulation_control.h"
#include <limits.h>

enum
{
	/* s_scenario_order::flags */
	_order_camouflage_bit = 6,
	_order_close_approach_bit = 7,
	_order_avoid_vehicles_bit = 8
};

// Counts down the actor's timers and counts ticks without combat. When their timers expire, clears the memory of
// the last vehicle and seat and of the obstacle saved in transition_object_index.
// The actor can save an obstacle even when it cannot start the crossing.
// The inactivity counter stops at the largest signed short.
// @retail 0x1e36d0
void actor_update_timers(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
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
	if (actor->combat_inactivity_ticks >= 0 && actor->combat_inactivity_ticks < SHRT_MAX)
		actor->combat_inactivity_ticks++;
}

// Sets whether to lower the weapon in both the combat state and the controls sent to the unit.
// @retail 0x1e4220
inline void actor_set_weapon_lowered(long actor_index, bool enabled)
{
	s_actor_view *actor = actor_get(actor_index);
	actor->weapon_lowered = enabled;
	if (enabled)
		actor->unit_action_requests |= k_unit_lower_weapon_button;
	else
		actor->unit_action_requests &= ~k_unit_lower_weapon_button;
}

// Requests a jump through the unit controls for this tick.
// @retail 0x1e4260
inline void actor_request_jump(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	dword flags = actor->unit_action_requests;
	actor->unit_action_requests = flags | k_control_jump;
}

// Sets or clears the actor's boost request. If a nonflying actor tries to boost while its vehicle is
// airborne, the existing request stays unchanged. Clearing the request is always allowed.
// @retail 0x1e4290
inline void actor_set_boost(long actor_index, bool enabled)
{
	// The original compiler keeps the request on the stack through this pointer.
	bool *enable = &enabled;
	s_actor_view *actor = actor_get(actor_index);

	if (*enable)
	{
		byte is_flying = actor->is_flying;
		if (!is_flying)
		{
			long vehicle_index = actor->vehicle_index;
			if (NONE != vehicle_index)
			{
				bool allowed = 0 >= ai_object_get(vehicle_index)->airborne_ticks;
				*enable = allowed;
				if (!allowed)
					return;
			}
		}
		dword flags = actor->unit_action_requests;
		actor->unit_action_requests = flags | k_control_boost;
	}
	else
	{
		actor->unit_action_requests &= ~k_control_boost;
	}
}

// Set the actor's alert state and reset its decay timer. Ignore requests above state 3.
// State 3 is fast notice, the lowest alert state at which the actor notices props at its fastest rate.
// A prop represents an object or swarm the actor knows about. The two lowest states erase
// remembered props. The hazard state ends searches for them but keeps the memories.
// @retail 0x1e4500
void actor_set_alert_state(long actor_index, short alert_state)
{
	if (alert_state <= k_alert_fast_notice)
	{
		s_actor_view *actor = actor_get(actor_index);
		switch (alert_state)
		{
		case k_alert_inactive:
		case k_alert_baseline:
			actor_forget_remembered_props(actor_index);
			break;
		case k_alert_hazard:
			actor_end_prop_searches(actor_index);
			break;
		}
		actor->alert_state = alert_state;
		actor->alert_decay_ticks = 0;
	}
}

// Sends the unit a request that needs nothing but its type and returns whether the unit accepts it.
static __forceinline bool unit_request_simple(long type, long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = type;
	return unit_request_dispatch(unit_index, &request);
}

// Request a grenade throw and return true if the unit accepts. Save the time only on acceptance.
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

// Clear the support ally if it was removed and notify the actor's running behaviors.
// Call each behavior's removal callback if present. At the first four levels the callback
// receives the behavior's slot, the record that holds its state. Deeper callbacks receive NULL.
// @retail 0x1e1740
void actor_on_actor_removed(long actor_index, long removed_actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	// The removed actor's index stays on the stack across behavior callbacks to match the original's code.
	const long *removed_actor_reference = &removed_actor_index;
	if (actor->support_ally_index == *removed_actor_reference)
		actor->support_ally_index = NONE;
	for (short i = 0; i <= actor->deepest_slot_index; i++)
	{
		s_slot *slot = &actor->slots[i];
		t_slot_release callback = g_actor_behavior_handler_table[slot->type]->on_actor_removed;
		if (callback)
			callback(actor_index, i < k_actor_behavior_depth ? &actor->slots[i] : NULL, *removed_actor_reference);
	}
}

// Controller type 0 selects a swarm. Its AI block holds the link to the next creature.
CHECK_OFFSET(s_object_controller_view, unit_flags, 0x134);
CHECK_OFFSET(s_object_controller_view, ai_offset, 0x13a);
CHECK_OFFSET(s_object_ai_data, next_creature_index, 0xc);

// Return the common object record with its parent link, placement flags and cluster index.
PRIVATE inline s_object_common_datum *object_get_common(long object_index)
{
	return (s_object_common_datum *)ai_object_get(object_index);
}

// Returns the outermost parent, the root, whose cluster counts for everything attached to it.
// The same as object_get_root, written out here to match the original's code.
PRIVATE inline long object_get_root_inlined(long object_index)
{
	long result = NONE;
	while (object_index != NONE)
	{
		result = object_index;
		object_index = object_get_common(object_index)->parent_index;
	}
	return result;
}

// Return true if the object is inside the structure and has not been removed from the world.
PRIVATE inline bool object_is_placed_in_structure(long object_index)
{
	s_object_common_datum *object = object_get_common(object_index);
	return !((bool)((object->object_flags >> (long)_object_outside_structure_bit) & 1)) &&
		!((bool)((object->object_flags >> (long)_object_removed_from_world_bit) & 1));
}

// Returns true if the unit or at least one swarm member has a root object inside the structure
// that has not been removed from the world.
// @retail 0x1e13f0
bool actor_can_activate(long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->unit_index != NONE)
	{
		if (object_is_placed_in_structure(object_get_root(actor->unit_index)))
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
				s_object_controller_view *object = (s_object_controller_view *)object_get_common(object_index);
				long creature_index = object_index;
				s_object_ai_data *links = object->controller_type == _creature_controller_swarm ?
					(s_object_ai_data *)((byte *)object + object->ai_offset) : NULL;
				object_index = links ? links->next_creature_index : NONE;
				if (object_is_placed_in_structure(object_get_root_inlined(creature_index)))
					result = true;
			}
		}
	}
	return result;
}

// Set whether the actor is awake and return true if it is in the requested state.
// An unchanged state succeeds without changing the active actor count.
// Waking the actor increases the count and wakes its clump (nearby teammates) if asleep.
// Putting it to sleep decreases the count and records the time. Only activation can fail.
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
				if (clump_index != NONE && !((s_clump *)g_clumps->data)[clump_index & k_record_pool_index_mask].active)
					clump_wake(clump_index);
				actor->is_awake = true;
				++g_ai_shared_state->awake_actor_count;
			}
			else
				result = false;
		}
		else
		{
			actor->is_awake = false;
			actor->deactivation_time = g_game_time_globals->game_time;
			--g_ai_shared_state->awake_actor_count;
		}
	}
	return result;
}

// Return true if the actor can activate and the root of its unit or a swarm member is in an active cluster.
// A cluster is a region of the level. Each set bit in clusters marks one region as active.
// The creature that permits activation and the one in an active cluster can be different.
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
					s_object_controller_view *object = (s_object_controller_view *)object_get_common(object_index);
					long creature_index = object_index;
					s_object_ai_data *links = object->controller_type == _creature_controller_swarm ?
						(s_object_ai_data *)((byte *)object + object->ai_offset) : NULL;
					object_index = links ? links->next_creature_index : NONE;
					long cluster = object_get_common(object_get_root_inlined(creature_index))->location.cluster_index;
					if (cluster == NONE)
						continue;
					result = (clusters[cluster >> (long)k_cluster_word_shift] &
						(1 << (cluster & (long)k_cluster_bit_mask))) != 0;
					if (!result)
						continue;
					break;
				}
			}
		}
		else
		{
			long cluster = object_get_common(object_get_root(actor->unit_index))->location.cluster_index;
			if (cluster != NONE)
				result = (clusters[cluster >> (long)k_cluster_word_shift] &
					(1 << (cluster & (long)k_cluster_bit_mask))) != 0;
		}
	}
	return result;
}

// Applies the squad's orders for camouflage, close approach, vehicle avoidance and alertness.
// Close approach lets the actor close in on its target and adjust its distance at close range.
// The actor releases its firing positions regardless of the order. If its unit is in a vehicle and the actor
// avoids vehicles without a command script, it requests an exit. Clearing the order leaves alertness unchanged.
// @retail 0x1e4570
void actor_apply_squad_orders(long actor_index, s_scenario_order const *order)
{
	// The actor index stays on the stack as the actor releases its firing position to match the original's code.
	const long *index_reference = &actor_index;
	s_actor_view *actor = actor_get(*index_reference);
	bool enables_close_approach = false;
	bool requests_camouflage = enables_close_approach;
	bool avoids_vehicles = enables_close_approach;
	actor_claim_firing_position(*index_reference, g_firing_position_none);
	actor->has_reached_firing_position = false;
	if (order)
	{
		requests_camouflage = (bool)((order->flags >> (long)_order_camouflage_bit) & 1);
		enables_close_approach = (bool)((order->flags >> (long)_order_close_approach_bit) & 1);
		avoids_vehicles = (bool)((order->flags >> (long)_order_avoid_vehicles_bit) & 1);
		// Zero leaves alertness alone. The scenario stores each other value one above its state.
		if (order->minimum_alertness > 0)
			actor_set_alert_state(*index_reference, order->minimum_alertness - 1);
	}
	actor->avoids_vehicles = avoids_vehicles;
	actor->is_close_approach_enabled = enables_close_approach;
	actor_toggle_unit_cloaking(*index_reference, requests_camouflage);
	if (actor->avoids_vehicles && actor->vehicle_index != NONE &&
		actor->unit_index != NONE && actor->first_command_script_index == NONE)
		unit_request_by_type(actor->unit_index, _unit_request_vehicle_exit);
	if (actor->dynamic_firing_points_index != NONE)
		dynamic_firing_points_set_owner(*index_reference, NONE);
}
