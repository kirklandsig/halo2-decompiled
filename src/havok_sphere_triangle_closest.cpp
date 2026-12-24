// @flags /O2 /GL-
// Havok (third-party physics library): queries of a sphere against a
// triangle in the world: the triangle's corners taken out of its frame, and
// the point of the triangle's surface nearest the sphere passed on when it
// lies within their radii and the tolerance.
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_timer_marks.h"
#include "havok_sphere_triangle.h"

void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

// a shape with a radius: a sphere, or a triangle whose corners follow
struct s_havok_sphere_triangle_closest_shape
{
	char unknown0[0xc];
	float radius;
	__m128 corners[3];
};

struct s_havok_sphere_triangle_closest_transform
{
	__m128 axes[3];
	__m128 position;
};

// where a body sits: two vectors, then its transform
struct s_havok_sphere_triangle_closest_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_closest_transform transform;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_sphere_triangle_closest_body
{
	s_havok_sphere_triangle_closest_shape const *shape;
	long key;
	s_havok_sphere_triangle_closest_placement const *placement;
	s_havok_sphere_triangle_closest_body const *parent;
};

struct s_havok_sphere_triangle_closest_input
{
	void *dispatcher;
	void *filter;
	float tolerance;
};

// a point where the two meet: the point, with how far apart they are in its
// fourth term, the direction from the triangle, and the two sides
struct s_havok_sphere_triangle_closest_contact
{
	__m128 position;
	__m128 normal;
	s_havok_sphere_triangle_closest_body const *a;
	s_havok_sphere_triangle_closest_body const *b;
};

// told of each contact found
class c_havok_sphere_triangle_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_sphere_triangle_closest_contact const *contact) {}
};

// a point taken out of a frame
inline void havok_sphere_triangle_place_corner(__m128 &out, s_havok_sphere_triangle_closest_transform const *frame, __m128 const &p)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(frame->axes[0], _mm_shuffle_ps(p, p, 0x00)),
		_mm_mul_ps(frame->axes[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(p, p, 0xaa)), frame->position));
}

// a vector of four copies of a float
inline __m128 havok_sphere_triangle_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

__forceinline int __cdecl havok_sphere_triangle_find_closest(s_havok_sphere_triangle_closest_body const *a, s_havok_sphere_triangle_closest_body const *b, s_havok_sphere_triangle_closest_input const *input, float const *terms, s_havok_sphere_triangle_closest_contact *contact)
{
	s_havok_sphere_triangle_closest_shape const *sphere = a->shape;
	s_havok_sphere_triangle_closest_shape const *triangle = b->shape;
	__m128 const *centre = &a->placement->transform.position;
	__m128 corners[3];
	__m128 *out = corners;
	__m128 const *in = triangle->corners;
	int count = 3;
	while (--count >= 0)
	{
		havok_sphere_triangle_place_corner(*out, &b->placement->transform, *in);
		out++;
		in++;
	}
	s_havok_point_triangle_distance closest;
	int status = havok_triangle_get_point_distance(centre, corners, terms, &closest);
	float const radii = sphere->radius + triangle->radius;
	if (radii + input->tolerance > closest.distance)
	{
		contact->position = _mm_add_ps(*centre, _mm_mul_ps(havok_sphere_triangle_splat(triangle->radius - closest.distance), closest.normal));
		contact->normal = closest.normal;
		contact->position.m128_f32[3] = closest.distance - radii;
		if (status == 0)
			return 1;
		else
			return 2;
	}
	return 0;
}

// @retail 0x2f1270
void c_havok_sphere_triangle_agent::get_closest_points(void const *a_, void const *b_, void const *input_, void *collector)
{
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_closest_body const *a = (s_havok_sphere_triangle_closest_body const *)a_;
	s_havok_sphere_triangle_closest_body const *b = (s_havok_sphere_triangle_closest_body const *)b_;
	s_havok_sphere_triangle_closest_contact contact;
	contact.a = a;
	contact.b = b;
	if (havok_sphere_triangle_find_closest(a, b, (s_havok_sphere_triangle_closest_input const *)input_, terms, &contact))
	{
		((c_havok_sphere_triangle_collector *)collector)->slot_1(&contact);
	}
	havok_timer_try_append("Et");
}

// Works out the terms of the triangle and passes its contact with the sphere to the collector.
// @retail 0x2f13e0
void __cdecl havok_sphere_triangle_closest_points(void const *a_, void const *b_, void const *input_, void *collector)
{
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_closest_body const *a = (s_havok_sphere_triangle_closest_body const *)a_;
	s_havok_sphere_triangle_closest_body const *b = (s_havok_sphere_triangle_closest_body const *)b_;
	float terms[4];
	havok_triangle_prepare_barycentric_terms(b->shape->corners, terms);
	s_havok_sphere_triangle_closest_contact contact;
	contact.a = a;
	contact.b = b;
	if (havok_sphere_triangle_find_closest(a, b, (s_havok_sphere_triangle_closest_input const *)input_, terms, &contact))
	{
		((c_havok_sphere_triangle_collector *)collector)->slot_1(&contact);
	}
	havok_timer_try_append("Et");
}
