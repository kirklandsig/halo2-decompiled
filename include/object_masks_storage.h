// The marks by which a search over objects handles each object only once.
#ifndef OBJECT_MASKS_STORAGE_H
#define OBJECT_MASKS_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

// Each search raises stamp; an object whose mark, by its index, equals stamp was seen in this search already.
struct s_object_masks_storage
{
    bool active;
    byte unknown_1[0x3];
    long stamp;
    long marks[0x800];
};

extern s_object_masks_storage g_object_masks_storage;
typedef char assert_object_masks_offset_0[(offsetof(s_object_masks_storage, active) == 0x0) ? 1 : -1];
typedef char assert_object_masks_offset_4[(offsetof(s_object_masks_storage, stamp) == 0x4) ? 1 : -1];
typedef char assert_object_masks_offset_8[(offsetof(s_object_masks_storage, marks) == 0x8) ? 1 : -1];

typedef char assert_object_masks_size[(sizeof(s_object_masks_storage) == 0x2008) ? 1 : -1];

#endif
