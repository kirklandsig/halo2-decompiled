// @flags /O2 /GL-
// The BSP collision filter adds rules for the level's collision geometry.
// It shares its descriptor with its base class, the collision group filter.
// The callbacks create a plain collision group filter and initialize, export and apply its settings.
#include "descriptor_callbacks.h"
#include "contact_rule_filter.h"
#include "physlib_world_object_dispatch.h"

enum
{
	k_mask_filter_description_size = sizeof(s_physlib_mask_filter_settings)
};

extern descriptor_callback const g_physlib_mask_filter_callback_table[k_physlib_descriptor_callback_count];

struct s_physlib_mask_filter_descriptor
{
	c_physlib_type_descriptor fields;
};

// The type has no name of its own. Its parent is the filter type, and its lists of items and members are empty.
s_physlib_mask_filter_descriptor g_physlib_mask_filter_type =
{
	c_physlib_type_descriptor(0, (long)&g_physlib_filter_type, g_physlib_mask_filter_callback_table,
		k_mask_filter_description_size, 0, 0, 0, 0)
};

// @retail 0x2fbac0
void *c_physlib_bsp_collision_filter::get_type_descriptor()
{
	return &g_physlib_mask_filter_type;
}
