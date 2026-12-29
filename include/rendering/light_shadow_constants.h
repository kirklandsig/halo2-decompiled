/* The size of the shadow map of a light, and the vertex shader constants to draw into it. */

#ifndef LIGHT_SHADOW_CONSTANTS_H
#define LIGHT_SHADOW_CONSTANTS_H

#include "base_definitions.h"

struct s_light_frame_view;
struct s_light_shape_view;
struct s_light_projection_definition;

/* Whether the shadow map of a light gets a border, and why. light_shadow_set_constants stores the answer in the
   shadow_border_mode of g_shader_input_state. */
enum e_shadow_border_mode
{
	_shadow_border_none = 0,
	_shadow_border_filtered = 1,   /* the light's shadow_filter_mode is 0 and its filter fade is above zero */
	_shadow_border_no_caster = 2,  /* nothing in the queue of shadow casters casts a shadow */
};

/* Chooses the size of the light's shadow map and sets the constants for its depth, direction, border and texture
   projection. Clears all four texture stages and applies that at once.
   An object shadow keeps its fixed target size unless the view requests a full map. Other maps fit the cone and
   its aspect ratio. */
void __fastcall light_shadow_set_constants(
	s_light_frame_view const *light_frame, s_light_shape_view const *light_shape,
	s_light_projection_definition const *light_projection_tag);

#endif
