/* Before physics, moving platforms wake nearby objects and mark them as riders. */

#ifndef MOVING_PLATFORMS_H
#define MOVING_PLATFORMS_H

union vector3f;

/* When the rider turns with the platform, delta gets the platform velocity at the new position and
   velocity gets the rider's rotated relative velocity. */
bool __fastcall object_move_with_platform(long object_index, vector3f *delta, bool rotate, vector3f *velocity);

/* The first platform to find a rider keeps it for this tick. Weapons, equipment, garbage and projectiles
   (mask 0x3c) wait for the late update so they can use the platform's new motion. */
void __fastcall platform_mark_carried_objects(long object_index);

/* The first body marked with flag 0x10 takes precedence over the component's default body. One sample
   makes the entry active. Two consecutive samples give a valid change in pose. */
void __fastcall platform_update_motion(long object_index, long entry_index);

#endif
