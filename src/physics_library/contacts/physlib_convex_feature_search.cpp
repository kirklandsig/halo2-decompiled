// @flags /O2 /GL-
// Finds the nearest vertices, edges or faces of two convex shapes, the direction between them and the distance.
// physlib_convex_find_closest_features at the end of the file does this. It starts from the vertex IDs in the
// search state, either newly chosen or saved from an earlier call. It asks for a support vertex, the vertex that lies
// farthest along a chosen direction. It alternates which shape has priority and stops adding vertices when
// neither eligible shape advances far enough along the search direction.
// A vertex is a vector of four components (lanes). The first three hold its position. The fourth holds its ID
// until a transform overwrites it.
// After each new vertex search_reduce_features in convex_search_internal.h drops those that are not needed. For a
// tetrahedron and a point it uses physlib_tetrahedron_select_separating_face below.
// If no direction separates the shapes, or the gap is too small, physlib_convex_find_penetration_features measures
// how deep they overlap, unless the caller has turned that off.
#include <xmmintrin.h>
#include <float.h>
#include <string.h>
#include "physlib_shape_penetration_test.h"
#include "physlib_shuffle_orders.h"
#include "physlib_convex_pair.h"
#include "sphere_box_contact.h"

// convex_search_internal.h uses this spelling for the same mask.
#define k_float_magnitude_mask k_physlib_float_magnitude_mask
// The square of 0.001 world units. If the largest face score falls below this, no face counts as separating.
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
	k_search_distance_lane = 3
};

// What to do with a triangle, by the mask of the edges that a point lies inside of. The point is the only vertex
// in the other shape's current feature. Bit i stands for the edge opposite corner i.
// One bit: the point is outside the two edges that meet at corner i. The entry is that corner, and further tests
// choose between it and the two edges.
// Two bits: the point is outside one edge only. The entry plus eight is the corner opposite, which is dropped.
// No bit: the entry plus eight is no corner, and the search drops corner 1.
// All three bits: the search keeps the triangle without consulting this table.
static const signed char search_corner[k_triangle_edge_mask_count] = { -1, 0, 1, -6, 2, -7, -8, -1 };

// Entry i is the corner before corner i, and entry i + 2 is the corner after it.
static const signed char g_physlib_triangle_corner_cycle[k_triangle_corner_cycle_count] = {2, 0, 1, 2, 0};

// Returns the dot product in three dimensions, ignoring the vertex ID.
inline float physlib_tetrahedron_dot3(__m128 const &first, __m128 const &second)
{
	__m128 product = _mm_mul_ps(first, second);
	__m128 sum = _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product));
	float result;
	_mm_store_ss(&result, sum);
	return result;
}

