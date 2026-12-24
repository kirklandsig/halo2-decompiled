// @flags /O2 /GL- /GX
// Havok (third-party physics library): the penetration query between two
// shapes: a simplex of support points grown towards the origin, and when it
// encloses the origin, a hull expanded face by face until the face nearest
// the origin lies on the shapes' difference; restarted with the position
// moved by a tiny random offset when the hull fails.
#include <math.h>
#include <xmmintrin.h>
#include "havok_referenced_objects.h"

static __declspec(align(16)) const float g_havok_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};
static __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};
static __declspec(align(16)) const float g_havok_penetration_height_tolerance[4] = {0.001f, 0.001f, 0.001f, 0.001f};

// the zero vector (src/havok_triangle_distance_queries.cpp)
extern __m128 g_havok_zero_vector;

// Matrix columns read by the vector rotation methods.
struct c_query_transform
{
	__m128 axes[3];
};

// a direction carried through a transform's axes (0x2da730)
struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

// a point's weights over a triangle's corners (havok_triangle_get_barycentric_weights)
void __cdecl havok_triangle_get_barycentric_weights(__m128 const *point, __m128 const *a, __m128 const *b, __m128 const *c, float *weights);

// a support point: the first shape's point, the second's in its own frame,
// and that point in the first shape's frame (src/havok_simplex_support_search.cpp)
struct s_havok_shape_pair_support
{
	__m128 first;
	__m128 second;
	__m128 second_placed;
};

class c_havok_support_shape;

// the supporting point of the pair along a direction (havok_pair_get_support_points)
class c_havok_pair_support_query
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;

	void havok_pair_get_support_points(__m128 const *direction, s_havok_shape_pair_support *out) const;
};

// a support point and how far along the search direction it lies
struct s_havok_projected_support_point
{
	s_havok_shape_pair_support support;
	float distance;
};

// what the query gives back: the direction of the penetration, the point,
// the distance and a fixed one half
struct s_havok_penetration_result
{
	__m128 direction;
	__m128 point;
	float distance;
	float weight;
};

// the one-byte answer of a step, returned through a hidden pointer
class c_havok_simplex_test_result
{
public:
	c_havok_simplex_test_result() {}
	c_havok_simplex_test_result(bool value_) : value((char)value_) {}

	char value;
};

struct s_havok_support_simplex;

// the steps of the search over the simplex (src/havok_simplex_support_search.cpp)
class c_havok_simplex_support_search
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;
	s_havok_support_simplex *simplex;
	long field_4c;
	__m128 *differences;

	void havok_simplex_choose_farther_support(__m128 const *direction, __m128 const *origin, s_havok_projected_support_point *out);
	c_havok_simplex_test_result havok_simplex_add_first_vertex(s_havok_penetration_result *out);
	void havok_simplex_add_second_vertex();
	void havok_simplex_add_third_vertex();
};

// three pseudo-random values between two bounds (havok_penetration_generate_retry_offset)
class c_havok_random_vector_generator
{
public:
	void havok_penetration_generate_retry_offset(long seed, float low, float high, float *out);
};

struct s_havok_penetration_hull_face;

struct s_havok_hull_half_edge
{
	__m128 const *vertex;
	s_havok_hull_half_edge const *next;
	s_havok_hull_half_edge const *twin;
	s_havok_penetration_hull_face *face;
};

// a face of the hull: its plane, and its three edges
struct s_havok_penetration_hull_face
{
	__m128 normal;
	float distance;
	s_havok_hull_half_edge edges[3];
	char mark;
};

struct s_havok_hull_face_distance;

// the hull's faces, seen as a list (havok_hull_find_nearest_face)
class c_havok_hull_face_list
{
public:
	s_havok_hull_face_distance *havok_hull_find_nearest_face() const;
};

// a vertex of the hull
struct s_havok_penetration_hull_vertex
{
	__m128 position;
	char unknown10[0x10];
};

// the hull's storage, and its destructor (0x309990)
class c_havok_penetration_hull_storage
{
public:
	char unknown0[0xc];
	long face_pointer_count;
	char unknown10[0x1a0];
	s_havok_penetration_hull_face *faces;
	long face_count;
	long face_capacity_and_flags;
	char unknown1bc[0x1f44];
	s_havok_penetration_hull_vertex *vertices;
	long vertex_count;
	long vertex_capacity_and_flags;

	__forceinline c_havok_simplex_test_result has_vertex_room() const
	{
		return c_havok_simplex_test_result(vertex_count < (vertex_capacity_and_flags & 0x7fffffff));
	}
	~c_havok_penetration_hull_storage();
};

// the hull built from the simplex's four points (0x309a50)
class c_havok_penetration_hull : public c_havok_penetration_hull_storage
{
public:
	char unknown210c[4];
	__m128 embedded_vertices[0x6e];

