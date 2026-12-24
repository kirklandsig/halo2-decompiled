// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_EVASION.CPP: the slot handlers of types 0x46, 0x2f, 0x2d and 0x58
   (0x47d980..0x47da7c), which watch a target moving towards the actor */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "firing_position_ownership.h"
#include "actor_shared_records.h"
#include "vector_magnitudes.h"

/* the state of a slot of type 0x58 */
struct s_slot_58
{
	s_slot_header header;
	short ticks;
	byte unknown0e[0x40 - 0xe];
};

short __stdcall actor_behavior_dive_trigger(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_avoid_threat_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_driver_evasion_control(long actor_index, s_slot *slot);
real vector3f_normalize_get_length(vector3f *v);
real point_to_segment_distance_squared(point3f const *b, point3f const *a, vector3f const *d);
real segment_to_segment_distance_squared(point3f const *a0, vector3f const *a, point3f const *b0, vector3f const *b);

/* where the target (actor +0x360) stands relative to the line the actor
   watches (from +0x370 along +0x37c): whether the actor's own position, the
   point at +0x510 and the segment along +0x5ec come within reach */
#pragma optimize("g", off)
PRIVATE __forceinline real vector3f_length(vector3f const *arg_0)
{
    real local_2 = arg_0->k;
    real local_1 = arg_0->j;
    real local_0 = arg_0->i;
    return (real)sqrt(local_0 * local_0 + local_1 * local_1 + local_2 * local_2);
}
#pragma optimize("", on)

// Tests whether the projected path of an approaching threat crosses the actor, its destination or its route.
// @retail 0x1a8fa0
void actor_check_threat_path(long actor_index, real distance, bool *near_point, bool *near_actor, bool *near_segment)
{
	s_ai_object *target = ai_object_get(actor_get(actor_index)->hazard_object_index);
	s_actor_view *actor = actor_get(actor_index);
	bool segment = false;
	bool point;
	bool within;
	bool away = false;

	real speed = vector3f_length(&target->velocity);

	if (speed > 0.1f)
	{
		vector3f direction;
		direction.i = actor->hazard_position.x - actor->position.x;
		direction.j = actor->hazard_position.y - actor->position.y;
		direction.k = actor->hazard_position.z - actor->position.z;
		vector3f_normalize_get_length(&direction);
		if (target->velocity.k * direction.k + target->velocity.j * direction.j + target->velocity.i * direction.i > 0.1f)
		{
			away = true;
		}
	}
	if (away)
	{
		point = false;
		within = false;
		segment = false;
	}
	else
	{
		point3f *start = &actor->hazard_position;
		point3f end;
		end.x = actor->hazard_velocity.i * 1.5f + start->x;
		end.y = actor->hazard_velocity.j * 1.5f + start->y;
		end.z = actor->hazard_velocity.k * 1.5f + start->z;
		vector3f line;
		vector3d_from_points3d(start, &end, &line);
		point3f *position = &actor->position;
		distance += actor->hazard_radius;
		within = point_to_segment_distance_squared(position, start, &line) < distance * distance;
		if (actor->has_valid_path && (near_point || near_segment))
		{
			point3f other;
			path_point_get_world_position(&actor->path_destination, &other);
			real reach = actor->hazard_radius;
			point = point_to_segment_distance_squared(&other, start, &line) < reach * reach;
			if (near_segment && actor->is_moving && !within && !point)
			{
				vector3f segment_vector;
				segment_vector.i = actor->path_direction.i * 3.0f;
				segment_vector.j = actor->path_direction.j * 3.0f;
				segment_vector.k = actor->path_direction.k * 3.0f;
				reach = actor->hazard_radius;
				if (segment_to_segment_distance_squared(position, &segment_vector, start, &line) < reach * reach)
					segment = true;
				else
					segment = false;
			}
		}
		else
		{
			point = within;
			segment = false;
		}
	}
	if (near_point)
		*near_point = point;
	if (near_actor)
		*near_actor = within;
	if (near_segment)
		*near_segment = segment;
}

// Chooses a child for the rally group and returns to combat if no child can continue.
// @retail 0x1a83b0
short __stdcall actor_behavior_rally_choose(long actor_index, short level, t_slot_choice_argument active)
{
	short result = actor_behavior_choose_prioritized(actor_index, level, active);

	if (result == g_actor_behavior_result_none)
		result = 0xe;
	return result;
}

// Raises avoidance priority when the actor or its route lies in the path of a nearby threat.
// @retail 0x1a92b0
short __stdcall actor_behavior_avoid_threat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->hazard_type != 0 &&
		prop_node_get(actor->hazard_prop_index)->state >= 1 &&
		!actor->is_hazard_attached)
	{
		real range = actor->hazard_bounds_radius + 3.0f;
		if (!(actor->hazard_midpoint_distance_squared > range * range) && !actor->is_pursuing_aggressively)
		{
			bool near_point;
			bool near_actor;
			bool near_segment;

			result = 1;
			actor_check_threat_path(actor_index, 0.0f, &near_point, &near_actor, &near_segment);
			if (near_point || near_segment && !near_actor)
			{
				if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
					actor_remember_firing_position(actor_index, actor->claimed_firing_position, true);
			}
			if (near_actor || near_segment)
				result = 3;
		}
	}
	return result;
}

