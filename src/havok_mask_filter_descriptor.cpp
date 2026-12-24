// @flags /O2 /GL-
// The BSP collision filter shares its type descriptor with the collision group filter.
#include "descriptor_callbacks.h"
#include "contact_rule_filter.h"

extern descriptor_callback const g_havok_mask_filter_callback_table[6];
struct s_havok_filter_class;
extern s_havok_filter_class g_havok_filter_type;

struct s_havok_mask_filter_descriptor
{
	c_havok_type_descriptor fields;
};

s_havok_mask_filter_descriptor g_havok_mask_filter_type = {
	c_havok_type_descriptor(0, (long)&g_havok_filter_type, g_havok_mask_filter_callback_table, 0x84, 0, 0, 0, 0)
};

// @retail 0x2fbac0
void *c_havok_bsp_collision_filter::v3()
{
    return &g_havok_mask_filter_type;
}
