// @flags /O2 /arch:SSE /Gr
/* The aim of a burst: how long an actor fires, how far beside its target the fire starts, and how the aim
   then moves until the burst ends. */

#include "angles.h"
#include "character_tag_accessors.h"
#include "actor_datum.h"
#include "props.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "path_point_positions.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
#include "actor_burst_aim.h"
#include "actor_firing_patterns.h"
#include "x87_round.h"
#include "path_node_bindings.h"

enum { k_reverse_burst_side_flag = 0x8000 };

#define k_burst_duration_limit_scale 1.5f
#define k_return_angle_limit_scale 2.0f

/* Sets up a burst. Chooses its barrel, duration, damage scale and spread, then a random side of the target
   where the aim starts. Stores the starting offset and the aim step per tick.
   If the actor does not see its target prop (a known object or swarm), scatter can shift the target point
   before these offsets apply. */
// @retail 0x1fe620
void actor_prepare_burst_aim(
	long actor_index, s_firing_pattern const *pattern, s_character_weapon_settings const *weapon_settings)
{
	// This second pointer to the settings stands to match the original's code.
	s_character_weapon_settings const *settings = weapon_settings;
	s_actor_combat_view *actor = (s_actor_combat_view *)actor_get(actor_index);
	bool scatter = false;

	// Recheck the special shot before committing to a barrel for the whole burst.
	if (actor->special_second_barrel && !actor_can_commit_special_fire(actor_index, settings->special_type))
		actor->special_second_barrel = false;
	actor->second_barrel = actor->special_second_barrel;
	actor->special_second_barrel = false;

	real seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
		pattern->minimum_burst_time, pattern->maximum_burst_time);
	actor->firing_state_ticks = (short)real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
	actor->burst_start_time = g_game_time_globals->game_time;
	actor->has_moved_during_burst = actor->is_moving;

	// A special shot can change both damage and spread. A zero special scale leaves the pattern scale alone.
	// A zero outgoing scale leaves the damage unscaled.
	actor->projectile_error = pattern->projectile_error;
	actor->outgoing_damage_scale = 0.0f;
	if (pattern->damage_scale > 0.0f)
		actor->outgoing_damage_scale = pattern->damage_scale;
	if (actor->second_barrel || actor->special_pending)
	{
		if (settings->special_damage_scale > 0.0f)
			actor->outgoing_damage_scale *= settings->special_damage_scale;
		actor->projectile_error += settings->special_projectile_error;
	}

	if (settings->scatter_distance > 0.0f && actor->target_type == k_actor_target_prop)
	{
		s_prop_node_view *node = prop_node_get(actor->target.target_prop_ref_index);

		scatter = node->state < _prop_perceived || !node->visual_detection_level;
	}

	// Resolve a moving node before adding any scatter in world space.
	s_path_node_position const *aim = &actor->aim_position;
	{
		point3f target;
		if (aim->binding_index != NONE)
		{
			if (!path_node_point_to_world(aim->binding_index, &aim->point, &target))
				target = aim->point;
		}
		else
		{
			target = aim->point;
		}
		if (scatter)
			actor_scatter_aim_point(&target, settings->scatter_distance);

		// Build a sideways axis perpendicular to the line of sight.
		vector3f direction;
		vector3f up;
		vector3f side;
		vector3d_from_points3d(&actor->head_position, &target, &direction);
		vector3f_assign(&up, 0.0f, 0.0f, 1.0f);
		cross3f(&direction, &up, &side);
		normalize3d(&side);
		real distance = (real)sqrt(direction.j * direction.j + direction.k * direction.k + direction.i * direction.i);
		actor->burst_distance = distance;

		// Choose the starting side and tilt the return sweep relative to it.
		if ((random_next(&g_random_seeds->deterministic_seed) & k_reverse_burst_side_flag) > 0)
			vector3f_negate_inline(&side, &side);
		real origin_angle_bound = pattern->origin_angle;
		real length_low = pattern->minimum_return_length;
		real length_high = pattern->maximum_return_length;
		real return_angle_bound = pattern->return_angle;
		real radius = pattern->origin_radius;
		real angular_velocity = pattern->angular_velocity;
		real origin_angle = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -origin_angle_bound, origin_angle_bound);
		real return_angle = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -return_angle_bound, return_angle_bound) + origin_angle;
		real length = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, length_low, length_high);

		// The maximum error angle limits the starting radius. Twice that angle limits the return length.
		if (radius > 0.0f && distance > 0.0f && (real)atan2(radius, distance) > pattern->maximum_error_angle)
			radius = (real)tan(pattern->maximum_error_angle) * distance;
		if (length > 0.0f && distance > 0.0f &&
			(real)atan2(length, distance) > pattern->maximum_error_angle * k_return_angle_limit_scale)
			length = (real)tan(pattern->maximum_error_angle * k_return_angle_limit_scale) * distance;

		/* Find how far the aim can move during the burst at the pattern's angular velocity. Use up to
		   45 degrees of turn and the original target distance. A starting radius beyond that reach
		   extends the burst in proportion, up to 1.5 times. If the radius exceeds 1.5 times the reach,
		   shrink it to that limit and shrink the return length by the same factor. */
		if (actor->firing_state_ticks > 0 && angular_velocity > 0.0f)
		{
			real ticks = (real)actor->firing_state_ticks;
			real angle = g_game_time_globals->seconds_per_tick * ticks * angular_velocity;

			if (angle > k_quarter_pi)
				angle = k_quarter_pi;
			real limit = (real)tan(angle) * actor->target_distance;
			if (radius > limit)
			{
				if (limit * k_burst_duration_limit_scale > radius)
				{
					actor->firing_state_ticks = (short)real_to_long((radius / limit) * ticks);
				}
				else
				{
					real longest = limit * k_burst_duration_limit_scale;

					actor->firing_state_ticks = (short)real_to_long(ticks * k_burst_duration_limit_scale);
					length = longest / radius * length;
					radius = longest;
				}
			}
		}

		// Convert the two angles into a starting offset and a step per tick.
		real origin_cosine = (real)cos(origin_angle);
		real origin_sine = (real)sin(origin_angle);
		real return_cosine = (real)cos(return_angle);
		real return_sine = (real)sin(return_angle);
		vector3f offset;
		vector3f step;
		offset.i = (side.i * origin_cosine + up.i * origin_sine) * radius;
		offset.j = (side.j * origin_cosine + up.j * origin_sine) * radius;
		offset.k = (side.k * origin_cosine + up.k * origin_sine) * radius;
		step.i = -((side.i * return_cosine + up.i * return_sine) * length);
		step.j = -((side.j * return_cosine + up.j * return_sine) * length);
		step.k = -((side.k * return_cosine + up.k * return_sine) * length);
		if (actor->firing_state_ticks > 0)
			vector3f_scale(&step, 1.0f / (real)actor->firing_state_ticks, &step);

		// Scatter affects the point below. Firing rebuilds it from the original aim position even on the first tick.
		actor->aim_base = actor->aim_position;
		actor->aim_offset = offset;
		actor->aim_offset_step = step;
		vector3f_add(&actor->aim_offset, (vector3f const *)&target, (vector3f *)&actor->aim_point);
	}
}
