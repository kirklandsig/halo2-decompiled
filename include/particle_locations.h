/* How a particle system links locations, emitters and particles. */

#ifndef PARTICLE_LOCATIONS_H
#define PARTICLE_LOCATIONS_H

#include "base_definitions.h"

struct s_particle_emitter_datum;
struct s_particle_location_datum;
struct matrix3x3;
struct s_particle_frame;
union point3f;
struct s_distance_fade;

/* Releases all particles of an emitter without starting their death effects. */
void __fastcall particle_emitter_clear_particles(s_particle_emitter_datum *emitter);

void __fastcall particle_location_link_emitter(
	s_particle_emitter_datum *emitter, long *first_index, long *last_index);

/* Adds a location to the end of a particle system's list. */
void __fastcall particle_system_link_location(
	s_particle_location_datum *particle_location, long *first_index, long *last_index);

/* For first person models (is_first_person), converts the camera-relative emitter transform to world space and
   returns pointers to the caller's rotation and position. Otherwise the pointers refer directly to the
   emitter's transform. */
void __fastcall particle_get_draw_transform(
	matrix3x3 *rotation, s_particle_frame const *frame, point3f *position,
	matrix3x3 const **rotation_result, point3f const **position_result, bool is_first_person);

/* Creates a particle location at the origin with no emitters, fully visible, and gives its index, or NONE
   when the pool is full. */
long __fastcall particle_location_create();

/* Releases a particle location with its emitters and their particles. It does not take the location out of
   its particle system's list. */
void __stdcall particle_location_delete(long particle_location_index);

/* Sums the emitters' stored counts without walking their particle lists. */
long __fastcall particle_location_count_particles(s_particle_location_datum *particle_location);

/* How visible particles are at a distance: 0 outside the near and far distances, 1 between the two fade
   ranges. While a cutscene plays it is always 1. */
real __fastcall particle_get_distance_fade(s_distance_fade const *fade, real distance);

#endif
