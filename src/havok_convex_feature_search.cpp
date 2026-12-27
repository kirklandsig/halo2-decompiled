// @flags /O2 /GL-
// havok_convex_find_closest_features, near the end, finds the nearest vertices, edges or faces of two convex shapes.
// A support vertex lies farthest along a chosen direction.
// Each vector has four components (lanes). A vertex uses three for position and the fourth for its ID.
// The search starts from cached vertices and alternates which shape it queries first.
// It refines the separating plane or uses a penetration query when the shapes overlap.
// When a feature reaches four vertices, search_reduce_features in convex_search_internal.h
// uses the tetrahedron tests below to find a face that separates it from the other shape's point.
#include <xmmintrin.h>
#include <float.h>
#include <string.h>
#include "havok_shape_penetration_test.h"
#include "havok_shuffle_orders.h"
#include "havok_convex_pair.h"
#include "sphere_box_contact.h"

// convex_search_internal.h uses this spelling for the same mask.
#define k_float_magnitude_mask k_havok_float_magnitude_mask
#define k_separating_face_distance_squared_cutoff 1.0000001111620804e-6f
#define k_separating_face_tie_ratio 1.1f
#define k_search_initial_tolerance 1.0e-10f

enum e_convex_search_restricted_side
{
	_restricted_side_second = -1,
	_restricted_side_none = 0,
	_restricted_side_first = 1
};

enum
{
	k_triangle_corner_cycle_count = 5,
	k_triangle_edge_mask_count = 8,
	k_tetrahedron_apex_face_count = 3,
	k_tetrahedron_apex_index = 3,
	k_no_separating_face = -1,
	k_search_vertex_id_lane = 3,
	k_search_distance_lane = 3
};

// What to do with a triangle, by the mask of the edges that the point lies inside of. Bit i stands for the edge
// opposite corner i.
// One bit: the point is outside the two edges that meet at corner i. The entry is that corner, and further tests
// choose between it and the two edges.
// Two bits: the point is outside one edge only. The entry plus eight is the corner opposite, which is dropped.
// No bit: the entry plus eight is no corner, and the search drops corner 1.
// All three bits: the search keeps the triangle without consulting this table.
static const signed char search_corner[k_triangle_edge_mask_count] = { -1, 0, 1, -6, 2, -7, -8, -1 };

static const signed char g_havok_triangle_corner_cycle[k_triangle_corner_cycle_count] = {2, 0, 1, 2, 0};

// Returns the dot product in three dimensions, ignoring the vertex ID.
inline float havok_tetrahedron_dot3(__m128 const &first, __m128 const &second)
{
	__m128 product = _mm_mul_ps(first, second);
	__m128 sum = _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product));
	float result;
	_mm_store_ss(&result, sum);
	return result;
}

// Selects a separating face when the two highest scores are close.
// At each base vertex, projections along the two edges rule out one competing face.
// Returns the first face index with a positive score, or -1 if none remains.
// Internal linkage preserves the original calling convention.
// @retail 0x303110
static int __cdecl havok_tetrahedron_break_face_ties(__m128 const *vertices, __m128 const *point, float *scores)
{
	int face = 0;
	__m128 const *origin = vertices;
	for (; face < k_tetrahedron_apex_face_count; ++face, ++origin)
	{
		int const next = g_havok_triangle_corner_cycle[face + 2];
		int const previous = g_havok_triangle_corner_cycle[face];
		if (scores[next] >= 0.0f && scores[previous] >= 0.0f)
		{
			__m128 const base = *origin;
			__m128 const edge_next = _mm_sub_ps(vertices[next], base);
			__m128 const edge_previous = _mm_sub_ps(vertices[previous], base);
			__m128 const query = _mm_sub_ps(*point, base);
			__m128 const apex = _mm_sub_ps(vertices[k_tetrahedron_apex_index], base);
			float projection[2][2];
			projection[0][0] = havok_tetrahedron_dot3(query, edge_next);
			projection[1][0] = havok_tetrahedron_dot3(query, edge_previous);
			projection[0][1] = havok_tetrahedron_dot3(apex, edge_next);
			projection[1][1] = havok_tetrahedron_dot3(apex, edge_previous);
			if (projection[0][0] * projection[1][1] < projection[1][0] * projection[0][1])
			{
				scores[previous] = -1.0f;
			}
			else
			{
				scores[next] = -1.0f;
			}
		}
	}
	if (scores[0] > 0.0f)
	{
		return 0;
	}
	if (scores[1] > 0.0f)
	{
		return 1;
	}
	if (scores[2] > 0.0f)
	{
		return 2;
	}
	return k_no_separating_face;
}

