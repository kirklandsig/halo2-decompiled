/* Checks where the transparent depth groups and their count sit in s_visible_geometry_list
   (visible_geometry_list.h). The renderer groups transparent surfaces as it collects visible objects.
   The depth and position of a group determine where all its surfaces go in the draw order. */

#ifndef DEPTH_GROUPS_STORAGE_H
#define DEPTH_GROUPS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "visible_geometry_list.h"

/* The depth groups start at depth_groups, with their count immediately after the last slot. */
CHECK_LAYOUT(offsetof(s_visible_geometry_list, depth_group_count) - offsetof(s_visible_geometry_list, depth_groups) == 0x480);
CHECK_LAYOUT(offsetof(s_visible_geometry_list, depth_groups) == 0x4c152c - 0x4c0b78 &&
	offsetof(s_visible_geometry_list, depth_group_count) == 0x4c19ac - 0x4c0b78);

#endif
