/* The visibility query: finds the clusters of the level that a camera, a light or the shadow of an object
   reaches, then the geometry instances, objects and lights in them, and hands the clusters and
   instances to the list of visible geometry. */

#ifndef VISIBILITY_QUERY_H
#define VISIBILITY_QUERY_H

#include "base_definitions.h"

struct s_bit_vector_pool;
typedef s_bit_vector_pool s_visible_cluster_bits_view;
struct s_planar_camera;
union point3f;

/* Tells whether a cluster is among those that a visibility query found. */
bool __fastcall visibility_cluster_is_visible(long cluster_index, s_visible_cluster_bits_view const *query);

/* Tells whether the first of two found clusters has the higher index, for the sort of the found clusters. */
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

/* Maps a value from 0 to 1 onto a smooth cosine curve, with the result kept between 0 and 1. */
real __fastcall cosine_transition_evaluate(real fraction);

/* Turns the flags of a found item into the render flags of its visible geometry. */
dword __fastcall visibility_get_geometry_flags(s_bit_vector_pool const *query, word flags);

/* Estimates each cluster's pixel diameter from the sphere around its box. The calculation uses the
   absolute depth of the center in camera space, with a minimum of 0.1 units. */
void __fastcall visibility_submit_clusters(s_bit_vector_pool const *query);

/* Instances fade out as their projected diameter falls from 32 to 25 pixels. */
void __stdcall visibility_submit_instances(s_bit_vector_pool *query);

/* Finds what a camera sees, a light reaches or the shadow of an object may fall on, within radius units of
   center. mode is an e_visibility_query_mode, and the flags are k_visibility_query_*_flag. filter is the query of
   the camera or NULL. */
s_bit_vector_pool *__fastcall visibility_query_run(
	long mode, long flags, s_planar_camera const *cameras, long camera_count, point3f const *center, real radius,
	s_bit_vector_pool *filter, bool use_plane, real plane_offset, long cluster);

#endif
