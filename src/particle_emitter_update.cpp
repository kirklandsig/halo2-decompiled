// @flags /Od /arch:SSE /Gr
// The update of one particle emitter: where it is now, and how many particles it spawns in this step.

#include "base_definitions.h"
#include "effects.h"

struct s_particle_spawn_inputs;
struct s_particle_spawn_frame;
struct s_particle_emitter_offsets;
struct s_particle_emission_flags;
struct s_particle_rate_definition;
struct s_particle_spawn_definition;
struct s_flag_holder;

vector3f *particle_emitter_local_translation(s_particle_emitter_offsets *emitter_definition);
real *particle_emitter_get_angles(s_particle_emitter_offsets *emitter_definition);
real particle_emitter_get_rate(s_particle_rate_definition const *definition, real const *values);
long particle_definition_can_interpolate(s_particle_emission_flags const *definition);
long particle_system_has_previous_emission(s_particle_emission_flags const *particle_system);
long particle_definition_emits_only_when_empty(s_flag_holder *definition);
long particle_system_is_in_sky(s_particle_system_datum *particle_system);
double __cdecl real_absolute_value(real value);
vector3f *matrix3x3_apply_to_vector(matrix3x3 const *matrix, vector3f const *vector, vector3f *out);
matrix3x3 *matrix3x3_from_euler_angles(real yaw, real pitch, real roll, matrix3x3 *out);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
void particle_emitter_spawn_from_shape(s_particle_system_datum *particle_system, s_particle_spawn_definition const *emitter_definition,
	dword color, real step_fraction, real time_step, real position_scale, s_particle_spawn_frame *emitter, s_particle_spawn_inputs *spawn_inputs);

// The emitter skips the extra rotation only when both angles are below this magnitude.
extern real const g_particle_emitter_angle_epsilon = 0.0001f;

// A particle emitter of g_particle_emitter_pool. emission_accumulator holds the part of a particle that is
// due but not spawned yet, and previous_position is where the emitter was at the update before.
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
	void particle_emitter_update_emission(real time_step, s_particle_system_datum *particle_system, s_particle_emitter_offsets *emitter_definition,
		s_particle_spawn_inputs *spawn_inputs, transform4x3f const *source_transform, dword color);
};

// Updates the emitter if a transform is supplied and carries fractional particles over between steps.
// An emitter set to emit only when empty accrues no particles while it has any. Each whole particle
// uses the emitter's shape, with a tolerance of 0.0001 in the count.
// @retail 0x247470
void c_particle_spawn_controller::particle_emitter_update_emission(real time_step, s_particle_system_datum *particle_system, s_particle_emitter_offsets *emitter_definition,
	s_particle_spawn_inputs *spawn_inputs, transform4x3f const *source_transform, dword color)
{
	s_effect_particle_system_definition *source = particle_system->particle_system_lookup_source_block();
	real position_scale = 1.f;
	previous_position = position;
	if (source_transform)
	{
		real const *turn = particle_emitter_get_angles(emitter_definition);
		/* Only a system in the sky takes the scale of the transform. */
		if ((byte)particle_system_is_in_sky(particle_system))
			position_scale = source_transform->scale;
		do {} while (false); /* Written this way to match the original's code. */
		rotation.forward = source_transform->forward;
		rotation.left = source_transform->left;
		rotation.up = source_transform->up;
		position = source_transform->position;
		position.x *= position_scale;
		position.y *= position_scale;
		position.z *= position_scale;
		vector3f offset;
		matrix3x3_apply_to_vector(&rotation, particle_emitter_local_translation(emitter_definition), &offset);
		if (!(real_absolute_value(turn[1] - 0.f) < g_particle_emitter_angle_epsilon) || !(real_absolute_value(turn[0] - 0.f) < g_particle_emitter_angle_epsilon))
		{
			matrix3x3 offset_rotation;
			matrix3x3_from_euler_angles(turn[0], turn[1], 0.f, &offset_rotation);
			matrix3x3_concatenate(&rotation, &offset_rotation, &rotation);
		}
		position.x += offset.i;
		position.y += offset.j;
		position.z += offset.k;
	}
	if (!(byte)particle_definition_emits_only_when_empty((s_flag_holder *)source) || first_particle_index == NONE)
		emission_accumulator += particle_emitter_get_rate((s_particle_rate_definition const *)emitter_definition, (real const *)spawn_inputs) * time_step;
	if (emission_accumulator + 0.0001f >= 1.f)
	{
		real step_fraction = 0.f;
		real fraction_increment;
		// If the system emitted last step and allows interpolation, space births across this step.
		// World space births also follow the emitter's path. Otherwise use the end transform and zero age.
		if ((byte)particle_system_has_previous_emission((s_particle_emission_flags const *)particle_system) && (byte)particle_definition_can_interpolate((s_particle_emission_flags const *)particle_system->particle_system_lookup_source_block()))
		{
			fraction_increment = 1.f / emission_accumulator;
			step_fraction = 0.f;
		}
		else
		{
			fraction_increment = 0.f;
			step_fraction = 1.f;
			time_step = 0.f;
		}
		while (emission_accumulator + 0.0001f >= 1.f)
		{
			long unused; /* Written this way to match the original's code. */

			emission_accumulator -= 1.f;
			particle_emitter_spawn_from_shape(particle_system, (s_particle_spawn_definition const *)emitter_definition, color, step_fraction, time_step, position_scale, (s_particle_spawn_frame *)this, spawn_inputs);
			step_fraction += fraction_increment;
		}
	}
}
