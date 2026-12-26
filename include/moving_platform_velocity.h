/* Movement and aiming use the velocities stored in the slots of g_object_carrier_list. */

#ifndef MOVING_PLATFORM_VELOCITY_H
#define MOVING_PLATFORM_VELOCITY_H

union vector3f;

/* Use the root parent's platform this tick or last. An active platform supplies its velocity at the
   object's position, including rotation. Optionally require that it turns riders. Failure leaves velocity alone. */
bool __fastcall object_get_platform_velocity(
	long object_index, vector3f *velocity, bool require_rotates_riders);

/* Returns the linear velocity stored in the platform's slot, even if inactive or reused.
   NONE or an unlisted platform returns false and leaves velocity alone. */
bool __fastcall platform_get_velocity(long object_index, vector3f *velocity);

#endif
