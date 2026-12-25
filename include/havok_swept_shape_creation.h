/* The game wraps a child shape to account for its owning body's motion in collision queries. */

#ifndef HAVOK_SWEPT_SHAPE_CREATION_H
#define HAVOK_SWEPT_SHAPE_CREATION_H

#include "base_definitions.h"

class c_havok_swept_shape;

/* The settings replace the initial threshold of 10 with the requested speed threshold and set the
   reduction to one quarter of that speed. */
c_havok_swept_shape *__fastcall havok_shape_create_swept_child(
	long wrapped_shape, void *owner, real requested_threshold);

#endif
