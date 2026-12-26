/* Draws the contrails: turns the points of each contrail into a ribbon of two vertices per point and
   queues it with the transparent geometry. */

#ifndef CONTRAIL_RENDERING_H
#define CONTRAIL_RENDERING_H

#include "base_definitions.h"

struct s_light_shape_view;
struct s_light_projection_constants;
struct s_light_frame_view;
struct s_light_projection_definition;
union vector3f;
struct vector4f;

/* Builds the light's projection, falloff and colors from its shape and placement. unshifted_u_axis and
   unshifted_v_axis receive the texture rows before the offset. The colors are limited to 0 to 1; halving_count tells how
   often they were halved for it. */
void __fastcall light_build_projection_constants(
	s_light_shape_view *light_shape, s_light_projection_constants *result, s_light_frame_view *light_frame, s_light_projection_definition *light_definition,
	vector3f const *primary_color, vector3f const *secondary_color, real scale, long *halving_count,
	vector4f *unshifted_u_axis, vector4f *unshifted_v_axis);

/* Queues every ribbon of two or more points. The mask has a bit for each mode (e_contrail_mode) that is to be drawn. */
void __stdcall contrails_queue_all_ribbons(dword mask);

#endif
