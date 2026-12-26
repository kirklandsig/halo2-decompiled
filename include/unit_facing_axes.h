/* A unit can walk forward, backward or sideways while aiming at a target. */

#ifndef UNIT_FACING_AXES_H
#define UNIT_FACING_AXES_H

union vector3f;

/* Choose a facing from movement (reference), aim (direction) and current facing (fallback).
   A unit already facing sideways can aim farther from perpendicular and still face sideways.
   Either output may be null. Axes are 0 forward, 1 back, 2 left and 3 right. On the ground only
   horizontal movement counts. In 3D a sideways choice returns axis 2 and a zero vector.
   Without usable movement, report axis 0 and keep the aim in 3D. On the ground use the normalized
   horizontal aim, or the current facing if that aim is too short to normalize. */
void __fastcall unit_snap_facing_to_axis(
	vector3f const *reference, vector3f const *direction, vector3f const *fallback, bool three_dimensional,
	vector3f *result, short *axis_index);

#endif
