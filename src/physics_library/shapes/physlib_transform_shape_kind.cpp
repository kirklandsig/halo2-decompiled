// @flags /O2 /GL-
// The collision dispatcher identifies a transform shape by kind 21.

#include "physlib_shape_type_names.h"
#include "physlib_tag_shape_queries.h"

// @retail 0x2de7a0
long c_physlib_transform_shape_kind::physlib_transform_shape_get_kind()
{
    return _physlib_shape_type_transform;
}
