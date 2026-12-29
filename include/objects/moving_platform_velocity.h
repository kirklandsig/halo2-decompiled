/* The velocity of the moving platform under an object, such as a lift. Movement and aiming use it. The platforms
   store their velocities in the slots of g_object_carrier_list. */

#ifndef MOVING_PLATFORM_VELOCITY_H
#define MOVING_PLATFORM_VELOCITY_H

union vector3f;

/* Writes the velocity of the platform that carries the object and returns true. It is the velocity at the object's
   position, including the platform's rotation. The platform is that of the object's root parent, in this tick or the
   last. Its slot must be active, which means that the last sample found a body. The caller can also require that the
   platform turns its riders. Failure leaves velocity alone.
   object_index must name a live object: unlike platform_get_velocity, this function does not check for NONE. */
bool __fastcall object_get_platform_velocity(
	long object_index, vector3f *velocity, bool require_rotates_riders);

/* Writes the platform's stored linear velocity and returns true if the platform has a slot.
   The slot can be inactive or reused. An inactive slot gives its last velocity, and a reused
   one can still give that of the platform before. NONE or an unlisted platform returns false
   and leaves velocity alone. */
bool __fastcall platform_get_velocity(long object_index, vector3f *velocity);

#endif
