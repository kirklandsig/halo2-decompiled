// @flags /O2 /arch:SSE /Gr
/* Tests a line segment against an object's collision model in its current pose.
   The object selects a version of each model region, called a permutation.
   Each permutation determines which collision trees the trace visits.
   Each tree (BSP) divides space with planes. Its leaves lead to the surfaces tested for a hit. */

#include <string.h>
#include <float.h>
#include "base_definitions.h"
#include "globals.h"
#include "collision_model_lookup.h"
#include "havok_bsp_rigid_body.h"
#include "collision_model_segment_trace.h"
#include "matrix4x3.h"
#include "collision_bsp_queries.h"

/* Transforms a point by the matrix. The x coordinate is summed term by term to match the original's code. */
static inline void transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *result)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	real up_x = matrix->up.i * z;
	real forward_x = matrix->forward.i * x;
	real left_x = matrix->left.i * y;
	result->x = up_x + forward_x + left_x + matrix->position.x;
	result->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	result->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

/* Applies the matrix's scale and rotation to the vector and writes the result to result.
   The segment offset takes the same scale and rotation as its start point, without translation. */
static inline void transform4x3f_apply_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *result)
{
	real i = vector->i;
	real j = vector->j;
	real k = vector->k;
	if (matrix->scale != 1.0f)
	{
		i *= matrix->scale;
		j *= matrix->scale;
		k *= matrix->scale;
	}
	result->i = matrix->up.i * k + matrix->left.i * j + matrix->forward.i * i;
	result->j = matrix->up.j * k + matrix->left.j * j + matrix->forward.j * i;
	result->k = matrix->up.k * k + matrix->left.k * j + matrix->forward.k * i;
}

// Returns true if the world-space segment from point to point + segment_offset hits the object's collision model.
// Records the nearest hit. Each BSP belongs to a model node whose transform places it in the world.
// The hit plane uses that model node's local coordinates. A miss leaves the fraction at FLT_MAX.
// Bit 4 of the flags from collision_flags_to_test_flags skips breakable surfaces. Otherwise they count
// as intact. The leaf list describes the last BSP tested, even if an earlier BSP supplied the hit.
// If the walk selects no BSP, the leaf count and list stay untouched.
// @retail 0x1eff40
bool collision_model_trace_segment(s_collision_model_lookup *lookup, long flags, const point3f *point,
	const vector3f *segment_offset, s_lookup_ray_result *result)
{
	s_bsp_trace_result *hit = &result->hit;
	bool found = false;
	s_collision_model_walk iterator;
	hit->fraction = FLT_MAX;
	// The s_collision_walk_start view lets the initializer copy all region choices at once.
	collision_model_bsp_iterator_initialize((dword)lookup->collision_model_definition, (s_collision_walk_start *)&iterator,
		(s_model_collision_mappings *)lookup->model_tag_data, (signed char *)lookup->region_permutations);
	while (iterator.advance())
	{
		dword bsp_key = iterator.bsp_key;
		long node = iterator.bsp_key & k_bsp_key_node_mask;
		transform4x3f inverse;
		matrix4x3_invert((const transform4x3f *)lookup->matrices_by_node + node, &inverse);
		point3f local_point;
		transform4x3f_apply_point(&inverse, point, &local_point);
		vector3f local_segment_offset;
		transform4x3f_apply_vector(&inverse, segment_offset, &local_segment_offset);

		// The same fraction along the segment applies in every node's local coordinates.
		s_bsp_trace_context query;
		query.flags = flags;
		query.geometry = (s_bsp_collision_tree const *)iterator.current_bsp;
		query.breakable_surface_count = 0;
		query.breakable_surface_mask = NULL;
		query.origin = &local_point;
		query.segment_offset = &local_segment_offset;
		query.hit_output = hit;
		real fraction = hit->fraction;
		hit->fraction = fraction < 0.0f ? 0.0f : fraction;
		hit->leaf_count = 0;
		query.previous_leaf_index = NONE;
		query.previous_leaf_state = _bsp_trace_leaf_none;
		query.crossing_plane_index = NONE;
		// Node zero is the root of each selected BSP.
		if (collision_bsp_trace_node(&query, 0, 0.0f, fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction))
		{
			result->bsp_key = bsp_key;
			result->node_index = (short)node;
			result->region_index = iterator.region_index;
			found = true;
		}
	}
	return found;
}
