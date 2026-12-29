/* The game wraps a child shape to account for its owning body's motion in collision queries. */

#ifndef PHYSLIB_SWEPT_SHAPE_CREATION_H
#define PHYSLIB_SWEPT_SHAPE_CREATION_H

#include "base_definitions.h"

class c_physlib_swept_shape;

/* Returns a wrapper that retains the child at wrapped_shape and records owner as its body.
   Contact queries sweep the shape only above requested_threshold, in world units per second.
   This replaces the initial threshold of 10. The speed reduction is one quarter of the requested
   threshold. An impact can slow the body to the threshold minus that reduction. */
c_physlib_swept_shape *__fastcall physlib_shape_create_swept_child(
	long wrapped_shape, void *owner, real requested_threshold);

#endif
