/* The simulation corrects an object's motion immediately or through its physics. */

#ifndef SIMULATION_OBJECT_MOTION_H
#define SIMULATION_OBJECT_MOTION_H

union vector3f;
union point3f;

/* Applies the e_motion_correction selection. Position and velocities are optional. For an immediate
   move, supply up whenever forward is supplied. A null forward keeps both axes.
   Steering needs at least one velocity and skips freely moving bipeds. Only when steering does
   mode 2 filter small velocity changes from the controlling player. The ignore selection changes nothing. */
void __fastcall simulation_object_correct_motion(
	long selection, long object_index, vector3f const *linear, long mode, point3f const *position,
	vector3f const *forward, vector3f const *up, vector3f const *angular);

#endif
