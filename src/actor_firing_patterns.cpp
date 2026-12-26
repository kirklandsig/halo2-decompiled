// @flags /O2 /Ob1 /arch:SSE /Gr
/* The parts of an actor's shooting that depend on its weapon: when a special attack is allowed, how long
   the actor waits before and between bursts, the firing pattern blended for the moment, and the direction
   of a shot. Also the check of a grenade's target. actor_firing_update.cpp runs the states of a burst. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "actor_path_movement.h"
#include "real_math_types.h"
#include "slot_handler.h"
#include "props.h"
#include "vector_products.h"

#include "actor_firing_patterns.h"
#include "vocalization_selection.h"
#include "actor_props.h"
#include "actor_unit_management.h"
#include "game_difficulty_table.h"
#include "multiplayer_score_tracking.h"
#include "creature_object_type.h"
#include "unit_object_type.h"
#include "character_tag_accessors.h"
#include "actor_targeting.h"
#include "render_light_setup.h"
#include "vector_angle_and_perpendicular.h"
#include "collision_queries.h"

struct s_combat_prop_view
{
	short threat_level;
};

// Type 2 requires no current firing target, a tracked threat level of at least 4 and at least
// 2.5 seconds on low_threat_ticks.
PRIVATE __forceinline bool actor_can_use_delayed_special(s_actor_moving *actor)
{
    bool result = false;
    s_combat_prop_view *view;
    result = actor->target_type == 0 && actor->prop_ref_index != NONE &&
        (view = (s_combat_prop_view *)prop_view_get_by_index(actor->prop_ref_index)) != 0 && view->threat_level >= 4 &&
        (real)actor->low_threat_ticks * g_game_time_globals->seconds_per_tick >= 2.5f;
    return result;
}

// Types 1 and 3 require a prop as the firing target and a threat level of at least 6 for the actor's
// tracked prop. Type 3 also requires a gunner. Type 2 uses actor_can_use_delayed_special.
// @retail 0x1fdbf0
bool actor_can_attempt_special_fire(long actor_index, short type)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	s_combat_prop_view *view;

	switch (type)
	{
	case 1:
		result = actor->target_type == 1 && actor->prop_ref_index != NONE &&
			(view = (s_combat_prop_view *)prop_view_get_by_index(actor->prop_ref_index)) != 0 && view->threat_level >= 6;
		break;
	case 2:
		result = actor_can_use_delayed_special(actor);
		break;
	case 3:
		result = actor->target_type == 1 && actor->prop_ref_index != NONE &&
			(view = (s_combat_prop_view *)prop_view_get_by_index(actor->prop_ref_index)) != 0 && view->threat_level >= 6 &&
			actor->is_gunner;
		break;
	}
	return result;
}

// Tells whether the actor has a target and is in the middle of a burst (firing state 2).
// @retail 0x1fdd90
bool actor_is_firing_at_target(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->target_type > 0)
		result = actor->firing_state == 2;
	return result;
}

struct s_equipped_weapon_tag;

// Returns the definition of the current weapon or null if the actor has no weapon.
// @retail 0x1fe0e0
s_equipped_weapon_tag *actor_lookup_equipped_weapon_tag(long actor_index)
{
	s_equipped_weapon_tag *result = 0;
	long weapon_index = actor_find_active_weapon(actor_index);

	if (weapon_index != NONE)
	{
		s_moving_object *weapon = moving_object_get(weapon_index);

		result = (s_equipped_weapon_tag *)g_tag_instances[weapon->tag_index & 0xffff].bytes;
	}
	return result;
}

/* The weapon settings' range of seconds to wait before the first burst. */
struct s_combat_delay
{
	byte unknown00[0x48];
	real delay_lower;
	real delay_upper;
};

