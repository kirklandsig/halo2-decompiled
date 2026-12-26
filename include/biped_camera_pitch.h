/* Moves the eye point of a unit towards the place of its head as the unit looks down. */

#ifndef BIPED_CAMERA_PITCH_H
#define BIPED_CAMERA_PITCH_H

union vector3f;
union vector2f;
union point3f;

/* For a nearly vertical view, uses the horizontal part of up as forward, reversing it when looking up. If
   both horizontal projections are shorter than 0.0001, falls back to the positive x axis. */
void __fastcall biped_camera_get_horizontal_axes(
	vector3f const *forward, vector3f const *up, vector2f *forward2d, vector2f *left2d);

/* Moves position towards the saved head offset as downward pitch crosses the range in the biped tag.
   Leaves position alone without an offset or a rising pitch range. The view axes stay unchanged. */
void __fastcall biped_camera_apply_pitch_offset(
	long unit_index, point3f *position, vector3f *forward, vector3f *up);

#endif
