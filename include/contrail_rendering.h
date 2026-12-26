/* Queuing contrail ribbons for transparent drawing and building texture and color constants for projected lights. */

#ifndef CONTRAIL_RENDERING_H
#define CONTRAIL_RENDERING_H

#include "base_definitions.h"

struct s_light_shape_view;
struct s_light_projection_constants;
struct s_light_frame_view;
struct s_light_projection_definition;
union vector3f;
struct vector4f;

/* Writes the projection and falloff to result. Copies both texture rows to unshifted_u_axis and
   unshifted_v_axis before applying the offsets. Parallel lights use the texture rows already in result.
   Scales both colors, halves them once for a peak above 1 or twice above 2, then clamps to [0, 1].
   halving_count receives 0, 1 or 2. */
void __fastcall light_build_projection_constants(
	s_light_shape_view *light_shape, s_light_projection_constants *result, s_light_frame_view *light_frame,
	s_light_projection_definition *light_definition,
	vector3f const *primary_color, vector3f const *secondary_color, real scale, long *halving_count,
	vector4f *unshifted_u_axis, vector4f *unshifted_v_axis);

/* Queues ribbons with at least two points and a loaded texture. Bit n of mask selects
   ribbons whose e_contrail_mode is n. */
void __stdcall contrails_queue_all_ribbons(dword mask);

#endif
