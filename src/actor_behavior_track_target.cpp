// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "path_sector_traces.h"

static __forceinline real slot_random(void);
static __forceinline real slot_random_range(real lower, real upper);
static __forceinline long real_to_long(real value);

#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* slot type 0x24 */

short __stdcall actor_behavior_tracking_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_tracking_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_tracking_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_tracking_trail_aim(long actor_index, s_slot *slot);
bool clump_can_announce_search(long prop_index, long actor_index, long clump_index);
void prop_search_finish(long prop_ref_index, short type, long actor_index);

// Returns priority three when an actor outside a swarm loses sight of a tracked target.
// @retail 0x1b2340
short __stdcall actor_behavior_tracking_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->unknown007)
		return 0;

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);

		if (prop_node_view(node) && node->unknown24 >= 3)
			result = 3;
	}
	return result;
}

/* slot type 0x24's data: the block after the slot's header (s_slot's unknownc) */
struct s_slot_24_data
{
	bool unknown00;
	bool unknown01;
	byte unknown02[8 - 2];
	short unknown08;
	short unknown0a;
	short unknown0c;
	byte unknown0e[0x34 - 0xe];
};

/* the block of the actor's character tag actor_get_character_tracking_settings returns */
struct s_character_tracking_flags
{
	dword flags;
};

void *actor_get_character_tracking_settings(long actor_index);
short actor_get_target_threat_level(s_actor_view *actor);

// Ends when the search finishes or tracking is lost and may announce the result.
// @retail 0x1b2630
short __stdcall actor_behavior_tracking_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_24_data *state = (s_slot_24_data *)slot->unknownc;
	short result = g_actor_behavior_result_continue;

	if (state->unknown00)
	{
		if (actor->prop_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);
			s_prop_view_fields *view = prop_node_view(node);

			if (view && clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c))
			{
				if (view->unknown70 == 0)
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

long g_actor_behavior_tracking_mask = 0xffc;

// retail sets mask at start-up (0x377b30) from the constant at 0x46f6d8
s_slot_handler_2 g_actor_behavior_track_target ={
	{
		0x24, 2, 0, -2, 0,
		actor_behavior_tracking_priority, actor_behavior_tracking_evaluate, actor_behavior_tracking_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_tracking_move, 0, actor_behavior_tracking_trail_aim
};
static c_slot_mask_initializer initialize_mask_47e080(g_actor_behavior_track_target.head.mask, g_actor_behavior_tracking_mask);

short __stdcall ai_rate_line_of_sight(short type, point3f const *origin, point3f const *point, short team,
	long object_index, long count, bool unknown, bool unknown2, bool unknown3, long *arg_9);
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference, void const *unknown0,
	void const *unknown1, point3f *position);
short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);
bool actor_has_arrived(long actor_index);
bool __stdcall actor_hold_position(long actor_index);
long pathfinding_get_current_block(void);
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long target_index, long unknown, bool unknown2);

/* slot type 0x24's update: moves the actor to its prop (to the point the
   prop names, or along its direction) and flags the slot when it is there
   or cannot get there (always returns true) */
/* Retail looks the prop up through a second actor lookup and tests type 0 on the field itself. */
// @retail 0x1b2770
bool __stdcall actor_behavior_tracking_move(long actor_index, s_slot *slot)
{
	s_slot_24_data *state = (s_slot_24_data *)slot->unknownc;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor_get(actor_index)->prop_index);
	s_prop_view_fields *view = prop_node_view(node);
	s_path_node_position target;
	short type;
	bool result;

	if (actor->unknown504 == 2)
	{
		state->unknown00 = true;
		return true;
	}
	if (actor->unknown040)
	{
		state->unknown00 = false;
		if (view->unknown70 == 1)
		{
			if (path_point_world_distance_squared(&view->unknown78, &actor->position) > 4.0f)
			{
				state->unknown00 = false;
			}
			else
			{
				if (actor_has_arrived(actor_index))
				{
					state->unknown00 = true;
				}
				else
				{
					point3f point;
					point3f position;
					short cluster;
					long count = 0;

					path_point_get_world_position(&view->unknown78, &point);
					actor_predict_aim_origin(actor->unknown018, 1, &point, NULL, NULL, &position);
					cluster = view->unknown78.output_index == NONE ?
						*(short *)((byte *)view + 0x72) : structure_find_cluster_above_point(g_loaded_level_section, &point);
					state->unknown00 = ai_rate_line_of_sight(*(short *)((byte *)actor + 0x254),
						(point3f const *)((byte *)actor + 0x22c), &position, cluster, NONE, count, false,
						actor->unknown26c != NONE, true, NULL) == 0;
				}
				if (state->unknown00)
				{
					actor_hold_position(actor_index);
					return true;
				}
			}
		}
		type = view->unknown70;
		if (view->unknown70 == 0)
		{
			vector3f *direction = (vector3f *)((byte *)view + 0x94);
			s_prop_state_view *prop_entry = prop_node_state(node);
			s_sector_trace_result trace;

			if ((real)sqrt(direction->i * direction->i + direction->j * direction->j + direction->k * direction->k) > 0.0f &&
				(path_trace_sectors((s_pathfinding_data const *)pathfinding_get_current_block(), &prop_entry->unknown48.point,
					*(long *)((byte *)prop_entry + 0x44), NONE, direction, 1.8f, NULL, (s_path_trace_result *)&trace),
					!trace.blocked || trace.distance > 0.3f))
			{
				real distance = trace.distance;

				if (distance > 1.5f)
					distance = 1.5f;
				distance -= 0.3f;
				point3f const *origin = &prop_entry->unknown48.point;
				target.point.x = direction->i * distance + origin->x;
				target.point.y = direction->j * distance + origin->y;
				target.point.z = direction->k * distance + origin->z;
				target.output_index = prop_entry->unknown48.output_index;
				result = actor_set_point_goal(actor_index, &target, trace.sector_index, NONE, false);
			}
			else
			{
				result = actor_set_prop_goal(actor_index, actor->prop_index, 0.7f, false);
				target = prop_entry->unknown48;
			}
			actor->unknown4cc = 0.7f;
		}
		else if (type == 1)
		{
			actor_claim_firing_position(actor_index, g_firing_position_none);
			result = actor_set_point_goal(actor_index, &view->unknown78, *(long *)((byte *)view + 0x74), NONE, false);
			target = view->unknown78;
		}
		else
		{
			actor_hold_position(actor_index);
			result = true;
		}
		if (!result)
		{
			point3f point;
			vector3f v;

			path_point_get_world_position(&target, &point);
			vector3d_from_points3d(&point, &actor->position, &v);
			if ((v.j * v.j + v.k * v.k) + v.i * v.i < 1.0f)
			{
				actor_hold_position(actor_index);
				state->unknown00 = true;
			}
			else if (actor->unknown229 || actor->unknown5b4 >= (actor->unknown26c == NONE ? 32 : 3))
			{
				if (view->unknown70 == 0)
					prop_search_finish(actor->prop_index, 3, actor_index);
				state->unknown00 = true;
			}
		}
	}
	return true;
}

