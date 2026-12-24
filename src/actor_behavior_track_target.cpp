// @flags /O2 /arch:SSE /Gr
/* Tracking a target that is out of sight (behavior 0x24): the actor goes to where the target was last known
   to be, or to a point picked to investigate, looks around there and calls out what it finds. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "path_sector_traces.h"

static __forceinline real slot_random(void);
static __forceinline real slot_random_range(real lower, real upper);
static __forceinline long real_to_long(real value);

#define MAX(a, b) ((a) > (b) ? (a) : (b))

short __stdcall actor_behavior_tracking_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_tracking_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_tracking_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_tracking_trail_aim(long actor_index, s_slot *slot);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);
void prop_search_finish(long prop_ref_index, short type, long actor_index);

// Priority 3 while the actor tracks a target that is out of sight, unless it is a swarm.
// @retail 0x1b2340
short __stdcall actor_behavior_tracking_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->is_swarm)
		return 0;

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);

		if (prop_node_view(node) && node->state >= 3)
			result = 3;
	}
	return result;
}

/* What the behavior keeps in its slot, after the slot header. */
struct s_slot_24_data
{
	bool is_finished;
	bool unknown01;
	byte unknown02[8 - 2];
	short unknown08;
	short remaining_ticks;
	short duration_ticks;
	byte unknown0e[0x34 - 0xe];
};

/* Bit 0 makes the actor crouch. Only if it is clear can bit 1 select half throttle,
   which requires a tracked target and an alert state of 3 or lower. */
struct s_character_tracking_flags
{
	dword flags;
};

void *actor_get_character_tracking_settings(long actor_index);
short actor_get_target_threat_level(s_actor_view *actor);

// Ends when the place has been checked, with a call if the group allows one, or when the target is lost.
// @retail 0x1b2630
short __stdcall actor_behavior_tracking_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_24_data *state = (s_slot_24_data *)slot->local_variables;
	short result = g_actor_behavior_result_continue;

	if (state->is_finished)
	{
		if (actor->prop_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);
			s_prop_view_fields *view = prop_node_view(node);

			if (view && clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
			{
				if (view->search_mode == 0)
					ai_dialogue_request_actor_line(0x2e, actor_index, NULL, node->object_index, NONE);
				else
					ai_dialogue_request_actor_line(0x30, actor_index, NULL, node->object_index, NONE);
			}
		}
		result = g_actor_behavior_result_none;
	}
	else if (actor->prop_index == NONE || !prop_node_view(prop_node_get(actor->prop_index)))
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Alert states 2 to 9, on foot or driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_tracking_mask = 0xffc;

s_slot_handler_2 g_actor_behavior_track_target ={
	{
		0x24, 2, 0, -2, 0,
		actor_behavior_tracking_priority, actor_behavior_tracking_evaluate, actor_behavior_tracking_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_tracking_move, 0, actor_behavior_tracking_trail_aim
};
static c_slot_mask_initializer actor_track_target_initialize_mask(g_actor_behavior_track_target.head.mask, g_actor_behavior_tracking_mask);

short __stdcall ai_rate_line_of_sight(short type, point3f const *origin, point3f const *point, short team,
	long object_index, long count, bool unknown, bool unknown2, bool unknown3, long *hit_object);
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference, void const *unknown0,
	void const *unknown1, point3f *position);
short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);
bool actor_has_arrived(long actor_index);
bool __stdcall actor_hold_position(long actor_index);
long pathfinding_get_current_block(void);
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2);

