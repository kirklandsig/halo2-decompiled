// @flags /O2 /GL-
// Closest point queries transform the triangle's corners into world space.
// Both shapes' radii count towards the contact distance.
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_timer_marks.h"
#include "havok_sphere_triangle.h"
#include "havok_sphere_triangle_closest.h"
#include "havok_triangle_distance_queries.h"

// Both shapes supply a radius. Only the triangle supplies corners.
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

struct s_havok_sphere_triangle_closest_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_closest_transform transform;
};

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

// The normal points towards the sphere's centre. If the centre lies on the face, the order
// of the corners determines the normal. The fourth component of the position holds the
// signed separation after subtracting both radii.
struct s_havok_sphere_triangle_closest_contact
{
	__m128 position;
	__m128 normal;
	s_havok_sphere_triangle_closest_body const *a;
	s_havok_sphere_triangle_closest_body const *b;
};

class c_havok_sphere_triangle_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_sphere_triangle_closest_contact const *contact) {}
};

inline void havok_sphere_triangle_place_corner(__m128 &out, s_havok_sphere_triangle_closest_transform const *frame, __m128 const &p)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(frame->axes[0], _mm_shuffle_ps(p, p, 0x00)),
		_mm_mul_ps(frame->axes[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(p, p, 0xaa)), frame->position));
}

inline __m128 havok_sphere_triangle_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// A gap at or above the tolerance returns 0. A face projection returns 1 even slightly beyond
// an edge, provided all three barycentric weights exceed -0.001. An edge or corner hit returns 2.
// The contact lies one triangle radius along the normal from the selected point.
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
		contact->position = _mm_add_ps(*centre,
			_mm_mul_ps(havok_sphere_triangle_splat(triangle->radius - closest.distance), closest.normal));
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
void c_havok_sphere_triangle_agent::get_closest_points(void const *sphere_body, void const *triangle_body, void const *query, void *collector)
{
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_closest_body const *a = (s_havok_sphere_triangle_closest_body const *)sphere_body;
	s_havok_sphere_triangle_closest_body const *b = (s_havok_sphere_triangle_closest_body const *)triangle_body;
	s_havok_sphere_triangle_closest_contact contact;
	contact.a = a;
	contact.b = b;
	if (havok_sphere_triangle_find_closest(a, b, (s_havok_sphere_triangle_closest_input const *)query, terms, &contact))
	{
		((c_havok_sphere_triangle_collector *)collector)->slot_1(&contact);
	}
	havok_timer_try_append("Et");
}

// Without an agent to cache the barycentric terms, each query computes them from the local corners.
// @retail 0x2f13e0
void __cdecl havok_sphere_triangle_closest_points(void const *sphere_body, void const *triangle_body, void const *query, void *collector)
{
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_closest_body const *a = (s_havok_sphere_triangle_closest_body const *)sphere_body;
	s_havok_sphere_triangle_closest_body const *b = (s_havok_sphere_triangle_closest_body const *)triangle_body;
	float terms[4];
	havok_triangle_prepare_barycentric_terms(b->shape->corners, terms);
	s_havok_sphere_triangle_closest_contact contact;
	contact.a = a;
	contact.b = b;
	if (havok_sphere_triangle_find_closest(a, b, (s_havok_sphere_triangle_closest_input const *)query, terms, &contact))
	{
		((c_havok_sphere_triangle_collector *)collector)->slot_1(&contact);
	}
	havok_timer_try_append("Et");
}