	c_havok_penetration_hull(__m128 const *a, __m128 const *b, __m128 const *c, __m128 const *d);
	s_havok_penetration_hull_face *havok_hull_walk_to_projection(s_havok_penetration_hull_face *start);
	int havok_hull_find_horizon(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point);
	int havok_hull_expand_with_vertex(long count, s_havok_hull_half_edge *horizon, __m128 const *position);
};

// an array of points with room for 55 of them held inside it
struct s_havok_hull_support_points
{
	__m128 *data;
	int size;
	int capacity_and_flags;
	__m128 embedded[55];

	__forceinline s_havok_hull_support_points()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000000 | 55;
	}
	__forceinline void append(__m128 const &point)
	{
		__m128 &slot = data[size];
		size++;
		slot = point;
	}
	__forceinline ~s_havok_hull_support_points()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(__m128), 0x12);
		}
	}
};

// the simplex: each point's first-shape point (and its second-shape point
// four entries on), and the number of points
struct s_havok_penetration_simplex
{
	__m128 points[8];
	long count;
};

class c_havok_convex_penetration_query
{
public:
	__m128 axes[3];
	__m128 position;
	c_havok_support_shape *first;
	c_havok_support_shape *second;
	s_havok_penetration_simplex *simplex;
	long attempts;
	__m128 *differences;

	long havok_convex_query_penetration(long arg_0);
};

// the sum of a vector's first three terms, in the first
__forceinline __m128 havok_penetration_sum_xyz(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v));
}

// three-term dot product of two vectors
__forceinline float havok_penetration_dot3(__m128 const &a, __m128 const &b)
{
	float result;
	_mm_store_ss(&result, havok_penetration_sum_xyz(_mm_mul_ps(a, b)));
	return result;
}

// a vector scaled to unit length
__forceinline __m128 havok_penetration_normalize(__m128 const &v)
{
	__m128 const sum = havok_penetration_sum_xyz(_mm_mul_ps(v, v));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	return _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), v);
}

// the cross product of two vectors' first three terms
// one point less another
__forceinline __m128 havok_penetration_edge_vector(__m128 const &from, __m128 const &to)
{
	return _mm_sub_ps(from, to);
}

// one vector copied over another
__forceinline __m128 &havok_penetration_copy_point(__m128 &to, __m128 const &from)
{
	to = from;
	return to;
}

__forceinline __m128 havok_penetration_cross3(__m128 const &a, __m128 const &b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, 0xc9);
	__m128 a_zxy = _mm_shuffle_ps(a, a, 0xd2);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	__m128 b_zxy = _mm_shuffle_ps(b, b, 0xd2);
	__m128 a_yzx = _mm_shuffle_ps(a, a, 0xc9);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// the point of the simplex's first three first-shape points with these weights
__forceinline __m128 havok_penetration_blend_hull_face(__m128 const *points, float const *weights)
{
	__m128 const w0 = _mm_set_ps1(weights[0]);
	__m128 const second = _mm_mul_ps(_mm_set_ps1(weights[1]), points[1]);
	return _mm_add_ps(_mm_add_ps(_mm_mul_ps(w0, points[0]), second), _mm_mul_ps(_mm_set_ps1(weights[2]), points[2]));
}

// the same point from weights spread after all three are read
__forceinline __m128 havok_penetration_blend_triangle(__m128 const *points, float const *weights)
{
	__m128 const w0 = _mm_set_ss(weights[0]);
	__m128 const w1 = _mm_set_ss(weights[1]);
	__m128 const w2 = _mm_set_ss(weights[2]);
	return _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_shuffle_ps(w0, w0, 0), points[0]), _mm_mul_ps(_mm_shuffle_ps(w1, w1, 0), points[1])), _mm_mul_ps(_mm_shuffle_ps(w2, w2, 0), points[2]));
}

