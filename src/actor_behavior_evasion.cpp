// @flags /O2 /arch:SSE /Gr
/* How an actor gets out of the way of a hazard or of its target: avoiding a hazard on foot (behavior 0x2d) or
   as a driver (0x58), the triggers for a dive (0x2f) and for an evade to the side (0x2e), and the choice of
   the dive animation. The rally group (0x46) is here as well. In a handler's mask, bits 0 to 9 stand for the
   alert states and bits 10 to 12 for an actor on foot, driving or riding along. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "firing_position_ownership.h"
#include "actor_shared_records.h"
#include "vector_magnitudes.h"

/* The state of a driver's evasion (0x58): the ticks since the path of the hazard became clear. */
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
real segment_to_segment_distance_squared(point3f const *first_start, vector3f const *a, point3f const *b0, vector3f const *b);

/* The length of a vector. The pragma and the copies are written this way to match the original's code. */
#pragma optimize("g", off)
PRIVATE __forceinline real vector3f_length(vector3f const *vector)
{
    real z = vector->k;
    real y = vector->j;
    real x = vector->i;
    return (real)sqrt(x * x + y * y + z * z);
}
#pragma optimize("", on)

// Tests the hazard's next 1.5 seconds against the actor and its destination. Only the actor gets the
// extra clearance in distance. Without a valid path, near_point repeats near_actor. Any output may be NULL.
// An outward velocity component above 0.1 clears all three results.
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
			// While moving, test the path direction scaled by three only if both endpoints are clear.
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

// Outside aggressive pursuit, a nearby unattached hazard with prop state at least 1 gives priority one.
// Danger to the actor or the tested path segment raises it to three. Danger to the destination alone
// leaves priority at one but records the claimed firing position, as does danger to the segment.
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

// Ends avoidance when the hazard is gone or sticks to the actor.
// @retail 0x1a93c0
short __stdcall actor_behavior_avoid_threat_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_continue;

	if (actor->hazard_type == 0 || actor->is_hazard_attached)
		result = g_actor_behavior_result_none;
	return result;
}

// Searches for a firing position away from the hazard and sends the actor there.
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
// Aims and fires at the target while its threat level is 6 or more. Otherwise the actor watches the hazard,
// or its target when there is no hazard.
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

// The same rating as actor_behavior_avoid_threat_priority for an actor whose steering mode is 3, with half a
// unit more clearance around the actor.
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

// Resets the time clear of danger and requests a call (0x26) from the driver.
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

// Ends evasion if the hazard disappears. After more than a second with neither the driver nor the
// tested segment at risk, switches to repositioning (0x54). Destination danger alone does not reset time.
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

s_slot_child g_actor_behavior_rally_child_table[1] =
{
	{2, 0, NONE, {0}, 0.0f, 0, 0},
};

// Alert states 2 to 9, on foot or in any seat. The handler gets this mask at startup, as in the original.
long g_actor_behavior_rally_mask = 0x1ffc;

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

// Alert states 1 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_dive_trigger_mask = 0x7fe;

s_slot_handler_0 g_actor_behavior_dive_trigger =
{
	0x2f, 0, 0, -2, 0, actor_behavior_dive_trigger
};

static c_slot_mask_initializer actor_dive_trigger_initialize_mask(g_actor_behavior_dive_trigger.mask, g_actor_behavior_dive_trigger_mask);

// Alert states 1 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_avoid_threat_mask = 0x7fe;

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

// Alert states 1 to 9, driving. The handler gets this mask at startup, as in the original.
long g_actor_behavior_driver_evasion_mask = 0xbfe;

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

/* The part of the unit's tag used here: how far its evade to the side goes. */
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

// Tries a clear side perpendicular to the target direction. The forward dot product must exceed 0.4.
// The horizontal test skips that limit if the target has no horizontal direction, in which case the
// actor uses its own heading.
// @retail 0x1ae820
bool actor_try_evade_sideways(long actor_index)
{
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    if (actor->vehicle_index != NONE)
        goto done;
    if (actor_has_uninterruptible_animation(actor_index))
        goto done;
    if (actor->prop_index == NONE || actor->is_airborne || actor->unit_index == NONE)
        goto done;
    {
        s_unit_evade_definition *unit_definition = (s_unit_evade_definition *)g_tag_instances[ai_object_get(actor->unit_index)->definition_index & 0xffff].bytes;
        s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));
        if (!view || !(unit_definition->sideways_distance > g_math_real_zero))
            goto done;
        point2f heading;
        real alignment;
        if (*(byte *)character_general_settings_get(actor->character_index) & 2)
        {
            alignment = dot3f(&view->direction_to_prop, &actor->forward);
        }
        else
        {
            heading = *(point2f const *)&view->direction_to_prop;
            if (!(normalize2d(&heading) > g_math_real_zero))
                goto choose_side;
            alignment = actor->forward.i * heading.x + actor->forward.j * heading.y;
        }
        if (!(alignment > 0.4f))
            goto done;
choose_side:
        long side = 4;
        heading = *(point2f const *)&view->direction_to_prop;
        if (normalize2d(&heading) == g_math_real_zero)
        {
            heading = *(point2f const *)&actor->forward;
        }
        bool is_over_drop;
        s_path_trace_result trace;
        if (actor_choose_evasion_direction(&heading, actor_index, unit_definition->sideways_distance, (short *)&side, 0.0f, &is_over_drop, &trace))
        {
            long animation_name = (short)side == 1 ? 0x0b00002e : 0x0a00002d;
            if (actor_can_play_animation(actor_index, animation_name))
                result = actor_request_animation(actor_index, animation_name, (long const *)&heading);
        }
    }
done:
    return result;
}


