// The inner part of the search for the closest features (points, edges or faces) of two convex shapes: the
// features found so far and the step that cuts them down to the ones that matter.
// havok_convex_feature_search.cpp, the only file that includes this, runs the search.

#ifndef CONVEX_SEARCH_INTERNAL_H
#define CONVEX_SEARCH_INTERNAL_H
#include "havok_convex_pair.h"
#include <math.h>
#include <string.h>
struct s_havok_oriented_triangle;
struct s_havok_search_segment;
struct s_havok_triangle_with_sources;
#include "havok_plane_priority.h"

// The functions that work on s_havok_convex_search_features. They are defined in
// havok_convex_triangle_tests.cpp and havok_convex_feature_reduction.cpp.
class c_havok_convex_feature_reducer
{
public:
	int havok_convex_test_triangle_edges(__m128 const *, s_havok_oriented_triangle *, int);
	int havok_convex_reduce_segment_triangle(s_havok_search_segment *, s_havok_triangle_with_sources *, int *, int *, s_havok_triangle_plane_priority, long);
	void havok_convex_reduce_feature_pair();
};
struct s_havok_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};
int __cdecl havok_segments_find_closest_points(__m128 const *, __m128 const *, __m128 const *, __m128 const *, s_havok_segment_closest_points *);
// The corner of a tetrahedron that lies opposite the face towards the point, or -1 when the point is inside.
// The last corner is never the answer. Defined in havok_convex_feature_search.cpp.
int __cdecl havok_tetrahedron_select_separating_face(__m128 const *point, __m128 const *vertices, float orientation);
extern __m128 g_havok_zero_vector;
static __declspec(align(16)) const unsigned long search_sign[4] = {0x80000000,0x80000000,0x80000000,0x80000000};
static __declspec(align(16)) const unsigned long search_magnitude[4] = {0x7fffffff,0x7fffffff,0x7fffffff,0x7fffffff};
// What to do with a triangle, by the bits of havok_convex_test_triangle_edges (a bit is set when the point
// lies inside that edge): from 0 on the corner nearest to the point, else, with 8 added, the corner to drop
// (1 if it exceeds 3).
static const signed char search_corner[8] = {-1,0,1,-6,2,-7,-8,-1};
static const signed char search_previous[5] = {2,0,1,2,0};

// The features of the two shapes: up to four points each. b has the points of the second shape in the space
// of the first, source_b in its own space. restricted_side is 1 or -1 when the first or the second shape
// gets no more points. previous_b is the number of points of the second shape after the last reduction.
struct s_havok_convex_search_features
{
	int first_vertex_count, second_vertex_count, previous_b;
	bool skip_penetration;
	char unknown_d[3];
	long restricted_side;
	char unknown_14[12];
	__m128 a[4], source_a[4], b[4], source_b[4];
	__m128 normal;
	s_havok_segment_closest_points closest;
	__m128 edge_dots;
};

// x + y + z, in the first lane
inline __m128 search_sum(__m128 v)
{
	return _mm_add_ss(_mm_shuffle_ps(v,v,0xaa), _mm_add_ss(_mm_shuffle_ps(v,v,0x55),v));
}
inline float search_dot(__m128 a, __m128 b)
{
	float result;
	_mm_store_ss(&result,search_sum(_mm_mul_ps(a,b)));
	return result;
}

// 1 when the dot product is negative, else 0
inline int search_negative_dot(__m128 a, __m128 b)
{
	return _mm_movemask_ps(search_sum(_mm_mul_ps(a,b))) & 1;
}
inline __m128 search_cross(__m128 a, __m128 b)
{
	return _mm_sub_ps(_mm_mul_ps(_mm_shuffle_ps(a,a,0xc9),_mm_shuffle_ps(b,b,0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a,a,0xd2),_mm_shuffle_ps(b,b,0xc9)));
}
inline __m128 search_sign_mask() { __m128 mask; memcpy(&mask,search_sign,sizeof(mask)); return mask; }
inline __m128 search_magnitude_mask() { __m128 mask; memcpy(&mask,search_magnitude,sizeof(mask)); return mask; }
inline __m128 search_negate(__m128 a) { return _mm_xor_ps(a,search_sign_mask()); }
inline __m128 search_transform(c_query_transform const *t, __m128 const &p)
{
	return _mm_add_ps(_mm_add_ps(_mm_mul_ps(t->axes[0],_mm_shuffle_ps(p,p,0)),_mm_mul_ps(t->axes[1],_mm_shuffle_ps(p,p,0x55))),
		_mm_add_ps(_mm_mul_ps(t->axes[2],_mm_shuffle_ps(p,p,0xaa)),t->position));
}