// The penetration of the two shapes: 0 with the direction, point and
// distance in `arg_0` (or nothing found by the first step), 2 when the
// simplex can't grow or the hull fails too often, and from the hull, 1 when
// it ran out of room
// @retail 0x309b50
long c_havok_convex_penetration_query::havok_convex_query_penetration(long arg_0)
{
	for (;;)
	{
		s_havok_penetration_result *result = (s_havok_penetration_result *)arg_0;
		int grown = -1;
		__m128 normal;
		switch (simplex->count)
		{
		case 0:
	first:
		if (((c_havok_simplex_support_search *)this)->havok_simplex_add_first_vertex(result).value)
		{
			goto finished;
		}
		grown = 0;
		case 1:
	point:
		{
			__m128 const &only = differences[0];
			float length_squared;
			_mm_store_ss(&length_squared, havok_penetration_sum_xyz(_mm_mul_ps(only, only)));
			if (length_squared <= 0.001f * 0.001f)
			{
				if (grown >= 0)
				{
					break;
				}
				simplex->count--;
				goto first;
			}
			grown = 1;
			((c_havok_simplex_support_search *)this)->havok_simplex_add_second_vertex();
		}
		case 2:
	segment:
		{
			__m128 const along = _mm_sub_ps(differences[0], differences[1]);
			float length_squared;
			_mm_store_ss(&length_squared, havok_penetration_sum_xyz(_mm_mul_ps(along, along)));
			if (length_squared <= 0.001f * 0.001f)
			{
				if (grown >= 2)
				{
					break;
				}
				simplex->count--;
				goto point;
			}
			grown = 2;
			((c_havok_simplex_support_search *)this)->havok_simplex_add_third_vertex();
		}
		case 3:
	triangle:
		{
			__m128 const a = _mm_sub_ps(differences[0], differences[1]);
			__m128 const b = _mm_sub_ps(differences[1], differences[2]);
			normal = havok_penetration_cross3(a, b);
			float length_squared;
			_mm_store_ss(&length_squared, havok_penetration_sum_xyz(_mm_mul_ps(normal, normal)));
			if (!(length_squared != 0.0f))
			{
				if (grown >= 2)
				{
					// the simplex is a segment: a direction across it, and the point
					// between its ends
					result->distance = 0.0f;
					__m128 along = _mm_sub_ps(differences[0], differences[1]);
					int across = 1;
					int smallest = 0;
					int other = 2;
					float least = fabsf(along.m128_f32[0]);
					float const second = fabsf(along.m128_f32[1]);
					float const third = fabsf(along.m128_f32[2]);
					if (second < least)
					{
						least = second;
						across = 0;
						smallest = 1;
					}
					if (third < least)
					{
						other = smallest;
						smallest = 2;
					}
					result->direction.m128_f32[smallest] = 0.0f;
					result->direction.m128_f32[across] = along.m128_f32[other];
					result->direction.m128_f32[other] = -along.m128_f32[across];
					result->direction = havok_penetration_normalize(result->direction);
					__m128 const magnitude = _mm_and_ps(differences[0], *(__m128 const *)g_havok_vector_absolute_value_mask);
					float second_size;
					float first_size;
					_mm_store_ss(&second_size, havok_penetration_sum_xyz(magnitude));
					_mm_store_ss(&first_size, havok_penetration_sum_xyz(magnitude));
					float const share = second_size / (first_size + second_size + 1.192092896e-07f);
					__m128 const share4 = _mm_set_ps1(share);
					result->point = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, share4), simplex->points[0]), _mm_mul_ps(share4, simplex->points[1]));
					result->weight = 0.5f;
					return 0;
				}
				simplex->count--;
				goto segment;
			}
			s_havok_projected_support_point scored;
			grown = 3;
			((c_havok_simplex_support_search *)this)->havok_simplex_choose_farther_support(&normal, differences, &scored);
			if (scored.distance < 0.001f)
			{
				// the triangle's plane is the direction
				normal = havok_penetration_normalize(normal);
				result->distance = 0.0f;
				result->direction = normal;
				float weights[3];
				havok_triangle_get_barycentric_weights(&g_havok_zero_vector, &differences[0], &differences[1], &differences[2], weights);
				result->point = havok_penetration_blend_triangle(simplex->points, weights);
				result->weight = 0.5f;
			finished:
				return 0;
			}
			differences[simplex->count] = _mm_sub_ps(scored.support.first, scored.support.second_placed);
			simplex->points[simplex->count] = scored.support.first;
			simplex->points[simplex->count + 4] = scored.support.second;
			simplex->count++;
		}
		case 4:
	tetrahedron:
		{
			__m128 const a = havok_penetration_edge_vector(differences[0], differences[1]);
			__m128 const b = havok_penetration_edge_vector(differences[1], differences[2]);
			__m128 const a_yzx = _mm_shuffle_ps(a, a, 0xc9);
			__m128 const b_zxy = _mm_shuffle_ps(b, b, 0xd2);
			__m128 const a_zxy = _mm_shuffle_ps(a, a, 0xd2);
			__m128 const b_yzx = _mm_shuffle_ps(b, b, 0xc9);
			__m128 const second = _mm_mul_ps(a_zxy, b_yzx);
			normal = _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
			float const height = havok_penetration_dot3(_mm_sub_ps(differences[3], differences[0]), normal);
			if ((float)fabs(height) <= 0.001f)
			{
				if (grown < 3)
				{
					simplex->count--;
					goto triangle;
				}
				break;
			}
		}

		default:
		{
			c_havok_penetration_hull hull(&differences[0], &differences[1], &differences[2], &differences[3]);
			s_havok_hull_support_points firsts;
			firsts.size = 4;
			firsts.data[0] = simplex->points[0];
			firsts.data[1] = simplex->points[1];
			firsts.data[2] = simplex->points[2];
			firsts.data[3] = simplex->points[3];
			s_havok_hull_support_points seconds;
			seconds.size = 4;
			seconds.data[0] = simplex->points[4];
			seconds.data[1] = simplex->points[5];
			seconds.data[2] = simplex->points[6];
			seconds.data[3] = simplex->points[7];
			long state = 0;
			s_havok_penetration_hull_face *face;
			int failed;
			for (;;)
			{
				face = (s_havok_penetration_hull_face *)((c_havok_hull_face_list const *)&hull)->havok_hull_find_nearest_face();
				s_havok_shape_pair_support support;
				((c_havok_pair_support_query const *)this)->havok_pair_get_support_points(&face->normal, &support);
				__m128 delta = _mm_sub_ps(support.first, support.second_placed);
				c_query_transform offsets;
				__m128 const &a = *face->edges[0].vertex;
				__m128 const first = a;
				__m128 const &b = *face->edges[1].vertex;
				offsets.axes[0] = _mm_sub_ps(delta, first);
				__m128 const second = b;
				__m128 const &c = *face->edges[2].vertex;
				offsets.axes[1] = _mm_sub_ps(delta, second);
				offsets.axes[2] = _mm_sub_ps(delta, c);
				s_havok_turned_direction heights;
				heights.inverse_rotate(&offsets, &face->normal);
				int const below = _mm_movemask_ps(_mm_cmplt_ps(heights.value, *(__m128 const *)g_havok_penetration_height_tolerance));
				if (below & 7)
				{
					goto found;
				}
				int count = 0;
				s_havok_hull_half_edge const *horizon;
				failed = hull.havok_hull_find_horizon(&count, &horizon, face, &delta);
				if (failed != 0)
				{
					break;
				}
				if (!hull.has_vertex_room().value)
				{
					state = 1;
					break;
				}
				long face_room = hull.face_capacity_and_flags & 0x7fffffff;
				face_room -= hull.face_count;
				face_room += hull.face_pointer_count;
				if (face_room < count)
				{
					state = 1;
					break;
				}
				failed = hull.havok_hull_expand_with_vertex(count, (s_havok_hull_half_edge *)horizon, &delta);
				firsts.append(support.first);
				seconds.append(support.second);
				if (failed != 0)
				{
					break;
				}
			}
			if (failed != 0)
			{
				if (++attempts == 1)
				{
					simplex->count = 1;
					continue;
				}
				if (attempts < 20)
				{
					__m128 nudge;
					simplex->count = 0;
					((c_havok_random_vector_generator *)this)->havok_penetration_generate_retry_offset(attempts, -0.0001f, 0.0001f, (float *)&nudge);
					nudge = _mm_add_ps(nudge, position);
					position = nudge;
					continue;
				}
				state = 2;
			}

		found:
			// the face the origin projects into, walked to from the nearest
			{
				float weights[3];
				for (int step = 0; ; )
				{
					havok_penetration_copy_point(differences[0], *face->edges[0].vertex);
					havok_penetration_copy_point(differences[1], *face->edges[1].vertex);
					havok_penetration_copy_point(differences[2], *face->edges[2].vertex);
					havok_triangle_get_barycentric_weights(&g_havok_zero_vector, &differences[0], &differences[1], &differences[2], weights);
					if (!(weights[0] < 0.0f) && !(weights[1] < 0.0f) && !(weights[2] < 0.0f))
					{
						break;
					}
					face = hull.havok_hull_walk_to_projection(face);
					if (++step >= 10)
					{
						break;
					}
				}
				long index = (s_havok_penetration_hull_vertex const *)face->edges[0].vertex - hull.vertices;
				havok_penetration_copy_point(simplex->points[0], firsts.data[index]);
				havok_penetration_copy_point(simplex->points[4], seconds.data[index]);
				index = (s_havok_penetration_hull_vertex const *)face->edges[1].vertex - hull.vertices;
				havok_penetration_copy_point(simplex->points[1], firsts.data[index]);
				havok_penetration_copy_point(simplex->points[5], seconds.data[index]);
				index = (s_havok_penetration_hull_vertex const *)face->edges[2].vertex - hull.vertices;
				havok_penetration_copy_point(simplex->points[2], firsts.data[index]);
				havok_penetration_copy_point(simplex->points[6], seconds.data[index]);
				simplex->count = 3;
				result->point = havok_penetration_blend_hull_face(simplex->points, weights);
				result->distance = -face->distance;
				result->direction = _mm_xor_ps(face->normal, *(__m128 const *)g_havok_vector_sign_mask);
			}
			return state;
		}
		}
		return 2;
	}
}
