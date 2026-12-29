// @flags /O2 /arch:SSE /Gr
/* The behavior that keeps the actors of a squad near the object that leads it. A script can start it
   with _script_order_run_behavior. No child table or queued request in the source names it.
   Only squad_select_target_areas in squad_management.cpp assigns a leader. When the order targets
   players, it sets the squad's target_object_index to the last qualifying player's unit or NONE.
   The actor takes firing positions near the leader to catch up when it has
   fallen too far behind. actor_behavior_follow_priority tests the gap.
   actor_behavior_start_reset_movement is also the start callback of _behavior_after_search in
   actor_behavior_target_search.cpp.
   The squad lookups stay written out to match the original code. */

#include "base_definitions.h"
#include "game_loop.h"
#include "firing_position_scoring.h"
#include "firing_position_ownership.h"
#include "actor_firing_position_request.h"
#include "actor_shared_records.h"
#include "actor_behavior.h"
#include "actor_path_movement.h"
#include "actor_movement.h"
#include "object_script_values.h"
#include "actor_behavior_follow_leader.h"
#include "scenario_squads.h"
#include "squads.h"
#include "simulation_entity_create.h"
#include "ai_path_locations.h"
#include "vector_magnitudes.h"
#include "ai.h"

#define k_follow_vehicle_distance_squared 100.0f
#define k_follow_on_foot_distance_squared 16.0f
#define k_fall_behind_distance_scale_squared 2.25f

// Try to send the actor to a firing position near the leader and always return true,
// even if none is found. The volatile accesses are written this way to match the original's code.
// @retail 0x1b0ab0
bool __stdcall actor_behavior_follow_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->can_update_path && actor->squad_index != NONE)
	{
		s_squad_datum *squad = (s_squad_datum *)(g_squads->data +
			(actor->squad_index & k_record_pool_index_mask) * sizeof(s_squad_datum));
		if (squad->target_object_index != NONE)
		{
			s_slot_object_view *leader = object_get(squad->target_object_index);
			s_firing_position_request request;
			// Only the scoring view names the flag for following a leader.
			s_firing_position_search_context *context = (s_firing_position_search_context *)&request;
			memset(&request, 0, sizeof(request));
			*(short volatile *)&request.type = _firing_position_search_target_or_leader;
			*(bool volatile *)&request.has_explicit_point = true;
			object_get_world_position(((volatile s_squad_datum *)squad)->target_object_index, &request.explicit_point);
			s_location_view *location = &request.explicit_location;
			location->sector_index = NONE;
			// The location view supplies the cluster missing from the slot object view.
			request.explicit_cluster_index = ((s_object_location_view *)leader)->location.cluster_index;
			context->is_following_leader = true;
			request.allows_perches = true;
			request.has_preferred_direction = true;
			request.preferred_direction = leader->velocity;
			vector3f_normalize_get_length(&request.preferred_direction);

			// Use the leader's path location if it has an actor, otherwise find the ground below it.
			if (leader->actor_index != NONE)
			{
				s_actor_view *leader_actor = actor_get(leader->actor_index);
				actor_update_path_location(leader->actor_index);
				location->sector_index = leader_actor->path_location.sector_index;
				location->point = leader_actor->path_location.point;
			}
			else
			{
				path_find_root_ground_point(((volatile s_squad_datum *)squad)->target_object_index,
					&location->sector_index, location);
			}

			byte *scratch = ai_scratch_buffer_get();
			long displaced_actor_index;
			bool has_valid_search_path;
			s_reference reference = firing_position_search_with_fallback((s_firing_position_search *)&request,
				actor_index, NULL, &displaced_actor_index, scratch, &has_valid_search_path);
			if (!REFERENCE_EQUAL(reference, g_firing_position_none))
				actor_adopt_firing_position(actor_index, reference, displaced_actor_index, scratch, has_valid_search_path, true);
			ai_scratch_buffer_release(scratch);
		}
	}
	return true;
}

// Gives two squared distances to the leader. At the first, the bonus that a firing position gets for being near
// the leader starts falling. Beyond the second, the actor tries to catch up. Both distances are shorter
// when the actor and the leader are on foot. Either output may be NULL.
// @retail 0x1b0710
void actor_follow_squared_distances(long actor_index, long object_index, real *distance_squared, real *maximum_distance_squared)
{
	real result = k_follow_vehicle_distance_squared;

	if (object_get(object_index)->seat_index == NONE && actor_get(actor_index)->vehicle_index == NONE)
		result = k_follow_on_foot_distance_squared;
	if (distance_squared)
		*distance_squared = result;
	if (maximum_distance_squared)
		*maximum_distance_squared = result * k_fall_behind_distance_scale_squared;
}