// Breaks a tie between the three faces that meet at the apex of a tetrahedron, each a candidate to separate it from
// the point. Face i lies opposite base corner i, and scores[i] is negative once the face is out.
// The two faces opposite the other corners share the edge from a base corner to the apex. If both are still in, the
// projections of the point and the apex onto the two base edges rule out one of them.
// Returns the first remaining face with a positive score, or -1 if there is none.
// Internal linkage preserves the original calling convention.
// @retail 0x303110
static int __cdecl physlib_tetrahedron_break_face_ties(__m128 const *vertices, __m128 const *point, float *scores)
{
	int base_corner = 0;
	__m128 const *base_vertex = vertices;
	for (; base_corner < k_tetrahedron_apex_face_count; ++base_corner, ++base_vertex)
	{
		int const next = g_physlib_triangle_corner_cycle[base_corner + 2];
		int const previous = g_physlib_triangle_corner_cycle[base_corner];
		if (scores[next] >= 0.0f && scores[previous] >= 0.0f)
		{
			__m128 const base = *base_vertex;
			__m128 const edge_next = _mm_sub_ps(vertices[next], base);
			__m128 const edge_previous = _mm_sub_ps(vertices[previous], base);
			__m128 const base_to_point = _mm_sub_ps(*point, base);
			__m128 const base_to_apex = _mm_sub_ps(vertices[k_tetrahedron_apex_index], base);
			// The first index stands for the edge (next or previous), the second for the vector (point or apex).
			float projection[2][2];
			projection[0][0] = physlib_tetrahedron_dot3(base_to_point, edge_next);
			projection[1][0] = physlib_tetrahedron_dot3(base_to_point, edge_previous);
			projection[0][1] = physlib_tetrahedron_dot3(base_to_apex, edge_next);
			projection[1][1] = physlib_tetrahedron_dot3(base_to_apex, edge_previous);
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
inline __m128 physlib_tetrahedron_cross3(__m128 const &first, __m128 const &second)
{
	__m128 const second_yzx = _mm_shuffle_ps(second, second, k_shuffle_yzx);
	__m128 const second_zxy = _mm_shuffle_ps(second, second, k_shuffle_zxy);
	__m128 const first_zxy = _mm_shuffle_ps(first, first, k_shuffle_zxy);
	__m128 const first_yzx = _mm_shuffle_ps(first, first, k_shuffle_yzx);
	__m128 const subtrahend = _mm_mul_ps(first_zxy, second_yzx);
	return _mm_sub_ps(_mm_mul_ps(first_yzx, second_zxy), subtrahend);
}

// Returns the corner opposite the selected separating face, or -1 if no face qualifies.
// The apex is the vertex that the search added last, so only the three faces that meet there compete. They are ranked
// by the signed square of the point's distance from their planes. Orientation is 1 for a tetrahedron on the first
// shape and -1 for one on the second. A zero normal gets the largest finite score.
// A winning score below the cutoff rules out all faces. Unless it exceeds 1.1 times the runner-up's score, edge
// tests reconsider all three faces.
// @retail 0x303540
static int __cdecl physlib_tetrahedron_select_separating_face(__m128 const *point, __m128 const *vertices, float orientation)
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
	normals[0] = physlib_tetrahedron_cross3(edge_12, edge_1_apex);
	normals[1] = physlib_tetrahedron_cross3(edge_20, edge_2_apex);
	normals[2] = physlib_tetrahedron_cross3(edge_01, edge_0_apex);
	__m128 const apex_to_point = _mm_sub_ps(*point, vertices[k_tetrahedron_apex_index]);
	__m128 const sign = _mm_set_ss(orientation);
	__m128 const oriented_offset = _mm_mul_ps(_mm_shuffle_ps(sign, sign, k_shuffle_splat_x), apex_to_point);

	// Grouping the normals by coordinate gives one signed projection per face in parallel.
	__m128 const normals_01_xy = _mm_shuffle_ps(normals[0], normals[1], k_pair_shuffle_xy_pair);
	__m128 const normal_2_xy = _mm_shuffle_ps(normals[2], normals[2], k_pair_shuffle_xy_pair);
	__m128 const normals_z = _mm_shuffle_ps(_mm_shuffle_ps(normals[0], normals[1], k_pair_shuffle_zw_pair),
		_mm_shuffle_ps(normals[2], normals[2], k_pair_shuffle_zw_pair), k_pair_shuffle_even_lanes);
	__m128 const normals_y = _mm_shuffle_ps(normals_01_xy, normal_2_xy, k_pair_shuffle_odd_lanes);
	__m128 const normals_x = _mm_shuffle_ps(normals_01_xy, normal_2_xy, k_pair_shuffle_even_lanes);
	__m128 const dots = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(normals_x, _mm_shuffle_ps(oriented_offset, oriented_offset, k_shuffle_splat_x)),
		_mm_mul_ps(normals_y, _mm_shuffle_ps(oriented_offset, oriented_offset, k_shuffle_splat_y))),
		_mm_mul_ps(normals_z, _mm_shuffle_ps(oriented_offset, oriented_offset, k_shuffle_splat_z)));
	static const unsigned long absolute_bits[4] = {k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask};
	__m128 absolute_mask;
	memcpy(&absolute_mask, absolute_bits, sizeof(absolute_mask));
	__m128 scores = _mm_mul_ps(dots, _mm_and_ps(dots, absolute_mask));
	float signed_squared_distances[k_tetrahedron_apex_face_count];
	for (int i = 0; i < k_tetrahedron_apex_face_count; i++)
	{
		float const length_squared = physlib_tetrahedron_dot3(normals[i], normals[i]);
		if (length_squared != 0.0f)
		{
			signed_squared_distances[i] = scores.m128_f32[i] / length_squared;
		}
		else
		{
			signed_squared_distances[i] = FLT_MAX;
		}
	}

	// Put the largest value in slot 2 and the next one in slot 1. best_face keeps the index of the winning face.
	int best_face = 1;
	if (signed_squared_distances[0] > signed_squared_distances[1])
	{
		float const swap_signed_squared_distance = signed_squared_distances[0];
		signed_squared_distances[0] = signed_squared_distances[1];
		signed_squared_distances[1] = swap_signed_squared_distance;
		best_face = 0;
	}
	if (signed_squared_distances[1] > signed_squared_distances[2])
	{
		float const swap_signed_squared_distance = signed_squared_distances[1];
		signed_squared_distances[1] = signed_squared_distances[2];
		signed_squared_distances[2] = swap_signed_squared_distance;
		if (signed_squared_distances[0] > signed_squared_distances[1])
		{
			signed_squared_distances[1] = signed_squared_distances[0];
		}
	}
	else
	{
		best_face = 2;
	}
	if (signed_squared_distances[2] < k_separating_face_distance_squared_cutoff)
	{
		return k_no_separating_face;
	}
	if (signed_squared_distances[2] > k_separating_face_tie_ratio * signed_squared_distances[1])
	{
		return best_face;
	}
	// The tie breaker needs the signed projections in their original face order.
	scores = dots;
	return physlib_tetrahedron_break_face_ties(vertices, point, scores.m128_f32);
}

