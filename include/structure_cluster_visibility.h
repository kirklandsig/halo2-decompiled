/* Tests potential visibility between clusters in the loaded structure BSP. */

#ifndef STRUCTURE_CLUSTER_VISIBILITY_H
#define STRUCTURE_CLUSTER_VISIBILITY_H

#include "base_definitions.h"

/* Test the target column in the source row. Both must be valid cluster indices. */
bool structure_cluster_can_see_cluster(short row, short column);

/* A missing cluster (NONE) on either side counts as visible. */
inline bool structure_cluster_is_potentially_visible(short row, short column)
{
	return row == NONE || column == NONE || structure_cluster_can_see_cluster(row, column);
}

#endif
