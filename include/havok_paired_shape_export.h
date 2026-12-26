/* A paired collision shape uses one child for bounds and another for ray tests. */

#ifndef HAVOK_PAIRED_SHAPE_EXPORT_H
#define HAVOK_PAIRED_SHAPE_EXPORT_H

#include "shape_user_value.h"

struct s_havok_paired_shape_description
{
	long user_value;
	long bounding_shape;
	long ray_target;
};

class c_havok_paired_shape_source
{
public:
	c_havok_shape_user_value shape_header; // Reference header followed by the user value.
	long bounding_shape;
	long ray_target;

	void havok_paired_shape_export_description(s_havok_paired_shape_description *out) const;
};

/* Copy the user value and both child pointers without taking references. */
void __cdecl havok_paired_shape_get_description(
	c_havok_paired_shape_source const *object, s_havok_paired_shape_description *out);

#endif