// Returns a face normal from two edges, before normalization.
inline __m128 havok_tetrahedron_cross3(__m128 const &first, __m128 const &second)
{
	__m128 const second_yzx = _mm_shuffle_ps(second, second, k_shuffle_yzx);
	__m128 const second_zxy = _mm_shuffle_ps(second, second, k_shuffle_zxy);
	__m128 const first_zxy = _mm_shuffle_ps(first, first, k_shuffle_zxy);
	__m128 const first_yzx = _mm_shuffle_ps(first, first, k_shuffle_yzx);
	__m128 const subtrahend = _mm_mul_ps(first_zxy, second_yzx);
	return _mm_sub_ps(_mm_mul_ps(first_yzx, second_zxy), subtrahend);
}

// Returns the corner opposite the selected separating face, or -1 if no face qualifies.
// The three faces at the apex are ranked by signed squared distance. Orientation is 1 for a tetrahedron
// on the first shape and -1 for one on the second. A zero normal gets the largest finite score.
// A winning score below the cutoff rules out all faces. If the largest score is at most 10 percent
// above the runner-up, edge projections decide which face to keep.
// @retail 0x303540
static int __cdecl havok_tetrahedron_select_separating_face(__m128 const *point, __m128 const *vertices, float orientation)
{
	__m128 const &corner_0 = vertices[0];
	__m128 const &corner_1 = vertices[1];
	__m128 const &corner_2 = vertices[2];
	__m128 const &apex = vertices[k_tetrahedron_apex_index];
	__m128 const edge_12 = _mm_sub_ps(corner_2, corner_1);
	__m128 const edge_20 = _mm_sub_ps(corner_0, corner_2);
	__m128 const edge_01 = _mm_sub_ps(corner_1, corner_0);
	__m128 const edge_0_apex = _mm_sub_ps(apex, corner_0);
	__m128 const edge_1_apex = _mm_sub_ps(apex, corner_1);
	__m128 const edge_2_apex = _mm_sub_ps(apex, corner_2);
	__m128 normals[k_tetrahedron_apex_face_count];
	normals[0] = havok_tetrahedron_cross3(edge_12, edge_1_apex);
	normals[1] = havok_tetrahedron_cross3(edge_20, edge_2_apex);
	normals[2] = havok_tetrahedron_cross3(edge_01, edge_0_apex);
	__m128 const delta = _mm_sub_ps(*point, vertices[k_tetrahedron_apex_index]);
	__m128 const sign = _mm_set_ss(orientation);
	__m128 const query = _mm_mul_ps(_mm_shuffle_ps(sign, sign, k_shuffle_splat_x), delta);

	// Grouping the normals by coordinate gives one signed projection per face in parallel.
	__m128 const normals_01_xy = _mm_shuffle_ps(normals[0], normals[1], k_pair_shuffle_xy_pair);
	__m128 const normal_2_xy = _mm_shuffle_ps(normals[2], normals[2], k_pair_shuffle_xy_pair);
	__m128 const normals_z = _mm_shuffle_ps(_mm_shuffle_ps(normals[0], normals[1], k_pair_shuffle_zw_pair),
		_mm_shuffle_ps(normals[2], normals[2], k_pair_shuffle_zw_pair), k_pair_shuffle_even_lanes);
	__m128 const normals_y = _mm_shuffle_ps(normals_01_xy, normal_2_xy, k_pair_shuffle_odd_lanes);
	__m128 const normals_x = _mm_shuffle_ps(normals_01_xy, normal_2_xy, k_pair_shuffle_even_lanes);
	__m128 const dots = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(normals_x, _mm_shuffle_ps(query, query, k_shuffle_splat_x)),
		_mm_mul_ps(normals_y, _mm_shuffle_ps(query, query, k_shuffle_splat_y))),
		_mm_mul_ps(normals_z, _mm_shuffle_ps(query, query, k_shuffle_splat_z)));
	static const unsigned long absolute_bits[4] = {k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask};
	__m128 absolute_mask;
	memcpy(&absolute_mask, absolute_bits, sizeof(absolute_mask));
	__m128 scores = _mm_mul_ps(dots, _mm_and_ps(dots, absolute_mask));
	float distances[k_tetrahedron_apex_face_count];
	for (int i = 0; i < k_tetrahedron_apex_face_count; i++)
	{
		float const length_squared = havok_tetrahedron_dot3(normals[i], normals[i]);
		if (length_squared != 0.0f)
		{
			distances[i] = scores.m128_f32[i] / length_squared;
		}
		else
		{
			distances[i] = FLT_MAX;
		}
	}

	// Put the two highest scores in slots 2 and 1. Keep the winning face's original index.
	int best_face = 1;
	if (distances[0] > distances[1])
	{
		float const swap_distance = distances[0];
		distances[0] = distances[1];
		distances[1] = swap_distance;
		best_face = 0;
	}
	if (distances[1] > distances[2])
	{
		float const swap_distance = distances[1];
		distances[1] = distances[2];
		distances[2] = swap_distance;
		if (distances[0] > distances[1])
		{
			distances[1] = distances[0];
		}
	}
	else
	{
		best_face = 2;
	}
	if (distances[2] < k_separating_face_distance_squared_cutoff)
	{
		return k_no_separating_face;
	}
	if (distances[2] > k_separating_face_tie_ratio * distances[1])
	{
		return best_face;
	}
	// The tie breaker needs the signed projections in their original face order.
	scores = dots;
	return havok_tetrahedron_break_face_ties(vertices, point, scores.m128_f32);
}

