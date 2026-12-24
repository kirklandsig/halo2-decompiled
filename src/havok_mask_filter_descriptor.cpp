// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of a static
// object in .data.
#include "descriptor_callbacks.h"
#include "contact_rule_filter.h"

extern descriptor_callback const g_413090[6];
struct s_havok_filter_class;
extern s_havok_filter_class g_48057c;

struct s_havok_mask_filter_descriptor
{
	c_havok_type_descriptor fields;
};

s_havok_mask_filter_descriptor g_48039c = {
	c_havok_type_descriptor(0, (long)&g_48057c, g_413090, 0x84, 0, 0, 0, 0) // verified at 0x378d60
};

// @retail 0x2fbac0
void *c_havok_bsp_collision_filter::v3()
{
    return &g_48039c;
}
