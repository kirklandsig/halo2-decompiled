/* What screen_quad_get_vertex_attribute (src/render_lights_shadows_sky.cpp) needs to know about a quad over the
   screen that is drawn with up to four textures. */

#ifndef SCREEN_QUAD_PARAMETERS_H
#define SCREEN_QUAD_PARAMETERS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

/* depth is the distance from the viewer. Each texture has an offset, a scale and a weight that pulls its
   coordinates toward the center of the quad, in full from the radius high on and not at all below low. The
   distortion moves the four textures apart, each toward another corner. scale multiplies the place of the
   corners. */
struct s_screen_quad_parameters
{
	real depth;
	real distortion;
	point2f offsets[4];
	point2f scales[4];
	real weights[4];
	real low, high, scale;
	long count;
};
CHECK_SIZE(s_screen_quad_parameters, 0x68);

/* What the callback of a screen quad is asked for */
enum e_screen_quad_attribute
{
	_screen_quad_position = 0,
	_screen_quad_first_texture = 1,
	_screen_quad_second_texture = 2,
	_screen_quad_third_texture = 3,
	_screen_quad_fourth_texture = 4,
	_screen_quad_plain_coordinates = 5,
};

#endif
