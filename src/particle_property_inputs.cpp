// Supplies the inputs that the properties of particle systems vary with: ages, random numbers, the scales of
// the effect, the view and the game time.

#include "base_definitions.h"
#include "frame_storage.h"
#include "effects.h"
#include "vector_products.h"
#include "particle_property_inputs.h"
#include "record_pool.h"

// @flags /O2 /arch:SSE /Gr

// The part of a particle that the inputs read.
struct s_particle_input_state
{
	byte field_00[8];
	real normalized_age;
	real field_0c;
	real system_age_at_birth;
	word random_channels[4];
	point3f position;
	byte field_28[0x38 - 0x28];
	real rotation_phase;
};

inline vector3f *vector3f_normalize_in_place(vector3f *vector);

// Both functions below wrap a number of turns to the range from 0 to 1.
PRIVATE __forceinline real particle_wrap_view_phase(real phase)
{
	real wrapped_phase = phase - (real)real_truncate(phase);
	if (wrapped_phase < 0.f)
		wrapped_phase += 1.f;
	return wrapped_phase;
}

PRIVATE __forceinline real particle_wrap_rotation(real const *rotation)
{
	long whole_turns = real_truncate(*rotation);
	real wrapped_rotation = *rotation - (real)whole_turns;
	if (wrapped_rotation < 0.f)
		wrapped_rotation += 1.f;
	return wrapped_rotation;
}

// Inputs 0 to 3, 11, 14 and 15 come from the particle, 4 to 6, 9 and 10 from the system, 7 and 16 from the
// location and 8 from game time. Inputs 12 and 13 need both a particle and a location. Missing sources
// give zero except that 9 and 10 require a system and 8 requires the game clock.
/* Mask 0x107f0 selects system, location and time inputs (4 to 10 and 16), 0xf80f selects particle inputs (0 to 3 and 11 to 15) and 0x1ffff selects all 17. */
PRIVATE __forceinline real particle_evaluate_input(long input_index, void *system_data, void *location_data, void const *particle_data)
{
	real result = 0.f;
	s_particle_input_state const *particle = (s_particle_input_state const *)particle_data;
	s_particle_system_datum *system = (s_particle_system_datum *)system_data;
	s_particle_location_datum const *location = (s_particle_location_datum const *)location_data;
	switch (input_index)
	{
	case 0: // the particle's age, 0 to 1
		if (particle) result = particle->normalized_age;
		break;
	case 1: // the system's age when the particle was made
		if (particle) result = particle->system_age_at_birth;
		break;
	case 2: // four random numbers of the particle, 0 to 1: inputs 2, 3, 14 and 15
	case 3:
		if (particle)
		{
			long channel_index = input_index - 2;
			word channel = particle->random_channels[channel_index];
			result = channel * (1.f / 65535.f);
		}
		break;
	case 14:
	case 15:
		if (particle)
		{
			long channel_index = input_index - 12;
			word channel = particle->random_channels[channel_index];
			result = channel * (1.f / 65535.f);
		}
		break;
	case 4: // the system's age, 0 to 1
		if (system) result = system->normalized_age;
		break;
	case 5: // the system's two random numbers
	case 6:
		if (system)
		{
			real const *values = (real const *)system;
			long value_index = input_index + 5;
			result = values[value_index];
		}
		break;
	case 7: // the location's distance fade
		if (location) result = location->distance_fade;
		break;
	case 8: // the game time in seconds
		{
			s_game_time_globals *time_globals = g_game_time_globals;
			long ticks = time_globals->game_time;
			real rate = time_globals->seconds_per_tick;
			result = (real)ticks * rate;
		}
		break;
	case 9: // the two scales of the effect: inputs 9 and 10
		{
			long effect_index = system->effect_index;
			if (effect_index != NONE)
			{
				s_effect_datum *effects = (s_effect_datum *)g_effects->data;
				s_effect_datum *effect = &effects[effect_index & 0xffff];
				result = effect->scale_a;
			}
			else
				return 0.f;
		}
		break;
	case 10:
		{
			long effect_index = system->effect_index;
			if (effect_index != NONE)
			{
				s_effect_datum *effects = (s_effect_datum *)g_effects->data;
				s_effect_datum *effect = &effects[effect_index & 0xffff];
				result = effect->scale_b;
			}
			else
				return 0.f;
		}
		break;
	case 11: // the particle's rotation, in turns
		if (particle) result = particle_wrap_rotation(&particle->rotation_phase);
		break;
	case 12: // Wrap the rotation after scaling it by the view direction's dot product with camera forward.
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
	case 13: // Use the camera's left axis instead.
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
			result = particle_wrap_view_phase((camera_left.k * view_direction.k + camera_left.j * view_direction.j + camera_left.i * view_direction.i) * particle->rotation_phase);
		}
		break;
	case 16: // A new location draws 0 to 254 and divides by 255 here.
		if (location) result = location->random * (1.f / 255.f);
		break;
	}
	return result;
}

// Returns one input of the particle properties; particle_evaluate_input above says what each one is.
// @retail 0x248df0
real particle_get_property_input(long input_index, void *system, void *location, void const *particle)
{
	return particle_evaluate_input(input_index, system, location, particle);
}
