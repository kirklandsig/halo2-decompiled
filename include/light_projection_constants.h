/* The shader constants of the light that is about to be drawn. */

#ifndef LIGHT_PROJECTION_CONSTANTS_H
#define LIGHT_PROJECTION_CONSTANTS_H

#include "base_definitions.h"

struct s_light_shape_view;
struct s_light_projection_constants;
struct s_light_frame_view;
struct s_light_projection_definition;
union vector3f;
struct vector4f;

/* Builds the light's projection, falloff and colors in result.
   A sphere requires depth from the light. Near-plane mode needs a cone's near distance.
   Parallel lights use the texture rows already in result. In near-plane mode they also
   keep the existing depth and falloff rows.
   Copies both texture rows to unshifted_u_axis and unshifted_v_axis before applying the offsets.
   Scales both colors, halves them once for a peak above 1 or twice above 2, then clamps to [0, 1].
   halving_count receives 0, 1 or 2. */
void __fastcall light_build_projection_constants(
	s_light_shape_view *light_shape, s_light_projection_constants *result, s_light_frame_view *light_frame,
	s_light_projection_definition *light_definition,
	vector3f const *primary_color, vector3f const *secondary_color, real light_intensity, long *halving_count,
	vector4f *unshifted_u_axis, vector4f *unshifted_v_axis);

#endif