#include "convex_search_internal.h"

// Returns true when the two vertices have the same x, y and z coordinates without a tolerance.
// The vertex ID in the fourth lane can differ.
inline bool search_same_position(__m128 const &first, __m128 const &second, __m128 const &mask)
{
	__m128 difference = _mm_sub_ps(first, second);
	difference = _mm_and_ps(difference, mask);
	int const bits = _mm_movemask_ps(_mm_cmplt_ps(g_havok_zero_vector, difference));
	return !(bits & k_havok_vector_xyz_mask);
}

// Rebuilds the two features and their separating normal in the workspace and returns the penetration status.
// The current features seed the query. The returned support pairs supply the new vertices.
// A single pair gives a normal along positive x. Otherwise the search reverses the penetration direction.
// The simplex is the set of support pairs used to measure overlap.
// If the simplex fails to grow, the query can leave that direction unset. The search still reads it.
// The state argument is unused.
// @retail 0x303dd0
int c_havok_convex_feature_search::havok_convex_find_penetration_features(c_havok_pair_support_shape const *first_shape, c_havok_pair_support_shape const *second_shape, c_query_transform const *transform, s_havok_convex_search_state *state)
{
	// Each support point is a vertex farthest along a search direction. The simplex, the set of
	// pairs that starts the query, keeps each point in its own shape's frame to preserve its ID.
	// The differences use the second shape's points transformed into the first shape's frame.
	// The query starts with one pair unless a feature has at least three vertices.
	s_havok_convex_search_features &s = *this;
	s_havok_support_simplex simplex;
	__m128 differences[k_simplex_max_vertex_count];
	s_havok_penetration_result penetration;
	simplex.count = k_simplex_max_vertex_count;
	differences[0] = _mm_sub_ps(s.a[0], s.b[0]);
	simplex.first[0] = s.a[0];
	simplex.second[0] = s.source_b[0];
	// The second shape supplies the triangle whenever possible.
	if (s.second_vertex_count >= (int)k_havok_triangle_corner_count)
	{
		differences[1] = _mm_sub_ps(s.a[0], s.b[1]);
		simplex.first[1] = s.a[0];
		simplex.second[1] = s.source_b[1];
		differences[2] = _mm_sub_ps(s.a[0], s.b[2]);
		simplex.first[2] = s.a[0];
		simplex.second[2] = s.source_b[2];
		// Either shape can supply the fourth vertex of the simplex.
		if (s.second_vertex_count > (int)k_havok_triangle_corner_count)
		{
			differences[3] = _mm_sub_ps(s.a[0], s.b[3]);
			simplex.first[3] = s.a[0];
			simplex.second[3] = s.source_b[3];
		}
		else if (s.first_vertex_count > 1)
		{
			differences[3] = _mm_sub_ps(s.a[1], s.b[0]);
			simplex.first[3] = s.a[1];
			simplex.second[3] = s.source_b[0];
		}
		else
		{
			simplex.count = k_havok_triangle_corner_count;
		}
	}
	else if (s.first_vertex_count >= (int)k_havok_triangle_corner_count)
	{
		// The first shape supplies the triangle if the second cannot.
		differences[1] = _mm_sub_ps(s.a[1], s.b[0]);
		simplex.first[1] = s.a[1];
		simplex.second[1] = s.source_b[0];
		differences[2] = _mm_sub_ps(s.a[2], s.b[0]);
		simplex.first[2] = s.a[2];
		simplex.second[2] = s.source_b[0];
		if (s.first_vertex_count > (int)k_havok_triangle_corner_count)
		{
			differences[3] = _mm_sub_ps(s.a[3], s.b[0]);
			simplex.first[3] = s.a[3];
			simplex.second[3] = s.source_b[0];
		}
		else if (s.second_vertex_count > 1)
		{
			differences[3] = _mm_sub_ps(s.a[0], s.b[1]);
			simplex.first[3] = s.a[0];
			simplex.second[3] = s.source_b[1];
		}
		else
		{
			simplex.count = k_havok_triangle_corner_count;
		}
	}
	else
	{
		simplex.count = 1;
	}

	// The penetration search takes addresses as longs and updates the support pairs in place.
	int status = havok_shapes_compute_penetration((long)first_shape, (long)second_shape,
		(s_havok_penetration_transform const *)transform, (long)&simplex, (long)differences, (long)&penetration);

	// The search copies back three pairs even when it found only one.
	int vertex_index;
	for (vertex_index = 0; vertex_index < (int)k_havok_triangle_corner_count; ++vertex_index)
	{
		s.a[vertex_index] = simplex.first[vertex_index];
	}
	for (vertex_index = 0; vertex_index < (int)k_havok_triangle_corner_count; ++vertex_index)
	{
		__m128 &point = s.source_b[vertex_index];
		point = simplex.second[vertex_index];
	}
	// A single pair uses the positive x axis. As in the original, the distance still uses the old b[0].
	if (simplex.count == 1)
	{
		{
			float &normal_x = s.normal.m128_f32[0];
			normal_x = 1.0f;
		}
		s.normal.m128_f32[1] = 0.0f;
		s.normal.m128_f32[2] = 0.0f;
		s.normal.m128_f32[k_search_distance_lane] = 0.0f;
		s.first_vertex_count = s.second_vertex_count = 1;
		return status;
	}

	// The search removes duplicate vertices before transforming the second feature into the first shape's frame.
	s.first_vertex_count = s.second_vertex_count = k_havok_triangle_corner_count;
	if (search_same_position(s.a[1], s.a[2], search_magnitude_mask()) ||
		search_same_position(s.a[0], s.a[2], search_magnitude_mask()))
	{
		s.first_vertex_count = k_segment_endpoint_count;
	}
	if (search_same_position(s.a[0], s.a[1], search_magnitude_mask()))
	{
		__m128 const &last = s.a[--s.first_vertex_count];
		_mm_store_ps(s.a[0].m128_f32, last);
	}
	// Comparisons with the second shape's third vertex use a separate magnitude mask.
	static __declspec(align(16)) const unsigned long vertex_difference_mask[4] = {k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask};
	if (search_same_position(s.source_b[1], s.source_b[2], *(__m128 const *)vertex_difference_mask))
	{
		--s.second_vertex_count;
	}
	else if (search_same_position(s.source_b[0], s.source_b[2], *(__m128 const *)vertex_difference_mask))
	{
		--s.second_vertex_count;
	}
	if (s.second_vertex_count >= (int)k_segment_endpoint_count && search_same_position(s.source_b[0], s.source_b[1], search_magnitude_mask()))
	{
		__m128 const &last = s.source_b[--s.second_vertex_count];
		s.source_b[0] = last;
	}
	{
		__m128 const *source = s.source_b;
		__m128 *target = s.b;
		for (vertex_index = s.second_vertex_count - 1; vertex_index >= 0; --vertex_index)
		{
			*target = search_transform_ordered(transform, source);
			++source;
			++target;
		}
	}

	// The two features together can keep at most four vertices. The reducer reads
	// these same arrays through a shorter view of the workspace.
	if (s.second_vertex_count + s.first_vertex_count > k_feature_pair_max_vertex_count)
	{
		((c_havok_convex_feature_reducer *)this)->havok_convex_reduce_feature_pair();
	}
	s.restricted_side = _restricted_side_none;
	search_reduce_features(s);
	s.normal = search_negate(penetration.direction);
	return status;
}