// Moves up to 1.2 units past the last known position (mode 0) or to the investigation point
// (mode 1). Arrival or a clear view of that point within two units ends tracking. The function
// returns true even when it gives up on a path.
// @retail 0x1b2770
bool __stdcall actor_behavior_tracking_move(long actor_index, s_slot *slot)
{
	s_slot_24_data *state = (s_slot_24_data *)slot->local_variables;
	s_actor_view *actor = actor_get(actor_index);
	// The second actor_get matches the original's code.
	s_prop_node_view *node = prop_node_get(actor_get(actor_index)->prop_index);
	s_prop_view_fields *view = prop_node_view(node);
	s_path_node_position target;
	short type;
	bool result;

	if (actor->route_status == 2)
	{
		state->is_finished = true;
		return true;
	}
	if (actor->can_update_path)
	{
		state->is_finished = false;
		if (view->search_mode == 1)
		{
			if (path_point_world_distance_squared(&view->investigation_destination, &actor->position) > 4.0f)
			{
				state->is_finished = false;
			}
			else
			{
				if (actor_has_arrived(actor_index))
				{
					state->is_finished = true;
				}
				else
				{
					point3f point;
					point3f position;
					short cluster;
					long count = 0;

					path_point_get_world_position(&view->investigation_destination, &point);
					actor_predict_aim_origin(actor->unit_index, 1, &point, NULL, NULL, &position);
					cluster = view->investigation_destination.output_index == NONE ?
						*(short *)((byte *)view + 0x72) : structure_find_cluster_above_point(g_loaded_level_section, &point);
					state->is_finished = ai_rate_line_of_sight(*(short *)((byte *)actor + 0x254),
						(point3f const *)((byte *)actor + 0x22c), &position, cluster, NONE, count, false,
						actor->vehicle_index != NONE, true, NULL) == 0;
				}
				if (state->is_finished)
				{
					actor_hold_position(actor_index);
					return true;
				}
			}
		}
		type = view->search_mode;
		if (view->search_mode == 0)
		{
			vector3f *direction = (vector3f *)((byte *)view + 0x94);
			s_prop_state_view *prop_entry = prop_node_state(node);
			s_sector_trace_result trace;

			if ((real)sqrt(direction->i * direction->i + direction->j * direction->j + direction->k * direction->k) > 0.0f &&
				(path_trace_sectors((s_pathfinding_data const *)pathfinding_get_current_block(), &prop_entry->location.point,
					*(long *)((byte *)prop_entry + 0x44), NONE, direction, 1.8f, NULL, (s_path_trace_result *)&trace),
					!trace.blocked || trace.distance > 0.3f))
			{
				real distance = trace.distance;

				if (distance > 1.5f)
					distance = 1.5f;
				distance -= 0.3f;
				point3f const *origin = &prop_entry->location.point;
				target.point.x = direction->i * distance + origin->x;
				target.point.y = direction->j * distance + origin->y;
				target.point.z = direction->k * distance + origin->z;
				target.output_index = prop_entry->location.output_index;
				result = actor_set_point_goal(actor_index, &target, trace.sector_index, NONE, false);
			}
			else
			{
				result = actor_set_prop_goal(actor_index, actor->prop_index, 0.7f, false);
				target = prop_entry->location;
			}
			actor->arrival_radius_override = 0.7f;
		}
		else if (type == 1)
		{
			actor_claim_firing_position(actor_index, g_firing_position_none);
			result = actor_set_point_goal(actor_index, &view->investigation_destination, *(long *)((byte *)view + 0x74), NONE, false);
			target = view->investigation_destination;
		}
		else
		{
			actor_hold_position(actor_index);
			result = true;
		}
		// A failed path ends tracking within one unit, for flying actors, or once the path
		// exclusion mask reaches 32 on foot or 3 in a vehicle.
		if (!result)
		{
			point3f point;
			vector3f v;

			path_point_get_world_position(&target, &point);
			vector3d_from_points3d(&point, &actor->position, &v);
			if ((v.j * v.j + v.k * v.k) + v.i * v.i < 1.0f)
			{
				actor_hold_position(actor_index);
				state->is_finished = true;
			}
			else if (actor->is_flying || actor->path_exclusion_mask >= (actor->vehicle_index == NONE ? 32 : 3))
			{
				if (view->search_mode == 0)
					prop_search_finish(actor->prop_index, 3, actor_index);
				state->is_finished = true;
			}
		}
	}
	return true;
}

