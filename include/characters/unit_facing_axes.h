/* Chooses which way a walking unit faces, so that it walks forward, backward or sideways while
   aiming at a target. */

#ifndef UNIT_FACING_AXES_H
#define UNIT_FACING_AXES_H

union vector3f;

/* The way a unit faces, relative to its movement. A unit that faces left of its path walks to its own right, so
   _facing_axis_left has the value of _movement_axis_right (actor_path_maneuvers.h). Orders of command scripts and
   axis_override in s_actor_view use the same values. */
enum
{
	_facing_axis_forward = 0,
	_facing_axis_backward = 1,
	_facing_axis_left = 2,
	_facing_axis_right = 3,
	k_facing_axis_count = 4
};

/* Turns the facing of a unit to the axis of its movement that suits its aim. Writes the direction to result and the
   _facing_axis_ value to axis_index. Either output may be null.
   An aim nearly across the movement gives a sideways axis unless it points nearly straight up or down.
   A unit that already faces sideways keeps doing so for a wider range of aims.
   On the ground only horizontal movement counts. In three dimensions a sideways choice gives
   _facing_axis_left and a zero vector.
   Without usable movement the axis is _facing_axis_forward and result is the aim. On the ground the result is
   the normalized horizontal aim, or the current facing if the horizontal aim is too short to normalize. */
void __fastcall unit_snap_facing_to_axis(
	vector3f const *movement, vector3f const *aim, vector3f const *current_facing, bool three_dimensional,
	vector3f *result, short *axis_index);

#endif
