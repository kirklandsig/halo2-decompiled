// @flags /O2 /GL-
// The convex search starts from cached vertices and alternates which shape it queries first.
// It refines the separating plane or uses a penetration query when the shapes overlap.
#include <xmmintrin.h>
#include <float.h>
#include <string.h>

static const signed char g_havok_triangle_corner_cycle[5] = {2, 0, 1, 2, 0};

inline float havok_tetrahedron_dot3(__m128 const &a, __m128 const &b)
{
	__m128 product = _mm_mul_ps(a, b);
	__m128 sum = _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product));
	float result;
	_mm_store_ss(&result, sum);
	return result;
}

// Internal linkage preserves the original calling convention.
// Compare projections along the two edges at each base vertex to rule out one competing face.
// Return the first face index with a positive score, or -1 if none remains.
// @retail 0x303110
static int __cdecl havok_tetrahedron_break_face_ties(__m128 const *vertices, __m128 const *point, float *scores)
{
	int face = 0;
	__m128 const *origin = vertices;
	for (; face < 3; ++face, ++origin)
	{
		int const next = g_havok_triangle_corner_cycle[face + 2];
		int const previous = g_havok_triangle_corner_cycle[face];
		if (scores[next] >= 0.0f && scores[previous] >= 0.0f)
		{
			__m128 const base = *origin;
			__m128 const edgeNext = _mm_sub_ps(vertices[next], base);
			__m128 const edgePrevious = _mm_sub_ps(vertices[previous], base);
			__m128 const query = _mm_sub_ps(*point, base);
			__m128 const apex = _mm_sub_ps(vertices[3], base);
			float projection[2][2];
			projection[0][0] = havok_tetrahedron_dot3(query, edgeNext);
			projection[1][0] = havok_tetrahedron_dot3(query, edgePrevious);
			projection[0][1] = havok_tetrahedron_dot3(apex, edgeNext);
			projection[1][1] = havok_tetrahedron_dot3(apex, edgePrevious);
			if (projection[0][0] * projection[1][1] < projection[1][0] * projection[0][1])
				scores[previous] = -1.0f;
			else
				scores[next] = -1.0f;
		}
	}
	if (scores[0] > 0.0f) return 0;
	if (scores[1] > 0.0f) return 1;
	if (scores[2] > 0.0f) return 2;
	return -1;
}

inline __m128 havok_tetrahedron_cross3(__m128 const &a, __m128 const &b)
{
	__m128 const b_yzx = _mm_shuffle_ps(b, b, 0xc9);
	__m128 const b_zxy = _mm_shuffle_ps(b, b, 0xd2);
	__m128 const a_zxy = _mm_shuffle_ps(a, a, 0xd2);
	__m128 const a_yzx = _mm_shuffle_ps(a, a, 0xc9);
	__m128 const second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// Rank the three faces at the apex by signed squared distance. A zero normal gets the largest
// finite score. Return the corner opposite the selected face, or -1 below the cutoff.
// If the largest score is at most 10 percent above the runner-up, use edge projections to decide.
// @retail 0x303540
static int __cdecl havok_tetrahedron_select_separating_face(__m128 const *point, __m128 const *vertices, float orientation)
{
	__m128 const &a = vertices[0];
	__m128 const &b = vertices[1];
	__m128 const &c = vertices[2];
	__m128 const &d = vertices[3];
	__m128 const cb = _mm_sub_ps(c, b);
	__m128 const ac = _mm_sub_ps(a, c);
	__m128 const ba = _mm_sub_ps(b, a);
	__m128 const da = _mm_sub_ps(d, a);
	__m128 const db = _mm_sub_ps(d, b);
	__m128 const dc = _mm_sub_ps(d, c);
	__m128 normals[3];
	normals[0] = havok_tetrahedron_cross3(cb, db);
	normals[1] = havok_tetrahedron_cross3(ac, dc);
	normals[2] = havok_tetrahedron_cross3(ba, da);
	__m128 const delta = _mm_sub_ps(*point, vertices[3]);
	__m128 const sign = _mm_set_ss(orientation);
	__m128 const query = _mm_mul_ps(_mm_shuffle_ps(sign, sign, 0), delta);
	__m128 const low = _mm_shuffle_ps(normals[0], normals[1], 0x44);
	__m128 const last_low = _mm_shuffle_ps(normals[2], normals[2], 0x44);
	__m128 const zs = _mm_shuffle_ps(_mm_shuffle_ps(normals[0], normals[1], 0xee),
		_mm_shuffle_ps(normals[2], normals[2], 0xee), 0x88);
	__m128 const ys = _mm_shuffle_ps(low, last_low, 0xdd);
	__m128 const xs = _mm_shuffle_ps(low, last_low, 0x88);
	__m128 const dots = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(xs, _mm_shuffle_ps(query, query, 0)),
		_mm_mul_ps(ys, _mm_shuffle_ps(query, query, 0x55))),
		_mm_mul_ps(zs, _mm_shuffle_ps(query, query, 0xaa)));
	static const unsigned long absolute_bits[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};
	__m128 absolute_mask;
	memcpy(&absolute_mask, absolute_bits, sizeof(absolute_mask));
	__m128 scores = _mm_mul_ps(dots, _mm_and_ps(dots, absolute_mask));
	float distances[3];
	for (int i = 0; i < 3; i++)
	{
		float const length = havok_tetrahedron_dot3(normals[i], normals[i]);
		if (length != 0.0f) distances[i] = scores.m128_f32[i] / length;
		else distances[i] = FLT_MAX;
	}
	int best = 1;
	if (distances[0] > distances[1])
	{
		float const t = distances[0];
		distances[0] = distances[1];
		distances[1] = t;
		best = 0;
	}
	if (distances[1] > distances[2])
	{
		float const t = distances[1];
		distances[1] = distances[2];
		distances[2] = t;
		if (distances[0] > distances[1]) distances[1] = distances[0];
	}
	else best = 2;
	if (distances[2] < 1.0000001111620804e-6f) return -1;
	if (distances[2] > 1.1f * distances[1]) return best;
	scores = dots;
	return havok_tetrahedron_break_face_ties(vertices, point, scores.m128_f32);
}

