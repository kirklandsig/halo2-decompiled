/* Each projected decal gets a record for its color, lifetime and fade time. */

#ifndef DECAL_QUAD_CREATION_H
#define DECAL_QUAD_CREATION_H

struct s_decal_projection_settings;
struct transform4x3f;
struct s_cluster_query;
struct s_decal_projected_polygons;
struct s_decal_chain_fractions;

/* Each polygon forms a fan of quads. */
long __stdcall decal_create_from_polygons(
	s_decal_projection_settings const *preparation, transform4x3f const *transform, long tag_index,
	s_cluster_query const *placement, bool is_permanent, s_decal_projected_polygons const *polygons,
	s_decal_chain_fractions *state);

#endif
