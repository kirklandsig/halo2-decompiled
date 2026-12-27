/* Swept shapes let a moving body test the space it crosses in one tick. */

#ifndef HAVOK_COMPONENT_SHAPE_SWEEPS_H
#define HAVOK_COMPONENT_SHAPE_SWEEPS_H

#include "base_definitions.h"

struct s_havok_sweep_body_view;
struct s_havok_sweep_builder;

/* Enables swept collision for the body and returns the same body. Pass the body's physics
   component as the sweep builder.
   Does nothing if sweeps are off or motion is fixed or keyframed. A keyframed body follows
   prescribed motion. Otherwise marks the component as swept and builds a swept shape.
   Bounding volumes keep their original shape. The speed threshold in world units per second is
   (maximum_width * width_fraction * 0.5 + contact margin) * ticks per second. */
s_havok_sweep_body_view *__fastcall havok_component_enable_body_sweep(
	s_havok_sweep_body_view *body, s_havok_sweep_builder *component, real width_fraction);

#endif