// The opposite of a direction, turned into the space of the transform.
__forceinline __m128 search_inverse_direction(c_query_transform const *t, __m128 const &p)
{
	__m128 c0 = t->axes[0];
	__m128 c1 = t->axes[1];
	__m128 c2 = t->axes[2];
	{
		__m128 const leading_xy = _mm_shuffle_ps(c0,c1,0x44);
		__m128 const leading_zw = _mm_shuffle_ps(c0,c1,0xee);
		__m128 const last_xy = _mm_shuffle_ps(c2,c2,0x44);
		__m128 const last_zw = _mm_shuffle_ps(c2,c2,0xee);
		c0 = _mm_shuffle_ps(leading_xy,last_xy,0x88);
		c1 = _mm_shuffle_ps(leading_xy,last_xy,0xdd);
		c2 = _mm_shuffle_ps(leading_zw,last_zw,0x88);
	}
	__m128 const b0 = _mm_shuffle_ps(p,p,0);
	__m128 const b1 = _mm_shuffle_ps(p,p,0x55);
	__m128 const b2 = _mm_shuffle_ps(p,p,0xaa);
	__m128 const r0 = _mm_mul_ps(c0,b0);
	__m128 const r1 = _mm_mul_ps(c1,b1);
	__m128 const r2 = _mm_mul_ps(c2,b2);
	return search_negate(_mm_add_ps(_mm_add_ps(r0,r1),r2));
}

// As search_transform, with the sums in another order to match the original's code.
inline __m128 search_transform_ordered(c_query_transform const *t, __m128 const *point)
{
	__m128 const p = *point;
	__m128 const x = _mm_mul_ps(t->axes[0],_mm_shuffle_ps(p,p,0));
	__m128 const y = _mm_mul_ps(t->axes[1],_mm_shuffle_ps(p,p,0x55));
	__m128 const z = _mm_mul_ps(t->axes[2],_mm_shuffle_ps(p,p,0xaa));
	return _mm_add_ps(_mm_add_ps(x,y),_mm_add_ps(z,t->position));
}
__forceinline void search_transform_points(c_query_transform const *t, __m128 *target, __m128 const *source, int count)
{
	for (int i = count - 1; i >= 0; --i) { *target = search_transform_ordered(t,source); ++source; ++target; }
}

