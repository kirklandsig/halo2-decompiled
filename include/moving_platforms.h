/* Before physics, moving platforms wake nearby objects and mark them as riders. */

#ifndef MOVING_PLATFORMS_H
#define MOVING_PLATFORMS_H

union vector3f;

/* Move an unparented rider when its platform has a main body and two valid samples. Otherwise return false.
   If rotate and the platform allow turning, delta gets the platform velocity at the new position and velocity
   gets the rotated relative velocity. Otherwise delta gets displacement per second and velocity its original value. */
bool __fastcall object_move_with_platform(long object_index, vector3f *delta, bool rotate, vector3f *velocity);

/* The first platform to find a rider keeps it for this tick. Weapons, equipment, garbage and projectiles
   wait for the late update so they can use the platform's new motion. */
void __fastcall platform_mark_carried_objects(long object_index);

/* Sample the first body marked for carrier motion, falling back to the main body. Two consecutive samples
   give the carrier list entry a change in pose. With no body the entry becomes inactive. */
void __fastcall platform_update_motion(long object_index, long entry_index);

#endif
