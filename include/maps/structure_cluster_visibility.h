/* Checks whether the level's visibility table allows a view from one cluster to another.
   A cluster is a region of the level. A set bit means a view is possible. The lookup
   does not test the line of sight between two points. */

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
