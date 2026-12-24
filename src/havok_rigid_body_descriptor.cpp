// @flags /O2 /GL-
// The Havok rigid body type descriptor links rigid bodies to their parent entity type and callbacks.
#include "descriptor_callbacks.h"
#include "havok_body_motion_entity.h"

extern descriptor_callback const g_havok_rigid_body_callback_table[6];

struct s_havok_object_class_descriptor;
extern s_havok_object_class_descriptor g_havok_entity_type;

static char const rigid_body_class_name[] = "hkRigidBody";

struct s_havok_rigid_body_class
{
	c_havok_type_descriptor fields;
};

s_havok_rigid_body_class g_havok_rigid_body_type = {
	c_havok_type_descriptor((long)rigid_body_class_name, (long)&g_havok_entity_type, g_havok_rigid_body_callback_table, 0xc0, 0, 0, 0, 0)
};

// @retail 0x3112d0
void *c_havok_rigid_body::v3()
{
    return &g_havok_rigid_body_type;
}
