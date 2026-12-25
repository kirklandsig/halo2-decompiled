/* How an object is brought to a position that came over the network: at once, by its physics, or not at
   all. */

#ifndef SIMULATION_OBJECT_CORRECTION_CHOICE_H
#define SIMULATION_OBJECT_CORRECTION_CHOICE_H

union point3f;

/* Returns 0 to ignore the motion, 1 to apply it immediately or 2 to steer through physics. Attached
   objects always return 0. Without a position, both distance tests are false. */
long __stdcall simulation_object_choose_correction(long object_index, long mode, point3f const *position);

#endif
