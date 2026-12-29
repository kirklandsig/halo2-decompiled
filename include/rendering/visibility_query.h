/* Visibility queries find the clusters, geometry, objects and lights in a camera's view or in reach
   of a light or shadow. The renderer submits clusters and geometry instances from the resulting lists.
   cosine_transition_evaluate also supplies a smooth transition between scenario values. */

#ifndef VISIBILITY_QUERY_H
#define VISIBILITY_QUERY_H

#include "base_definitions.h"

/* Depths in the view count as at least this many world units when sizes on the screen are worked out. */
#define k_visibility_minimum_depth 0.1f

struct s_visibility_query;
typedef s_visibility_query s_visible_cluster_bits_view;
struct s_planar_camera;
union point3f;

/* Returns true if the query recorded the cluster's level index in its visibility bits.
   Skipping geometry leaves all these bits clear, even for clusters the search reached. */
bool __fastcall visibility_cluster_is_visible(long cluster_index, s_visible_cluster_bits_view const *query);

/* Returns true if the first cluster has the higher level index, for sorting.
   first and second are positions in the s_visible_cluster_collection passed as context. */
bool __stdcall visibility_cluster_sort_compare(long first, long second, void const *context);

/* Allocates a bit vector from the query's pool. A nonpositive request returns NULL. If the vector would fill or
   overrun the pool, returns the start of the pool without advancing pool_used. The bits can overlap earlier
   allocations. In the PC version a vector larger than the whole pool gets NULL instead. */
dword *__fastcall visibility_allocate_bit_vector(long bit_count, s_visibility_query *query);

/* Allocates the shared buffer and the two queries, one for the camera and one for lights and shadows. */
void visibility_allocate_queries(void);

/* Frees the two visibility queries and their shared buffer. */
void visibility_free_queries(void);

/* Moves the objects whose render model has vertex lighting data to the front of the object list. */
void __fastcall visibility_move_lit_models_first(s_visibility_query *query);

/* Eases a fraction along a half cosine. Both input and result are clamped to 0 through 1. */
real __fastcall cosine_transition_evaluate(real fraction);

/* Converts the k_visible_item_ flags of a found item (visibility_query_record.h) to the _visible_entry_ flags of its
   geometry (visible_geometry_entries.h). Carries over lighting, shadow, sky and plane flags and applies the current
   view's fog. Also marks the geometry if the query keeps all items. */
dword __fastcall visibility_get_geometry_flags(s_visibility_query const *query, word flags);

/* Submits each cluster with a pixel diameter estimated from the sphere around its box. The calculation uses the
   absolute depth of the center in camera space, with a minimum of 0.1 units. */
void __fastcall visibility_submit_clusters(s_visibility_query const *query);

/* Submits instances as their projected diameter fades from full opacity at 32 pixels to zero at 25.
   Radii below 0.13 world units count as 1.75 times as large. Marks fully faded entries instead of drawing them. */
void __stdcall visibility_submit_instances(s_visibility_query *query);

/* Finds what a camera sees, a light reaches or an object's shadow may fall on. Returns the camera query or the query
   shared by lights and shadows. The next use overwrites it.
   mode is an e_visibility_query_mode and flags takes k_visibility_query_ flags (visibility_query_record.h).
   A camera with k_visibility_query_keeps_all_flag uses the level's visibility
   bits and finds no clusters for cluster NONE. Other searches look up NONE from center.
   With cameras, a radius of at least 3 world units or k_visibility_query_always_uses_portals_flag selects a portal
   search. Otherwise a sphere search tests distance against radius.
   A filter supplies the camera's results for lighting and shadows. Portal searches also record overlapping view
   volumes. use_plane copies the first camera's near plane and adds plane_offset in world units to its distance. */
s_visibility_query *__fastcall visibility_query_run(
	long mode, long flags, s_planar_camera const *cameras, long camera_count, point3f const *center, real radius,
	s_visibility_query *filter, bool use_plane, real plane_offset, long cluster);

#endif
