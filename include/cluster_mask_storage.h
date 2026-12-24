/* The mask of the clusters, one bit for each, that any view has seen in the current frame. */

#ifndef CLUSTER_MASK_STORAGE_H
#define CLUSTER_MASK_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_cluster_mask_storage
{
    dword bits[16];
};

extern s_cluster_mask_storage g_cluster_mask_storage;
typedef char assert_cluster_mask_offset_0[(offsetof(s_cluster_mask_storage, bits) == 0x0) ? 1 : -1];

typedef char assert_cluster_mask_size[(sizeof(s_cluster_mask_storage) == 0x40) ? 1 : -1];

#endif