#include "convex_search_internal.h"

// Returns true if two vertices have the same position. The IDs in the fourth lane do not count, and a coordinate
// difference that is no number (NaN) counts as zero.
inline bool search_same_position(__m128 const &first, __m128 const &second, __m128 const &magnitude_mask)
{
	__m128 difference = _mm_sub_ps(first, second);
	difference = _mm_and_ps(difference, magnitude_mask);
	int const bits = _mm_movemask_ps(_mm_cmplt_ps(g_physlib_zero_vector, difference));
	return !(bits & k_physlib_vector_xyz_mask);
}

// Measures how deep the two shapes overlap, then rebuilds both features and the normal from the contact found.
// Returns the status of the penetration query: 0 for success, 1 for a full hull or 2 for a failure.
// The new normal is the reverse of the penetration direction, also if the query fails and leaves that direction
// unset. If the query ends with a single pair of vertices, the normal points along positive x instead.
// The state argument is unused.
// @retail 0x303dd0
int c_physlib_convex_feature_search::physlib_convex_find_penetration_features(c_physlib_pair_support_shape const *first_shape, c_physlib_pair_support_shape const *second_shape, c_query_transform const *transform, s_physlib_convex_search_state *state)
{
	// The query starts from a simplex: up to four pairs of a vertex of the first shape and one of the second. Each
	// vertex stays in its own shape's frame there to preserve its ID. The differences subtract the second vertex
	// from the first with both in the first shape's frame.
	// The query starts with one pair unless a feature has at least three vertices.
	s_physlib_convex_search_features &features = *this;
	s_physlib_support_simplex simplex;
	__m128 differences[k_simplex_max_vertex_count];
	s_physlib_penetration_result penetration;
	simplex.count = k_simplex_max_vertex_count;
	differences[0] = _mm_sub_ps(features.a[0], features.b[0]);
	simplex.first[0] = features.a[0];
	simplex.second[0] = features.source_b[0];
	// The second shape supplies the triangle whenever possible.
	if (features.second_vertex_count >= (int)k_physlib_triangle_corner_count)
	{
		differences[1] = _mm_sub_ps(features.a[0], features.b[1]);
		simplex.first[1] = features.a[0];
		simplex.second[1] = features.source_b[1];
		differences[2] = _mm_sub_ps(features.a[0], features.b[2]);
		simplex.first[2] = features.a[0];
		simplex.second[2] = features.source_b[2];
		// Either shape can supply the fourth vertex of the simplex.
		if (features.second_vertex_count > (int)k_physlib_triangle_corner_count)
		{
			differences[3] = _mm_sub_ps(features.a[0], features.b[3]);
			simplex.first[3] = features.a[0];
			simplex.second[3] = features.source_b[3];
		}
		else if (features.first_vertex_count > 1)
		{
			differences[3] = _mm_sub_ps(features.a[1], features.b[0]);
			simplex.first[3] = features.a[1];
			simplex.second[3] = features.source_b[0];
		}
		else
		{
			simplex.count = k_physlib_triangle_corner_count;
		}
	}
	else if (features.first_vertex_count >= (int)k_physlib_triangle_corner_count)
	{
		// The first shape supplies the triangle if the second cannot.
		differences[1] = _mm_sub_ps(features.a[1], features.b[0]);
		simplex.first[1] = features.a[1];
		simplex.second[1] = features.source_b[0];
		differences[2] = _mm_sub_ps(features.a[2], features.b[0]);
		simplex.first[2] = features.a[2];
		simplex.second[2] = features.source_b[0];
		if (features.first_vertex_count > (int)k_physlib_triangle_corner_count)
		{
			differences[3] = _mm_sub_ps(features.a[3], features.b[0]);
			simplex.first[3] = features.a[3];
			simplex.second[3] = features.source_b[0];
		}
		else if (features.second_vertex_count > 1)
		{
			differences[3] = _mm_sub_ps(features.a[0], features.b[1]);
			simplex.first[3] = features.a[0];
			simplex.second[3] = features.source_b[1];
		}
		else
		{
			simplex.count = k_physlib_triangle_corner_count;
		}
	}
	else
	{
		simplex.count = 1;
	}

	// The penetration search takes addresses as longs and updates the support pairs in place.
	int status = physlib_shapes_compute_penetration((long)first_shape, (long)second_shape,
		(s_physlib_penetration_transform const *)transform, (long)&simplex, (long)differences, (long)&penetration);

	// The search copies back three pairs even when it found only one.
	int vertex_index;
	for (vertex_index = 0; vertex_index < (int)k_physlib_triangle_corner_count; ++vertex_index)
	{
		features.a[vertex_index] = simplex.first[vertex_index];
	}
	for (vertex_index = 0; vertex_index < (int)k_physlib_triangle_corner_count; ++vertex_index)
	{
		__m128 &point = features.source_b[vertex_index];
		point = simplex.second[vertex_index];
	}
	// A single pair uses the positive x axis. As in the original, the distance still uses the old b[0].
	if (simplex.count == 1)
	{
		{
			float &normal_x = features.normal.m128_f32[0];
			normal_x = 1.0f;
		}
		features.normal.m128_f32[1] = 0.0f;
		features.normal.m128_f32[2] = 0.0f;
		features.normal.m128_f32[k_search_distance_lane] = 0.0f;
		features.first_vertex_count = features.second_vertex_count = 1;
		return status;
	}

	// The search removes duplicate vertices before transforming the second feature into the first shape's frame.
	features.first_vertex_count = features.second_vertex_count = k_physlib_triangle_corner_count;
	if (search_same_position(features.a[1], features.a[2], search_magnitude_mask()) ||
		search_same_position(features.a[0], features.a[2], search_magnitude_mask()))
	{
		features.first_vertex_count = k_segment_endpoint_count;
	}
	if (search_same_position(features.a[0], features.a[1], search_magnitude_mask()))
	{
		__m128 const &last = features.a[--features.first_vertex_count];
		_mm_store_ps(features.a[0].m128_f32, last);
	}
	// Comparisons with the second shape's third vertex use a separate magnitude mask.
	static __declspec(align(16)) const unsigned long vertex_difference_mask[4] = {k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask, k_float_magnitude_mask};
	if (search_same_position(features.source_b[1], features.source_b[2], *(__m128 const *)vertex_difference_mask))
	{
		--features.second_vertex_count;
	}
	else if (search_same_position(features.source_b[0], features.source_b[2], *(__m128 const *)vertex_difference_mask))
	{
		--features.second_vertex_count;
	}
	if (features.second_vertex_count >= (int)k_segment_endpoint_count &&
		search_same_position(features.source_b[0], features.source_b[1], search_magnitude_mask()))
	{
		__m128 const &last = features.source_b[--features.second_vertex_count];
		features.source_b[0] = last;
	}
	{
		__m128 const *source = features.source_b;
		__m128 *target = features.b;
		for (vertex_index = features.second_vertex_count - 1; vertex_index >= 0; --vertex_index)
		{
			*target = search_transform_by_pointer(transform, source);
			++source;
			++target;
		}
	}

	// The two features can keep four vertices in all. The reducer reads the same arrays through a view with three slots
	// per feature.
	if (features.second_vertex_count + features.first_vertex_count > k_feature_pair_max_vertex_count)
	{
		((c_physlib_convex_feature_reducer *)this)->physlib_convex_reduce_feature_pair();
	}
	features.restricted_side = _restricted_side_none;
	search_reduce_features(features);
	features.normal = search_negate(penetration.direction);
	return status;
}

