/* Tests potential visibility between clusters in the loaded structure BSP. */

#ifndef STRUCTURE_CLUSTER_VISIBILITY_H
#define STRUCTURE_CLUSTER_VISIBILITY_H

/* The row selects the source cluster and the column selects the target. */
bool structure_cluster_can_see_cluster(short row, short column);

/* A missing cluster (NONE) on either side counts as visible. */
inline bool structure_cluster_is_potentially_visible(short row, short column)
{
	return row == NONE || column == NONE || structure_cluster_can_see_cluster(row, column);
}

#endif
