/* A particle system keeps a list of the locations where it emits. Each location has emitters, and each emitter has a
   list of its particles. Besides the record of a location and the functions for these lists, this header has the
   transform in which an emitter's particles are drawn and the way particles fade with distance. */

#ifndef PARTICLE_LOCATIONS_H
#define PARTICLE_LOCATIONS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_particle_location_link_count = 3 }; /* the two ends of the emitter list and the next location */

struct s_particle_emitter_datum;
struct s_effect_particle_system_definition;

/* A place where a particle system emits. The simulation starts a box at the location and expands it
   to include each emitter's surviving particles before applying that emitter's motion rules.
   It then builds the sphere (bounds_center, bounds_radius) around the box with room for particle size.
   Positions relative to the emitter enter the bounds without conversion to world space.
   A collision can move a particle after its position enters the bounds.
   A location index holds the pool slot in its low 16 bits and the salt in its high 16 bits.
   The salt lets a lookup detect an old index after the pool reuses the slot. */
struct s_particle_location_datum
{
	short salt;
	byte for_first_person;  /* The location is on a first person weapon or arms. Only emitter-space
	                           particles then need the camera transform. */
	byte random; /* Drawn once at creation, 0 to 254. Particle properties use this value divided by 255. */
	union
	{
		struct
		{
			long first_emitter_index; /* Both ends are NONE for an empty list. */
			long last_emitter_index;
			long next_index; /* Next location in this system, or NONE. */
		};
		long link_indices[k_particle_location_link_count];
	};
	point3f position;
	real distance_fade;  /* 1 fully visible, 0 too near or too far */
	point3f bounds_center;
	real bounds_radius;
	/* Last frame counted as visible. A location counts even if distance fades it out.
	   The first person drawing pass also counts world locations as seen, and the world
	   pass counts first person locations as seen. Missing a whole frame can cost the
	   location its particles. */
	union
	{
		dword last_visible_frame;
		long signed_last_visible_frame; /* the same number for the signed comparison in particle_simulation.cpp */
	};
};
CHECK_SIZE(s_particle_location_datum, 0x34);
CHECK_OFFSET(s_particle_location_datum, for_first_person, 2);
CHECK_OFFSET(s_particle_location_datum, random, 3);
CHECK_OFFSET(s_particle_location_datum, first_emitter_index, 4);
CHECK_OFFSET(s_particle_location_datum, last_emitter_index, 8);
CHECK_OFFSET(s_particle_location_datum, next_index, 0xc);
CHECK_OFFSET(s_particle_location_datum, position, 0x10);
CHECK_OFFSET(s_particle_location_datum, distance_fade, 0x1c);
CHECK_OFFSET(s_particle_location_datum, bounds_center, 0x20);
CHECK_OFFSET(s_particle_location_datum, bounds_radius, 0x2c);
CHECK_OFFSET(s_particle_location_datum, last_visible_frame, 0x30);
CHECK_OFFSET(s_particle_location_datum, signed_last_visible_frame, 0x30);

/* Releases all particles of an emitter without starting their death effects. */
void __fastcall particle_emitter_clear_particles(s_particle_emitter_datum *emitter);

/* Append the emitter, setting both ends of the list if it was empty. */
void __fastcall particle_location_link_emitter(
	s_particle_emitter_datum *emitter, long *first_index, long *last_index);

/* Adds a location to the end of a particle system's list. */
void __fastcall particle_system_link_location(
	s_particle_location_datum *particle_location, long *first_index, long *last_index);

/* Gives the rotation and position that take an emitter's particles to world space, through rotation_result and
   position_result. For first person models (for_first_person) the emitter's transform is relative to the camera. It is
   converted into the caller's rotation and position, and the results point there. Otherwise the results point at the
   emitter's own transform. */
void __fastcall particle_get_draw_transform(
	matrix3x3 *rotation, s_particle_emitter_datum const *emitter, point3f *position,
	matrix3x3 const **rotation_result, point3f const **position_result, bool for_first_person);

/* Creates a particle location at the origin with no emitters, fully visible, and gives its index, or NONE
   when the pool is full. */
long __fastcall particle_location_create();

/* Releases a particle location with its emitters and their particles. It does not take the location out of
   its particle system's list. */
void __stdcall particle_location_delete(long particle_location_index);

/* Sums the emitters' stored counts. A particle marked dead still counts until it is removed. */
long __fastcall particle_location_count_particles(s_particle_location_datum *particle_location);

/* Returns how visible particles are at a viewing distance: 0 at or beyond the near and far limits of the
   definition, 1 between its two fade ranges. The distance is in world units, adjusted for zoom. During a cutscene
   the result is always 1. */
real __fastcall particle_get_distance_fade(s_effect_particle_system_definition const *definition, real distance);

#endif
