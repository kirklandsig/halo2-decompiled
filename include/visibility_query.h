/* The visibility query: finds the clusters of the level that a camera, a light or the shadow of an object
   reaches, then the geometry instances, objects and lights in them, and hands the clusters and
   instances to the list of visible geometry. */

#ifndef VISIBILITY_QUERY_H
#define VISIBILITY_QUERY_H

#include "base_definitions.h"

struct s_visible_cluster_bits_view;
struct s_bit_vector_pool;

/* Tells whether a cluster is among those that a visibility query found. */
bool __fastcall visibility_cluster_is_visible(long index, s_visible_cluster_bits_view const *data);

/* Tells whether the first of two found clusters has the higher index, for the sort of the found clusters. */
bool __stdcall visibility_cluster_sort_compare(long a, long b, void const *context);

/* A nonpositive bit count returns NULL. If the request would fill or exceed the 512 words in the pool, the
   result points to the start of the pool and can overlap earlier allocations. */
dword *__fastcall visibility_allocate_bit_vector(long bit_count, s_bit_vector_pool *data);

/* Allocates the shared buffer and the two queries, one for the camera and one for lights and shadows. */
void visibility_allocate_queries(void);

/* Frees the two visibility queries and their shared buffer. */
void visibility_free_queries(void);

/* Moves the objects whose render model has vertex lighting data to the front of the object list. */
void __fastcall visibility_move_lit_models_first(s_bit_vector_pool *data);

/* Maps a value from 0 to 1 onto a smooth cosine curve, with the result kept between 0 and 1. */
real __fastcall cosine_transition_evaluate(real x);

/* Turns the flags of a found item into render flags of the visible geometry: 0x1 all parts are visible,
   0x2 lit, 0x4 casts a shadow, 0x10 behind the plane, 0x20 in front of it, 0x4000 the sky. */
dword __fastcall visibility_get_geometry_flags(s_bit_vector_pool const *data, word flags);

/* Estimates each cluster's pixel diameter from the sphere around its box. The calculation uses the
   absolute depth of the center in camera space, with a minimum of 0.1 units. */
void __fastcall visibility_submit_clusters(s_bit_vector_pool const *data);

/* Instances fade out as their projected diameter falls from 32 to 25 pixels. */
void __stdcall visibility_submit_instances(s_bit_vector_pool *data);

/* Runs the renderer's query for a camera (mode 0), light (1) or object shadow (2). */
s_bit_vector_pool *__fastcall visibility_query_run(
	long mode, long flags, byte const *frusta, long count, byte const *center, real radius, void *filter,
	bool use_plane, real plane_offset, long cluster);

#endif
