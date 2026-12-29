/* Chooses how an object is brought to a motion that came over the network: not at all, at once or by steering, which
   gives it the motion's velocities plus limited corrections toward the motion's position and axes. The source of the
   motion and the distance to its position decide.
   simulation_object_correct_motion in simulation_object_motion.h carries the choice out. */

#ifndef SIMULATION_OBJECT_CORRECTION_CHOICE_H
#define SIMULATION_OBJECT_CORRECTION_CHOICE_H

/* What to do with a motion that arrived for an object. */
enum e_motion_correction
{
	_correction_ignore,
	_correction_move_at_once,
	_correction_steer /* give it the motion's velocities, adjusted so that the physics brings it closer */
};

/* Whose motion an update brings. The first two come from the host: _motion_for_local_unit if a player on the receiving
   client controls the object, _motion_from_host if not. The third is what a player's machine reports to the host about
   the unit or vehicle that the player controls. */
enum e_motion_source
{
	_motion_from_host,
	_motion_for_local_unit,
	_motion_from_controlling_player
};

union point3f;

/* Chooses whether to ignore a motion update, move the object at once or steer toward it, and returns an
   e_motion_correction. motion_source tells where the update came from (e_motion_source). Attached objects ignore the
   update. A null position counts as zero error. For _motion_for_local_unit, accept a host correction only beyond
   3 world units (8 for vehicles). _motion_from_controlling_player rejects jumps beyond 2 world units (5 for
   vehicles). For _motion_from_host and accepted player updates, small errors select steering for units and crates.
   Other moves are immediate, with one exception. Every machine except a client of a distributed game tests
   a biped's first shape if it is a capsule. The test subtracts the contact margin and 0.001 world units
   from the radius, keeping at least the contact margin. Contact at the new position selects steering. */
long __stdcall simulation_object_choose_correction(long object_index, long motion_source, point3f const *position);

#endif