// Scales a random first-burst delay by difficulty row 13. Forced fire or a target prop in perception
// state 3 or higher skips the wait and returns false. Missing delay settings alone give zero ticks
// but still return true.
// @retail 0x1fee20
bool actor_start_initial_fire_delay(long actor_index, s_combat_delay const *delay)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool engaged = actor->is_fire_forced;

	if (actor->target_type == 1 && prop_node_get(actor->target_prop_ref_index)->state >= 3)
		engaged = true;
	if (!engaged && delay)
	{
		real seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, delay->delay_lower, delay->delay_upper);

		seconds *= game_lookup_difficulty_modifier(g_current_game->game_type == _game_state_campaign ? g_current_game->difficulty : 1, 13);
		actor->firing_state_ticks = (short)real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
	}
	else
	{
		actor->firing_state_ticks = 0;
	}

	return !engaged;
}

/* The wait between bursts, in seconds, in a firing pattern (s_combat_blend_values). */
struct s_combat_wait_range
{
	byte unknown00[0x28];
	real lower;
	real upper;
};

// Sets the wait until the next burst: a random time from the range, times the difficulty modifier of the
// team.
// @retail 0x1fed70
void actor_set_recovery_time(long actor_index, s_combat_wait_range const *range)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	double upper = range->upper;
	double lower = range->lower;
	real seconds = (real)(lower + (upper - lower) * slot_random());
	seconds *= game_get_allegiance_modifier(14, ((s_actor_view *)actor)->team);
	actor->firing_state_ticks = (short)real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

struct s_aim_definition
{
	byte unknown00[0x1ec];
	dword flags;
};

// Gets the direction the actor's weapon points in: the aim of its unit, or for a gunner that of the object
// that holds the weapon, within the limits of its aim. A vehicle whose definition has flag bit 8 points
// along its facing instead.
// @retail 0x1fe120
void actor_resolve_aim_direction(long actor_index, vector3f *direction)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	long object_index = actor->unit_index;
	if (actor->is_gunner)
	{
		if (actor->weapon_holder_index != NONE)
		{
			object_index = actor->weapon_holder_index;
			s_object_header_view *header = object_header_get(actor->weapon_holder_index);
			if (header->type == _object_kind_vehicle)
			{
				s_moving_object *object = (s_moving_object *)header->object;
				s_aim_definition *definition = (s_aim_definition *)g_tag_instances[object->tag_index & 0xffff].bytes;
				if ((bool)((definition->flags >> 8) & 1))
				{
					object_get_facing_vector(actor->weapon_holder_index, direction);
					return;
				}
			}
		}
	}
	*direction = ((s_unit_record *)object_header_get(object_index)->object)->aim_direction;
	unit_clamp_aim_direction(object_index, direction, false);
}

/* A firing pattern: how fast a weapon fires, how the aim follows and leads the target, where a burst starts
   beside the target and how it returns, the times of a burst and of the wait after it, and the error of the
   shots. */
struct s_combat_blend_values
{
	real firing_rate;
	real tracking_fraction;
	real lead_fraction;
	real origin_radius;
	real origin_angle;
	real minimum_return_length;
	real maximum_return_length;
	real return_angle;
	real minimum_burst_time;
	real maximum_burst_time;
	real minimum_separation_time;
	real maximum_separation_time;
	real damage_scale;
	real projectile_error;
	real angular_velocity;
	real maximum_error_angle;
};

struct s_combat_blend_block
{
	byte unknown00[8];
	long count;
	s_combat_blend_values *values;
};

