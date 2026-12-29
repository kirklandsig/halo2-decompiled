/* Full-screen passes draw a rectangle or grid with up to four textures. The vertex callback
   shifts the samples for blur and can pull them toward the center. */

#ifndef SCREEN_QUAD_PARAMETERS_H
#define SCREEN_QUAD_PARAMETERS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

/* Attributes requested from screen_quad_get_vertex_attribute. */
enum e_screen_quad_attribute
{
	_screen_quad_position = 0,
	_screen_quad_first_texture = 1,
	_screen_quad_second_texture = 2,
	_screen_quad_third_texture = 3,
	_screen_quad_fourth_texture = 4,
	_screen_quad_plain_coordinates = 5, /* 0 to 1 across the rectangle, without a transform */
};

enum { k_screen_quad_texture_count = _screen_quad_fourth_texture - _screen_quad_first_texture + 1 };

/* The draw supplies one transform per texture. Scale the sample coordinates before adding offsets.
   Radius is zero at the center and reaches one at the midpoint of each edge. It stays at one
   farther out, including the corners. Equal thresholds apply the full weight everywhere. */
struct s_screen_quad_parameters
{
	real depth; /* Distance from the viewer. */
	real distortion; /* Shift each sample by half this many pixels on each axis before scaling.
	                    The four textures shift toward different corners. */
	point2f offsets[k_screen_quad_texture_count];
	point2f scales[k_screen_quad_texture_count];
	real weights[k_screen_quad_texture_count]; /* Fraction toward the center. Negative values push samples outward. */
	real low; /* Radius at which the weight starts at zero. */
	real high; /* Radius at which the weight reaches its full value. */
	real scale; /* Multiplies the vertex position in x and y. */
	long count; /* Number of textures. Higher slots have no coordinates. */
};
CHECK_SIZE(s_screen_quad_parameters, 0x68);

#endif
