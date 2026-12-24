#include "base_definitions.h"
#include "effects.h"

// @flags /Od /arch:SSE /Gr

struct s_particle_spawn_inputs;
struct s_particle_spawn_frame;
struct s_particle_emitter_offsets;
struct s_particle_emission_flags;
struct s_particle_rate_definition;
struct s_particle_spawn_definition;
struct s_flag_holder;

vector3f *particle_emitter_local_translation(s_particle_emitter_offsets *arg_0);
real *particle_emitter_get_angles(s_particle_emitter_offsets *arg_0);
real particle_emitter_get_rate(s_particle_rate_definition const *arg_0, real const *arg_1);
long particle_definition_can_interpolate(s_particle_emission_flags const *arg_0);
long particle_system_has_previous_emission(s_particle_emission_flags const *arg_0);
long particle_definition_emits_only_when_empty(s_flag_holder *arg_0);
long particle_system_is_in_sky(s_particle_system_datum *arg_0);
double __cdecl real_absolute_value(real arg_0);
vector3f *matrix3x3_apply_to_vector(matrix3x3 const *arg_1, vector3f const *arg_0, vector3f *arg_2);
matrix3x3 *matrix3x3_from_euler_angles(real arg_0, real arg_1, real arg_2, matrix3x3 *arg_3);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
void particle_emitter_spawn_from_shape(s_particle_system_datum *arg_2, s_particle_spawn_definition const *arg_3,
	dword arg_4, real arg_5, real arg_6, real arg_7, s_particle_spawn_frame *arg_1, s_particle_spawn_inputs *arg_0);

extern real const g_44ac18 = 0.0001f;

class c_particle_spawn_controller
{
public:
	word field_0;
	word field_2;
	long first_particle_index;
	long field_8;
	real emission_accumulator;
	matrix3x3 rotation;
	point3f position;
	point3f previous_position;
	void particle_emitter_update_emission(real arg_0, s_particle_system_datum *arg_1, s_particle_emitter_offsets *arg_2,
		s_particle_spawn_inputs *arg_3, transform4x3f const *arg_4, dword arg_5);
};

// Updates the emitter pose and spawns particles at the accumulated rate, interpolating motion when enabled.
// @retail 0x247470
void c_particle_spawn_controller::particle_emitter_update_emission(real arg_0, s_particle_system_datum *arg_1, s_particle_emitter_offsets *arg_2,
	s_particle_spawn_inputs *arg_3, transform4x3f const *arg_4, dword arg_5)
{
	s_effect_particle_system_definition *local_0 = arg_1->particle_system_lookup_source_block();
	real local_1 = 1.f;
	previous_position = position;
	if (arg_4)
	{
		real const *local_2 = particle_emitter_get_angles(arg_2);
		if ((byte)particle_system_is_in_sky(arg_1))
			local_1 = arg_4->scale;
		do {} while (false);
		rotation.forward = arg_4->forward;
		rotation.left = arg_4->left;
		rotation.up = arg_4->up;
		position = arg_4->position;
		position.x *= local_1;
		position.y *= local_1;
		position.z *= local_1;
		vector3f local_3;
		matrix3x3_apply_to_vector(&rotation, particle_emitter_local_translation(arg_2), &local_3);
		if (!(real_absolute_value(local_2[1] - 0.f) < g_44ac18) || !(real_absolute_value(local_2[0] - 0.f) < g_44ac18))
		{
			matrix3x3 local_4;
			matrix3x3_from_euler_angles(local_2[0], local_2[1], 0.f, &local_4);
			matrix3x3_concatenate(&rotation, &local_4, &rotation);
		}
		position.x += local_3.i;
		position.y += local_3.j;
		position.z += local_3.k;
	}
	if (!(byte)particle_definition_emits_only_when_empty((s_flag_holder *)local_0) || first_particle_index == NONE)
		emission_accumulator += particle_emitter_get_rate((s_particle_rate_definition const *)arg_2, (real const *)arg_3) * arg_0;
	if (emission_accumulator + 0.0001f >= 1.f)
	{
		real local_5 = 0.f;
		real local_6;
		if ((byte)particle_system_has_previous_emission((s_particle_emission_flags const *)arg_1) && (byte)particle_definition_can_interpolate((s_particle_emission_flags const *)arg_1->particle_system_lookup_source_block()))
		{
			local_6 = 1.f / emission_accumulator;
			local_5 = 0.f;
		}
		else
		{
			local_6 = 0.f;
			local_5 = 1.f;
			arg_0 = 0.f;
		}
		while (emission_accumulator + 0.0001f >= 1.f)
		{
			long local_7; /* unreferenced; retail's frame keeps its slot at -0x48 */

			emission_accumulator -= 1.f;
			particle_emitter_spawn_from_shape(arg_1, (s_particle_spawn_definition const *)arg_2, arg_5, local_5, arg_0, local_1, (s_particle_spawn_frame *)this, arg_3);
			local_5 += local_6;
		}
	}
}
