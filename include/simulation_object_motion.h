/* How an object takes over a position, axes and velocities that came over the network, in the way that
   simulation_object_choose_correction chose: put there at once, or steered there by its velocities. */

#ifndef SIMULATION_OBJECT_MOTION_H
#define SIMULATION_OBJECT_MOTION_H

union vector3f;
union point3f;

/* A selection of 0 leaves the object alone, 1 moves it at once and 2 steers it using supplied velocities. */
void __fastcall simulation_object_correct_motion(
	long selection, long object_index, vector3f const *linear, long mode, point3f const *position,
	vector3f const *forward, vector3f const *up, vector3f const *angular);

#endif
