// @flags /O2 /GL-
// The type descriptor of Havok's rigid bodies. It names the type and links it to its parent, the entity type,
// and to the callbacks that create a body from a description, a plain record of its settings, and write a body
// back into one. havok_type_descriptor.h explains descriptors and their callbacks.
#include "descriptor_callbacks.h"
#include "havok_body_motion_entity.h"
#include "havok_motion_description.h"
#include "havok_rigid_body_descriptor.h"
#include "havok_class_descriptors.h"

extern descriptor_callback const g_havok_rigid_body_callback_table[k_havok_descriptor_callback_count];

static char const rigid_body_class_name[] = "hkRigidBody";

// A struct of its own, so that the header can name the object without the class of descriptors.
struct s_havok_rigid_body_class
{
	c_havok_type_descriptor fields;
};

s_havok_rigid_body_class g_havok_rigid_body_type = {
	// A body is created from an s_havok_body_description.
	// The four zeros mean that the type declares no items and no members of its own.
	c_havok_type_descriptor((long)rigid_body_class_name, (long)&g_havok_entity_type,
		g_havok_rigid_body_callback_table, (long)sizeof(s_havok_body_description), 0, 0, 0, 0)
};

// Gives the type descriptor of rigid bodies.
// @retail 0x3112d0
void *c_havok_rigid_body::get_type_descriptor()
{
    return &g_havok_rigid_body_type;
}