#include "convex_search_internal.h"

// Comparisons with the second shape's third vertex use a separate magnitude mask.
static __declspec(align(16)) const unsigned long vertex_difference_mask[4] = {0x7fffffff,0x7fffffff,0x7fffffff,0x7fffffff};

// Only the three position coordinates count when checking for duplicate vertices.
inline bool search_points_close(__m128 const &first, __m128 const &second, __m128 const &mask)
{
	__m128 difference = _mm_sub_ps(first, second);
	difference = _mm_and_ps(difference, mask);
	int const bits = _mm_movemask_ps(_mm_cmplt_ps(g_havok_zero_vector, difference));
	return !(bits & 7);
}
struct s_havok_penetration_transform;
long __cdecl havok_shapes_compute_penetration(long, long, s_havok_penetration_transform const *, long, long, long);
struct s_havok_penetration_seed { __m128 a[4], b[4]; int count; };
struct s_havok_convex_penetration_result { __m128 direction, point; float distance, fraction; };

// Use the current features to seed the penetration query. Remove duplicate vertices from the result
// and reverse the penetration direction for the separating normal.
// @retail 0x303dd0
int c_havok_convex_feature_search::havok_convex_find_penetration_features(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform, s_havok_convex_search_state *state)
{
	s_havok_convex_search_features &s = *(s_havok_convex_search_features *)this;
	s_havok_penetration_seed simplex;
	__m128 differences[4];
	s_havok_convex_penetration_result penetration;
	simplex.count = 4;
	differences[0] = _mm_sub_ps(s.a[0],s.b[0]); simplex.a[0] = s.a[0]; simplex.b[0] = s.source_b[0];
	if (s.second_vertex_count >= 3)
	{
		differences[1] = _mm_sub_ps(s.a[0],s.b[1]); simplex.a[1] = s.a[0]; simplex.b[1] = s.source_b[1];
		differences[2] = _mm_sub_ps(s.a[0],s.b[2]); simplex.a[2] = s.a[0]; simplex.b[2] = s.source_b[2];
		if (s.second_vertex_count > 3) { differences[3] = _mm_sub_ps(s.a[0],s.b[3]); simplex.a[3] = s.a[0]; simplex.b[3] = s.source_b[3]; }
		else if (s.first_vertex_count > 1) { differences[3] = _mm_sub_ps(s.a[1],s.b[0]); simplex.a[3] = s.a[1]; simplex.b[3] = s.source_b[0]; }
		else simplex.count = 3;
	}
	else if (s.first_vertex_count >= 3)
	{
		differences[1] = _mm_sub_ps(s.a[1],s.b[0]); simplex.a[1] = s.a[1]; simplex.b[1] = s.source_b[0];
		differences[2] = _mm_sub_ps(s.a[2],s.b[0]); simplex.a[2] = s.a[2]; simplex.b[2] = s.source_b[0];
		if (s.first_vertex_count > 3) { differences[3] = _mm_sub_ps(s.a[3],s.b[0]); simplex.a[3] = s.a[3]; simplex.b[3] = s.source_b[0]; }
		else if (s.second_vertex_count > 1) { differences[3] = _mm_sub_ps(s.a[0],s.b[1]); simplex.a[3] = s.a[0]; simplex.b[3] = s.source_b[1]; }
		else simplex.count = 3;
	}
	else simplex.count = 1;
	int result = havok_shapes_compute_penetration((long)first,(long)second,(s_havok_penetration_transform const *)transform,(long)&simplex,(long)differences,(long)&penetration);
	int i;
	for (i=0; i<3; ++i) s.a[i] = simplex.a[i];
	for (i=0; i<3; ++i) { __m128 &point = s.source_b[i]; point = simplex.b[i]; }
	// A single point pair uses the positive x axis as its normal.
	if (simplex.count == 1) {
		{ float &normal_x = s.normal.m128_f32[0]; normal_x = 1.0f; } s.normal.m128_f32[1] = 0.0f; s.normal.m128_f32[2] = 0.0f; s.normal.m128_f32[3] = 0.0f;
		s.first_vertex_count = s.second_vertex_count = 1;
		return result;
	}
	s.first_vertex_count = s.second_vertex_count = 3;
	if (search_points_close(s.a[1],s.a[2],search_magnitude_mask()) || search_points_close(s.a[0],s.a[2],search_magnitude_mask())) s.first_vertex_count = 2;
	if (search_points_close(s.a[0],s.a[1],search_magnitude_mask())) { __m128 const &last = s.a[--s.first_vertex_count]; _mm_store_ps(s.a[0].m128_f32, last); }
	if (search_points_close(s.source_b[1],s.source_b[2],*(__m128 const *)vertex_difference_mask)) --s.second_vertex_count;
	else if (search_points_close(s.source_b[0],s.source_b[2],*(__m128 const *)vertex_difference_mask)) --s.second_vertex_count;
	if (s.second_vertex_count >= 2 && search_points_close(s.source_b[0],s.source_b[1],search_magnitude_mask())) { __m128 const &last = s.source_b[--s.second_vertex_count]; s.source_b[0] = last; }
	{ __m128 const *source = s.source_b; __m128 *target = s.b; for (i = s.second_vertex_count - 1; i >= 0; --i) { *target = search_transform_ordered(transform,source); ++source; ++target; } }
	if (s.second_vertex_count+s.first_vertex_count > 4) ((c_havok_convex_feature_reducer *)this)->havok_convex_reduce_feature_pair();
	s.restricted_side = 0;
	search_reduce_features(s);
	s.normal = search_negate(penetration.direction);
	return result;
}

