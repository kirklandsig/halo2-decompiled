/* Swept shapes let a moving body test the space it crosses in one tick. */

#ifndef HAVOK_COMPONENT_SHAPE_SWEEPS_H
#define HAVOK_COMPONENT_SHAPE_SWEEPS_H

#include "base_definitions.h"

struct s_havok_sweep_body_view;
struct s_havok_sweep_builder;

/* Returns body unchanged if sweeps are off or the body is fixed or keyframed. Otherwise replaces
   its shape and marks the component as swept. The speed threshold covers half the upper width
   times width_fraction plus the contact margin in one tick. Returns the same body. */
s_havok_sweep_body_view *__fastcall havok_component_enable_body_sweep(
	s_havok_sweep_body_view *body, s_havok_sweep_builder *component, real width_fraction);

#endif