// Ends avoidance when the threat disappears or the actor can ignore it.
// @retail 0x1a93c0
short __stdcall actor_behavior_avoid_threat_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_continue;

	if (actor->hazard_type == 0 || actor->is_hazard_attached)
		result = g_actor_behavior_result_none;
	return result;
}

// Searches for a position away from the threat and sends the actor there.
// @retail 0x1a9400
bool __stdcall actor_behavior_avoid_threat_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->can_update_path && actor->hazard_type)
	{
		byte *buffer = ai_scratch_buffer_get();
		s_prop_search search;
		long a;
		bool b;
		s_reference reference;

		memset(&search, 0, sizeof(search));
		search.type = 6;
		search.allows_fallback_candidates = true;
		search.allows_both_area_types = true;
		reference = firing_position_search_with_fallback(&search, actor_index, NULL, &a, buffer, &b);
		actor_adopt_firing_position(actor_index, reference, a, buffer, b, true);
		ai_scratch_buffer_release(buffer);
	}
	return true;
}
#pragma inline_depth(0)
// Directs the actor to look at its target or the approaching threat during avoidance.
// @retail 0x1a94b0
void __stdcall actor_behavior_avoid_threat_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	if (actor->prop_index != NONE)
	{
		short *view = (short *)prop_view_get_by_index(actor->prop_index);
		if (view && *view >= 6)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = 4;
			actor->aiming_direction_type = 2;
			return;
		}
	}
	if (actor->hazard_type > 0)
	{
		actor->aiming_mode = 2;
		actor->aiming_direction_type = 5;
	}
	else
	{
		actor->aiming_mode = 2;
		actor->aiming_direction_type = 2;
	}
}
#pragma inline_depth(255)

// Rates the need for a driver to evade a nearby threat with extra clearance around the vehicle.
// @retail 0x1a9540
short __stdcall actor_behavior_driver_evasion_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->steering_mode == 3 &&
		actor->hazard_type != 0 &&
		prop_node_get(actor->hazard_prop_index)->state >= 1 &&
		!actor->is_hazard_attached)
	{
		real range = actor->hazard_bounds_radius + 3.0f;
		if (!(actor->hazard_midpoint_distance_squared > range * range) && !actor->is_pursuing_aggressively)
		{
			bool near_point;
			bool near_actor;
			bool near_segment;

			result = 1;
			actor_check_threat_path(actor_index, 0.5f, &near_point, &near_actor, &near_segment);
			if (near_point || near_segment && !near_actor)
			{
				if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
					actor_remember_firing_position(actor_index, actor->claimed_firing_position, true);
			}
			if (near_actor || near_segment)
				result = 3;
		}
	}
	return result;
}

// Resets the time clear of danger and requests a call from the driver.
// @retail 0x1a9660
bool __stdcall actor_behavior_driver_evasion_start(long actor_index, s_slot *slot)
{
	s_slot_58 *state = (s_slot_58 *)slot;

	state->ticks = 0;
	long unit_index = actor_get(actor_index)->unit_index;
	if (unit_index != NONE)
		vocalization_request(0x26, unit_index, NONE, NONE, NONE, NULL);
	return true;
}

