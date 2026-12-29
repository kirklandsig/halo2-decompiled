/* Rebuilds a unit's aim or look direction in world coordinates after the PC version clamps its yaw and pitch. */

#ifndef UNIT_AIM_DIRECTIONS_H
#define UNIT_AIM_DIRECTIONS_H

#if GAME_BUILD

#include <math.h>
#include "vector_magnitudes.h"

/* Turns a yaw (i) and a pitch (j) in a frame into a direction. Like the original this rounds only the three results. */
inline void unit_direction_from_frame_angles(vector3f *direction, transform4x3f const *frame, vector2f const *angles)
{
	double cosine = cos((double)angles->j);
	double forward = cos((double)angles->i) * cosine;
	double left = sin((double)angles->i) * cosine;
	double up = sin((double)angles->j);

	direction->i = (real)(frame->up.i * up + frame->left.i * left + frame->forward.i * forward);
	direction->j = (real)(frame->up.j * up + frame->left.j * left + frame->forward.j * forward);
	direction->k = (real)(frame->up.k * up + frame->left.k * left + frame->forward.k * forward);
}

#endif

#endif