// A convex shape as the search asks it for vertices, through the virtual table of c_convex_shape in
// convex_shape_queries.h. Only support and gather are called through this view. The other functions hold their places.
class c_physlib_convex_vertex_provider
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
inline void search_support(c_physlib_pair_support_shape const *shape, __m128 const *direction, __m128 *out)
{
	((c_physlib_convex_vertex_provider const *)shape)->support(direction, out);
}

// Writes the vertices with the given IDs in the shape's own frame. Nothing calls this helper. The search below
// calls gather itself.
inline void search_vertices(c_physlib_pair_support_shape const *shape, __m128 *out, int count,
	unsigned short const *ids)
{
	((c_physlib_convex_vertex_provider const *)shape)->gather(ids, count, out);
}

// Returns true if the point lies far enough beyond every corner of the feature along the search direction.
// The signed square of the projected advance must exceed the threshold at the first corner.
// At the others, only a value below the threshold fails.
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
	case k_physlib_triangle_corner_count:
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

// Reads the ID of a vertex in the workspace, which stores its vertices as plain vectors.
#define SEARCH_VERTEX_ID(point) (((s_physlib_tagged_support_vertex const *)&(point))->vertex.id)

// Finds the closest features of the two shapes. On success, writes a unit normal in the first shape's frame and
// the signed distance to closest. Saves the vertex IDs in state for the next call. The transform takes the second
// shape into the first shape's frame. The distance leaves out both radii.
// Returns 0 on success, 1 if the penetration hull fills, 2 if the penetration query fails and 3 if the shapes need
// that query and the caller has turned it off. All four write the result, but it can be invalid on failure or a skip.
// @retail 0x3048a0
int c_physlib_convex_feature_search::physlib_convex_find_closest_features(c_physlib_pair_support_shape const *first_shape, c_physlib_pair_support_shape const *second_shape, c_query_transform const *transform, s_physlib_convex_search_state *state, s_physlib_convex_search_result *closest)
{
	// The four consecutive 16-bit IDs start at state->vertex_id_0. The search indexes them as one array,
	// with the first shape's IDs first. Separate pointers to the counts and IDs match the original's code.
	// Keep the second shape's vertices in both frames so their IDs survive the transform.
	s_physlib_convex_search_features &features = *this;
	s_physlib_convex_search_state *counts = state;
	unsigned short *vertex_ids = &state->vertex_id_0;
	int iteration = 0;
	float tolerance = k_search_initial_tolerance;
	features.first_vertex_count = counts->first_count;
	features.second_vertex_count = counts->second_count;
	((c_physlib_convex_vertex_provider const *)first_shape)->gather(vertex_ids, features.first_vertex_count,
		features.a);
	__m128 *source = features.source_b;
	((c_physlib_convex_vertex_provider const *)second_shape)->gather(
		vertex_ids + features.first_vertex_count, features.second_vertex_count, source);
	{
		__m128 *target = features.b;
		source = features.source_b;
		for (int i = features.second_vertex_count - 1; i >= 0; --i)
		{
			*target = search_transform_by_pointer(transform, source);
			++source;
			++target;
		}
	}

	// Each pass drops the vertices that are not needed, finds the direction that separates the rest and looks for one
	// more vertex along it. The tolerance doubles on each pass. A new vertex has to gain more and more distance, so
	// the loop cannot go on for ever.
	int status = _convex_search_result_ok;
	for (;;)
	{
		__m128 direction;
		tolerance += tolerance;
		++iteration;
		features.restricted_side = _restricted_side_none;
		int no_separating_direction = search_reduce_features(features);
		float length_squared = search_dot(features.normal, features.normal);
		__m128 const &normal = features.normal;
		float separation = search_dot(_mm_sub_ps(features.b[0], features.a[0]), normal);

		// The normal still has its original length. A sufficiently small projection also triggers
		// penetration handling, even when feature reduction found a separating direction.
		if (no_separating_direction ||
			separation * separation * separation <= (FLT_EPSILON * tolerance) * length_squared)
		{
			if (!features.skips_penetration_search)
			{
				status = physlib_convex_find_penetration_features(first_shape, second_shape, transform, state);
			}
			else
			{
				// The state has room for four IDs in all. A larger pair of features keeps a triangle and a point.
				if (features.first_vertex_count + features.second_vertex_count > k_feature_pair_max_vertex_count)
				{
					if (features.first_vertex_count > features.second_vertex_count)
					{
						features.first_vertex_count = k_physlib_triangle_corner_count;
						features.second_vertex_count = 1;
					}
					else
					{
						features.first_vertex_count = 1;
						features.second_vertex_count = k_physlib_triangle_corner_count;
					}
				}
				status = _convex_search_result_skipped_penetration;
			}
			break;
		}

		// Look for one more vertex. Odd iterations test the first shape first. Even iterations start with the second.
		// A shape at its vertex limit gets none. Neither does the shape that restricted_side names. The reduction
		// above can set it when it cuts that shape's edge down to the second endpoint against a triangle.
		// Adding a vertex restarts the reduction immediately.
		float threshold = length_squared * tolerance;
		if ((iteration & 1) && features.first_vertex_count != state->first_vertex_limit &&
			features.restricted_side != _restricted_side_first)
		{
			search_support(first_shape, &features.normal, &features.a[features.first_vertex_count]);
			if (search_new_point(features.a[0], features.a[1], features.a[2],
				features.a[features.first_vertex_count], features.first_vertex_count, features.normal, threshold))
			{
				++features.first_vertex_count;
				continue;
			}
		}
		if (features.second_vertex_count != state->second_vertex_limit &&
			features.restricted_side != _restricted_side_second)
		{
			direction = search_inverse_direction(transform, features.normal);
			search_support(second_shape, &direction, &features.source_b[features.second_vertex_count]);
			if (search_new_point(features.source_b[0], features.source_b[1], features.source_b[2],
				features.source_b[features.second_vertex_count], features.second_vertex_count, direction, threshold))
			{
				features.b[features.second_vertex_count] =
					search_transform(transform, features.source_b[features.second_vertex_count]);
				int &count = features.second_vertex_count;
				++count;
				continue;
			}
		}
		if (!(iteration & 1) && features.first_vertex_count != state->first_vertex_limit &&
			features.restricted_side != _restricted_side_first)
		{
			search_support(first_shape, &features.normal, &features.a[features.first_vertex_count]);
			if (search_new_point(features.a[0], features.a[1], features.a[2],
				features.a[features.first_vertex_count], features.first_vertex_count, features.normal, threshold))
			{
				++features.first_vertex_count;
				continue;
			}
		}
		break;
	}

	// The fourth lane holds the signed distance. Even a failed search writes the result.
	__m128 const &normal = features.normal;
	__m128 const projected = _mm_mul_ps(_mm_sub_ps(features.b[0], features.a[0]), normal);
	__m128 normal_length_squared = search_sum(_mm_mul_ps(features.normal, features.normal));
	__m128 inverse_length_estimate = _mm_rsqrt_ss(normal_length_squared);
	// One Newton step refines the reciprocal length estimate r to r * (3 - length_squared * r * r) / 2.
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f),
		_mm_mul_ss(_mm_mul_ss(normal_length_squared, inverse_length_estimate), inverse_length_estimate));
	__m128 inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length_estimate), correction);
	closest->normal_and_distance = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, k_shuffle_splat_x), normal);
	float distance;
	_mm_store_ss(&distance, _mm_mul_ss(search_sum(projected), inverse_length));
	closest->normal_and_distance.m128_f32[k_search_distance_lane] = distance;

	counts->first_count = (signed char)features.first_vertex_count;
	counts->second_count = (signed char)features.second_vertex_count;
	// Transforming the second shape overwrites the ID lane, so its IDs come from source_b.
	int id_index = 0;
	do
	{
		vertex_ids[id_index] = SEARCH_VERTEX_ID(features.a[id_index]);
		++id_index;
	}
	while (id_index < features.first_vertex_count);
	int second_vertex_index = 0;
	do
	{
		vertex_ids[id_index++] = SEARCH_VERTEX_ID(features.source_b[second_vertex_index]);
		++second_vertex_index;
	}
	while (second_vertex_index < features.second_vertex_count);
	return status;
}

