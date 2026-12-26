// @flags /O2 /GL-
// The Havok rigid body type descriptor links rigid bodies to their parent entity type and callbacks.
#include "descriptor_callbacks.h"
#include "havok_body_motion_entity.h"
#include "havok_rigid_body_descriptor.h"
#include "havok_class_descriptors.h"

extern descriptor_callback const g_havok_rigid_body_callback_table[6];

static char const rigid_body_class_name[] = "hkRigidBody";

struct s_havok_rigid_body_class
{
	c_havok_type_descriptor fields;
};

s_havok_rigid_body_class g_havok_rigid_body_type = {
	// The 0xc0 bytes describe the creation record. The body itself occupies 0xa0 bytes.
	c_havok_type_descriptor((long)rigid_body_class_name, (long)&g_havok_entity_type,
		g_havok_rigid_body_callback_table, 0xc0, 0, 0, 0, 0)
};

// @retail 0x3112d0
void *c_havok_rigid_body::get_type_descriptor()
{
    return &g_havok_rigid_body_type;
}
