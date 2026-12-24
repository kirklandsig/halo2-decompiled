#ifndef STRUCTURE_CLUSTER_VISIBILITY_H
#define STRUCTURE_CLUSTER_VISIBILITY_H

/* whether cluster row can see cluster column (the visibility bit table) */
bool structure_cluster_can_see_cluster(short row, short column);

/* the same test where NONE on either side counts as visible; retail compares
   both indices as shorts before the call */
inline bool structure_cluster_is_potentially_visible(short row, short column)
{
	return row == NONE || column == NONE || structure_cluster_can_see_cluster(row, column);
}

#endif
