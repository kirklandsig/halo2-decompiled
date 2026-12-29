// @flags /O2 /GL-
// Every shape description starts with a user value that defaults to zero.
// The base shape descriptor covers this field for all derived shapes.

#include "physlib_shape_descriptions.h"
#include "physlib_type_descriptor.h"
#include "physlib_shape_user_value.h"
#include "physlib_object_base.h"
#include "shape_user_value.h"

// @retail 0x2df1e0
s_physlib_shape_description::s_physlib_shape_description()
{
	user_value = 0;
}

struct s_physlib_shape_base_type
{
	c_physlib_type_descriptor fields;
};

s_physlib_shape_base_type g_physlib_shape_base_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_base_type_descriptor, 0,
		(long)sizeof(s_physlib_shape_description), 0, 0, 0, 0)
};

// @retail 0x2df1f0
s_physlib_shape_base_type *c_physlib_shape_user_value::physlib_shape_get_base_type()
{
	return &g_physlib_shape_base_type;
}

// @retail 0x2df200
void c_physlib_shape_user_value::physlib_shape_set_user_value(long const *value)
{
	user_value = *value;
}

// @retail 0x2df210
void c_physlib_shape_user_value::physlib_shape_get_user_value(long *value) const
{
	*value = user_value;
}
