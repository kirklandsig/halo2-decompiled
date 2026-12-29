/* Swept shapes let a moving body test the space it crosses in one tick. */

#ifndef PHYSLIB_COMPONENT_SHAPE_SWEEPS_H
#define PHYSLIB_COMPONENT_SHAPE_SWEEPS_H

#include "base_definitions.h"

class c_physlib_rigid_body_view;
struct s_physlib_sweep_builder;

/* Enables swept collision for the body and returns the same body. Pass the body's physics
   component as the sweep builder.
   Does nothing if sweeps are off or motion is fixed or keyframed. A keyframed body follows
   prescribed motion. Otherwise marks the component as swept and builds a swept shape.
   Bounding volumes keep their original shape.
   Contact queries use the sweep only while the body moves faster than a speed threshold.
   The threshold in world units per second is
   (maximum_width * width_fraction * 0.5 + contact margin) * ticks per second.
   maximum_width is the largest width that physlib_shape_get_dimensions estimates for the shape. */
c_physlib_rigid_body_view *__fastcall physlib_component_enable_body_sweep(
	c_physlib_rigid_body_view *body, s_physlib_sweep_builder *component, real width_fraction);

#endif