// Looks along the path while moving. At rest the actor aims at the target or investigation point
// while elapsed time is below the greater of three seconds and a third of the duration.
// In mode 0 the actor requests fire at threat level 5 or higher.
// @retail 0x1b2bb0
void __stdcall actor_behavior_tracking_trail_aim(long actor_index, s_slot *slot)
{
	s_slot_24_data *state = (s_slot_24_data *)slot->local_variables;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));
		s_character_tracking_flags *character;

		actor->wants_weapon_raised = true;
		if (actor->is_moving)
		{
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 0;
		}
		else if (state->duration_ticks - state->remaining_ticks < MAX(state->duration_ticks / 3, real_to_long((real)g_game_time_globals->ticks_per_second * 3.0f)))
		{
			if (view)
			{
				if (view->search_mode == 0)
				{
					actor->aiming_mode = 3;
					actor->aiming_direction_type = 2;
				}
				else
				{
					point3f point;

					path_point_get_world_position(&view->investigation_destination, &point);
					actor->aiming_mode = 3;
					actor->aiming_direction_type = 3;
					actor->aiming_target.point = point;
				}
			}
		}
		if (view && view->search_mode == 0)
			actor->wants_to_fire = actor_get_target_threat_level(actor) >= 5;
		character = (s_character_tracking_flags *)actor_get_character_tracking_settings(actor_index);
		if (character)
		{
			if (character->flags & 1)
			{
				actor->should_crouch_while_moving = true;
				actor->should_crouch_at_rest = true;
			}
			else if ((character->flags & 2) && view && actor->alert_state <= 3)
			{
				actor->uses_half_throttle = true;
			}
		}
	}
}

bool squad_has_nearby_firing_position(long actor_index, s_path_node_position const *point, long sector, real radius, real path_distance);
void actor_reset_movement_goal(long actor_index);

// Requires a nearby squad firing position. In mode 0 a missing sector or position also ends the
// search as failed. Initializes both timers to three seconds in mode 0 or to a duration from the
// character settings (default eight seconds) otherwise. The group may allow a callout.
// @retail 0x1b23c0
bool __stdcall actor_behavior_tracking_start(long actor_index, s_slot *slot)
{
    volatile bool result = true;
    s_actor_view *actor = actor_get(actor_index);
    s_slot_24_data *state = (s_slot_24_data *)slot->local_variables;
    s_prop_node_view *node = prop_node_get(actor->prop_index);
    s_prop_state_view *target_observation = prop_node_state(node);
    s_prop_view_fields *view = prop_node_view(node);
    real duration;
    if (!view)
        goto failed;
    if (view->search_mode == 0)
    {
        duration = 3.0f;
        if (*(long *)((byte *)target_observation + 0x44) == NONE ||
            !squad_has_nearby_firing_position(actor_index, &target_observation->location, *(long *)((byte *)target_observation + 0x44),
                actor->vehicle_index != NONE ? 6.0f : 3.0f, 0.0f))
        {
            prop_search_finish(actor->prop_index, 3, actor_index);
            goto failed;
        }
    }
    else
    {
        byte *character = (byte *)actor_get_character_tracking_settings(actor_index);
        duration = character ? random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, *(real *)(character + 4), *(real *)(character + 8)) : 8.0f;
        if (!squad_has_nearby_firing_position(actor_index, &view->investigation_destination, *(long *)((byte *)view + 0x74),
            actor->vehicle_index == NONE ? 2.0f : 5.0f, 0.0f))
            goto failed;
    }
    long ticks = real_to_long((real)g_game_time_globals->ticks_per_second * duration);
    state->remaining_ticks = (short)ticks;
    state->duration_ticks = (short)ticks;
    state->unknown08 = 0;
    state->is_finished = false;
    state->unknown01 = false;
    if (clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
    {
        if (view->search_mode == 0)
        {
            byte *prop = g_props->data + (node->prop_index & 0xffff) * 0xc4;
            /* Suppress further requests about this prop once a call succeeds. */
            if (!prop[0x32])
                prop[0x32] = ai_dialogue_request_actor_line(0x31, actor_index, NULL, node->object_index, NONE);
        }
        else
            ai_dialogue_request_actor_line(0x36, actor_index, NULL, node->object_index, NONE);
    }
    actor_reset_movement_goal(actor_index);
    return result;
failed:
    return false;
}
