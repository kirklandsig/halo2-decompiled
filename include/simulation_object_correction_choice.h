/* How an object is brought to a position that came over the network: at once, by its physics, or not at
   all. */

#ifndef SIMULATION_OBJECT_CORRECTION_CHOICE_H
#define SIMULATION_OBJECT_CORRECTION_CHOICE_H

union point3f;

enum e_motion_correction
{
	_correction_ignore,
	_correction_move_at_once,
	_correction_steer
};

enum e_host_motion_source
{
	_motion_from_host,
	_motion_for_local_unit
};

// Attached objects ignore corrections. Without a position, both distance tests are false.
long __stdcall simulation_object_choose_correction(long object_index, long mode, point3f const *position);

#endif
