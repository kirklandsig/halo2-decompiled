/* The depth groups: transparent geometry that is drawn together, placed among the other transparent items by
   the depth and position of its group. The renderer fills them while it collects the visible geometry. */

#ifndef DEPTH_GROUPS_STORAGE_H
#define DEPTH_GROUPS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"
#include "material_records_storage.h"

/* One depth group. projected_rectangle is a box2f, its bounds on the screen. Groups of type 1 that do not
   overlap there are queued as one item, and groups of type 3 one by one. */
struct s_transparent_depth_group
{
    real depth;
    point3f position;
    byte projected_rectangle[0x10];
    long type;
};

/* The 32 groups and the number in use, which follows them directly. */
struct s_depth_groups_storage
{
    s_transparent_depth_group entries[32];
    long count;
};

/* They are the last part of the material records, which s_visible_geometry_globals calls entries. */

typedef char assert_depth_group_size[(sizeof(s_transparent_depth_group) == 0x24) ? 1 : -1];
typedef char assert_depth_groups_count[(offsetof(s_depth_groups_storage, count) == 0x480) ? 1 : -1];
typedef char assert_depth_groups_place[(offsetof(s_visible_geometry_globals, entries) == 0x4c152c - 0x4c0b78 &&
    offsetof(s_visible_geometry_globals, entry_count) == 0x4c19ac - 0x4c0b78) ? 1 : -1];

#endif