class c_havok_convex_vertex_provider
{
public:
	virtual void slot_0() = 0; virtual void slot_1() = 0;
	virtual void slot_2() = 0; virtual void slot_3() = 0;
	virtual void slot_4() = 0; virtual void slot_5() = 0;
	virtual void slot_6() = 0; virtual void slot_7() = 0;
	virtual void slot_8() = 0; virtual void slot_9() = 0;
	virtual void slot_10() = 0; virtual void slot_11() = 0;
	virtual void support(__m128 const *, __m128 *) const = 0;
	virtual int vertices(unsigned short const *, int, __m128 *) const = 0;
};
inline void search_support(c_havok_pair_support_shape const *shape, __m128 const *direction, __m128 *out)
{
	((c_havok_convex_vertex_provider const *)shape)->support(direction,out);
}
inline int search_vertices(c_havok_pair_support_shape const *shape, __m128 *out, int count, unsigned short const *ids)
{
	return ((c_havok_convex_vertex_provider const *)shape)->vertices(ids,count,out);
}

// The signed squared advance must exceed the threshold at the first corner and match or exceed it
// at every other corner.
__forceinline bool search_new_point(__m128 const &first_corner, __m128 const &second_corner, __m128 const &third_corner, __m128 const &point, int count, __m128 const &direction, float threshold)
{
	__m128 const along = direction;
	__m128 const added = point;
	float first = search_dot(_mm_sub_ps(added,first_corner),along);
	if (!(fabs(first)*first > threshold)) return false;
	switch (count)
	{
	case 3:
	{
		float third = search_dot(_mm_sub_ps(added,third_corner),along);
		if (fabs(third)*third < threshold) return false;
	}
	case 2:
	{
		float second = search_dot(_mm_sub_ps(added,second_corner),along);
		if (fabs(second)*second < threshold) return false;
	}
	}
	return true;
}

