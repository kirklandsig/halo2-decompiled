/* Tells the ai whether a grenade it wants to throw would fly freely to its target. */

#ifndef AI_PROJECTILE_CLEARANCE_H
#define AI_PROJECTILE_CLEARANCE_H

#include "base_definitions.h"
#include "real_math_types.h"

/* A shot blocker extends vertically from its center, with extra clearance around the biped. */
struct s_ai_capsule_view
{
	byte is_sphere;
	byte unknown01[3];
	point3f center;
	real axis_x;
	real axis_y;
	real height;
	long prop_ref_index;
	long object_index;
	real radius;
};

/* Tests the first 90 percent of flight time in steps of up to 0.2 seconds. */
bool __fastcall ai_projectile_path_is_clear(
	long actor_index, point3f const *origin, vector3f const *velocity, real flight_time, real gravity,
	long ignored_object_index, bool ignore_vehicles);

#endif
