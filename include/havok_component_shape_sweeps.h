/* Gives a body that can move a swept shape in place of its own. */

#ifndef HAVOK_COMPONENT_SHAPE_SWEEPS_H
#define HAVOK_COMPONENT_SHAPE_SWEEPS_H

#include "base_definitions.h"

struct s_havok_sweep_body_view;
struct s_havok_sweep_builder;

/* Gives a body a swept shape and sets flag 0x10 of its component, if swept collision is on. Keyframed and
   fixed bodies (motion kinds 6 and 7) keep their shape. The sweep builder that callers pass is the
   component itself. */
s_havok_sweep_body_view *__fastcall havok_component_enable_body_sweep(
	s_havok_sweep_body_view *body, s_havok_sweep_builder *component, real width_fraction);

#endif
