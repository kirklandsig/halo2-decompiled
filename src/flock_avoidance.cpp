// @flags /O2 /arch:SSE /Gr
/* How the members of a flock keep away from players and from the place of a recent disturbance, such as an
   explosion or the death of a member. */

#include "base_definitions.h"
#include "player_datum.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include "flock_avoidance.h"
#include "simulation_entity_create.h"
#include "render_light_setup.h"

#define k_vector_normalize_epsilon 0.0001f
#define k_flock_default_avoidance_radius 3.0f

/* A flock, as read here. nearby_player_mask has a bit for each player near the flock's volume. */
struct s_flock_avoidance_state
{
	byte unknown00[0x12];
	short nearby_player_mask;
	point3f disturbance_position;
	real disturbance_strength;
	short disturbance_ticks;
};

/* The flock definition sets the speed range, avoidance radius and steering weight. */
struct s_flock_avoidance_settings
{
	byte unknown00[0x54];
	real minimum_speed;
	real maximum_speed;
	byte unknown5c[0x10];
	real proximity_radius;
	real avoidance_weight;
};

// Add the j and k squares first here. The shared normalizers group them differently.
__forceinline real vector3f_magnitude(vector3f const *vector)
{
	return (real)sqrt(vector->i * vector->i + (vector->j * vector->j + vector->k * vector->k));
}

// Normalizes a vector and returns its former length. One shorter than 0.0001 stays as it is and gives 0.
__forceinline real vector3f_normalize_with_length(vector3f *vector)
{
	real length = vector3f_magnitude(vector);
	if (!(fabs(length) < k_vector_normalize_epsilon))
		vector3f_scale(vector, 1.0f / length, vector);
	else
		length = 0.0f;
	return length;
}

// The order of the factors matches the original's code.
__forceinline void vector3f_accumulate_scaled(vector3f *sum, real scale, vector3f const *vector)
{
	sum->i = scale * vector->i + sum->i;
	sum->j = vector->j * scale + sum->j;
	sum->k = vector->k * scale + sum->k;
}

// Combines directions away from players and a disturbance. The strongest force sets strength,
// scales the combined direction by that force times avoidance_weight and sets speed up to maximum_speed.
// Without a positive force, direction is zero and strength and speed stay unchanged.
// @retail 0x294050
void flock_compute_avoidance(s_flock_avoidance_state const *flock, s_flock_avoidance_settings const *definition,
	point3f const *member_position, vector3f *direction, real *strength, real *speed)
{
	*direction = *g_real_math_zero_vector3d;
	real strongest_force = 0.0f;

	// Player influence fades from full at one radius to zero at two.
	real avoidance_radius = k_flock_default_avoidance_radius;
	if (definition->proximity_radius > 0.0f)
		avoidance_radius = definition->proximity_radius;

	// A positive mask enables all players. Bit 15 makes the signed mask negative and skips them all.
	if (flock->nearby_player_mask > 0)
	{
		s_record_pool_iterator player_iterator;
		player_iterator.data = g_player_records;
		player_iterator.index = NONE;
		byte *player;
		while ((player = data_iterator_next_inlined(&player_iterator)) != NULL)
		{
			long player_object_index = ((s_player_datum *)player)->unit_index;
			if (player_object_index != NONE)
			{
				point3f player_position;
				object_get_world_position(player_object_index, &player_position);
				vector3f player_offset;
				vector3d_from_points3d(member_position, &player_position, &player_offset);
				real player_distance = vector3f_normalize_with_length(&player_offset);
				real player_force;
				if (avoidance_radius > player_distance)
					player_force = 1.0f;
				else if (avoidance_radius * 2.0f > player_distance)
					player_force = (avoidance_radius * 2.0f - player_distance) / avoidance_radius;
				else
					continue;
				if (player_force > 0.0f)
				{
					vector3f_accumulate_scaled(direction, 0.0f - player_force, &player_offset);
					if (player_force > strongest_force)
						strongest_force = player_force;
				}
			}
		}
	}

	// A member's death sets the scale to 1. An explosion doubles both the radius and the force.
	if (flock->disturbance_ticks > 0)
	{
		vector3f disturbance_offset;
		vector3d_from_points3d(member_position, &flock->disturbance_position, &disturbance_offset);
		real disturbance_distance = vector3f_normalize_get_length(&disturbance_offset);
		real disturbance_radius = flock->disturbance_strength * avoidance_radius;
		real disturbance_force = 0.0f;
		if (disturbance_radius > disturbance_distance)
			disturbance_force = 1.0f;
		else if (disturbance_radius * 2.0f > disturbance_distance)
			disturbance_force = (disturbance_radius * 2.0f - disturbance_distance) / disturbance_radius;
		if (disturbance_force > 0.0f)
		{
			disturbance_force = flock->disturbance_strength * disturbance_force;
			vector3f_accumulate_scaled(direction, 0.0f - disturbance_force, &disturbance_offset);
			if (disturbance_force > strongest_force)
				strongest_force = disturbance_force;
		}
	}

	// Limit speed to the configured range even when the steering force exceeds one.
	if (strongest_force > 0.0f)
	{
		vector3f_normalize_get_length(direction);
		real direction_scale = definition->avoidance_weight * strongest_force;
		direction->i *= direction_scale;
		direction->j *= direction_scale;
		direction->k *= direction_scale;
		*strength = strongest_force;
		real speed_fraction = strongest_force > 1.0f ? 1.0f : strongest_force;
		*speed = (definition->maximum_speed - definition->minimum_speed) * speed_fraction + definition->minimum_speed;
	}
}
