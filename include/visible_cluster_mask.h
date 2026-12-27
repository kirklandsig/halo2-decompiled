/* The mask of the clusters, one bit for each, that any view has seen in the current frame. */

#ifndef VISIBLE_CLUSTER_MASK_H
#define VISIBLE_CLUSTER_MASK_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"

/* The renderer sets bits as clusters become visible. Effect creation tests them for distant sources,
   and particle updates clear non-persistent systems in unseen clusters. Resource prediction also checks
   them to find unseen neighbors. The mask holds 512 bits in 16 dwords. */
struct s_visible_cluster_mask
{
	dword bits[k_game_cluster_mask_words];
};

CHECK_OFFSET(s_visible_cluster_mask, bits, 0x0);

CHECK_SIZE(s_visible_cluster_mask, 0x40);

extern s_visible_cluster_mask g_visible_cluster_mask;

#endif
