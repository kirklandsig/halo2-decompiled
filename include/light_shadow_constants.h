/* The size of the shadow map of a light, and the constants to draw into it. */

#ifndef LIGHT_SHADOW_CONSTANTS_H
#define LIGHT_SHADOW_CONSTANTS_H

#include "base_definitions.h"

struct s_light_frame_view;
struct s_light_shape_view;
struct s_light_projection_definition;

/* Sets the depth, direction and texture projection for the shadow map. An object shadow keeps its fixed target
   size unless the view requests a full map. Other maps fit the cone and its aspect ratio. */
void __fastcall light_shadow_set_constants(
	s_light_frame_view const *light_frame, s_light_shape_view const *light_shape,
	s_light_projection_definition const *light_definition);

#endif
