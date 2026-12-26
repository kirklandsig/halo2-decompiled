/* Permanent decals appear and disappear as level clusters become active or inactive.
   The renderer also reads vertex positions and their animation nodes here. */

#ifndef CLUSTER_DECALS_H
#define CLUSTER_DECALS_H

struct s_mesh_vertex_source;
struct s_vertex_position_bounds;
union point3f;

/* Removes permanent decal groups whose first decal is in a cluster with level decal placements. */
void __fastcall decals_clear_structure_clusters(void);

/* Places the level's decals in the clusters that have become active and deletes them in those that no
   longer are. The addresses are those of two masks with one bit per cluster. */
void __stdcall decals_update_visible_clusters(long previous_mask_address, long current_mask_address, long cluster_count);

/* Reads the position of a vertex and, if node is given, the node that it moves with, 0 where the format
   has none. Only the packed formats use the bounds. An unknown format gives the origin. */
void __fastcall render_model_read_vertex_position(
	s_mesh_vertex_source const *source, long index, s_vertex_position_bounds const *bounds, point3f *point,
	long *node);

#endif
