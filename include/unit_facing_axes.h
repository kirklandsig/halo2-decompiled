/* A unit can walk forward, backward or sideways while aiming at a target. */

#ifndef UNIT_FACING_AXES_H
#define UNIT_FACING_AXES_H

union vector3f;

/* Choose a facing from movement (reference), aim (direction) and current facing (fallback).
   Either output may be null. Axes are 0 forward, 1 back, 2 left and 3 right. In 3D the side axes
   are zero. Without movement, report forward and keep the aim, using its horizontal direction
   on the ground or fallback if the aim is vertical. */
void __fastcall unit_snap_facing_to_axis(
	vector3f const *reference, vector3f const *direction, vector3f const *fallback, bool three_dimensional,
	vector3f *result, short *axis_index);

#endif
