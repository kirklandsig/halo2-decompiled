/* Before physics, moving platforms wake nearby objects and mark them as riders.
   After physics, each platform that asked for a late update (one after physics) takes a sample of its pose and
   velocity. The change between two samples moves the items and projectiles among its riders. Nothing here moves
   a unit. Bipeds read the platform's velocity instead (moving_platform_velocity.h). A platform whose updates
   wait for the end of the tick, such as one just created, takes no sample. */

#ifndef MOVING_PLATFORMS_H
#define MOVING_PLATFORMS_H

union vector3f;

/* Moves an unparented rider with its platform and returns true if it applies the platform's motion.
   The platform needs a main body and two valid samples. Its change in pose can be zero.
   On success it subtracts the platform's motion from the rider's velocity. The caller moves the rider
   by the remaining velocity, then adds platform_velocity back.
   The caller uses impact_velocity for collisions. If rotate and the platform allow turning,
   platform_velocity is measured at the new position and impact_velocity is the rider's rotated
   velocity relative to the platform. Otherwise platform_velocity is displacement per second and
   impact_velocity is the rider's velocity before subtraction.
   A false result leaves both outputs untouched. The caller initializes impact_velocity to the rider's velocity. */
bool __fastcall object_move_with_platform(long object_index, vector3f *platform_velocity, bool rotate,
	vector3f *impact_velocity);

/* Wake the objects near a platform and mark them as its riders. The first platform to find a rider keeps it
   for this tick. Weapons, equipment, garbage and projectiles wait for the end of the tick so they can use the
   platform's new motion. */
void __fastcall platform_mark_carried_objects(long object_index);

/* Records the platform's pose and velocities for its riders. entry_index is the platform's entry in
   g_object_carrier_list. The sample is of the first body marked for carrier motion, or else of the main body.
   Two consecutive samples give the entry a change in pose. With no body the entry becomes inactive. */
void __fastcall platform_update_motion(long object_index, long entry_index);

#endif