// Ends evasion when the threat vanishes or switches to repositioning after a second clear of its path.
// @retail 0x1a96b0
short __stdcall actor_behavior_driver_evasion_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_58 *state = (s_slot_58 *)slot;
	short result = g_actor_behavior_result_continue;

	if (actor_get(actor_index)->hazard_type == 0)
	{
		result = g_actor_behavior_result_none;
	}
	else
	{
		bool near_actor;
		bool near_segment;
		actor_check_threat_path(actor_index, 0.5f, NULL, &near_actor, &near_segment);
		if (!near_actor && !near_segment)
		{
			if ((real)state->ticks * g_game_time_globals->rate > 1.0f)
				result = 0x54;
			else
				state->ticks++;
		}
		else
		{
			state->ticks = 0;
		}
	}
	return result;
}

/* ---- the handlers ---- */

s_slot_child g_actor_behavior_rally_child_table[1] =
{
	{2, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_rally_mask = 0x1ffc;

// retail sets mask at start-up from the constant at g_actor_behavior_rally_mask
s_slot_handler_1 g_actor_behavior_rally_group =
{
	{
		0x46, 1, 0, -2, 0,
		0, actor_behavior_evaluate_finish, slot_start_true, slot_proc_nothing, 1, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_rally_choose, 1, g_actor_behavior_rally_child_table
};
static c_slot_mask_initializer actor_rally_group_initialize_mask(g_actor_behavior_rally_group.head.mask, g_actor_behavior_rally_mask);

long g_actor_behavior_dive_trigger_mask = 0x7fe;

// retail sets mask at start-up from the constant at g_actor_behavior_dive_trigger_mask
s_slot_handler_0 g_actor_behavior_dive_trigger =
{
	0x2f, 0, 0, -2, 0, actor_behavior_dive_trigger
};

static c_slot_mask_initializer actor_dive_trigger_initialize_mask(g_actor_behavior_dive_trigger.mask, g_actor_behavior_dive_trigger_mask);

long g_actor_behavior_avoid_threat_mask = 0x7fe;

// retail sets mask at start-up from the constant at g_actor_behavior_avoid_threat_mask
s_slot_handler_2 g_actor_behavior_avoid_threat =
{
	{
		0x2d, 2, 0, -2, 0,
		actor_behavior_avoid_threat_priority, actor_behavior_avoid_threat_evaluate, 0, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_avoid_threat_move, 0, actor_behavior_avoid_threat_control
};
static c_slot_mask_initializer actor_avoid_threat_initialize_mask(g_actor_behavior_avoid_threat.head.mask, g_actor_behavior_avoid_threat_mask);

long g_actor_behavior_driver_evasion_mask = 0xbfe;

// retail sets mask at start-up from the constant at g_actor_behavior_driver_evasion_mask
s_slot_handler_2 g_actor_behavior_driver_evasion =
{
	{
		0x58, 2, 0, -2, 0,
		actor_behavior_driver_evasion_priority, actor_behavior_driver_evasion_evaluate, actor_behavior_driver_evasion_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)slot_start_true, 0, actor_behavior_driver_evasion_control
};
static c_slot_mask_initializer actor_driver_evasion_initialize_mask(g_actor_behavior_driver_evasion.head.mask, g_actor_behavior_driver_evasion_mask);

#include "props.h"
#include "path_sector_traces.h"

struct s_unit_evade_definition
{
    byte field_0[0x120];
    real sideways_distance;
};

real normalize2d(point2f *v);
long character_general_settings_get(long index);
bool actor_choose_evasion_direction(point2f const *heading, long actor_index, real distance,
    short *mode, real vertical_distance, bool *vertical_out, s_path_trace_result *trace);
bool actor_can_play_animation(long actor_index, long name);
bool actor_request_animation(long actor_index, long animation, long const *target);
bool actor_has_uninterruptible_animation(long actor_index);

// Tries a left or right evade animation across the line to a target in front of the actor.
// @retail 0x1ae820
bool actor_try_evade_sideways(long arg_0)
{
    bool local_0 = false;
    s_actor_view *local_1 = actor_get(arg_0);
    if (local_1->vehicle_index != NONE)
        goto local_10;
    if (actor_has_uninterruptible_animation(arg_0))
        goto local_10;
    if (local_1->prop_index == NONE || local_1->is_airborne || local_1->unit_index == NONE)
        goto local_10;
    {
        s_unit_evade_definition *local_2 = (s_unit_evade_definition *)g_tag_instances[ai_object_get(local_1->unit_index)->definition_index & 0xffff].bytes;
        s_prop_view_fields *local_3 = prop_node_view(prop_node_get(local_1->prop_index));
        if (!local_3 || !(local_2->sideways_distance > g_math_real_zero))
            goto local_10;
        point2f local_5;
        real local_11;
        if (*(byte *)character_general_settings_get(local_1->character_index) & 2)
        {
            local_11 = dot3f(&local_3->direction_to_prop, &local_1->forward);
        }
        else
        {
            local_5 = *(point2f const *)&local_3->direction_to_prop;
            if (!(normalize2d(&local_5) > g_math_real_zero))
                goto local_12;
            local_11 = local_1->forward.i * local_5.x + local_1->forward.j * local_5.y;
        }
        if (!(local_11 > 0.4f))
            goto local_10;
local_12:
        long local_6 = 4;
        local_5 = *(point2f const *)&local_3->direction_to_prop;
        if (normalize2d(&local_5) == g_math_real_zero)
        {
            local_5 = *(point2f const *)&local_1->forward;
        }
        bool local_7;
        s_path_trace_result local_8;
        if (actor_choose_evasion_direction(&local_5, arg_0, local_2->sideways_distance, (short *)&local_6, 0.0f, &local_7, &local_8))
        {
            long local_9 = (short)local_6 == 1 ? 0x0b00002e : 0x0a00002d;
            if (actor_can_play_animation(arg_0, local_9))
                local_0 = actor_request_animation(arg_0, local_9, (long const *)&local_5);
        }
    }
local_10:
    return local_0;
}


#include "ai_dialogue_requests.h"

struct s_character_evade_settings
{
    real minimum_pressure;
    real cooldown_time;
    real evade_chance;
    real proximity_threshold;
};

void *actor_get_character_evasion_settings(long actor_index);
real ai_probability_per_tick(real fraction);

// Checks range, delay and chance before evading, then records the time and requests a call on success.
// @retail 0x1aea20
short __stdcall actor_behavior_evade_trigger(long arg_0, s_slot *arg_1)
{
    short local_0 = g_actor_behavior_result_none;
    s_actor_view *local_1 = actor_get(arg_0);
    s_character_evade_settings *local_2 = (s_character_evade_settings *)actor_get_character_evasion_settings(arg_0);
    if (local_2)
    {
        long local_3 = local_1->prop_index;
        s_prop_node_view *local_4 = prop_node_get(local_3);
        real local_5 = local_2->minimum_pressure;
        if (local_3 != NONE && local_4->visibility >= 1 &&
            !local_1->firing_line_flags[1] && !local_1->firing_line_flags[0] &&
            (local_5 > g_math_real_zero && local_1->smoothed_threat > local_5 ||
                local_2->proximity_threshold > local_4->distance))
        {
            long local_6 = local_1->times[10];
            if (local_6 == NONE || (real)(g_game_time_globals->game_time - local_6) * g_game_time_globals->rate > local_2->cooldown_time)
            {
                real local_7 = random_draw_fraction(&g_random_seeds->deterministic_seed);
                if (ai_probability_per_tick(local_2->evade_chance) > local_7 && actor_try_evade_sideways(arg_0))
                {
                    local_1->smoothed_threat = 0.0f;
                    local_1->times[10] = g_game_time_globals->game_time;
                    local_1->unknown3f1 = true;
                    ai_dialogue_request_actor_line(0x25, arg_0, NULL, NONE, NONE);
                }
            }
        }
    }
    return local_0;
}

long g_actor_behavior_evade_trigger_mask = 0x780;

// retail sets mask at start-up from the constant at g_actor_behavior_evade_trigger_mask
s_slot_handler_0 g_actor_behavior_evade_trigger =
{
    0x2e, 0, 0, -2, 0, actor_behavior_evade_trigger
};
static c_slot_mask_initializer actor_evade_trigger_initialize_mask(g_actor_behavior_evade_trigger.mask, g_actor_behavior_evade_trigger_mask);


struct s_actor_dive_animation
{
    long action_name;
    short axis;
    short field_6;
    real score_bias;
};

s_actor_dive_animation g_actor_dive_animation_table[] =
{
    {0x09000012, 0, 0, 1.5f},
    {0x0a00002d, 0, 0, 0.0f},
    {0x0a000013, 1, 0, 1.5f},
    {0x0b00002e, 1, 0, 0.0f},
    {0x0a000010, 2, 0, 1.5f},
    {0x09000011, 3, 0, 1.5f},
    {NONE, NONE, 0, 0.0f}
};

#pragma inline_depth(0)
/* The actor index comes before the point: retail's actor_behavior_dive_trigger loads the point (EAX) before the
   index (EBX), and callers set up register arguments last to first. */
// @retail 0x1a8a10
bool actor_try_dive_animation(long arg_0, point2f const *arg_1, short arg_2, real arg_3, real arg_4)
{
    s_actor_view *local_1 = (s_actor_view *)(g_actors->data + (arg_0 & 0xffff) * sizeof(s_actor_view));
    bool local_0 = false;
    bool local_2;
    s_path_trace_result local_3;
    if (local_1->vehicle_index == NONE && actor_choose_evasion_direction(arg_1, arg_0, arg_3, &arg_2, arg_4, &local_2, &local_3))
    {
        point2f local_4;
        switch (arg_2)
        {
        case 0:
            local_4.x = 0.0f - arg_1->y;
            local_4.y = arg_1->x;
            break;
        case 1:
            local_4.x = arg_1->y;
            local_4.y = 0.0f - arg_1->x;
            break;
        case 2:
            local_4.x = arg_1->x;
            local_4.y = arg_1->y;
            break;
        case 3:
            local_4.x = arg_1->x;
            local_4.y = arg_1->y;
            break;
        default:
            __assume(0);
        }
        real local_5[4];
        /* the facing turned a quarter left, then the point's offsets along the facing and along that */
        vector2f left;
        left.i = 0.0f - local_1->forward.j;
        left.j = local_1->forward.i;
        real facing_i = local_1->forward.i;
        real facing_j = local_1->forward.j;
        local_5[2] = facing_i * local_4.x + facing_j * local_4.y;
        local_5[0] = left.i * local_4.x + left.j * local_4.y;
        local_5[3] = 0.0f - local_5[2];
        local_5[1] = 0.0f - local_5[0];
        long local_7 = NONE;
        short local_8 = NONE;
        real local_6 = -0.5f;
        s_actor_dive_animation *local_9 = g_actor_dive_animation_table;
        do
        {
            real const &bias = local_9->score_bias;
            short const &axis = local_9->axis;
            long const &identifier = local_9->action_name;
            if (local_5[axis] + bias > local_6 && actor_can_play_animation(arg_0, identifier))
            {
                local_8 = axis;
                local_7 = identifier;
                local_6 = local_5[local_8] + bias;
            }
            local_9++;
        }
        while (local_9->action_name != NONE);
        if (local_7 != NONE)
        {
            switch (local_8)
            {
            case 0:
                local_5[0] = local_4.y;
                local_5[1] = 0.0f - local_4.x;
                break;
            case 1:
                local_5[0] = 0.0f - local_4.y;
                local_5[1] = local_4.x;
                break;
            case 2:
                local_5[0] = local_4.x;
                local_5[1] = local_4.y;
                break;
            case 3:
                local_5[0] = local_4.x;
                local_5[1] = local_4.y;
                break;
            }
            local_0 = actor_request_animation(arg_0, local_7, (long const *)local_5);
        }
    }
    return local_0;
}
#pragma inline_depth(255)
