/* Movement and aiming use the velocities that platform_update_motion records in g_object_carrier_list. */

#ifndef MOVING_PLATFORM_VELOCITY_H
#define MOVING_PLATFORM_VELOCITY_H

union vector3f;

/* The root parent identifies the platform for this tick or the last. */
bool __fastcall object_get_platform_velocity(
	long object_index, vector3f *velocity, bool definition_flag_required);

/* A listed platform supplies its last recorded linear velocity even when its entry is inactive. */
bool __fastcall platform_get_velocity(long object_index, vector3f *velocity);

#endif
