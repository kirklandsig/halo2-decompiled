/* How air, water, gravity and collisions move an antenna node or a point on a contrail. */

#ifndef PHYSICS_POINT_MOTION_H
#define PHYSICS_POINT_MOTION_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_location;

/* Advances position and velocity by dt seconds using the point's physics definition and optional
   force. Radius is in world units. Updates location when the new leaf is known. Stops after three
   bounces. Optional normal and material_type receive the last hit and stay untouched without a hit.
   Flag 1 samples wind at cell_slot and takes water from flag 2. Otherwise the location gives wind
   in air. Flag 4 skips collisions. Returns 1 for air or 2 for water, plus 4 for a level hit and 8
   for a fog plane hit. A zero time step changes nothing and returns zero. */
long physics_move_point(dword flags, void const *mover_settings, s_location *location, long cell_slot,
	point3f *position, vector3f *velocity, vector3f const *force, vector3f *normal,
	short *material_type, real radius, real dt);

#endif