// Only support and gather are called through this view. The preceding names mark virtual table positions.
class c_havok_convex_vertex_provider
{
public:
	virtual void destroy() = 0;
	virtual void copy_name() = 0;
	virtual void set_name() = 0;
	virtual void get_type_descriptor() = 0;
	virtual void add_referenced_object() = 0;
	virtual void shape_kind() = 0;
	virtual void get_bounds() = 0;
	virtual void reach() = 0;
	virtual void cast_ray() = 0;
	virtual void collect_hit() = 0;
	virtual void get_descriptor() = 0;
	virtual void get_vertices() = 0;
	virtual void support(__m128 const *, __m128 *) const = 0;
	virtual void gather(unsigned short const *, int, __m128 *) const = 0;
};

// Writes the vertex farthest along direction, with its ID in the fourth lane.
inline void search_support(c_havok_pair_support_shape const *shape, __m128 const *direction, __m128 *out)
{
	((c_havok_convex_vertex_provider const *)shape)->support(direction, out);
}

// Gathers the cached vertices by ID in the shape's own coordinates.
inline void search_vertices(c_havok_pair_support_shape const *shape, __m128 *out, int count, unsigned short const *ids)
{
	((c_havok_convex_vertex_provider const *)shape)->gather(ids, count, out);
}

