// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.

#include "shape_contact_listener.h"
#include "havok_type_descriptor.h"

struct s_havok_shape_base_type;
extern s_havok_shape_base_type g_havok_shape_base_type;

struct s_havok_contact_listener_type
{
    c_havok_type_descriptor fields;
};

s_havok_contact_listener_type g_havok_contact_listener_type = {
    c_havok_type_descriptor(0, (long)&g_havok_shape_base_type, 0, 4, 0, 0, 0, 0) // verified at 0x378f40
};

// @retail 0x2fdfa0
void *c_shape_contact_listener::v3()
{
    return &g_havok_contact_listener_type;
}
