/* The source of a motion update and the distance to its position decide whether to ignore it,
   move the object at once or steer toward it. */

#ifndef SIMULATION_OBJECT_CORRECTION_CHOICE_H
#define SIMULATION_OBJECT_CORRECTION_CHOICE_H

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

union point3f;

/* Returns an e_motion_correction. Attached objects follow their parent. For a local unit, only a
   large error warrants a move. Mode 2 rejects large jumps from the controlling player. In other
   cases a small error or null position selects steering for units and crates, an immediate move for
   other objects. Outside distributed clients, a blocked biped capsule can force steering. */
long __stdcall simulation_object_choose_correction(long object_index, long mode, point3f const *position);

#endif
