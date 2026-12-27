/* Finds the level cluster just above a point in a structure BSP. A cluster is a region of the level joined
   to its neighbors by portals. The AI probes above a position when choosing where to stand, and flocks check
   whether their spawn points lie in active clusters. */

#ifndef STRUCTURE_POINT_CLUSTER_H
#define STRUCTURE_POINT_CLUSTER_H

#define k_cluster_probe_height 0.1f

struct s_structure_bsp_tag;
union point3f;

/* Return the cluster 0.1 world units above point, or NONE outside the supplied structure. */
short __stdcall structure_find_cluster_above_point(s_structure_bsp_tag *structure, point3f const *point);

#endif
