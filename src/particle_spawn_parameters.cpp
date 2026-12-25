// Gives a new particle its lifetime, rotation, position and velocity, either from the shape of its emitter or
// from a given point.

#include "particle_properties.h"
#include "real_math_types.h"
#include <math.h>
#include "effects.h"
#include "normalize3d.h"
#include "particle_spawn_parameters.h"
#include "game_time_and_random.h"
#include "record_pool.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

// The part of an emitter's definition that a new particle is made from. rotation is in degrees per second and
// angle in degrees.
struct s_particle_spawn_definition
{
	byte unknown00[0x18];
	s_particle_property lifetime;
	s_particle_property speed;
	s_particle_property rotation;
	byte unknown48[0x78 - 0x48];
	long shape;
	s_particle_property radius;
	s_particle_property angle;
};

struct s_particle_spawn_state
{
	byte unknown00[0xc];
	real inverse_lifetime;
	byte unknown10[0xc];
	point3f position;
	vector3f velocity;
	real rotation;
};

PRIVATE __forceinline real particle_inverse_sqrt(real squared)
{
	real inverse;
	__asm
	{
#if GAME_BUILD && defined(PORT_RSQRTSS_XMM0_FROM) /* the PC version's own routine for this instruction */
		PORT_RSQRTSS_XMM0_FROM(squared)
#else
		rsqrtss xmm0, squared
#endif
		movss inverse, xmm0
	}
	return inverse;
}

