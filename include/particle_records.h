/* The records of the particles: a particle (g_particle_pool), the emitter it comes from (g_particle_emitter_pool)
   and the definition of an emitter in a tag. A location (particle_locations.h) owns emitters, and a system
   (effects.h) owns locations. */

#ifndef PARTICLE_RECORDS_H
#define PARTICLE_RECORDS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "particle_properties.h"

/* With any other coordinate system the particles move with their emitter. */
enum
{
	_particle_world_space = 0
};

enum
{
	_particle_at_rest_bit = 3,
	_particle_collision_countdown_bit = 13,  /* the first of three */

	k_particle_dead_flag = 1,  /* the next update removes it */
	k_particle_touches_surface_flag = 2,  /* and has started its impact effect, until a collision test finds nothing */
	k_particle_created_flag = 4,  /* set at birth and not read */
	k_particle_at_rest_flag = 1 << _particle_at_rest_bit,  /* and no longer moves */
	k_particle_on_floor_flag = 0x10,  /* the last surface it hit is nearly level, so it comes to rest once it is slow */
	k_particle_flags_mask = 0x1fff,
	k_particle_collision_countdown_mask = 0xe000,

	k_particle_collision_test_interval = 5,  /* updates */
};

/* How far off a surface a particle is put after a hit */
#define k_particle_distance_from_surface 0.005f

/* A particle. Its position and velocity are in the world, or relative to the emitter if the system moves with its
   effect. */
struct s_particle_datum
{
	short salt;
	union
	{
		word flags;
		struct
		{
			word : 13;
			word collision_countdown : 3;  /* updates to wait before the next collision test */
		};
	};
	long next_index;  /* in the emitter's list */
	real normalized_age;  /* 0 at birth, 1 at the end of its life */
	real inverse_lifetime;  /* per second */
	real system_age_at_birth;
	union
	{
		struct
		{
			word horizontal_flip_seed;
			word sequence_seed;
			word property_seed;
			word mesh_seed;
		};
		word random_seeds[4];
	};
	point3f position;
	vector3f velocity;  /* per second */
	real rotation_rate;  /* turns per second */
	real rotation_phase;  /* turns */
	dword color;
};
CHECK_SIZE(s_particle_datum, 0x40);
CHECK_OFFSET(s_particle_datum, flags, 0x2);
CHECK_OFFSET(s_particle_datum, next_index, 0x4);
CHECK_OFFSET(s_particle_datum, random_seeds, 0x14);
CHECK_OFFSET(s_particle_datum, position, 0x1c);
CHECK_OFFSET(s_particle_datum, velocity, 0x28);
CHECK_OFFSET(s_particle_datum, rotation_rate, 0x34);
CHECK_OFFSET(s_particle_datum, color, 0x3c);

struct s_particle_emitter_definition;
struct s_particle_input_cache;
struct s_particle_system_datum;
struct transform4x3f;

/* An emitter and the list of its particles. For a first person model its place is relative to the camera. */
struct s_particle_emitter_datum
{
	short salt;
	word particle_count;
	long first_particle_index;
	long next_index;  /* in the location's list */
	real emission_accumulator;  /* the part of a particle that is due but not made yet */
	matrix3x3 rotation;
	point3f position;
	point3f previous_position;  /* at the update before */

	void particle_emitter_update_emission(real time_step, s_particle_system_datum *particle_system,
		s_particle_emitter_definition *definition, s_particle_input_cache *inputs,
		transform4x3f const *source_transform, dword color);
};
CHECK_SIZE(s_particle_emitter_datum, 0x4c);
CHECK_OFFSET(s_particle_emitter_datum, emission_accumulator, 0xc);
CHECK_OFFSET(s_particle_emitter_datum, rotation, 0x10);
CHECK_OFFSET(s_particle_emitter_datum, position, 0x34);
CHECK_OFFSET(s_particle_emitter_datum, previous_position, 0x40);

/* Where the shape of an emitter makes particles, and which way they leave. x is forward, y left and z up. */
enum e_particle_emitter_shape
{
	_particle_emitter_shape_point = 0,  /* within the angle around forward */
	_particle_emitter_shape_ring_outward = 1,  /* a circle around the forward axis, straight outwards */
	_particle_emitter_shape_sphere_outward = 2,
	_particle_emitter_shape_sphere_inward = 3,
	_particle_emitter_shape_ring_cone = 4,  /* a circle around the forward axis, at the angle from forward */
	_particle_emitter_shape_sphere_cone = 5,  /* a sphere, within the angle around forward */
	_particle_emitter_shape_area_edge = 6,  /* the edge of the effect's area, outwards at the angle from forward */
	_particle_emitter_shape_area = 7,  /* anywhere in the effect's area, at the angle from forward */
	_particle_emitter_shape_disc = 8,  /* a disc across the forward axis; the particle is put on the surface above it */
	_particle_emitter_shape_line = 9,  /* a line along the left axis, within the angle around forward */
};

/* The properties that are the same for all particles of an emitter */
enum
{
	k_particle_emitter_alpha_is_shared_flag = 1,
	k_particle_emitter_color_is_shared_flag = 2,
	_particle_emitter_scale_is_shared_bit = 2,
};

/* An emitter in a tag */
struct s_particle_emitter_definition
{
	byte unknown00[4];
	long motion_rules_index;  /* a tag (particle_motion_rules.cpp), or NONE */
	s_particle_property rate;  /* particles per 1/30 second */
	s_particle_property lifetime;  /* seconds */
	s_particle_property speed;
	s_particle_property rotation_rate;  /* degrees per second */
	s_particle_property scale;
	s_particle_property color;
	s_particle_property alpha;
	long shape;  /* e_particle_emitter_shape */
	s_particle_property radius;  /* of the shape */
	s_particle_property angle;  /* degrees */
	vector3f offset;  /* from the place of the system */
	real yaw_offset;
	real pitch_offset;
	dword shared_flags;
	dword input_mask;  /* the inputs that scale, color and alpha need */
};
CHECK_SIZE(s_particle_emitter_definition, 0xb8);
CHECK_OFFSET(s_particle_emitter_definition, rate, 0x8);
CHECK_OFFSET(s_particle_emitter_definition, lifetime, 0x18);
CHECK_OFFSET(s_particle_emitter_definition, scale, 0x48);
CHECK_OFFSET(s_particle_emitter_definition, shape, 0x78);
CHECK_OFFSET(s_particle_emitter_definition, radius, 0x7c);
CHECK_OFFSET(s_particle_emitter_definition, offset, 0x9c);
CHECK_OFFSET(s_particle_emitter_definition, yaw_offset, 0xa8);
CHECK_OFFSET(s_particle_emitter_definition, shared_flags, 0xb0);
CHECK_OFFSET(s_particle_emitter_definition, input_mask, 0xb4);

#endif
