/* The steering of an actor on foot. */

#ifndef ACTOR_BIPED_STEERING_H
#define ACTOR_BIPED_STEERING_H

union vector3f;

/* Steers toward the path point at path_offset. */
void __stdcall actor_update_biped_movement(
	long actor_index, vector3f const *path_offset, vector3f *facing_out, short *axis_out, vector3f *movement_out,
	bool *turning, bool *reached);

#endif
