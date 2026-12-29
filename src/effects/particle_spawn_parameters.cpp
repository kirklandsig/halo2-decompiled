// @flags /O2 /Ob1 /arch:SSE /Gr
// Gives a new particle its lifetime, rotation rate, position and velocity.
// Start at particle_initialize_from_shape for the emitter shapes or particle_initialize_at_point
// for a supplied position and velocity.

#include "angles.h"
#include "particle_records.h"
#include "particle_properties.h"
#include "real_math_types.h"
#include <math.h>
#include "effects.h"
#include "normalize3d.h"
#include "particle_spawn_parameters.h"
#include "random_numbers.h"
#include "estimate_instructions.h"

#define k_shortest_particle_lifetime 0.01f /* seconds */
#define k_minimum_particle_speed 0.0001f
#define k_degrees_per_turn 360.f

/* An estimate of one over the square root, from the processor's instruction for it */
PRIVATE __forceinline real particle_inverse_sqrt(real squared)
{
	real inverse;
	__asm
	{
		ESTIMATE_INVERSE_ROOT_XMM0_FROM(squared)
		movss inverse, xmm0
	}
	return inverse;
}

PRIVATE inline void particle_scale_position(real scale, vector3f const *direction, point3f *point)
{
	point->x = direction->i * scale;
	point->y = direction->j * scale;
	point->z = direction->k * scale;
}

point2f const *g_real_math_origin2d = (point2f const *)g_real_math_zero_components;

PRIVATE __forceinline void particle_random_fraction(dword *seed, real &result)
{
	result = random_next_real(seed, NULL, 0);
}

// Points to the half width (x) and half height (y) of the area in which the system's effect spawns particles. For a
// system without an effect it points to the origin, so both are zero.
PRIVATE __forceinline point2f const *particle_spawn_extents(s_particle_system_datum const *system)
{
	if (system->effect_index != NONE)
		return (point2f const *)&DATUM(g_effects, s_effect_datum, system->effect_index)->spawn_half_width;
	return g_real_math_origin2d;
}

/* Sets a new particle's lifetime (at least 0.01 seconds), rotation in turns per second, position and velocity
   from the shape of its emitter. Everything is relative to the emitter: x is forward, y left and z up. */