// Returns true when the new point lies far enough beyond the current corners along the search direction.
// Advance is the projection of the difference from each corner onto that direction.
// Its signed square must exceed the threshold at the first corner and match or exceed it at every other corner.
__forceinline bool search_new_point(__m128 const &first_corner, __m128 const &second_corner, __m128 const &third_corner, __m128 const &point, int count, __m128 const &direction, float threshold)
{
	__m128 const along = direction;
	__m128 const added = point;
	float first_advance = search_dot(_mm_sub_ps(added, first_corner), along);
	if (!(fabs(first_advance) * first_advance > threshold))
	{
		return false;
	}
	switch (count)
	{
	case k_havok_triangle_corner_count:
	{
		float third_advance = search_dot(_mm_sub_ps(added, third_corner), along);
		if (fabs(third_advance) * third_advance < threshold)
		{
			return false;
		}
	}
	// A triangle must also pass the test at the second corner.
	case k_segment_endpoint_count:
	{
		float second_advance = search_dot(_mm_sub_ps(added, second_corner), along);
		if (fabs(second_advance) * second_advance < threshold)
		{
			return false;
		}
	}
	}
	return true;
}

// The workspace stores plain vectors. The low 16 bits of the fourth lane hold vertex.id
// of s_havok_tagged_support_vertex in havok_convex_search_initialization.cpp.
#define SEARCH_VERTEX_ID(point) (*(unsigned short const *)&(point).m128_f32[k_search_vertex_id_lane])

