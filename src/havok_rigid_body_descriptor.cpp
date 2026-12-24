// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "rigid_body_311ba0.h"

extern descriptor_callback const g_414108[6];

struct s_class_descriptor_315b40;
extern s_class_descriptor_315b40 g_480b40;

static char const rigid_body_class_name[] = "hkRigidBody";

struct object_480608
{
	eight_values_2d96c0 fields;
};

object_480608 g_480608 = {
	eight_values_2d96c0((long)rigid_body_class_name, (long)&g_480b40, g_414108, 0xc0, 0, 0, 0, 0)
};

// @retail 0x3112d0
void *c_311ba0::v3()
{
    return &g_480608;
}