// @retail 0x249170
void particle_initialize_from_shape(real const *property_inputs, s_particle_datum *particle,
	s_particle_emitter_definition const *definition, s_particle_system_datum const *system)
{
	// Convert the tag values to inverse seconds and turns per second.
	dword *seed;
	real lifetime = particle_evaluate_scalar_property(&definition->lifetime, property_inputs);
	particle->inverse_lifetime = 1.f / (lifetime > k_shortest_particle_lifetime ? lifetime : k_shortest_particle_lifetime);
	particle->rotation_rate = particle_evaluate_scalar_property(&definition->rotation_rate, property_inputs) *
		(1.f / k_degrees_per_turn);

	// Choose the starting point and direction in the emitter's frame.
	switch (definition->shape)
	{
	case _particle_emitter_shape_point:  // from the emitter, into a cone about forward
	{
		real azimuth;
		particle_random_fraction(&g_random_seeds->local_seed, azimuth);
		azimuth *= k_radians_per_turn;
		real angle = particle_evaluate_scalar_property(&definition->angle, property_inputs) * k_radians_per_degree;
		real polar;
		particle_random_fraction(&g_random_seeds->local_seed, polar);
		polar *= angle;
		real radial = (real)sin(polar);
		particle->position.x = 0.f;
		particle->position.y = 0.f;
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = (real)sin(azimuth) * radial;
		particle->velocity.k = (real)cos(azimuth) * radial;
		particle->position.z = 0.f;
		break;
	}
	case _particle_emitter_shape_ring_outward:  // from a ring about forward, away from its center
	{
		real azimuth = random_real_between(&g_random_seeds->local_seed, NULL, 0, 0.f, k_radians_per_turn);
		real radius = particle_evaluate_scalar_property(&definition->radius, property_inputs);
		real sine = (real)sin(azimuth);
		particle->velocity.i = 0.f;
		particle->velocity.j = sine;
		particle->velocity.k = (real)cos(azimuth);
		particle->position.x = 0.f;
		particle->position.y = particle->velocity.j * radius;
		particle->position.z = particle->velocity.k * radius;
		break;
	}
	case _particle_emitter_shape_sphere_outward:  // from a sphere, away from its center
	{
		real radius = particle_evaluate_scalar_property(&definition->radius, property_inputs);
		random_unit_vector(&g_random_seeds->local_seed, &particle->velocity);
		particle->position.x = particle->velocity.i * radius;
		particle->position.y = particle->velocity.j * radius;
		particle->position.z = particle->velocity.k * radius;
		break;
	}
	case _particle_emitter_shape_sphere_inward:  // from a sphere, toward its center
	{
		vector3f direction;
		random_unit_vector(&g_random_seeds->local_seed, &direction);
		real radius = particle_evaluate_scalar_property(&definition->radius, property_inputs);
		particle_scale_position(radius, &direction, &particle->position);
		particle->velocity.i = -direction.i;
		particle->velocity.j = -direction.j;
		particle->velocity.k = -direction.k;
		break;
	}
	case _particle_emitter_shape_ring_cone:  // from a ring, at the angle to forward
	{
		real azimuth;
		particle_random_fraction(&g_random_seeds->local_seed, azimuth);
		azimuth *= k_radians_per_turn;
		real polar = particle_evaluate_scalar_property(&definition->angle, property_inputs) * k_radians_per_degree;
		real radius = particle_evaluate_scalar_property(&definition->radius, property_inputs);
		real sine = (real)sin(azimuth);
		real cosine = (real)cos(azimuth);
		particle->position.x = 0.f;
		particle->position.y = sine * radius;
		particle->position.z = cosine * radius;
		real radial = (real)sin(polar);
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = sine * radial;
		particle->velocity.k = cosine * radial;
		break;
	}
	case _particle_emitter_shape_sphere_cone:  // from a sphere, into a cone about forward
	{
		seed = &g_random_seeds->local_seed;
		real azimuth;
		particle_random_fraction(seed, azimuth);
		azimuth *= k_radians_per_turn;
		real angle = particle_evaluate_scalar_property(&definition->angle, property_inputs) * k_radians_per_degree;
		real polar;
		particle_random_fraction(seed, polar);
		polar *= angle;
		real radial = (real)sin(polar);
		real radius = particle_evaluate_scalar_property(&definition->radius, property_inputs);
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = (real)sin(azimuth) * radial;
		particle->velocity.k = (real)cos(azimuth) * radial;
		vector3f direction;
		random_unit_vector(seed, &direction);
		particle_scale_position(radius, &direction, &particle->position);
		break;
	}
	case _particle_emitter_shape_area_edge:  // from one of the four edges of the area, tilted outward
	{
		point2f const *extents = particle_spawn_extents(system);
		real polar = particle_evaluate_scalar_property(&definition->angle, property_inputs) * k_radians_per_degree;
		seed = &g_random_seeds->local_seed;
		// One draw chooses the pair of edges and the next chooses the sign.
		bool vertical_edge = (real)(long)(random_next(seed) & 1) == 0.f;
		particle->position.x = 0.f;
		particle->velocity.i = (real)cos(polar);
		random_next(seed);
		dword edge_sign_seed = *seed;
		if (vertical_edge)
		{
			real sign = ((byte)(edge_sign_seed >> (long)k_random_result_shift) & 1) ? -1.f : 1.f;
			particle->position.y = extents->x * sign;
			particle->position.z = random_real_between(seed, NULL, 0, -extents->y, extents->y);
			particle->velocity.j = (real)sin(polar) * sign;
			particle->velocity.k = 0.f;
		}
		else
		{
			real sign = ((byte)(edge_sign_seed >> (long)k_random_result_shift) & 1) ? -1.f : 1.f;
			particle->position.y = random_real_between(seed, NULL, 0, -extents->x, extents->x);
			particle->position.z = extents->y * sign;
			particle->velocity.j = 0.f;
			particle->velocity.k = (real)sin(polar) * sign;
		}
		break;
	}
	case _particle_emitter_shape_area:  // from anywhere in the area, at the angle to forward
	{
		point2f const *extents = particle_spawn_extents(system);
		seed = &g_random_seeds->local_seed;
		real azimuth;
		particle_random_fraction(seed, azimuth);
		azimuth *= k_radians_per_turn;
		real polar = particle_evaluate_scalar_property(&definition->angle, property_inputs) * k_radians_per_degree;
		real radial = (real)sin(polar);
		particle->position.x = 0.f;
		particle->position.y = random_real_between(seed, NULL, 0, -extents->x, extents->x);
		particle->position.z = random_real_between(seed, NULL, 0, -extents->y, extents->y);
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = (real)sin(azimuth) * radial;
		particle->velocity.k = (real)cos(azimuth) * radial;
		break;
	}
	// From a disc about the forward axis, straight up. In world space particle_emitter_spawn_from_shape
	// looks for a surface up to one unit above the point. It places the particle just off the surface
	// on a hit and marks it dead on a miss.
	case _particle_emitter_shape_disc:
	{
		real azimuth;
		particle_random_fraction(&g_random_seeds->local_seed, azimuth);
		azimuth *= k_radians_per_turn;
		real radius = particle_evaluate_scalar_property(&definition->radius, property_inputs);
		real distance;
		particle_random_fraction(&g_random_seeds->local_seed, distance);
		distance *= radius;
		particle->position.x = 0.f;
		particle->position.y = (real)sin(azimuth) * distance;
		particle->position.z = (real)cos(azimuth) * distance;
		particle->velocity.i = 0.f;
		particle->velocity.j = 0.f;
		particle->velocity.k = 1.f;
		break;
	}
	case _particle_emitter_shape_line:  // from a line across, into a cone about forward
	{
		seed = &g_random_seeds->local_seed;
		real azimuth;
		particle_random_fraction(seed, azimuth);
		azimuth *= k_radians_per_turn;
		real angle = particle_evaluate_scalar_property(&definition->angle, property_inputs) * k_radians_per_degree;
		real polar;
		particle_random_fraction(seed, polar);
		polar *= angle;
		real radial = (real)sin(polar);
		real radius = particle_evaluate_scalar_property(&definition->radius, property_inputs);
		particle->position.x = 0.f;
		particle->position.y = random_real_between(seed, NULL, 0, -radius, radius);
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = (real)sin(azimuth) * radial;
		particle->velocity.k = (real)cos(azimuth) * radial;
		particle->position.z = 0.f;
		break;
	}
	default:
		__assume(0);
	}

	// Normalize the direction before applying the speed from the tag.
	real speed_squared = length_sq3f(&particle->velocity);
	if (speed_squared != 0.f)
	{
		real inverse_speed = particle_inverse_sqrt(speed_squared);
		vector3f_scale(&particle->velocity, inverse_speed, &particle->velocity);
	}
	vector3f_scale(&particle->velocity, particle_evaluate_scalar_property(&definition->speed, property_inputs),
		&particle->velocity);
}

