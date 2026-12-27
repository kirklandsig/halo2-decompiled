// @flags /O2 /Gr /arch:SSE
/* Places a particle emitter by the transform of its source and reads the settings that decide where new particles
   start. particle_emitter_set_transform places the emitter. The two tests above it tell whether
   births can spread along its path from the last update. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "matrix_transform.h"
#include <math.h>
#include "matrix_products.h"
#include "particle_emitter_placement.h"
#include "effects.h"

#define k_real_epsilon 0.0001f

// Returns the emitter's offset, in the space of its source.
// @retail 0x2470e0
inline vector3f *particle_emitter_local_translation(s_particle_emitter_definition *definition)
{
	return &definition->offset;
}

// Returns the two angles that turn the emitter from its source: yaw, then pitch, in radians.
// @retail 0x2470f0
real *particle_emitter_get_angles(s_particle_emitter_definition *definition)
{
	return &definition->yaw_offset;
}

// Tells whether the definition allows new particles to be spread along the way that the emitter moved.
// @retail 0x247120
long particle_definition_can_interpolate(s_effect_particle_system_definition const *definition)
{
	return definition->spreads_births;
}

/* The flags of a particle system on their own, to match the original's code. Bit 9 at offset 0xc
   is s_particle_system_datum::has_previous_emission. particle_system_advance_tree copies the previous
   step's has_current_emission here before clearing it. */
struct s_particle_system_flags_view
{
	byte unknown00[0xc];
	word : 9;
	word has_previous_emission : 1;
	word : 6;
};

// Tells whether the system had an emission request last step, even if it produced no particles.
// @retail 0x247130
long particle_system_has_previous_emission(s_particle_system_datum const *system)
{
	return TEST_FIELD_BIT(((s_particle_system_flags_view const *)system)->has_previous_emission);
}

// Places the emitter by the transform of its source and the offset and angles of its definition. The scale of
// the transform is not used. Without a source the emitter stays where it is.
// @retail 0x2477b0
void particle_emitter_set_transform(
	s_particle_emitter_definition *definition,
	s_particle_emitter_datum *emitter,
	transform4x3f const *source)
{
	if (source)
	{
		real const *angles = particle_emitter_get_angles(definition);
		emitter->rotation.forward = source->forward;
		emitter->rotation.left = source->left;
		emitter->rotation.up = source->up;
		emitter->position = source->position;
		// The offset follows the source axes before yaw and pitch turn the emitter.
		vector3f offset;
		matrix3x3_rotate_vector(&emitter->rotation, particle_emitter_local_translation(definition), &offset);
		if (!(fabs(angles[_emitter_pitch]) < k_real_epsilon) || !(fabs(angles[_emitter_yaw]) < k_real_epsilon))
		{
			matrix3x3 rotation;
			matrix3x3_from_euler_angles(angles[_emitter_yaw], angles[_emitter_pitch], 0.f, &rotation);
			matrix3x3_concatenate(&emitter->rotation, &rotation, &emitter->rotation);
		}
		emitter->position.x += offset.i;
		emitter->position.y += offset.j;
		emitter->position.z += offset.k;
	}
}