// Searches for the closest features of two convex shapes, starting from their cached vertices.
// On success the result packs the unit normal and signed distance into one vector.
// The search saves both sets of vertex IDs for the next query and returns the search status.
// The penetration query builds a convex hull from differences between opposing support points.
// It expands the hull to measure how far the shapes overlap.
// Zero means success. Status 1 means the hull runs out of room for vertices or faces.
// Status 2 means the penetration query fails. Status 3 means the search skips that query.
// @retail 0x3048a0
int c_havok_convex_feature_search::havok_convex_find_closest_features(c_havok_pair_support_shape const *first_shape, c_havok_pair_support_shape const *second_shape, c_query_transform const *transform, s_havok_convex_search_state *state, s_havok_convex_search_result *closest)
{
	// The four consecutive 16-bit IDs start at state->first_id. The search indexes them as one array,
	// with the first shape's IDs first. Separate pointers to the counts and IDs match the original's code.
	// The second shape's vertices stay in both frames so their IDs survive the transform.
	s_havok_convex_search_features &s = *this;
	s_havok_convex_search_state *counts = state;
	unsigned short *vertex_ids = &state->first_id;
	int iteration = 0;
	float tolerance = k_search_initial_tolerance;
	s.first_vertex_count = counts->first_count;
	s.second_vertex_count = counts->second_count;
	((c_havok_convex_vertex_provider const *)first_shape)->gather(vertex_ids, s.first_vertex_count, s.a);
	__m128 *source = s.source_b;
	((c_havok_convex_vertex_provider const *)second_shape)->gather(
		vertex_ids + s.first_vertex_count, s.second_vertex_count, source);
	{
		__m128 *target = s.b;
		source = s.source_b;
		for (int i = s.second_vertex_count - 1; i >= 0; --i)
		{
			*target = search_transform_ordered(transform, source);
			++source;
			++target;
		}
	}

	// Extreme vertices from each shape refine the separating normal.
	int status = _convex_search_result_ok;
	for (;;)
	{
		__m128 direction;
		tolerance += tolerance;
		++iteration;
		s.restricted_side = _restricted_side_none;
		int overlap = search_reduce_features(s);
		float length_squared = search_dot(s.normal, s.normal);
		__m128 const &normal = s.normal;
		float separation = search_dot(_mm_sub_ps(s.b[0], s.a[0]), normal);

		// The normal still has its original length. A sufficiently small projection also triggers
		// penetration handling, even when feature reduction found a separating direction.
		if (overlap || separation * separation * separation <= (FLT_EPSILON * tolerance) * length_squared)
		{
			if (!s.skips_penetration_search)
			{
				status = havok_convex_find_penetration_features(first_shape, second_shape, transform, state);
			}
			else
			{
				if (s.first_vertex_count + s.second_vertex_count > k_feature_pair_max_vertex_count)
				{
					if (s.first_vertex_count > s.second_vertex_count)
					{
						s.first_vertex_count = k_havok_triangle_corner_count;
						s.second_vertex_count = 1;
					}
					else
					{
						s.first_vertex_count = 1;
						s.second_vertex_count = k_havok_triangle_corner_count;
					}
				}
				status = _convex_search_result_skipped_penetration;
			}
			break;
		}

		// Odd iterations test the first shape first. Even iterations start with the second.
		// Adding a vertex restarts the reduction immediately.
		float threshold = length_squared * tolerance;
		if ((iteration & 1) && s.first_vertex_count != state->first_vertex_limit && s.restricted_side != _restricted_side_first)
		{
			search_support(first_shape, &s.normal, &s.a[s.first_vertex_count]);
			if (search_new_point(s.a[0], s.a[1], s.a[2], s.a[s.first_vertex_count], s.first_vertex_count, s.normal, threshold))
			{
				++s.first_vertex_count;
				continue;
			}
		}
		if (s.second_vertex_count != state->second_vertex_limit && s.restricted_side != _restricted_side_second)
		{
			direction = search_inverse_direction(transform, s.normal);
			search_support(second_shape, &direction, &s.source_b[s.second_vertex_count]);
			if (search_new_point(s.source_b[0], s.source_b[1], s.source_b[2],
				s.source_b[s.second_vertex_count], s.second_vertex_count, direction, threshold))
			{
				s.b[s.second_vertex_count] = search_transform(transform, s.source_b[s.second_vertex_count]);
				int &count = s.second_vertex_count;
				++count;
				continue;
			}
		}
		if (!(iteration & 1) && s.first_vertex_count != state->first_vertex_limit && s.restricted_side != _restricted_side_first)
		{
			search_support(first_shape, &s.normal, &s.a[s.first_vertex_count]);
			if (search_new_point(s.a[0], s.a[1], s.a[2], s.a[s.first_vertex_count], s.first_vertex_count, s.normal, threshold))
			{
				++s.first_vertex_count;
				continue;
			}
		}
		break;
	}

	// The fourth lane of the unit normal holds the signed distance.
	__m128 const &normal = s.normal;
	__m128 const projected = _mm_mul_ps(_mm_sub_ps(s.b[0], s.a[0]), normal);
	__m128 normal_length_squared = search_sum(_mm_mul_ps(s.normal, s.normal));
	__m128 inverse_length_estimate = _mm_rsqrt_ss(normal_length_squared);
	// One Newton step refines the reciprocal length estimate r to r * (3 - length_squared * r * r) / 2.
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f),
		_mm_mul_ss(_mm_mul_ss(normal_length_squared, inverse_length_estimate), inverse_length_estimate));
	__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length_estimate), correction);
	closest->normal_and_distance = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, k_shuffle_splat_x), normal);
	float distance;
	_mm_store_ss(&distance, _mm_mul_ss(search_sum(projected), inverse_length));
	closest->normal_and_distance.m128_f32[k_search_distance_lane] = distance;

	counts->first_count = (signed char)s.first_vertex_count;
	counts->second_count = (signed char)s.second_vertex_count;
	// Transforming the second shape overwrites the ID lane, so its IDs come from source_b.
	int id_index = 0;
	do
	{
		vertex_ids[id_index] = SEARCH_VERTEX_ID(s.a[id_index]);
		++id_index;
	}
	while (id_index < s.first_vertex_count);
	int second_vertex_index = 0;
	do
	{
		vertex_ids[id_index++] = SEARCH_VERTEX_ID(s.source_b[second_vertex_index]);
		++second_vertex_index;
	}
	while (second_vertex_index < s.second_vertex_count);
	return status;
}

