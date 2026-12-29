/* Reading an animation's movement, turn, position keys and affected nodes. The movement is how far the whole
   object goes and turns in each frame. A position key gives one frame's position relative
   to the object's origin in the object's own coordinates. */

#ifndef ANIMATION_FRAME_MOTION_H
#define ANIMATION_FRAME_MOTION_H

#include "base_definitions.h"

union vector3f;
struct s_animation_data_sizes;

/* One animation, or clip, as these functions read it: an s_animation_data with an unsigned frame_info_type. */
struct s_animation_motion_data
{
	byte *data;
	s_animation_data_sizes *sizes;
	byte node_count;
	byte frame_info_type; /* e_animation_movement */
	short frame_count;

	/* Reads the displacement and the turn in radians of one frame, from 0 through frame_count - 1.
	   Components that the clip does not store are zero. */
	void movement_get(vector3f *out, long frame, real *turn);
};

/* Averages the movement of all frames. The translation is divided by the frames less one,
   but the turn by all of them. The movement of a single frame stays as it is. */
void __fastcall animation_compute_average_movement(
	s_animation_motion_data *clip, vector3f *average_movement, real *turn);

/* Reads the position of a frame and its change to the next frame. The change is zero at the
   last frame, and both are zero for an animation without position keys. */
void __fastcall animation_sample_position_key(
	s_animation_motion_data *clip, vector3f *position_out, vector3f *delta_out, long index);

/* Adds the nodes that the animation moves to dest, a mask with one bit per node. A node counts if it is rotated,
   moved or scaled. Bits already set stay. Nodes with a fixed pose count only if the animation contains static data. */
void __fastcall animation_merge_node_flags(s_animation_motion_data *clip, byte *dest);

#endif