// Sets a new particle's lifetime (at least 0.01 seconds), rotation rate in turns per second and position.
// The given velocity keeps its direction and takes the defined speed, but stays as it is when it is nearly zero.
// @retail 0x249aa0
void particle_initialize_at_point(s_particle_emitter_definition const *definition, s_particle_datum *particle,
	point3f const *position, real const *property_inputs, vector3f const *velocity)
{
	real lifetime = particle_evaluate_scalar_property(&definition->lifetime, property_inputs);
	real speed_squared = velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k;
	particle->inverse_lifetime = 1.f / (lifetime > k_shortest_particle_lifetime ? lifetime : k_shortest_particle_lifetime);
	particle->rotation_rate = particle_evaluate_scalar_property(&definition->rotation_rate, property_inputs) *
		(1.f / k_degrees_per_turn);

	particle->position = *position;
	vector3f *initial_velocity = &particle->velocity;
	*initial_velocity = *velocity;
	if (speed_squared > k_minimum_particle_speed * k_minimum_particle_speed)
	{
		real inverse_speed = particle_inverse_sqrt(speed_squared);
		real velocity_scale = particle_evaluate_scalar_property(&definition->speed, property_inputs) * inverse_speed;
		// Keep the component stores separate for the original compiler.
		volatile vector3f *scaled_velocity = initial_velocity;
		scaled_velocity->i = velocity_scale * initial_velocity->i;
		scaled_velocity->j *= velocity_scale;
		scaled_velocity->k *= velocity_scale;
	}
}
