#ifndef ALLOCATED_SHAPE_QUERIES_H
#define ALLOCATED_SHAPE_QUERIES_H

#include "shape_2de750.h"
#include "shape_query_base.h"

inline c_shape_query_base::c_shape_query_base(shape_info_2de750 const &info)
	: c_a(1)
{
	field_8 = info.user_value;
}

#endif
