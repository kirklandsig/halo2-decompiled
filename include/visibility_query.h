/* Visibility queries find the clusters, geometry, objects and lights in a camera's view or in reach
   of a light or shadow. The renderer submits clusters and geometry instances from the resulting lists. */

#ifndef VISIBILITY_QUERY_H
#define VISIBILITY_QUERY_H

#include "base_definitions.h"

struct s_bit_vector_pool;
typedef s_bit_vector_pool s_visible_cluster_bits_view;
struct s_planar_camera;
union point3f;

/* Tells whether a cluster is among those that a visibility query found. */
bool __fastcall visibility_cluster_is_visible(long cluster_index, s_visible_cluster_bits_view const *query);

/* Compares two positions in the collection. True if the first cluster has the higher index. */
bool __stdcall visibility_cluster_sort_compare(long first, long second, void const *context);

/* A nonpositive request returns NULL. If the vector would fill or overrun the pool,
   the caller gets the start of the pool and shares its bits with earlier callers. */
dword *__fastcall visibility_allocate_bit_vector(long bit_count, s_bit_vector_pool *query);

/* Allocates the shared buffer and the two queries, one for the camera and one for lights and shadows. */
void visibility_allocate_queries(void);

/* Frees the two visibility queries and their shared buffer. */
void visibility_free_queries(void);

/* Moves the objects whose render model has vertex lighting data to the front of the object list. */
void __fastcall visibility_move_lit_models_first(s_bit_vector_pool *query);

/* Eases a fraction along a half cosine. Both input and result are clamped to 0 through 1. */
real __fastcall cosine_transition_evaluate(real fraction);

/* Converts lighting, shadow, sky and plane flags to render flags and applies the current view's fog. */
dword __fastcall visibility_get_geometry_flags(s_bit_vector_pool const *query, word flags);

/* Submits each cluster with a pixel diameter estimated from the sphere around its box. The calculation uses the
   absolute depth of the center in camera space, with a minimum of 0.1 units. */
void __fastcall visibility_submit_clusters(s_bit_vector_pool const *query);

/* Submits instances as their projected diameter fades from full opacity at 32 pixels to zero at 25.
   Radii below 0.13 world units count as 1.75 times as large. Marks fully faded entries instead of drawing them. */
void __stdcall visibility_submit_instances(s_bit_vector_pool *query);

/* Returns the camera query or the query shared by lights and shadows. The next use overwrites it.
   mode is an e_visibility_query_mode. A camera with k_visibility_query_keeps_all_flag uses the level's
   visibility bits and finds nothing for cluster NONE. Other searches look up NONE from center.
   Only a sphere search tests distance against radius. Portal searches can intersect the camera filter
   if supplied. use_plane shifts the first camera's near plane by plane_offset in world units. */
s_bit_vector_pool *__fastcall visibility_query_run(
	long mode, long flags, s_planar_camera const *cameras, long camera_count, point3f const *center, real radius,
	s_bit_vector_pool *filter, bool use_plane, real plane_offset, long cluster);

#endif
