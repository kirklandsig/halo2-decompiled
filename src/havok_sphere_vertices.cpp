// @flags /O2 /GL-
// Havok (third-party physics library): a descriptor accessor, vectors
// cleared and a bounding box around a centre.
#include <xmmintrin.h>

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

// Gives the origin as the vertex of a sphere furthest along any direction.
// @retail 0x2decf0
void c_havok_centered_sphere::havok_sphere_get_support_vertex(long a, __m128 *out) const
{
	*out = _mm_setzero_ps();
}

// Writes the origin once for each vertex asked for, as a sphere has no other.
// @retail 0x2ded10
void c_havok_centered_sphere::havok_sphere_gather_vertices(long a, int count, __m128 *out) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		*out = _mm_setzero_ps();
		out++;
	}
}

// Gives the origin as the first vertex of a sphere.
// @retail 0x2ded40
void c_havok_centered_sphere::havok_sphere_get_first_vertex(__m128 *out) const
{
	*out = _mm_setzero_ps();
}

// @retail 0x2ded60
void c_havok_centered_sphere::get_bounds(const s_havok_sphere_placement *body, float tolerance, __m128 *out) const
{
	__m128 extent = _mm_set_ps1(tolerance + radius);
	out[0] = _mm_sub_ps(body->centre, extent);
	out[1] = _mm_add_ps(body->centre, extent);
}