#include "ai_dialogue_requests.h"

/* The part of the character's evasion settings used here. */
struct s_character_evade_settings
{
    real minimum_pressure;
    real cooldown_time;
    real evade_chance;
    real proximity_threshold;
};

void *actor_get_character_evasion_settings(long actor_index);
real ai_probability_per_tick(real fraction);

// With a visible target and both firing line flags clear, rolls for a sideways evade after cooldown if
// the target is near or pressure exceeds a positive threshold. Success clears pressure and requests
// line 0x25. The trigger never starts another behavior.
// @retail 0x1aea20
short __stdcall actor_behavior_evade_trigger(long actor_index, s_slot *slot)
{
    short result = g_actor_behavior_result_none;
    s_actor_view *actor = actor_get(actor_index);
    s_character_evade_settings *settings = (s_character_evade_settings *)actor_get_character_evasion_settings(actor_index);
    if (settings)
    {
        long target_index = actor->prop_index;
        s_prop_node_view *target = prop_node_get(target_index);
        real pressure_threshold = settings->minimum_pressure;
        if (target_index != NONE && target->visibility >= 1 &&
            !actor->firing_line_flags[1] && !actor->firing_line_flags[0] &&
            (pressure_threshold > g_math_real_zero && actor->smoothed_threat > pressure_threshold ||
                settings->proximity_threshold > target->distance))
        {
            long last_evade_time = actor->times[10];
            if (last_evade_time == NONE || (real)(g_game_time_globals->game_time - last_evade_time) * g_game_time_globals->rate > settings->cooldown_time)
            {
                real random_fraction = random_draw_fraction(&g_random_seeds->deterministic_seed);
                if (ai_probability_per_tick(settings->evade_chance) > random_fraction && actor_try_evade_sideways(actor_index))
                {
                    actor->smoothed_threat = 0.0f;
                    actor->times[10] = g_game_time_globals->game_time;
                    actor->has_evaded = true;
                    ai_dialogue_request_actor_line(0x25, actor_index, NULL, NONE, NONE);
                }
            }
        }
    }
    return result;
}

// Alert states 7 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_evade_trigger_mask = 0x780;

s_slot_handler_0 g_actor_behavior_evade_trigger =
{
    0x2e, 0, 0, -2, 0, actor_behavior_evade_trigger
};
static c_slot_mask_initializer actor_evade_trigger_initialize_mask(g_actor_behavior_evade_trigger.mask, g_actor_behavior_evade_trigger_mask);


/* A dive animation, the axis it moves along (0 left, 1 right, 2 forward, 3 back) and a bonus for its score,
   which favors the four dives over the two evades to the side. */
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
// Tests left (0), right (1), forward (2), back (3) or either side (4) for clearance. Among playable
// animations, chooses the highest sum of alignment and score bias above -0.5 and requests its facing.
// Side 3 tests backward clearance but uses the forward heading for scoring, as in the original.
// @retail 0x1a8a10
bool actor_try_dive_animation(long actor_index, point2f const *heading, short side, real distance, real vertical_distance)
{
    s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
    bool result = false;
    bool is_over_drop;
    s_path_trace_result trace;
    if (actor->vehicle_index == NONE && actor_choose_evasion_direction(heading, actor_index, distance, &side, vertical_distance, &is_over_drop, &trace))
    {
        point2f dive_direction;
        switch (side)
        {
        case 0:
            dive_direction.x = 0.0f - heading->y;
            dive_direction.y = heading->x;
            break;
        case 1:
            dive_direction.x = heading->y;
            dive_direction.y = 0.0f - heading->x;
            break;
        case 2:
            dive_direction.x = heading->x;
            dive_direction.y = heading->y;
            break;
        case 3:
            dive_direction.x = heading->x;
            dive_direction.y = heading->y;
            break;
        default:
            __assume(0);
        }
        real axis_values[4];
        /* The dive direction measured along the actor's left, right, front and back. The array is used again
           below for the direction the animation faces. */
        vector2f left;
        left.i = 0.0f - actor->forward.j;
        left.j = actor->forward.i;
        real facing_i = actor->forward.i;
        real facing_j = actor->forward.j;
        axis_values[2] = facing_i * dive_direction.x + facing_j * dive_direction.y;
        axis_values[0] = left.i * dive_direction.x + left.j * dive_direction.y;
        axis_values[3] = 0.0f - axis_values[2];
        axis_values[1] = 0.0f - axis_values[0];
        long best_animation = NONE;
        short best_axis = NONE;
        real best_score = -0.5f;
        s_actor_dive_animation *entry = g_actor_dive_animation_table;
        do
        {
            real const &bias = entry->score_bias;
            short const &axis = entry->axis;
            long const &identifier = entry->action_name;
            if (axis_values[axis] + bias > best_score && actor_can_play_animation(actor_index, identifier))
            {
                best_axis = axis;
                best_animation = identifier;
                best_score = axis_values[best_axis] + bias;
            }
            entry++;
        }
        while (entry->action_name != NONE);
        if (best_animation != NONE)
        {
            switch (best_axis)
            {
            case 0:
                axis_values[0] = dive_direction.y;
                axis_values[1] = 0.0f - dive_direction.x;
                break;
            case 1:
                axis_values[0] = 0.0f - dive_direction.y;
                axis_values[1] = dive_direction.x;
                break;
            case 2:
                axis_values[0] = dive_direction.x;
                axis_values[1] = dive_direction.y;
                break;
            case 3:
                axis_values[0] = dive_direction.x;
                axis_values[1] = dive_direction.y;
                break;
            }
            result = actor_request_animation(actor_index, best_animation, (long const *)axis_values);
        }
    }
    return result;
}
#pragma inline_depth(255)
