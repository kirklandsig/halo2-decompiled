/* The depth groups: transparent geometry that is drawn together, placed among the other transparent items by
   the depth and position of its group. The renderer fills them while it collects the visible geometry. */

#ifndef DEPTH_GROUPS_STORAGE_H
#define DEPTH_GROUPS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "material_records_storage.h"

/* projected_rectangle holds screen bounds as a box2f. A type 1 group starts a draw item that can include
   unused groups of any type whose bounds overlap none already selected. Type 3 groups also have a separate
   pass that queues them individually. */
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

CHECK_SIZE(s_transparent_depth_group, 0x24);
CHECK_OFFSET(s_depth_groups_storage, count, 0x480);
CHECK_LAYOUT(offsetof(s_visible_geometry_globals, entries) == 0x4c152c - 0x4c0b78 &&
    offsetof(s_visible_geometry_globals, entry_count) == 0x4c19ac - 0x4c0b78);

#endif
