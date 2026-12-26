/* The renderer groups transparent surfaces as it collects visible objects. The depth and position
   of a group determine where all its surfaces go in the draw order. */

#ifndef DEPTH_GROUPS_STORAGE_H
#define DEPTH_GROUPS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "material_records_storage.h"

/* The last index is k_no_depth_group, so only the preceding slots can hold groups. */
enum { k_depth_group_limit = 1 << k_visible_entry_depth_group_bits };

/* Submitting an object and its children can start a camouflage or overlay group. */
enum e_depth_group_type
{
	_depth_group_camouflage = 1,  /* drawn over a copy of the screen, several groups at once */
	_depth_group_overlay = 3,  /* with an overlay from a function of the object, one by one */
};

/* The material override supplies the depth, world position and screen rectangle.
   A camouflage draw can take unused groups of any type whose rectangles miss all those already chosen.
   The renderer sorts them together using their minimum depth and the center of their combined world bounds. */
struct s_transparent_depth_group
{
	real depth;
	point3f position;
	byte projected_rectangle[sizeof(box2f)];
	long type;  /* e_depth_group_type */
};

/* The tail of s_visible_geometry_globals, starting at entries. The count reaches one past
   the highest group index seen, even when some indices were skipped. */
struct s_depth_groups_storage
{
	s_transparent_depth_group entries[k_depth_group_limit];
	long count;
};

CHECK_SIZE(s_transparent_depth_group, 0x24);
CHECK_OFFSET(s_depth_groups_storage, count, 0x480);
CHECK_LAYOUT(offsetof(s_visible_geometry_globals, entries) == 0x4c152c - 0x4c0b78 &&
	offsetof(s_visible_geometry_globals, entry_count) == 0x4c19ac - 0x4c0b78);

#endif
