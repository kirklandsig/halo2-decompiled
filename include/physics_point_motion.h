/* PHYSICS_POINT_MOTION.H: moving a point through a medium, with bounces
   (src/physics_point_motion.cpp, docs/physics_point_motion.md) */

#ifndef PHYSICS_POINT_MOTION_H
#define PHYSICS_POINT_MOTION_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_location;

long physics_move_point(dword flags, void const *mover_settings, s_location *location, long cell_slot,
	point3f *position, vector3f *velocity, vector3f const *force, vector3f *normal, short *material_type, real radius,
	real dt);

#endif
