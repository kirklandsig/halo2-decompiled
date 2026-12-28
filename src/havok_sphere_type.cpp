// @flags /O2 /GL-
// The sphere type descriptor links spheres to their rounded shape base and supplies the description callbacks.
// The sphere inherits its entire description from the base. The callbacks create spheres,
// read their descriptions and write only the user value back to an existing sphere.
#include "havok_type_descriptor.h"
#include "havok_shape_descriptions.h"
#include "havok_rounded_shape_types.h"
#include "havok_tag_shape_queries.h"

extern descriptor_callback const g_havok_sphere_callback_table[k_havok_descriptor_callback_count];

struct s_havok_sphere_type
{
	c_havok_type_descriptor fields;
};

s_havok_sphere_type g_havok_sphere_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_sphere_callback_table,
		(long)sizeof(s_havok_radius_description), 0, 0, 0, 0)
};

// @retail 0x2df3f0
s_havok_sphere_type *c_havok_sphere_type_source::havok_sphere_get_type()
{
	return &g_havok_sphere_type;
}
