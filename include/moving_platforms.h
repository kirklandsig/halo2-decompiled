/* Before physics, moving platforms wake nearby objects and mark them as riders.
   After physics, each platform that asked for a late update (one after physics) takes a sample of its pose and
   velocity. The change between two samples moves its riders. A platform whose updates wait for the end of
   the tick, such as one just created, takes no sample. */

#ifndef MOVING_PLATFORMS_H
#define MOVING_PLATFORMS_H

union vector3f;

/* Move an unparented rider when its platform has a main body and two valid samples. Otherwise return false.
   On success the caller moves the rider by its remaining velocity, then adds delta back to that velocity.
   If rotate and the platform allow turning, delta gets the platform velocity at the new position and velocity
   gets the rider's rotated relative velocity. Otherwise delta gets the displacement per second and velocity
   gets the rider's velocity before that amount is subtracted from it. */
bool __fastcall object_move_with_platform(long object_index, vector3f *delta, bool rotate, vector3f *velocity);

/* Wake the objects near a platform and mark them as its riders. The first platform to find a rider keeps it
   for this tick. Weapons, equipment, garbage and projectiles wait for the end of the tick so they can use the
   platform's new motion. */
void __fastcall platform_mark_carried_objects(long object_index);

/* Sample the first body marked for carrier motion, falling back to the main body. Two consecutive samples
   give the platform's entry in g_object_carrier_list a change in pose. With no body the entry becomes
   inactive. */
void __fastcall platform_update_motion(long object_index, long entry_index);

#endif
