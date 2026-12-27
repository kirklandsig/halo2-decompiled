// Supplies the inputs that the properties of particle systems vary with: ages, random numbers, the scales of
// the effect, the view and the game time.

#include <stddef.h>
#include "base_definitions.h"
#include "frame_storage.h"
#include "effects.h"
#include "vector_products.h"
#include "particle_property_inputs.h"
#include "particle_records.h"

// @flags /O2 /arch:SSE /Gr

#define k_particle_seed_scale (1.f / 65535.f)
#define k_particle_location_random_scale (1.f / 255.f)

// Scales a nonzero vector to unit length in place and returns its address. A zero vector stays zero.
// Keep the inline declaration for the original compiler at both camera projections.
inline vector3f *vector3f_normalize_in_place(vector3f *vector);

// Both functions below wrap a number of turns to the range from 0 to 1.
PRIVATE __forceinline real particle_wrap_view_phase(real phase)
{
	real wrapped_phase = phase - (real)real_truncate(phase);
	if (wrapped_phase < 0.f)
		wrapped_phase += 1.f;
	return wrapped_phase;
}

// Returns the fractional turn of the stored rotation. Negative turns wrap into the same range.
PRIVATE __forceinline real particle_wrap_rotation(real const *rotation)
{
	long whole_turns = real_truncate(*rotation);
	real wrapped_rotation = *rotation - (real)whole_turns;
	if (wrapped_rotation < 0.f)
		wrapped_rotation += 1.f;
	return wrapped_rotation;
}

// Returns the value of one input (e_particle_input), or zero if the particle, system or location that it comes from
// is missing. For an effect scale the caller must supply a system. The two rotations relative to the view also give
// zero without a location, although they are worked out from the camera and the particle alone.
PRIVATE __forceinline real particle_evaluate_input(long input_index, s_particle_system_datum *system_data,
	s_particle_location_datum const *location_data, s_particle_datum const *particle_data)
{
	real result = 0.f;
	// The particle, system and location pointers are copied to match the original's code.
	s_particle_datum const *particle = particle_data;
	s_particle_system_datum *system = system_data;
	s_particle_location_datum const *location = location_data;
	switch (input_index)
	{
	// A particle remembers the system's age at birth and has four seeds of its own.
	case _particle_input_age:
		if (particle)
			result = particle->normalized_age;
		break;
	case _particle_input_system_age_at_birth:
		if (particle)
			result = particle->system_age_at_birth;
		break;
	case _particle_input_random_0:
	case _particle_input_random_1:
		if (particle)
		{
			long seed_index = input_index - _particle_input_random_0;
			word seed = particle->random_seeds[seed_index];
			result = seed * k_particle_seed_scale;
		}
		break;
	// The last pair of seeds follows the first pair in memory, but their input numbers are separate.
	case _particle_input_random_2:
	case _particle_input_random_3:
		if (particle)
		{
			long seed_index = input_index - (_particle_input_random_2 - 2);
			word seed = particle->random_seeds[seed_index];
			result = seed * k_particle_seed_scale;
		}
		break;

	// These values are shared across particles at the location.
	case _particle_input_system_age:
		if (system)
			result = system->normalized_age;
		break;
	case _particle_input_system_random_0:
	case _particle_input_system_random_1:
		if (system)
		{
			/* The two consecutive input numbers select system->random[0] and system->random[1]. The system read as an
			   array of reals, to match the original's code. The index counts from the start of the system. */
			real const *values = (real const *)system;
			long value_index = input_index + (long)(offsetof(s_particle_system_datum, random) / sizeof(real)) -
				_particle_input_system_random_0;
			result = values[value_index];
		}
		break;
	case _particle_input_distance_fade:
		if (location)
			result = location->distance_fade;
		break;
	case _particle_input_game_time:
		{
			s_game_time_globals *time_globals = g_game_time_globals;
			long ticks = time_globals->game_time;
			real seconds_per_tick = time_globals->seconds_per_tick;
			result = (real)ticks * seconds_per_tick;
		}
		break;

	// Only systems attached to an effect can inherit its scales.
	case _particle_input_effect_scale_a:
		{
			long effect_index = system->effect_index;
			if (effect_index != NONE)
			{
				s_effect_datum *effects = (s_effect_datum *)g_effects->data;
				s_effect_datum *effect = &effects[effect_index & k_record_pool_index_mask];
				result = effect->scale_a;
			}
			else
				return 0.f;
		}
		break;
	case _particle_input_effect_scale_b:
		{
			long effect_index = system->effect_index;
			if (effect_index != NONE)
			{
				s_effect_datum *effects = (s_effect_datum *)g_effects->data;
				s_effect_datum *effect = &effects[effect_index & k_record_pool_index_mask];
				result = effect->scale_b;
			}
			else
				return 0.f;
		}
		break;

	case _particle_input_rotation:
		if (particle)
			result = particle_wrap_rotation(&particle->rotation_phase);
		break;
	case _particle_input_rotation_along_view: // the rotation, scaled by the cosine between the view and the particle
		if (particle && location)
		{
			vector3f view_direction;
			point3f const *position = &particle->position;
			view_direction.i = position->x - g_frame_storage.camera.position.x;
			view_direction.j = position->y - g_frame_storage.camera.position.y;
			view_direction.k = position->z - g_frame_storage.camera.position.z;
			vector3f_normalize_in_place(&view_direction);
			result = particle_wrap_view_phase(dot3f(&view_direction, &g_frame_storage.camera.forward) * particle->rotation_phase);
		}
		break;
	case _particle_input_rotation_across_view: // the same with the camera's left axis
		if (particle && location)
		{
			vector3f view_direction;
			vector3f camera_left;
			point3f const *position = &particle->position;
			view_direction.i = position->x - g_frame_storage.camera.position.x;
			view_direction.j = position->y - g_frame_storage.camera.position.y;
			view_direction.k = position->z - g_frame_storage.camera.position.z;
			cross3f(&g_frame_storage.camera.up, &g_frame_storage.camera.forward, &camera_left);
			vector3f_normalize_in_place(&view_direction);
			// Keep the dot product in k, j, i order for the original rounding.
			result = particle_wrap_view_phase((camera_left.k * view_direction.k + camera_left.j * view_direction.j +
				camera_left.i * view_direction.i) * particle->rotation_phase);
		}
		break;
	case _particle_input_location_random: // a new location draws 0 to 254
		if (location)
			result = location->random * k_particle_location_random_scale;
		break;
	}
	return result;
}

// Returns one input of the particle properties.
// @retail 0x248df0
real particle_get_property_input(long input_index, s_particle_system_datum *system,
	s_particle_location_datum *location, s_particle_datum const *particle)
{
	return particle_evaluate_input(input_index, system, location, particle);
}
