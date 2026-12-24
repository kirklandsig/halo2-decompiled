#ifndef SAMPLE_MASK_STORAGE_H
#define SAMPLE_MASK_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_sample_mask_storage
{
    dword mask[8];
};

extern s_sample_mask_storage g_sample_mask_storage;
typedef char assert_sample_mask_offset_0[(offsetof(s_sample_mask_storage, mask) == 0x0) ? 1 : -1];

typedef char assert_sample_mask_size[(sizeof(s_sample_mask_storage) == 0x20) ? 1 : -1];

#endif
