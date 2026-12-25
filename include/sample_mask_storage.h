// Object animation uses this mask to select which of up to 256 model nodes to sample.

#ifndef SAMPLE_MASK_STORAGE_H
#define SAMPLE_MASK_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

struct s_sample_mask_storage
{
    dword mask[8];
};

extern s_sample_mask_storage g_sample_mask_storage;
CHECK_OFFSET(s_sample_mask_storage, mask, 0x0);

CHECK_SIZE(s_sample_mask_storage, 0x20);

#endif
