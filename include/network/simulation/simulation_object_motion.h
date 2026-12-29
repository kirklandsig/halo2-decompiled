/* Carries out the correction to an object's motion that simulation_object_choose_correction chose, immediately or through
   the object's physics. */

#ifndef SIMULATION_OBJECT_MOTION_H
#define SIMULATION_OBJECT_MOTION_H

union vector3f;
union point3f;

/* Applies the selected correction. selection is an e_motion_correction and motion_source an e_motion_source, both from
   simulation_object_correction_choice.h. Position and velocities are optional. For an immediate move, supply up whenever
   forward is supplied. For an immediate move, a null forward keeps both axes. Steering keeps each missing axis separately.
   The ignore selection changes nothing.
   Steering needs at least one velocity. It skips a biped that is dead on the ground, plays a death animation or was hit in
   a lethal region (biped_skips_steering). Only when steering does _motion_from_controlling_player leave out small changes
   of velocity. */
void __fastcall simulation_object_correct_motion(
	long selection, long object_index, vector3f const *linear, long motion_source, point3f const *position,
	vector3f const *forward, vector3f const *up, vector3f const *angular);

#endif