PRIVATE inline void particle_scale_vector(real scale, vector3f *vector)
{
	vector->i = scale * vector->i;
	vector->j = vector->j * scale;
	vector->k = vector->k * scale;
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

// The half width and half height of the area that the effect spawns in, or 0 for a system without an effect.
PRIVATE __forceinline point2f const *particle_spawn_extents(s_particle_system_datum const *system)
{
	if (system->effect_index != NONE)
		return (point2f const *)&((s_effect_datum *)g_effects->data)[system->effect_index & 0xffff].spawn_half_width;
	return g_real_math_origin2d;
}

/* Sets a new particle's lifetime (at least 0.01 seconds), rotation in turns per second, position and velocity
   from the shape of its emitter. Everything is relative to the emitter: x is forward, y left and z up. */
// @retail 0x249170
void particle_initialize_from_shape(real const *values, s_particle_spawn_state *particle, s_particle_spawn_definition const *definition, s_particle_system_datum const *system)
{
	dword *seed;
	real lifetime = particle_evaluate_scalar_property(&definition->lifetime, values);
	particle->inverse_lifetime = 1.f / (lifetime > 0.01f ? lifetime : 0.01f);
	particle->rotation = particle_evaluate_scalar_property(&definition->rotation, values) * (1.f / 360.f);
	switch (definition->shape)
	{
	case 0: // from a point, within the angle around forward
	{
		real azimuth;
		particle_random_fraction(&g_random_seeds->seed, azimuth);
		azimuth *= 6.2831855f;
		real angle = particle_evaluate_scalar_property(&definition->angle, values) * 0.017453292f;
		real polar;
		particle_random_fraction(&g_random_seeds->seed, polar);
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
	case 1: // from a circle around the forward axis, straight outwards
	{
		real azimuth = random_real_between(&g_random_seeds->seed, NULL, 0, 0.f, 6.2831855f);
		real radius = particle_evaluate_scalar_property(&definition->radius, values);
		real sine = (real)sin(azimuth);
		particle->velocity.i = 0.f;
		particle->velocity.j = sine;
		particle->velocity.k = (real)cos(azimuth);
		particle->position.x = 0.f;
		particle->position.y = particle->velocity.j * radius;
		particle->position.z = particle->velocity.k * radius;
		break;
	}
	case 2: // from the surface of a sphere, outwards
	{
		real radius = particle_evaluate_scalar_property(&definition->radius, values);
		random_unit_vector(&g_random_seeds->seed, &particle->velocity);
		particle->position.x = particle->velocity.i * radius;
		particle->position.y = particle->velocity.j * radius;
		particle->position.z = particle->velocity.k * radius;
		break;
	}
	case 3: // from the surface of a sphere, inwards
	{
		vector3f direction;
		random_unit_vector(&g_random_seeds->seed, &direction);
		real radius = particle_evaluate_scalar_property(&definition->radius, values);
		particle_scale_position(radius, &direction, &particle->position);
		particle->velocity.i = -direction.i;
		particle->velocity.j = -direction.j;
		particle->velocity.k = -direction.k;
		break;
	}
	case 4: // from a circle around the forward axis, outwards at the angle from forward
	{
		real azimuth;
		particle_random_fraction(&g_random_seeds->seed, azimuth);
		azimuth *= 6.2831855f;
		real polar = particle_evaluate_scalar_property(&definition->angle, values) * 0.017453292f;
		real radius = particle_evaluate_scalar_property(&definition->radius, values);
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
	case 5: // from the surface of a sphere, within the angle around forward
	{
		seed = &g_random_seeds->seed;
		real azimuth;
		particle_random_fraction(seed, azimuth);
		azimuth *= 6.2831855f;
		real angle = particle_evaluate_scalar_property(&definition->angle, values) * 0.017453292f;
		real polar;
		particle_random_fraction(seed, polar);
		polar *= angle;
		real radial = (real)sin(polar);
		real radius = particle_evaluate_scalar_property(&definition->radius, values);
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = (real)sin(azimuth) * radial;
		particle->velocity.k = (real)cos(azimuth) * radial;
		vector3f direction;
		random_unit_vector(seed, &direction);
		particle_scale_position(radius, &direction, &particle->position);
		break;
	}
	case 6: // from the edge of the effect's spawn area, outwards at the angle from forward
	{
		point2f const *extents = particle_spawn_extents(system);
		real polar = particle_evaluate_scalar_property(&definition->angle, values) * 0.017453292f;
		seed = &g_random_seeds->seed;
		bool side = (real)(long)(random_next(seed) & 1) == 0.f;
		particle->position.x = 0.f;
		particle->velocity.i = (real)cos(polar);
		random_next(seed);
		dword local_sign = *seed;
		if (side)
		{
			real sign = ((byte)(local_sign >> 16) & 1) ? -1.f : 1.f;
			particle->position.y = extents->x * sign;
			particle->position.z = random_real_between(seed, NULL, 0, -extents->y, extents->y);
			particle->velocity.j = (real)sin(polar) * sign;
			particle->velocity.k = 0.f;
		}
		else
		{
			real sign = ((byte)(local_sign >> 16) & 1) ? -1.f : 1.f;
			particle->position.y = random_real_between(seed, NULL, 0, -extents->x, extents->x);
			particle->position.z = extents->y * sign;
			particle->velocity.j = 0.f;
			particle->velocity.k = (real)sin(polar) * sign;
		}
		break;
	}
	case 7: // The angle from forward is fixed. The azimuth and the point in the spawn area are random.
	{
		point2f const *extents = particle_spawn_extents(system);
		seed = &g_random_seeds->seed;
		real azimuth;
		particle_random_fraction(seed, azimuth);
		azimuth *= 6.2831855f;
		real polar = particle_evaluate_scalar_property(&definition->angle, values) * 0.017453292f;
		real radial = (real)sin(polar);
		particle->position.x = 0.f;
		particle->position.y = random_real_between(seed, NULL, 0, -extents->x, extents->x);
		particle->position.z = random_real_between(seed, NULL, 0, -extents->y, extents->y);
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = (real)sin(azimuth) * radial;
		particle->velocity.k = (real)cos(azimuth) * radial;
		break;
	}
	case 8: // from a disc across the forward axis, up; the caller can then put it on a surface
	{
		real azimuth;
		particle_random_fraction(&g_random_seeds->seed, azimuth);
		azimuth *= 6.2831855f;
		real radius = particle_evaluate_scalar_property(&definition->radius, values);
		real distance;
		particle_random_fraction(&g_random_seeds->seed, distance);
		distance *= radius;
		particle->position.x = 0.f;
		particle->position.y = (real)sin(azimuth) * distance;
		particle->position.z = (real)cos(azimuth) * distance;
		particle->velocity.i = 0.f;
		particle->velocity.j = 0.f;
		particle->velocity.k = 1.f;
		break;
	}
	case 9: // from a line along the left axis, within the angle around forward
	{
		seed = &g_random_seeds->seed;
		real azimuth;
		particle_random_fraction(seed, azimuth);
		azimuth *= 6.2831855f;
		real angle = particle_evaluate_scalar_property(&definition->angle, values) * 0.017453292f;
		real polar;
		particle_random_fraction(seed, polar);
		polar *= angle;
		real radial = (real)sin(polar);
		real radius = particle_evaluate_scalar_property(&definition->radius, values);
		particle->position.x = 0.f;
		particle->position.y = random_real_between(seed, NULL, 0, -radius, radius);
		particle->velocity.i = (real)cos(polar);
		particle->velocity.j = (real)sin(azimuth) * radial;
		particle->velocity.k = (real)cos(azimuth) * radial;
		particle->position.z = 0.f;
		break;
	}
	default: __assume(0);
	}
	real speed_squared = length_sq3f(&particle->velocity);
	if (speed_squared != 0.f)
	{
		real inverse_speed = particle_inverse_sqrt(speed_squared);
		vector3f_scale(&particle->velocity, inverse_speed, &particle->velocity);
	}
	vector3f_scale(&particle->velocity, particle_evaluate_scalar_property(&definition->speed, values), &particle->velocity);
}

// Sets a new particle's lifetime (at least 0.01 seconds), rotation and position. The given velocity keeps its
// direction and takes the defined speed, but stays as it is when it is nearly zero.
// @retail 0x249aa0
void particle_initialize_at_point(s_particle_spawn_definition const *definition, s_particle_spawn_state *particle, point3f const *position, real const *values, vector3f const *velocity)
{
	real lifetime = particle_evaluate_scalar_property(&definition->lifetime, values);
	real speed_squared = velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k;
	particle->inverse_lifetime = 1.f / (lifetime > 0.01f ? lifetime : 0.01f);
	particle->rotation = particle_evaluate_scalar_property(&definition->rotation, values) * (1.f / 360.f);
	particle->position = *position;
	vector3f *out_velocity = &particle->velocity;
	*out_velocity = *velocity;
	if (speed_squared > 0.0001f * 0.0001f)
	{
		real inverse_speed = particle_inverse_sqrt(speed_squared);
		real speed = particle_evaluate_scalar_property(&definition->speed, values) * inverse_speed;
		/* Written this way to match the original's code. */
		volatile vector3f *target = out_velocity;
		target->i = speed * out_velocity->i;
		target->j *= speed;
		target->k *= speed;
	}
}
