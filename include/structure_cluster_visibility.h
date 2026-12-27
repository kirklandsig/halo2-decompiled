/* Tests potential visibility between clusters in the loaded structure BSP. */

#ifndef STRUCTURE_CLUSTER_VISIBILITY_H
#define STRUCTURE_CLUSTER_VISIBILITY_H

#include "base_definitions.h"

/* Return true if the target cluster (column) is potentially visible from the source cluster (row).
   Both indices must be valid. This lookup ignores the current state of doors. */
bool structure_cluster_can_see_cluster(short row, short column);

/* Return true if the target cluster is potentially visible from the source cluster.
   A missing cluster (NONE) on either side counts as visible. */
inline bool structure_cluster_is_potentially_visible(short row, short column)
{
	return row == NONE || column == NONE || structure_cluster_can_see_cluster(row, column);
}

#endif
