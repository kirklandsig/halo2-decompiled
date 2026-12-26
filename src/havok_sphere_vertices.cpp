// @flags /O2 /GL-
// A sphere has one support vertex at its local origin, regardless of direction.
// Support queries return zero in all four components. The vertex returned by
// havok_sphere_get_vertices carries the radius in its fourth component.
#include <xmmintrin.h>

// kind holds the vertex count and stride is the distance in bytes between vertices.
struct s_havok_sphere_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_sphere_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

struct s_havok_sphere_placement
{
	char unknown0[0x30];
	__m128 centre;
};

class c_havok_centered_sphere
{
public:
	long field_0;
	long field_4;
	long field_8;
	float radius;

	s_havok_sphere_vertex_layout get_descriptor() const;
	void havok_sphere_get_support_vertex(long a, __m128 *out) const;
	void havok_sphere_gather_vertices(long a, int count, __m128 *out) const;
	void havok_sphere_get_first_vertex(__m128 *out) const;
	void get_bounds(const s_havok_sphere_placement *body, float tolerance, __m128 *out) const;
};

// @retail 0x2decd0
s_havok_sphere_vertex_layout c_havok_centered_sphere::get_descriptor() const
{
	return s_havok_sphere_vertex_layout(1, 0x10, true);
}

// @retail 0x2decf0
void c_havok_centered_sphere::havok_sphere_get_support_vertex(long direction_address, __m128 *out) const
{
	*out = _mm_setzero_ps();
}

// @retail 0x2ded10
void c_havok_centered_sphere::havok_sphere_gather_vertices(long indices_address, int count, __m128 *out) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		*out = _mm_setzero_ps();
		out++;
	}
}

// @retail 0x2ded40
void c_havok_centered_sphere::havok_sphere_get_first_vertex(__m128 *out) const
{
	*out = _mm_setzero_ps();
}

// The first corner gives the minimum and the second gives the maximum, including tolerance on each side.
// @retail 0x2ded60
void c_havok_centered_sphere::get_bounds(const s_havok_sphere_placement *body, float tolerance, __m128 *out) const
{
	__m128 extent = _mm_set_ps1(tolerance + radius);
	out[0] = _mm_sub_ps(body->centre, extent);
	out[1] = _mm_add_ps(body->centre, extent);
}
