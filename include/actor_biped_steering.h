/* An actor on foot turns, walks, jumps or climbs to reach the next point on its path. */

#ifndef ACTOR_BIPED_STEERING_H
#define ACTOR_BIPED_STEERING_H

union vector3f;

/* Uses the offset to the next waypoint to choose facing, walking axis and throttle. Updates turning when
   deciding whether to turn in place and reached when checking arrival. Climbs test the surface instead of
   horizontal distance. */
void __stdcall actor_update_biped_movement(
	long actor_index, vector3f const *path_offset, vector3f *facing_out, short *axis_out, vector3f *movement_out,
	bool *turning, bool *reached);

#endif
