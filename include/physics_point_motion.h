/* Moves a small point of matter, such as a contrail point or a node of an antenna, through air or water, with
   bounces (physics_point_motion.cpp). */

#ifndef PHYSICS_POINT_MOTION_H
#define PHYSICS_POINT_MOTION_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_location;

/* mover_settings is the point's physics definition and dt the length of the time step. force, normal and
   material_type may be NULL; the last two receive those of the last surface hit.
   flags: 1 samples the wind of cell_slot instead of the location's, and 2 then says the point is in water;
   4 moves the point without collision.
   The result has 1 for air or 2 for water, 4 when the point hit the level's own geometry and 8 when it hit a
   fog plane; it is 0 when dt is 0. */
long physics_move_point(dword flags, void const *mover_settings, s_location *location, long cell_slot,
	point3f *position, vector3f *velocity, vector3f const *force, vector3f *normal, short *material_type, real radius,
	real dt);

#endif
