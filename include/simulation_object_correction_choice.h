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
	_motion_for_local_unit,
	_motion_from_controlling_player
};

union point3f;

/* Chooses whether to ignore a motion update, move the object at once or steer toward it, and returns an
   e_motion_correction. mode tells where the update came from (e_host_motion_source). Attached objects ignore the
   update. A null position counts as zero error. For _motion_for_local_unit, accept a host correction only beyond
   3 world units (8 for vehicles). _motion_from_controlling_player rejects jumps beyond 2 world units (5 for
   vehicles). For _motion_from_host and accepted player updates, small errors select steering for units and crates.
   Other moves are immediate, except that outside distributed clients a blocked biped capsule can force
   steering. */
long __stdcall simulation_object_choose_correction(long object_index, long mode, point3f const *position);

#endif