// Gives the firing pattern for the current weapon. With two or more patterns the first two are blended,
// from the first at blend 0 to the second at 1. False when the character has no pattern for the weapon.
// @retail 0x1fe1e0
bool actor_blend_firing_patterns(long actor_index, real blend, s_combat_blend_values *out)
{
	bool result = false;
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		s_combat_blend_block *block = (s_combat_blend_block *)actor_get_character_firing_pattern_settings(actor_index, moving_object_get(weapon_index)->tag_index);
		if (block && block->count > 0)
		{
			s_combat_blend_values const *lower = &block->values[0];
			result = true;
			if (block->count < 2)
				*out = *lower;
			else
			{
				s_combat_blend_values const *upper = &block->values[1];
				/* Written this way to match the original's code. */
				real blended_rate = *(real const volatile *)&upper->firing_rate;
				blended_rate *= blend;
				blended_rate += lower->firing_rate * (1.0f - blend);
				out->firing_rate = blended_rate;
				out->tracking_fraction = lower->tracking_fraction * (1.0f - blend) + upper->tracking_fraction * blend;
				out->lead_fraction = lower->lead_fraction * (1.0f - blend) + upper->lead_fraction * blend;
				out->origin_radius = lower->origin_radius * (1.0f - blend) + upper->origin_radius * blend;
				out->origin_angle = lower->origin_angle * (1.0f - blend) + upper->origin_angle * blend;
				out->minimum_return_length = lower->minimum_return_length * (1.0f - blend) + upper->minimum_return_length * blend;
				out->maximum_return_length = lower->maximum_return_length * (1.0f - blend) + upper->maximum_return_length * blend;
				out->return_angle = lower->return_angle * (1.0f - blend) + upper->return_angle * blend;
				out->minimum_burst_time = lower->minimum_burst_time * (1.0f - blend) + upper->minimum_burst_time * blend;
				out->maximum_burst_time = lower->maximum_burst_time * (1.0f - blend) + upper->maximum_burst_time * blend;
				out->minimum_separation_time = lower->minimum_separation_time * (1.0f - blend) + upper->minimum_separation_time * blend;
				out->maximum_separation_time = lower->maximum_separation_time * (1.0f - blend) + upper->maximum_separation_time * blend;
				out->damage_scale = lower->damage_scale * (1.0f - blend) + upper->damage_scale * blend;
				out->projectile_error = lower->projectile_error * (1.0f - blend) + upper->projectile_error * blend;
				out->angular_velocity = lower->angular_velocity * (1.0f - blend) + upper->angular_velocity * blend;
				out->maximum_error_angle = lower->maximum_error_angle * (1.0f - blend) + upper->maximum_error_angle * blend;
			}
		}
	}
	return result;
}

// Tells whether the target is worth special attack type 3: any target in a vehicle, never a player on foot,
// and any other only when at least three enemies are within 6 units of it.
PRIVATE __forceinline bool actor_has_special_fire_target(long actor_index)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *node = prop_node_get(actor->target_prop_ref_index);
	s_actor_object_observation *state = prop_state_get_from_ref((s_prop_datum *)node);
	if (state->vehicle_index != NONE)
		return true;
	byte *prop = g_props->data + (node->prop_index & 0xffff) * 0xc4;
	if (prop[0x25])
		return false;
	short count = 0;
	actor_is_blast_area_safe(actor_index, &state->position, 6.0f, 0.0f, &count);
	result = count >= 3;
	return result;
}

// Tests the target once more before a special attack is used; only type 3 has a condition.
// @retail 0x1fdce0
bool actor_can_commit_special_fire(long actor_index, short type)
{
	bool result = true;
	if (type == 3)
	{
		result = actor_has_special_fire_target(actor_index);
	}
	return result;
}

// Moves the target of the pending grenade throw, unless the actor has no grenade settings or an ally would
// be in the blast.
// @retail 0x1fef40
bool actor_try_set_grenade_target(s_path_node_position const *target, long actor_index)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_character_grenade_settings *ranges = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
	point3f point;
	if (target->output_index != NONE)
	{
		if (!path_node_point_to_world(target->output_index, &target->point, &point))
			point = target->point;
	}
	else
	{
		point = target->point;
	}
	if (ranges && actor_is_blast_area_safe(actor_index, &point, ranges->enemy_radius, ranges->friend_radius, NULL))
	{
		actor->planned_destination = *target;
		result = true;
	}
	return result;
}

