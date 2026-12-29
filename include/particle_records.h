/* The records of a particle, of an emitter and of an emitter's definition in a tag. The record of a particle
   system is in effects.h and that of a location in particle_locations.h.
   Each particle system owns locations. Each location has emitters in g_particle_emitter_pool,
   each with a list of particles in g_particle_pool. An emitter definition in the system's tag
   sets emission, initial properties, motion rules and drawn properties. */

#ifndef PARTICLE_RECORDS_H
#define PARTICLE_RECORDS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "particle_properties.h"

/* The coordinate system of a particle system's definition (effects.h). Every other value makes the particles move
   with their emitter. */
enum
{
	_particle_world_space = 0
};

/* The flags of a particle, and how many updates its collision tests leave out */
enum
{
	_particle_at_rest_bit = 3,
	_particle_collision_countdown_bit = 13,  /* the first of three */

	k_particle_dead_flag = 1,  /* removed in the next removal pass, which precedes collision tests */
	k_particle_touches_surface_flag = 2,  /* Suppress repeated impact effects until a miss. */
	k_particle_created_flag = 4,  /* set at birth and not read */
	k_particle_at_rest_flag = 1 << _particle_at_rest_bit,  /* and no longer moves */
	k_particle_on_floor_flag = 0x10,  /* The surface just hit faces up: its normal's z exceeds 0.8.
	   At 0.25 world units per second or less the particle comes to rest on it. */
	k_particle_flags_mask = 0x1fff,
	k_particle_collision_countdown_mask = 0xe000,

	k_particle_collision_test_interval = 5,  /* updates */
	k_particle_collision_countdown_bits = 3,
	k_particle_random_seed_count = 4,
};

/* How far off a surface a particle is put after a hit */
#define k_particle_distance_from_surface 0.005f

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
	_particle_emitter_shape_disc = 8,  /* disc across the forward axis, projected onto a surface in world space */
	_particle_emitter_shape_line = 9,  /* a line along the left axis, within the angle around forward */
};

/* The properties that are the same for all particles of an emitter, in s_particle_emitter_definition::shared_flags */
enum
{
	k_particle_emitter_alpha_is_shared_flag = 1,
	k_particle_emitter_color_is_shared_flag = 2,
	_particle_emitter_scale_is_shared_bit = 2,  /* the number of the bit, whose mask is 4 */
};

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
			word : _particle_collision_countdown_bit;
			word collision_countdown : k_particle_collision_countdown_bits;  /* Updates to skip. */
		};
	};
	long next_index;  /* next in the emitter's list, or NONE */
	real normalized_age;  /* Fraction of a lifetime elapsed. Above 1 the particle dies or starts over. */
	real inverse_lifetime;  /* per second */
	real system_age_at_birth; /* Normalized age of the system when it emitted this particle. */
	/* Random numbers drawn at birth. Properties can vary with all four, which are their inputs random_0 to random_3
	   in this order. Three of them have a second use, which gives them their names. */
	union
	{
		struct
		{
			word horizontal_flip_seed;
			word sequence_seed; /* Selects the bitmap's sequence and the vertical flip. */
			word property_seed; /* has no use but as input random_2 */
			word mesh_seed; /* Selects one of a particle model's meshes. */
		};
		word random_seeds[k_particle_random_seed_count];
	};
	point3f position;
	vector3f velocity;  /* per second */
	real rotation_rate;  /* turns per second */
	real rotation_phase;  /* turns */
	dword color; /* Packed color supplied at birth. */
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

/* An emitter and the list of its particles. On a first person model its transform stays relative
   to the camera only if the particles move with the emitter. */
struct s_particle_emitter_datum
{
	short salt;
	word particle_count;
	long first_particle_index; /* NONE when empty. */
	long next_index;  /* next in the location's list, or NONE */
	real emission_accumulator;  /* the part of a particle that is due but not made yet */
	matrix3x3 rotation;
	point3f position;
	point3f previous_position;  /* at the update before */

	/* Move with source_transform when supplied and emit for time_step seconds. Carry fractions
	   into the next update. An emitter set to wait until empty accrues nothing while occupied.
	   Each attempt spends one particle even if the effect is hidden or the pool is full. */
	void particle_emitter_update_emission(real time_step, s_particle_system_datum *particle_system,
		s_particle_emitter_definition *definition, s_particle_input_cache *inputs,
		transform4x3f const *source_transform, dword color);
};
CHECK_SIZE(s_particle_emitter_datum, 0x4c);
CHECK_OFFSET(s_particle_emitter_datum, emission_accumulator, 0xc);
CHECK_OFFSET(s_particle_emitter_datum, rotation, 0x10);
CHECK_OFFSET(s_particle_emitter_datum, position, 0x34);
CHECK_OFFSET(s_particle_emitter_datum, previous_position, 0x40);

/* One emitter in a particle system definition, in the same order as the live emitters. */
struct s_particle_emitter_definition
{
	byte unknown00[4];
	long motion_rules_index;  /* a tag (particle_motion_rules.cpp), or NONE */
	s_particle_property rate;  /* particles per 1/30 second */
	s_particle_property lifetime;  /* seconds */
	s_particle_property speed; /* World units per second. */
	s_particle_property rotation_rate;  /* degrees per second */
	s_particle_property scale;
	s_particle_property color;
	s_particle_property alpha;
	long shape;  /* e_particle_emitter_shape */
	s_particle_property radius;  /* of the shape */
	s_particle_property angle;  /* degrees */
	vector3f offset;  /* from the place of the system */
	real yaw_offset; /* Radians. */
	real pitch_offset; /* Radians. */
	dword shared_flags;  /* k_particle_emitter_alpha_is_shared_flag, k_particle_emitter_color_is_shared_flag */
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