// Drops points of the two features until a pair is left whose separating direction is known. Returns 1 when
// the shapes overlap, else 0 with that direction in normal. A case is the number of points of the first
// feature times 8 plus that of the second. The odd nesting and the references are there to match the
// original's code.
__forceinline int search_reduce_features(s_havok_convex_search_features &s)
{
	c_havok_convex_feature_reducer *helper = (c_havok_convex_feature_reducer *)&s;
	for (;;)
	{
		switch ((s.first_vertex_count << 3) | s.second_vertex_count)
		{
		{
		// an edge and a triangle: 1 is an overlap, 2 leaves two edges, and the rest is separated
		case 19:
			switch (helper->havok_convex_reduce_segment_triangle((s_havok_search_segment *)s.a,(s_havok_triangle_with_sources *)s.b,&s.first_vertex_count,&s.second_vertex_count,s_havok_triangle_plane_priority(s.previous_b == 2),1))
			{
			case 1: return 1;
			case 2: break;
			default: goto separated;
			}
			if (0)
			{
		case 26:
				switch (helper->havok_convex_reduce_segment_triangle((s_havok_search_segment *)s.b,(s_havok_triangle_with_sources *)s.a,&s.second_vertex_count,&s.first_vertex_count,s_havok_triangle_plane_priority(s.previous_b == 2),-1))
				{
				case 1: return 1;
				case 2: break;
				default: goto separated;
				}
			}
		}
		case 18:
		{
			__m128 da = _mm_sub_ps(s.a[1],s.a[0]);
			__m128 db = _mm_sub_ps(s.b[1],s.b[0]);
			int flags = havok_segments_find_closest_points(&s.a[0],&da,&s.b[0],&db,&s.closest);
			if (flags)
			{
				if (flags & 1) { s.a[0] = s.a[1]; s.first_vertex_count = 1; }
				else if (flags & 2) s.first_vertex_count = 1;
				if (flags & 4) { s.b[0] = s.b[1]; s.source_b[0] = s.source_b[1]; s.second_vertex_count = 1; }
				else if (flags & 8) s.second_vertex_count = 1;
				continue;
			}
			s.normal = search_cross(da,db);
			if (!search_negative_dot(s.normal,_mm_sub_ps(s.a[0],s.b[0]))) s.normal = search_negate(s.normal);
			break;
		}
		case 12:
		{
			int index = havok_tetrahedron_select_separating_face(s.a,s.b,-1.0f);
			if (index < 0) return 1;
			--s.second_vertex_count;
			s.b[index] = s.b[3];
			s.source_b[index] = s.source_b[3];
		}
		case 11:
		{
			int inside = helper->havok_convex_test_triangle_edges(s.a,(s_havok_oriented_triangle *)s.b,1);
			if (inside == 7) break;
			int index = search_corner[inside];
			if (index >= 0)
			{
				int previous = g_havok_triangle_corner_cycle[index], next = g_havok_triangle_corner_cycle[index+2];
				__m128 delta = _mm_sub_ps(s.a[0],s.b[index]);
				__m128 before = _mm_sub_ps(s.b[previous],s.b[index]);
				__m128 after = _mm_sub_ps(s.b[next],s.b[index]);
				int const behind = search_negative_dot(delta,before);
				s.second_vertex_count = 2;
				if (behind)
				{
					s.b[previous] = s.b[2];
					s.source_b[previous] = s.source_b[2];
					if (search_negative_dot(delta,after))
					{
						if (next == s.second_vertex_count) next = previous;
						--s.second_vertex_count;
						s.b[next] = s.b[s.second_vertex_count];
						s.source_b[next] = s.source_b[s.second_vertex_count];
					}
				}
				else { s.b[next] = s.b[2]; s.source_b[next] = s.source_b[2]; }
				continue;
			}
			index += 8;
			if (index > 3) index = 1;
			--s.second_vertex_count;
			s.b[index] = s.b[2];
			s.source_b[index] = s.source_b[2];
		}
		case 10:
		{
			__m128 direction = _mm_sub_ps(s.b[1],s.b[0]);
			__m128 start = _mm_sub_ps(s.b[0],s.a[0]), end = _mm_sub_ps(s.b[1],s.a[0]);
			__m128 end_dot = search_sum(_mm_mul_ps(end,direction));
			__m128 start_dot = search_sum(_mm_mul_ps(start,direction));
			int end_sign = _mm_movemask_ps(end_dot) & 1;
			if (end_sign != (_mm_movemask_ps(start_dot) & 1))
			{
				__m128 across = search_cross(end,start);
				s.normal = search_cross(across,direction);
				break;
			}
			if (end_sign)
			{
				s.b[0] = s.b[1];
				s.source_b[0] = s.source_b[1];
			}
			--s.second_vertex_count;
			{ __m128 const &to = s.b[0]; __m128 const &from = s.a[0]; s.normal = _mm_sub_ps(to,from); }
			break;
		}
		case 33:
		{
			int index = havok_tetrahedron_select_separating_face(s.b,s.a,1.0f);
			if (index < 0) return 1;
			--s.first_vertex_count;
			s.a[index] = s.a[3];
		}
		case 25:
		{
			int inside = helper->havok_convex_test_triangle_edges(s.b,(s_havok_oriented_triangle *)s.a,-1);
			if (inside == 7) break;
			int index = search_corner[inside];
			if (index >= 0)
			{
				int previous = g_havok_triangle_corner_cycle[index], next = g_havok_triangle_corner_cycle[index+2];
				__m128 delta = _mm_sub_ps(s.b[0],s.a[index]);
				__m128 before = _mm_sub_ps(s.a[previous],s.a[index]);
				__m128 after = _mm_sub_ps(s.a[next],s.a[index]);
				int const behind = search_negative_dot(delta,before);
				s.first_vertex_count = 2;
				if (behind)
				{
					s.a[previous] = s.a[2];
					if (search_negative_dot(delta,after))
					{
						if (next == s.first_vertex_count) next = previous;
						--s.first_vertex_count;
						s.a[next] = s.a[s.first_vertex_count];
					}
				}
				else s.a[next] = s.a[2];
				continue;
			}
			index += 8;
			if (index > 3) index = 1;
			--s.first_vertex_count;
			s.a[index] = s.a[2];
		}
		case 17:
		{
			__m128 direction = _mm_sub_ps(s.a[1],s.a[0]);
			__m128 start = _mm_sub_ps(s.a[0],s.b[0]), end = _mm_sub_ps(s.a[1],s.b[0]);
			__m128 end_dot = search_sum(_mm_mul_ps(end,direction));
			__m128 start_dot = search_sum(_mm_mul_ps(start,direction));
			int end_sign = _mm_movemask_ps(end_dot) & 1;
			if (end_sign != (_mm_movemask_ps(start_dot) & 1))
			{
				__m128 across = search_cross(end,start);
				s.normal = search_cross(direction,across);
				break;
			}
			if (end_sign)
			{
				s.a[0] = s.a[1];
				s.source_a[0] = s.source_a[1];
			}
			--s.first_vertex_count;
		}
		case 9:
			{ __m128 const &to = s.b[0]; s.normal = _mm_sub_ps(to,s.a[0]); }
			break;
		default: return 1;
		}
	separated:
		{ int const &count = s.second_vertex_count; s.previous_b = count; }
		return 0;
	}
}
#endif
