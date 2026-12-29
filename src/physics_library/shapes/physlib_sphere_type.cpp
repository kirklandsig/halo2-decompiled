// @flags /O2 /GL-
// The sphere type descriptor inherits both settings from the rounded shape type, the user value and radius.
// Its callbacks initialize a description, create a sphere from it and copy both settings back into a description.
// Applying a description to an existing sphere changes only the user value.
#include "physlib_type_descriptor.h"
#include "physlib_shape_descriptions.h"
#include "physlib_rounded_shape_types.h"
#include "physlib_tag_shape_queries.h"

extern descriptor_callback const g_physlib_sphere_callback_table[k_physlib_descriptor_callback_count];

struct s_physlib_sphere_type
{
	c_physlib_type_descriptor fields;
};

s_physlib_sphere_type g_physlib_sphere_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_rounded_shape_type, g_physlib_sphere_callback_table,
		(long)sizeof(s_physlib_radius_description), 0, 0, 0, 0)
};

// @retail 0x2df3f0
s_physlib_sphere_type *c_physlib_sphere_type_source::physlib_sphere_get_type()
{
	return &g_physlib_sphere_type;
}
