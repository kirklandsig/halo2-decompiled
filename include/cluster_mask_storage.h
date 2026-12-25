/* The mask of the clusters, one bit for each, that any view has seen in the current frame. */

#ifndef CLUSTER_MASK_STORAGE_H
#define CLUSTER_MASK_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

struct s_cluster_mask_storage
{
    dword bits[16];
};

extern s_cluster_mask_storage g_cluster_mask_storage;
CHECK_OFFSET(s_cluster_mask_storage, bits, 0x0);

CHECK_SIZE(s_cluster_mask_storage, 0x40);

#endif
