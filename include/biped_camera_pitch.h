/* Moves a biped's eye as it looks down, and gives the horizontal axes of a view. Looking down draws the eye
   toward the camera marker, or toward the head marker if there is no camera marker.
   biped_camera_update_offset in bipeds.cpp saves the offset of that marker from the root node. */

#ifndef BIPED_CAMERA_PITCH_H
#define BIPED_CAMERA_PITCH_H

union vector3f;
union vector2f;
union point3f;

/* Gives the horizontal unit vectors that point forward and left in a view. For a nearly vertical view, uses
   the horizontal part of up as forward, reversing it when looking up. If both horizontal projections are
   shorter than 0.0001, falls back to the positive x axis. */
void __fastcall biped_camera_get_horizontal_axes(
	vector3f const *forward, vector3f const *up, vector2f *forward2d, vector2f *left2d);

/* Moves the eye at position toward the saved camera offset (camera_head_offset) as the biped looks down.
   The move starts at camera_interpolation_start and is complete at camera_interpolation_end, both downward
   pitch in radians. The biped definition holds these limits and scales the move along each axis separately.
   The target lies at least camera_exclusion_distance ahead of the root node. Leaves position alone if no
   offset is saved or if the end is not greater than the start. The view axes stay unchanged. */
void __fastcall biped_camera_apply_pitch_offset(
	long unit_index, point3f *position, vector3f *forward, vector3f *up);

#endif
