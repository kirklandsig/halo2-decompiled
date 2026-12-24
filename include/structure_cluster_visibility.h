/* Tells which clusters of the loaded structure bsp can see each other. */

#ifndef STRUCTURE_CLUSTER_VISIBILITY_H
#define STRUCTURE_CLUSTER_VISIBILITY_H

/* whether the cluster column can be seen from the cluster row */
bool structure_cluster_can_see_cluster(short row, short column);

/* the same test, where NONE on either side counts as visible */
inline bool structure_cluster_is_potentially_visible(short row, short column)
{
	return row == NONE || column == NONE || structure_cluster_can_see_cluster(row, column);
}

#endif
