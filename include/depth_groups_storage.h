#ifndef DEPTH_GROUPS_STORAGE_H
#define DEPTH_GROUPS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "real_math_types.h"
#include "material_records_storage.h"

/* One depth group: its nearest depth, a position, its screen bounds and its
   type. */
struct s_transparent_depth_group
{
    real depth;
    point3f position;
    byte unknown10[0x10];
    long type;
};

/* The 32 groups and the number in use, which follows them directly. */
struct s_depth_groups_storage
{
    s_transparent_depth_group entries[32];
    long count;
};

/* in retail the entries at the end of the material records' positions, 0x4c152c */
#define g_depth_groups_storage (*(s_depth_groups_storage *)g_material_records_storage.positions.entries)
#define g_4c152c (g_depth_groups_storage.entries)
#define g_4c19ac (g_depth_groups_storage.count)
typedef char assert_depth_group_size[(sizeof(s_transparent_depth_group) == 0x24) ? 1 : -1];
typedef char assert_depth_groups_count[(offsetof(s_depth_groups_storage, count) == 0x480) ? 1 : -1];
typedef char assert_depth_groups_place[(offsetof(s_visible_geometry_globals, entries) == 0x4c152c - 0x4c0b78 &&
    offsetof(s_visible_geometry_globals, entry_count) == 0x4c19ac - 0x4c0b78) ? 1 : -1];

#endif
