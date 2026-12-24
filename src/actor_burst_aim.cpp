// @flags /O2 /arch:SSE /Gr
/* The aim of a burst: how long an actor fires, how far beside its target the fire starts, and how the aim
   then moves until the burst ends. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "real_math_types.h"
#include "path_point_positions.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>

bool actor_can_commit_special_fire(long actor_index, short type);
void actor_scatter_aim_point(point3f *point, real distance);

static __forceinline long real_to_long(real value);

/* The part of an actor's record that its firing uses. */
struct s_burst_actor
{
	byte unknown000[0x22c];
	point3f origin;
	byte unknown238[0x5d0 - 0x238];
	bool is_moving;
	byte unknown5d1[0x700 - 0x5d1];
	short timer;
	byte unknown702[0x70c - 0x702];
	bool special_pending;
	bool second_barrel;
	bool special_second_barrel;
	byte unknown70f[0x714 - 0x70f];
	bool has_moved_during_burst;
	byte unknown715[3];
	long burst_start_time;
	real burst_distance;
	byte unknown720[2];
	short target_type;
	long prop_reference;
	byte unknown728[0x744 - 0x728];
	s_path_node_position aim_position;
	real target_distance;
	vector3f aim_direction;
	real aim_distance;
	s_path_node_position aim_base;
	point3f aim_point_base;
	vector3f aim_offset;
	vector3f aim_offset_step;
	point3f aim_point;
	byte unknown7a8[0x7bc - 0x7a8];
	real projectile_error;
	real damage_scale;
	byte unknown7c4[0x888 - 0x7c4];
};

/* A firing pattern. A burst starts origin_radius beside the target, tilted by up to origin_angle, and its aim
   moves back by return_length, tilted by up to return_angle more. duration is in seconds, angular_velocity in
   radians a second. maximum_error_angle limits how far off the target the burst starts, and twice that angle
   how far the aim moves. */
struct s_burst_pattern
{
	byte unknown00[0xc];
	real origin_radius;
	real origin_angle;
	real_bounds return_length;
	real return_angle;
	real_bounds duration;
	real_bounds separation;
	real damage_scale;
	real projectile_error;
	real angular_velocity;
	real maximum_error_angle;
};

/* The part of the character's weapon settings used here: the scatter against a target out of sight, and what
   a special shot changes. */
struct s_burst_weapon_entry
{
	byte unknown00[0x1c];
	real scatter_distance;
	byte unknown20[0x7a - 0x20];
	short special_type;
	byte unknown7c[0x84 - 0x7c];
	real special_damage_scale;
	real special_projectile_error;
};

/* Prepares a burst: draws its duration, the point beside the target where it starts and the step by which the
   aim moves each tick, and stores them in the actor. The burst starts on either side of the target at random.
   If the aim cannot make up for the start's distance in that time at the pattern's angular velocity, the
   burst lasts up to 1.5 times as long, and beyond that both distances shrink. Against a target out of sight
   the target point is scattered. */
// @retail 0x1fe620
void actor_prepare_burst_aim(long actor_index, byte const *pattern_data, byte const *entry_bytes)
{
	s_burst_pattern const *pattern = (s_burst_pattern const *)pattern_data;
	s_burst_weapon_entry const *entry = (s_burst_weapon_entry const *)entry_bytes;
	s_burst_actor *actor = (s_burst_actor *)actor_get(actor_index);
	bool scatter = false;

	if (actor->special_second_barrel && !actor_can_commit_special_fire(actor_index, entry->special_type))
		actor->special_second_barrel = false;
	actor->second_barrel = actor->special_second_barrel;
	actor->special_second_barrel = false;

	real seconds = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, pattern->duration.lo, pattern->duration.hi);
	actor->timer = (short)real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
	actor->burst_start_time = g_game_time_globals->game_time;
	actor->has_moved_during_burst = actor->is_moving;

	actor->projectile_error = pattern->projectile_error;
	actor->damage_scale = 0.0f;
	if (pattern->damage_scale > 0.0f)
		actor->damage_scale = pattern->damage_scale;
	if (actor->second_barrel || actor->special_pending)
	{
		if (entry->special_damage_scale > 0.0f)
			actor->damage_scale *= entry->special_damage_scale;
		actor->projectile_error += entry->special_projectile_error;
	}

	if (entry->scatter_distance > 0.0f && actor->target_type == 1)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_reference);

		scatter = node->state < 1 || !node->visibility;
	}

	s_path_node_position const *aim = &actor->aim_position;
	{
		point3f target;
		if (aim->output_index != NONE)
		{
			if (!path_node_point_to_world(aim->output_index, &aim->point, &target))
				target = aim->point;
		}
		else
		{
			target = aim->point;
		}
		if (scatter)
			actor_scatter_aim_point(&target, entry->scatter_distance);

		vector3f direction;
		vector3f up;
		vector3f side;
		vector3d_from_points3d(&actor->origin, &target, &direction);
		vector3f_assign(&up, 0.0f, 0.0f, 1.0f);
		cross3f(&direction, &up, &side);
		normalize3d(&side);
		real distance = (real)sqrt(direction.j * direction.j + direction.k * direction.k + direction.i * direction.i);
		actor->burst_distance = distance;

		if ((random_next(&g_random_seeds->deterministic_seed) & 0x8000) > 0)
			vector3f_negate_ab(&side, &side);
		real origin_angle_bound = pattern->origin_angle;
		real length_low = pattern->return_length.lo;
		real length_high = pattern->return_length.hi;
		real return_angle_bound = pattern->return_angle;
		real radius = pattern->origin_radius;
		real angular_velocity = pattern->angular_velocity;
		real origin_angle = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -origin_angle_bound, origin_angle_bound);
		real return_angle = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -return_angle_bound, return_angle_bound) + origin_angle;
		real length = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, length_low, length_high);

		if (radius > 0.0f && distance > 0.0f && (real)atan2(radius, distance) > pattern->maximum_error_angle)
			radius = (real)tan(pattern->maximum_error_angle) * distance;
		if (length > 0.0f && distance > 0.0f && (real)atan2(length, distance) > pattern->maximum_error_angle * 2.0f)
			length = (real)tan(pattern->maximum_error_angle * 2.0f) * distance;

		if (actor->timer > 0 && angular_velocity > 0.0f)
		{
			real ticks = (real)actor->timer;
			real angle = g_game_time_globals->rate * ticks * angular_velocity;

			if (angle > 0.7853981852531433f)
				angle = 0.7853981852531433f;
			real limit = (real)tan(angle) * actor->target_distance;
			if (radius > limit)
			{
				if (limit * 1.5f > radius)
				{
					actor->timer = (short)real_to_long((radius / limit) * ticks);
				}
				else
				{
					real longest = limit * 1.5f;

					actor->timer = (short)real_to_long(ticks * 1.5f);
					length = longest / radius * length;
					radius = longest;
				}
			}
		}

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
		if (actor->timer > 0)
			vector3f_scale(&step, 1.0f / (real)actor->timer, &step);

		actor->aim_base = actor->aim_position;
		actor->aim_offset = offset;
		actor->aim_offset_step = step;
		vector3f_add(&actor->aim_offset, (vector3f const *)&target, (vector3f *)&actor->aim_point);
	}
}
