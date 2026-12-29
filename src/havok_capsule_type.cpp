// @flags /O2 /GL-
// Havok (third-party physics library): the type descriptor of capsule shapes. It names the descriptor it
// derives from, the callbacks for capsule descriptions, and the size of such a description, 0x30 bytes.
#include "havok_type_descriptor.h"
#include "havok_rounded_shape_types.h"
#include "havok_tag_shape_queries.h"

enum
{
	k_capsule_description_size = 0x30
};

extern descriptor_callback const g_havok_capsule_callback_table[k_havok_descriptor_callback_count];

struct s_havok_capsule_type
{
	c_havok_type_descriptor fields;
};

// The first zero means the type has no name. The last four mean it declares no items or members of its own.
s_havok_capsule_type g_havok_capsule_type = {
	c_havok_type_descriptor(0, (long)&g_havok_rounded_shape_type, g_havok_capsule_callback_table,
		k_capsule_description_size, 0, 0, 0, 0)
};

// Returns the shared capsule type descriptor.
// c_physics_capsule_shape::get_type_descriptor passes this pointer to its caller.
// @retail 0x2df310
s_havok_capsule_type *c_havok_capsule_type_source::havok_capsule_get_type()
{
	return &g_havok_capsule_type;
}
