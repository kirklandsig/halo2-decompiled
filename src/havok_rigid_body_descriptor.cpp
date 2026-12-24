// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "rigid_body_311ba0.h"

extern descriptor_callback const g_414108[6];

struct s_havok_object_class_descriptor;
extern s_havok_object_class_descriptor g_480b40;

static char const rigid_body_class_name[] = "hkRigidBody";

struct s_havok_rigid_body_class
{
	c_havok_type_descriptor fields;
};

s_havok_rigid_body_class g_480608 = {
	c_havok_type_descriptor((long)rigid_body_class_name, (long)&g_480b40, g_414108, 0xc0, 0, 0, 0, 0)
};

// @retail 0x3112d0
void *c_havok_rigid_body::v3()
{
    return &g_480608;
}