// Directs attention along the path or at the suspected point and allows fire at higher threat levels.
// @retail 0x1b2bb0
void __stdcall actor_behavior_tracking_trail_aim(long actor_index, s_slot *slot)
{
	s_slot_24_data *state = (s_slot_24_data *)slot->unknownc;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));
		s_character_tracking_flags *character;

		actor->unknown4a2 = true;
		if (actor->unknown5d0)
		{
			actor->unknown41c = 3;
			actor->unknown420 = 0;
		}
		else if (state->unknown0c - state->unknown0a < MAX(state->unknown0c / 3, real_to_long((real)g_game_time_globals->field_2_3 * 3.0f)))
		{
			if (view)
			{
				if (view->unknown70 == 0)
				{
					actor->unknown41c = 3;
					actor->unknown420 = 2;
				}
				else
				{
					point3f point;

					path_point_get_world_position(&view->unknown78, &point);
					actor->unknown41c = 3;
					actor->unknown420 = 3;
					actor->unknown424.point = point;
				}
			}
		}
		if (view && view->unknown70 == 0)
			actor->unknown488 = actor_get_target_threat_level(actor) >= 5;
		character = (s_character_tracking_flags *)actor_get_character_tracking_settings(actor_index);
		if (character)
		{
			if (character->flags & 1)
			{
				actor->unknown44a = true;
				actor->unknown449 = true;
			}
			else if ((character->flags & 2) && view && actor->unknown086 <= 3)
			{
				actor->unknown483 = true;
			}
		}
	}
}
bool squad_has_nearby_firing_position(long actor_index, s_path_node_position const *point, long sector, real radius, real path_distance);
void actor_reset_movement_goal(long actor_index);

// Checks reachability, sets the search duration and may announce the start of the search.
// @retail 0x1b23c0
bool __stdcall actor_behavior_tracking_start(long actor_index, s_slot *slot)
{
    volatile bool result = true;
    s_actor_view *actor = actor_get(actor_index);
    s_slot_24_data *state = (s_slot_24_data *)slot->unknownc;
    s_prop_node_view *node = prop_node_get(actor->prop_index);
    s_prop_state_view *local_5cfb45 = prop_node_state(node);
    s_prop_view_fields *view = prop_node_view(node);
    real duration;
    if (!view)
        goto failed;
    if (view->unknown70 == 0)
    {
        duration = 3.0f;
        if (*(long *)((byte *)local_5cfb45 + 0x44) == NONE ||
            !squad_has_nearby_firing_position(actor_index, &local_5cfb45->unknown48, *(long *)((byte *)local_5cfb45 + 0x44),
                actor->unknown26c != NONE ? 6.0f : 3.0f, 0.0f))
        {
            prop_search_finish(actor->prop_index, 3, actor_index);
            goto failed;
        }
    }
    else
    {
        byte *character = (byte *)actor_get_character_tracking_settings(actor_index);
        duration = character ? random_real_between(&g_random_seeds->unknown0, NULL, 0, *(real *)(character + 4), *(real *)(character + 8)) : 8.0f;
        if (!squad_has_nearby_firing_position(actor_index, &view->unknown78, *(long *)((byte *)view + 0x74),
            actor->unknown26c == NONE ? 2.0f : 5.0f, 0.0f))
            goto failed;
    }
    long ticks = real_to_long((real)g_game_time_globals->field_2_3 * duration);
    state->unknown0a = (short)ticks;
    state->unknown0c = (short)ticks;
    state->unknown08 = 0;
    state->unknown00 = false;
    state->unknown01 = false;
    if (clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c))
    {
        if (view->unknown70 == 0)
        {
            byte *prop = g_props->data + (node->unknown08 & 0xffff) * 0xc4;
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
