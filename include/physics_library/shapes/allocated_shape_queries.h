/* A collision shape built from a description carries its user value and starts with one reference. */

#ifndef ALLOCATED_SHAPE_QUERIES_H
#define ALLOCATED_SHAPE_QUERIES_H

#include "physlib_shape_base.h"
#include "shape_query_base.h"

inline c_shape_query_base::c_shape_query_base(s_physlib_shape_description_header const &info)
	: c_physlib_object_base(1)
{
	user_value = info.user_value;
}

#endif
