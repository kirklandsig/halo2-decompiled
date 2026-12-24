#include "base_definitions.h"
#include "frame_storage.h"
#include "effects.h"
#include "vector_products.h"

// @flags /O2 /arch:SSE /Gr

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


inline vector3f *vector3f_normalize_in_place(vector3f *arg_0);

PRIVATE __forceinline real particle_wrap_view_phase(real arg_0)
{
	real local_0 = arg_0 - (real)real_truncate(arg_0);
	if (local_0 < 0.f)
		local_0 += 1.f;
	return local_0;
}

PRIVATE __forceinline real particle_wrap_rotation(real const *arg_0)
{
	long local_0 = real_truncate(*arg_0);
	real local_1 = *arg_0 - (real)local_0;
	if (local_1 < 0.f)
		local_1 += 1.f;
	return local_1;
}

PRIVATE __forceinline real particle_evaluate_input(long arg_0, void *arg_1, void *arg_2, void const *arg_3)
{
	real local_0 = 0.f;
	s_particle_input_state const *local_1 = (s_particle_input_state const *)arg_3;
	s_particle_system_datum *local_2 = (s_particle_system_datum *)arg_1;
	byte const *local_5 = (byte const *)arg_2;
	switch (arg_0)
	{
	case 0:
		if (local_1) local_0 = local_1->normalized_age;
		break;
	case 1:
		if (local_1) local_0 = local_1->system_age_at_birth;
		break;
	case 2:
	case 3:
		if (local_1)
		{
			long channel_index = arg_0 - 2;
			word channel = local_1->random_channels[channel_index];
			local_0 = channel * (1.f / 65535.f);
		}
		break;
	case 14:
	case 15:
		if (local_1)
		{
			long channel_index = arg_0 - 12;
			word channel = local_1->random_channels[channel_index];
			local_0 = channel * (1.f / 65535.f);
		}
		break;
	case 4:
		if (local_2) local_0 = local_2->normalized_age;
		break;
	case 5:
	case 6:
		if (local_2)
		{
			real const *values = (real const *)local_2;
			long value_index = arg_0 + 5;
			local_0 = values[value_index];
		}
		break;
	case 7:
		if (local_5) local_0 = *(real const *)(local_5 + 0x1c);
		break;
	case 8:
		{
			s_game_time_globals *time_globals = g_game_time_globals;
			long ticks = time_globals->game_time;
			real rate = time_globals->rate;
			local_0 = (real)ticks * rate;
		}
		break;
	case 9:
		{
			long effect_index = local_2->effect_index;
			if (effect_index != NONE)
			{
				s_effect_datum *effects = (s_effect_datum *)g_effects->data;
				s_effect_datum *effect = &effects[effect_index & 0xffff];
				local_0 = effect->scale_a;
			}
			else
				return 0.f;
		}
		break;
	case 10:
		{
			long effect_index = local_2->effect_index;
			if (effect_index != NONE)
			{
				s_effect_datum *effects = (s_effect_datum *)g_effects->data;
				s_effect_datum *effect = &effects[effect_index & 0xffff];
				local_0 = effect->scale_b;
			}
			else
				return 0.f;
		}
		break;
	case 11:
		if (local_1) local_0 = particle_wrap_rotation(&local_1->rotation_phase);
		break;
	case 12:
		if (local_1 && local_5)
		{
			vector3f local_3;
			point3f const *position = &local_1->position;
			local_3.i = position->x - g_frame_storage.camera.position.x;
			local_3.j = position->y - g_frame_storage.camera.position.y;
			local_3.k = position->z - g_frame_storage.camera.position.z;
			vector3f_normalize_in_place(&local_3);
			local_0 = particle_wrap_view_phase(dot3f(&local_3, &g_frame_storage.camera.forward) * local_1->rotation_phase);
		}
		break;
	case 13:
		if (local_1 && local_5)
		{
			vector3f local_3;
			vector3f local_4;
			point3f const *position = &local_1->position;
			local_3.i = position->x - g_frame_storage.camera.position.x;
			local_3.j = position->y - g_frame_storage.camera.position.y;
			local_3.k = position->z - g_frame_storage.camera.position.z;
			cross3f(&g_frame_storage.camera.up, &g_frame_storage.camera.forward, &local_4);
			vector3f_normalize_in_place(&local_3);
			local_0 = particle_wrap_view_phase((local_4.k * local_3.k + local_4.j * local_3.j + local_4.i * local_3.i) * local_1->rotation_phase);
		}
		break;
	case 16:
		if (local_5) local_0 = local_5[3] * (1.f / 255.f);
		break;
	}
	return local_0;
}

// Returns one input for a particle property using the supplied system, location and particle.
// @retail 0x248df0
real particle_get_property_input(long arg_0, void *arg_1, void *arg_2, void const *arg_3)
{
	return particle_evaluate_input(arg_0, arg_1, arg_2, arg_3);
}
