// The marks by which a search over objects handles each object only once.
#ifndef OBJECT_MASKS_STORAGE_H
#define OBJECT_MASKS_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

// Each search increments stamp. A matching entry in marks means this search has seen the object.
struct s_object_masks_storage
{
    bool active;
    byte unknown_1[0x3];
    long stamp;
    long marks[0x800];
};

extern s_object_masks_storage g_object_masks_storage;
CHECK_OFFSET(s_object_masks_storage, active, 0x0);
CHECK_OFFSET(s_object_masks_storage, stamp, 0x4);
CHECK_OFFSET(s_object_masks_storage, marks, 0x8);

CHECK_SIZE(s_object_masks_storage, 0x2008);

#endif
