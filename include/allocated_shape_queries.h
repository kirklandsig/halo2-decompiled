// Havok (third-party physics library): the constructor of a shape made on the heap from its description.
#ifndef ALLOCATED_SHAPE_QUERIES_H
#define ALLOCATED_SHAPE_QUERIES_H

#include "havok_shape_base.h"
#include "shape_query_base.h"

// Starts the shape with one reference and the user value of its description.
inline c_shape_query_base::c_shape_query_base(s_havok_shape_description_header const &info)
	: c_havok_object_base(1)
{
	user_value = info.user_value;
}

#endif