// The result packs the unit normal and signed distance into one vector. The search saves both sets
// of vertex IDs for the next query and returns 3 if it skips a needed penetration test.
// @retail 0x3048a0
int c_havok_convex_feature_search::havok_convex_find_closest_features(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform, s_havok_convex_search_state *state, s_havok_convex_search_result *closest)
{
	s_havok_convex_search_features &s = *(s_havok_convex_search_features *)this;
	signed char *counts = (signed char *)state;
	unsigned short *ids = (unsigned short *)state;
	int iteration = 0;
	float tolerance = 1.0e-10f;
	s.first_vertex_count = counts[8]; s.second_vertex_count = counts[9];
	((c_havok_convex_vertex_provider const *)first)->vertices(ids,s.first_vertex_count,s.a);
	__m128 *source = s.source_b;
	((c_havok_convex_vertex_provider const *)second)->vertices(ids+s.first_vertex_count,s.second_vertex_count,source);
	{ __m128 *target = s.b; source = s.source_b; for (int i = s.second_vertex_count - 1; i >= 0; --i) { *target = search_transform_ordered(transform,source); ++source; ++target; } }
	int result = 0;
	for (;;)
	{
		__m128 direction;
		tolerance += tolerance;
		++iteration;
		s.restricted_side = 0;
		int overlap = search_reduce_features(s);
		float length_squared = search_dot(s.normal,s.normal);
		__m128 const &normal = s.normal;
		float separation = search_dot(_mm_sub_ps(s.b[0],s.a[0]),normal);
		if (overlap || separation*separation*separation <= (1.1920928955078125e-7f*tolerance)*length_squared)
		{
			if (!s.skip_penetration) result = havok_convex_find_penetration_features(first,second,transform,state);
			else {
				if (s.first_vertex_count+s.second_vertex_count > 4) {
					if (s.first_vertex_count > s.second_vertex_count) { s.first_vertex_count=3; s.second_vertex_count=1; }
					else { s.first_vertex_count=1; s.second_vertex_count=3; }
				}
				result = 3;
			}
			break;
		}
		float threshold = length_squared*tolerance;
		if ((iteration & 1) && s.first_vertex_count != counts[10] && s.restricted_side != 1)
		{
			search_support(first,&s.normal,&s.a[s.first_vertex_count]);
			if (search_new_point(s.a[0],s.a[1],s.a[2],s.a[s.first_vertex_count],s.first_vertex_count,s.normal,threshold)) { ++s.first_vertex_count; continue; }
		}
		if (s.second_vertex_count != counts[11] && s.restricted_side != -1)
		{
			direction = search_inverse_direction(transform,s.normal);
			search_support(second,&direction,&s.source_b[s.second_vertex_count]);
			if (search_new_point(s.source_b[0],s.source_b[1],s.source_b[2],s.source_b[s.second_vertex_count],s.second_vertex_count,direction,threshold)) {
				s.b[s.second_vertex_count] = search_transform(transform,s.source_b[s.second_vertex_count]);
				int &count = s.second_vertex_count;
				++count;
				continue;
			}
		}
		if (!(iteration & 1) && s.first_vertex_count != counts[10] && s.restricted_side != 1)
		{
			search_support(first,&s.normal,&s.a[s.first_vertex_count]);
			if (search_new_point(s.a[0],s.a[1],s.a[2],s.a[s.first_vertex_count],s.first_vertex_count,s.normal,threshold)) { ++s.first_vertex_count; continue; }
		}
		break;
	}
	__m128 const &normal = s.normal;
	__m128 const projected = _mm_mul_ps(_mm_sub_ps(s.b[0],s.a[0]),normal);
	__m128 length = search_sum(_mm_mul_ps(s.normal,s.normal));
	__m128 estimate = _mm_rsqrt_ss(length);
	__m128 correction = _mm_sub_ss(_mm_set_ss(3.0f),_mm_mul_ss(_mm_mul_ss(length,estimate),estimate));
	__m128 inverse = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f),estimate),correction);
	closest->point = _mm_mul_ps(_mm_shuffle_ps(inverse,inverse,0),normal);
	float distance;
	_mm_store_ss(&distance,_mm_mul_ss(search_sum(projected),inverse));
	closest->point.m128_f32[3] = distance;
	counts[8] = (signed char)s.first_vertex_count; counts[9] = (signed char)s.second_vertex_count;
	int j=0;
	do { ids[j] = *(unsigned short const *)&s.a[j].m128_f32[3]; ++j; } while (j<s.first_vertex_count);
	int k=0;
	do { ids[j++] = *(unsigned short const *)&s.source_b[k].m128_f32[3]; ++k; } while (k<s.second_vertex_count);
	return result;
}

