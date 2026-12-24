// @flags /O2 /GL-
// Havok (third-party physics library): steps of a closest-point search
// between two shapes over a simplex of support points: the better of two
// opposite support points along a direction, a first support point along the
// offset between the shapes, and the second simplex point taken from the
// first.
// (Its own file: in havok_pair_get_support_points's file the compiler inlines that callee.)
#include <math.h>
#include <xmmintrin.h>

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// a packed vector with native copy operations
struct s_havok_simplex_vector
{
	__m128 value;

	s_havok_simplex_vector() {}
	s_havok_simplex_vector(__m128 initial) : value(initial) {}
	s_havok_simplex_vector(s_havok_simplex_vector const &other) : value(other.value) {}
	s_havok_simplex_vector &operator=(s_havok_simplex_vector const &other)
	{
		value = other.value;
		return *this;
	}
	operator __m128() const { return value; }
};

// a support point: the first shape's point, the second's in its own frame,
// and that point in the first shape's frame
struct s_havok_shape_pair_support
{
	s_havok_simplex_vector first;
	s_havok_simplex_vector second;
	s_havok_simplex_vector second_placed;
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

struct s_havok_simplex_support_vertex
{
	__m128 first;
	__m128 second;
	__m128 third;
};

struct s_havok_support_simplex;

// a support point added to the simplex (0x309200)
class c_havok_simplex_builder
{
public:
	char unknown0[0x48];
	s_havok_support_simplex *simplex;
	char unknown4c[4];
	__m128 *differences;

	void add(s_havok_simplex_support_vertex const *vertex);
};

// a support point and how far along the search direction it lies
struct s_havok_projected_support_point
{
	s_havok_shape_pair_support support;
	float distance;
};

// the result of the first step: the direction searched, the point found,
// its distance and a fixed one half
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

// three-term dot product of two vectors
inline float havok_simplex_support_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// the length of a vector's first three terms
inline float havok_simplex_support_length3(__m128 const &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	float result;
	_mm_store_ss(&result, _mm_sqrt_ss(_mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares))));
	return result;
}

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

// the support points along a direction and against it, keeping in out the
// one that lies further along its own direction from the origin
// @retail 0x3093e0
void c_havok_simplex_support_search::havok_simplex_choose_farther_support(__m128 const *direction, __m128 const *origin, s_havok_projected_support_point *out)
{
	__m128 const opposite = _mm_xor_ps(*direction, *(__m128 const *)g_havok_vector_sign_mask);
	s_havok_shape_pair_support along;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(direction, &along);
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(&opposite, &out->support);
	float const along_distance = havok_simplex_support_dot3(_mm_sub_ps(_mm_sub_ps(along.first, along.second_placed), *origin), *direction);
	float const against_distance = havok_simplex_support_dot3(_mm_sub_ps(_mm_sub_ps(out->support.first, out->support.second_placed), *origin), opposite);
	if (along_distance >= against_distance)
	{
		out->support = along;
		out->distance = along_distance;
	}
	else
	{
		out->distance = against_distance;
	}
}
// the first simplex point, found along the offset from the second shape to
// the first (or straight up when they nearly coincide); true with the result
// filled in when that point lies at the origin
// @retail 0x3094d0
c_havok_simplex_test_result c_havok_simplex_support_search::havok_simplex_add_first_vertex(s_havok_penetration_result *out)
{
	__m128 direction = _mm_xor_ps(position, *(__m128 const *)g_havok_vector_sign_mask);
	if (havok_simplex_support_dot3(direction, direction) <= 0.001f)
	{
		direction.m128_f32[0] = 0.0f;
		direction.m128_f32[1] = 1.0f;
		direction.m128_f32[2] = 0.0f;
		direction.m128_f32[3] = 0.0f;
	}
	s_havok_shape_pair_support support;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(&direction, &support);
	((c_havok_simplex_builder *)this)->add((s_havok_simplex_support_vertex const *)&support);
	__m128 const *difference = differences;
	if (havok_simplex_support_dot3(*difference, *difference) <= 0.001f * 0.001f)
	{
		out->distance = havok_simplex_support_length3(_mm_load_ps(difference->m128_f32));
		out->direction = direction;
		out->point = support.first;
		out->weight = 0.5f;
		return true;
	}
	return false;
}

// the support points along the first simplex point's offset and against it;
// the one further from that offset is added to the simplex
// @retail 0x309610
void c_havok_simplex_support_search::havok_simplex_add_second_vertex()
{
	__m128 const *direction = differences;
	s_havok_shape_pair_support along;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(direction, &along);
	__m128 const along_offset = _mm_sub_ps(_mm_sub_ps(along.first, along.second_placed), differences[0]);
	float const along_distance = havok_simplex_support_dot3(along_offset, along_offset);
	__m128 const opposite = _mm_xor_ps(*direction, *(__m128 const *)g_havok_vector_sign_mask);
	s_havok_shape_pair_support against;
	((c_havok_pair_support_query *)this)->havok_pair_get_support_points(&opposite, &against);
	__m128 const against_offset = _mm_sub_ps(_mm_sub_ps(against.first, against.second_placed), differences[0]);
	float const against_distance = havok_simplex_support_dot3(against_offset, against_offset);
	if (along_distance >= against_distance)
	{
		((c_havok_simplex_builder *)this)->add((s_havok_simplex_support_vertex const *)&along);
	}
	else
	{
		((c_havok_simplex_builder *)this)->add((s_havok_simplex_support_vertex const *)&against);
	}
}

// a vector scaled to unit length, by the reciprocal square root refined once
__forceinline void havok_simplex_normalize_direction(__m128 &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	__m128 const sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	v = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), v);
}

// two directions square to the edge between the first two simplex points
// (one in the plane of the edge's smallest term, one square to both), and
// the support point along either that lies further out added to the simplex
// @retail 0x309700
void c_havok_simplex_support_search::havok_simplex_add_third_vertex()
{
	s_havok_simplex_vector const edge = _mm_sub_ps(differences[0], differences[1]);
	int smallest = 0;
	int second = 1;
	int third = 2;
	float least = fabsf(edge.value.m128_f32[0]);
	float const size_1 = fabsf(edge.value.m128_f32[1]);
	float const size_2 = fabsf(edge.value.m128_f32[2]);
	if (size_1 < least)
	{
		second = 0;
		least = size_1;
		smallest = 1;
	}
	if (size_2 < least)
	{
		third = smallest;
		smallest = 2;
	}
	s_havok_simplex_vector square;
	square.value.m128_f32[smallest] = 0.0f;
	square.value.m128_f32[second] = edge.value.m128_f32[third];
	square.value.m128_f32[third] = -edge.value.m128_f32[second];
	s_havok_simplex_vector cross = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(edge, edge, 0xc9), _mm_shuffle_ps(square, square, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(edge, edge, 0xd2), _mm_shuffle_ps(square, square, 0xc9)));
	havok_simplex_normalize_direction(square.value);
	havok_simplex_normalize_direction(cross.value);
	s_havok_projected_support_point first;
	havok_simplex_choose_farther_support(&square.value, differences, &first);
	s_havok_projected_support_point second_support;
	havok_simplex_choose_farther_support(&cross.value, differences, &second_support);
	if (first.distance > second_support.distance)
	{
		((c_havok_simplex_builder *)this)->add((s_havok_simplex_support_vertex const *)&first);
	}
	else
	{
		((c_havok_simplex_builder *)this)->add((s_havok_simplex_support_vertex const *)&second_support);
	}
}
