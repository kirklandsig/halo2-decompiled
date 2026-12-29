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

/* Builds the light's projection, falloff and colors in result. Falloff is the fade near the light.
   Each texture, depth and falloff row consists of an axis and its bias
   (s_light_projection_constants in render_pass_states.h).
   For a sphere, the projection_mode of light_projection_tag must be _light_depth_from_light, because
   _light_depth_from_near_plane needs a cone's near distance (e_light_projection_mode).
   Parallel lights keep the origin and use the texture rows already in result. The shared rows start
   at zero and can retain values from an earlier light. With _light_depth_from_near_plane they also
   keep the existing depth and falloff rows.
   Copies both texture rows to unshifted_u_axis and unshifted_v_axis before applying the offsets.
   Scales both colors, halves them once for a peak above 1 or twice above 2, then clamps to [0, 1].
   halving_count receives 0, 1 or 2. */
void __fastcall light_build_projection_constants(
	s_light_shape_view *light_shape, s_light_projection_constants *result, s_light_frame_view *light_frame,
	s_light_projection_definition *light_projection_tag,
	vector3f const *primary_color, vector3f const *secondary_color, real light_intensity, long *halving_count,
	vector4f *unshifted_u_axis, vector4f *unshifted_v_axis);

#endif
