// @flags /Od /arch:SSE /Gr
// The update of one particle emitter: where it is now, and how many particles it spawns in this step.

#include "bitstream_vectors.h"
#include "effects.h"
#include "particle_emitter_placement.h"
#include "particle_properties.h"
#include "particle_simulation_and_rendering.h"
#include "view_projection_and_weather.h"
#include "matrix_products.h"
#include "particle_spawning.h"
#include "particle_property_inputs.h"

// An emitter with both angles smaller than this is not turned from its source.
extern real const g_particle_emitter_angle_epsilon = k_real_epsilon;

// Moves the emitter if a transform is supplied and spawns particles from its shape at the emission rate.
// Carries fractional particles over between steps. An emitter set to emit only when empty accrues no
// particles while it has any.
// @retail 0x247470
void s_particle_emitter_datum::particle_emitter_update_emission(real time_step, s_particle_system_datum *particle_system,
	s_particle_emitter_definition *definition, s_particle_input_cache *inputs, transform4x3f const *source_transform, dword color)
{
	s_effect_particle_system_definition *source = particle_system->find_definition();
	real position_scale = 1.f;
	previous_position = position;
	// Move the emitter with its source before applying its own offset and turn.
	if (source_transform)
	{
		// This function is compiled without optimization, where the name of a local decides its place on the stack.
		// Here source is the definition of the particle system, not the thing that source_transform places.
		// turn points to the emitter's yaw and pitch.
		real const *turn = particle_emitter_get_angles(definition);
		if ((byte)particle_system_is_in_sky(particle_system))
			position_scale = source_transform->scale;
		// The unoptimized emitter update includes this empty loop to match the original's code.
		do
		{
		} while (false);
		rotation.forward = source_transform->forward;
		rotation.left = source_transform->left;
		rotation.up = source_transform->up;
		position = source_transform->position;
		position.x *= position_scale;
		position.y *= position_scale;
		position.z *= position_scale;
		vector3f offset;
		matrix3x3_apply_to_vector(&rotation, particle_emitter_local_translation(definition), &offset);
		// Only skip the rotation if both yaw and pitch are within tolerance.
		if (!(real_absolute_value(turn[_emitter_pitch] - 0.f) < g_particle_emitter_angle_epsilon) ||
			!(real_absolute_value(turn[_emitter_yaw] - 0.f) < g_particle_emitter_angle_epsilon))
		{
			matrix3x3 offset_rotation;
			matrix3x3_from_euler_angles(turn[_emitter_yaw], turn[_emitter_pitch], 0.f, &offset_rotation);
			matrix3x3_concatenate(&rotation, &offset_rotation, &rotation);
		}
		position.x += offset.i;
		position.y += offset.j;
		position.z += offset.k;
	}

	// Add the particles that are due in this step. A value within 0.0001 below one counts as a whole particle.
	// The remainder carries over to the next update.
	if (!(byte)particle_definition_accrues_only_when_empty(source) || first_particle_index == NONE)
		emission_accumulator += particle_emitter_get_rate(definition, inputs->values) * time_step;
	if (emission_accumulator + k_real_epsilon >= 1.f)
	{
		real step_fraction = 0.f;
		real fraction_increment;

		// A previous emission update of the system allows interpolation, even if it produced no particles.
		// Spread births over the step and, in world space, from the emitter's previous position.
		// Without interpolation all births use the end transform and start at age zero.
		if ((byte)particle_system_has_previous_emission(particle_system) &&
			(byte)particle_definition_can_interpolate(particle_system->find_definition()))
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

		// Each attempt consumes one particle, even if the effect is hidden or the pool is full.
		while (emission_accumulator + k_real_epsilon >= 1.f)
		{
			// This unused slot keeps the stack layout of the unoptimized update.
			long unused;

			emission_accumulator -= 1.f;
			particle_emitter_spawn_from_shape(particle_system, definition, color, step_fraction,
				time_step, position_scale, this, inputs);
			step_fraction += fraction_increment;
		}
	}
}
