// @flags /Od /arch:SSE /Gr
// The update of one particle emitter: where it is now, and how many particles it spawns in this step.

#include "base_definitions.h"
#include "effects.h"
#include "collision_shape_tests.h"
#include "particle_properties.h"
#include "particle_simulation_and_rendering.h"
#include "view_projection_and_weather.h"
#include "matrix_products.h"
#include "particle_spawning.h"
#include "particle_property_inputs.h"

// An emitter with both angles smaller than this is not turned from its source.
extern real const g_particle_emitter_angle_epsilon = 0.0001f;

// Updates the emitter if a transform is supplied and carries fractional particles over between steps.
// An emitter set to emit only when empty accrues no particles while it has any. Each whole particle
// uses the emitter's shape, with a tolerance of 0.0001 in the count.
// @retail 0x247470
void s_particle_emitter_datum::particle_emitter_update_emission(real time_step, s_particle_system_datum *particle_system,
	s_particle_emitter_definition *definition, s_particle_input_cache *inputs, transform4x3f const *source_transform, dword color)
{
	s_effect_particle_system_definition *source = particle_system->particle_system_lookup_source_block();
	real position_scale = 1.f;
	previous_position = position;
	// The place and the axes, from the transform and the offset and angles of the definition
	if (source_transform)
	{
		real const *turn = particle_emitter_get_angles(definition);
		/* Only a system in the sky takes the scale of the transform. */
		if ((byte)particle_system_is_in_sky(particle_system))
			position_scale = source_transform->scale;
		do {} while (false);
		rotation.forward = source_transform->forward;
		rotation.left = source_transform->left;
		rotation.up = source_transform->up;
		position = source_transform->position;
		position.x *= position_scale;
		position.y *= position_scale;
		position.z *= position_scale;
		vector3f offset;
		matrix3x3_apply_to_vector(&rotation, particle_emitter_local_translation(definition), &offset);
		if (!(real_absolute_value(turn[1] - 0.f) < g_particle_emitter_angle_epsilon) ||
			!(real_absolute_value(turn[0] - 0.f) < g_particle_emitter_angle_epsilon))
		{
			matrix3x3 offset_rotation;
			matrix3x3_from_euler_angles(turn[0], turn[1], 0.f, &offset_rotation);
			matrix3x3_concatenate(&rotation, &offset_rotation, &rotation);
		}
		position.x += offset.i;
		position.y += offset.j;
		position.z += offset.k;
	}
	// The particles that this step adds
	if (!(byte)particle_definition_emits_only_when_empty(source) || first_particle_index == NONE)
		emission_accumulator += particle_emitter_get_rate(definition, inputs->values) * time_step;
	if (emission_accumulator + 0.0001f >= 1.f)
	{
		real step_fraction = 0.f;
		real fraction_increment;
		// If the system emitted last step and allows interpolation, space births across this step.
		// World space births also follow the emitter's path. Otherwise use the end transform and zero age.
		if ((byte)particle_system_has_previous_emission(particle_system) &&
			(byte)particle_definition_can_interpolate(particle_system->particle_system_lookup_source_block()))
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
			long unused;

			emission_accumulator -= 1.f;
			particle_emitter_spawn_from_shape(particle_system, definition, color, step_fraction, time_step, position_scale, this, inputs);
			step_fraction += fraction_increment;
		}
	}
}