// The order must target a player or borrow another squad's areas.
// Give following high priority if the actor is too far from a nonhostile leader
// and a candidate firing position is close enough to the leader.
// A moving actor skips this behavior if its claimed position is within the
// same distance of the actor itself.
// @retail 0x1b0780
short __stdcall actor_behavior_follow_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->squad_index != NONE)
	{
		s_squad_datum *squad = (s_squad_datum *)(g_squads->data +
			(actor->squad_index & k_record_pool_index_mask) * sizeof(s_squad_datum));

		s_scenario_order *order = squad->order_index != NONE ?
			&g_scenario->orders[squad->order_index] : NULL;

		if (order && ((order->flags & k_order_target_player_flag) ||
			((order->flags & k_order_use_squad_areas_flag) && order->area_squad_index != NONE)) &&
			squad->target_object_index != NONE &&
			!game_is_team_hostile(actor->team, object_get(squad->target_object_index)->team))
		{
			real maximum_distance_squared;
			point3f position;

			actor_follow_squared_distances(actor_index, squad->target_object_index, NULL, &maximum_distance_squared);
			object_get_world_position(squad->target_object_index, &position);
			vector3f offset;
			vector3d_from_points3d(&position, &actor->position, &offset);
			if (length_sq3f(&offset) > maximum_distance_squared &&
				(REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) || !actor->is_moving ||
				path_point_world_distance_squared(
					&firing_position_resolve_reference(actor->claimed_firing_position)->point,
					&actor->position) > maximum_distance_squared))
			{
				s_firing_position_candidate_view entries[k_maximum_firing_position_candidates];
				short count = firing_position_collect_candidates(actor_index, entries, (long)NUMBEROF(entries), NULL);

				for (short i = 0; i < count; i++)
				{
					vector3f entry_offset;
					vector3d_from_points3d(&position, &entries[i].position, &entry_offset);
					if (maximum_distance_squared > length_sq3f(&entry_offset))
					{
						result = k_actor_priority_high;
						break;
					}
				}
			}
		}
	}
	return result;
}

// Reset movement and saved path state when the behavior starts and always return true.
// @retail 0x1b09b0
bool __stdcall actor_behavior_start_reset_movement(long actor_index, s_slot *slot)
{
	actor_reset_state(actor_index);
	return true;
}

// Continues until arrival, loss of the squad or leader, or an order that no longer calls for following.
// @retail 0x1b0a10
short __stdcall actor_behavior_follow_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_none;

	if (actor_get(actor_index)->route_status != k_route_arrived && actor_get(actor_index)->squad_index != NONE)
	{
		s_squad_datum *squad = (s_squad_datum *)(g_squads->data +
			(actor_get(actor_index)->squad_index & k_record_pool_index_mask) * sizeof(s_squad_datum));

		if (squad->order_index != NONE)
		{
			s_scenario_order *order = &g_scenario->orders[squad->order_index];

			if (order && ((order->flags & k_order_target_player_flag) ||
				((order->flags & k_order_use_squad_areas_flag) && order->area_squad_index != NONE)) &&
				squad->target_object_index != NONE)
			{
				result = g_actor_behavior_result_continue;
			}
		}
	}
	return result;
}

// Aims the actor at its target, and allows it to fire at combat alertness or higher. Forward flight is left alone.
// @retail 0x1b0c70
void __stdcall actor_behavior_follow_update_controls(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->steering_mode != _actor_steer_forward_flight)
	{
		if (actor->alert_state >= k_actor_combat_alertness)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_target;
		}
		else
		{
			actor->aiming_mode = _actor_aim_requested;
			actor->aiming_direction_type = _actor_direction_target;
		}
	}
}

long g_actor_behavior_follow_mask = k_any_alert_on_foot_or_driver_mask;

s_slot_action_handler g_actor_behavior_follow_leader =
{
	{
		_behavior_follow_leader, _slot_action, 0, k_initial_decision_stamp, 0,
		actor_behavior_follow_priority, actor_behavior_follow_evaluate,
		actor_behavior_start_reset_movement, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_follow_move, slot_proc_nothing, actor_behavior_follow_update_controls
};
static c_slot_mask_initializer actor_follow_leader_initialize_mask(g_actor_behavior_follow_leader.head.mask,
	g_actor_behavior_follow_mask);
