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

/* Builds the light's projection and falloff from its shape and placement. old20 and old30 receive the
   texture rows before the offset. */
void __fastcall light_build_projection_constants(
	s_light_shape_view *light_shape, s_light_projection_constants *result, s_light_frame_view *light_frame, s_light_projection_definition *light_definition,
	vector3f const *c_in, vector3f const *d_in, real scale, long *mode, vector4f *old20, vector4f *old30);

/* Queues every ribbon of two or more points. The mask has a bit for each mode that is to be drawn. */
void __stdcall contrails_queue_all_ribbons(dword mask);

#endif