// State 2 aims along the ballistic trajectory or directly at the aim point, within 30 degrees of the
// weapon's aim. It reports spread and target object (NONE if unperceived), and speed only for ballistic
// shots. State 4 also succeeds but sets only the optional object output to NONE.
// @retail 0x1fddd0
bool actor_get_shot_aim(long actor_index, point3f const *origin, vector3f *direction,
    real *out_speed, real *out_spread, long *out_object)
{
    s_actor_view *actor = (s_actor_view *)actor_moving_get(actor_index);
    long object_index = NONE;
    bool result = false;
    short state = actor->firing_state;
    if (state == 4)
        result = true;
    else if (state == 2)
    {
        result = true;
        if (actor->target_type == 1 && actor->target_prop_ref_index != NONE)
        {
            s_prop_node_view *node = prop_node_get(actor->target_prop_ref_index);
            if (node->state >= 1)
                object_index = *(long *)((byte *)node + 0x20);
        }
        if (((byte *)actor)[0x7a8])
        {
            *direction = actor->launch_direction;
            if (out_speed)
                *out_speed = actor->projectile_speed;
        }
        else
        {
            point3f *target = (point3f *)((byte *)actor + 0x79c);
            direction->i = target->x - origin->x;
            direction->j = target->y - origin->y;
            direction->k = target->z - origin->z;
            vector3f_normalize_get_length(direction);
        }
        vector3f forward;
        actor_resolve_aim_direction(actor_index, &forward);
        real dot = direction->k * forward.k;
        dot += direction->j * forward.j;
        dot += direction->i * forward.i;
        if (dot < 0.8660253882408142f)
        {
            vector3f axis;
            bool valid = true;
            cross3f(&forward, direction, &axis);
            if (vector3f_normalize_get_length(&axis) == 0.0f)
            {
                vector3f_get_any_perpendicular(&forward, &axis);
                if (vector3f_normalize_get_length(&axis) == 0.0f)
                    valid = false;
            }
            *direction = forward;
            if (valid)
            {
                /* the forward vector turned 30 degrees about the axis, toward the wanted direction */
                real axis_i = axis.i;
                real along_axis = (direction->k * axis.k + direction->j * axis.j + direction->i * axis_i) * 0.1339746117591858f;
                real cross_i = direction->j * axis.k - direction->k * axis.j;
                real cross_j = direction->k * axis_i - direction->i * axis.k;
                real cross_k = direction->i * axis.j - direction->j * axis_i;
                direction->i = along_axis * axis_i + direction->i * 0.8660253882408142f - cross_i * 0.5f;
                direction->j = direction->j * 0.8660253882408142f + along_axis * axis.j - cross_j * 0.5f;
                direction->k = direction->k * 0.8660253882408142f + along_axis * axis.k - cross_k * 0.5f;
            }
        }
        *out_spread = actor->projectile_error;
    }
    if (out_object)
        *out_object = object_index;
    return result;
}

#include "slot_handler.h"
#include <math.h>
struct s_collision_test_result;
struct s_point_collision
{
    long type;
    real fraction;
    byte field_8[0x24 - 8];
    short material;
    byte field_26[0x5c - 0x26];
};

// Picks a point 1.5 units higher and a random horizontal direction for the given distance. If the rise
// is blocked, the trace starts at the original height but still aims at the raised destination. A hit
// shortens horizontal travel by 0.1 units from the hit and keeps the trace's starting height.
// @retail 0x1fe410
void actor_scatter_aim_point(point3f *point, real distance)
{
    point3f start;
    start.x = g_real_math_up3d->i * 1.5f + point->x;
    start.y = g_real_math_up3d->j * 1.5f + point->y;
    start.z = g_real_math_up3d->k * 1.5f + point->z;
    real angle = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -3.1415927410125732f, 3.1415927410125732f);
    vector3f radial;
    radial.i = (real)cos(angle);
    radial.j = (real)sin(angle);
    radial.k = 0.0f;
    point3f destination;
    destination.x = radial.i * distance + start.x;
    destination.y = radial.j * distance + start.y;
    destination.z = radial.k * distance + start.z;
    vector3f direction;
    vector3d_from_points3d(point, &start, &direction);
    s_point_collision collision;
    collision.material = NONE;
    if (collision_trace_line(k_collision_ai_sight_any_hit_mask, point, &direction, NONE, NONE,
        (s_collision_test_result *)&collision))
        start = *point;
    vector3d_from_points3d(&start, &destination, &direction);
    if (collision_trace_line(k_collision_ai_sight_mask, &start, &direction, NONE, NONE,
        (s_collision_test_result *)&collision))
    {
        distance = collision.fraction * distance - 0.1f;
        if (distance < 0.0f) distance = 0.0f;
        destination.x = radial.i * distance + start.x;
        destination.y = radial.j * distance + start.y;
        destination.z = radial.k * distance + start.z;
    }
    *point = destination;
}
