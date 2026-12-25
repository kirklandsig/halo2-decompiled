/* Turns the facing of a walking unit to one of the four axes of its movement, so that it walks forward,
   backward or sideways. */

#ifndef UNIT_FACING_AXES_H
#define UNIT_FACING_AXES_H

union vector3f;

/* Snaps direction to a movement axis of reference (0 forward, 1 back, 2 left, 3 right). */
void __fastcall unit_snap_facing_to_axis(
	vector3f const *reference, vector3f const *direction, vector3f const *fallback, bool three_dimensional,
	vector3f *result, short *axis_index);

#endif
