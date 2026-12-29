// @flags /O2 /GL-
// The type descriptor of capsule shapes. It names the descriptor it derives from, the callbacks for capsule
// descriptions, and the size of such a description, 0x30 bytes.
#include "physlib_type_descriptor.h"
#include "physlib_rounded_shape_types.h"
#include "physlib_tag_shape_queries.h"

enum
{
	k_capsule_description_size = 0x30
};

extern descriptor_callback const g_physlib_capsule_callback_table[k_physlib_descriptor_callback_count];

struct s_physlib_capsule_type
{
	c_physlib_type_descriptor fields;
};

// The first zero means the type has no name. The last four mean it declares no items or members of its own.
s_physlib_capsule_type g_physlib_capsule_type = {
	c_physlib_type_descriptor(0, (long)&g_physlib_rounded_shape_type, g_physlib_capsule_callback_table,
		k_capsule_description_size, 0, 0, 0, 0)
};

// Returns the shared capsule type descriptor.
// c_physics_capsule_shape::get_type_descriptor passes this pointer to its caller.
// @retail 0x2df310
s_physlib_capsule_type *c_physlib_capsule_type_source::physlib_capsule_get_type()
{
	return &g_physlib_capsule_type;
}
