// @flags /O2 /GL-
// Havok (third-party physics library): a sphere against a capsule: the
// contact between them from the point of the capsule's segment nearest the
// sphere's centre, kept under an id its owner hands out once, or passed on;
// and the pair reported when the centre is closer to the segment than the sum
// of their radii. Each is bracketed by two marks in the timing stream.
#include "sphere_capsule_pair.h"
#include "havok_pair_collector.h"
#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include <xmmintrin.h>
#include <math.h>

// the point of a segment nearest a point (havok_segment_find_closest_point)
long __cdecl havok_segment_find_closest_point(__m128 const &point, __m128 const &start, __m128 const &end, __m128 &out);

struct s_havok_sphere_capsule_sphere
{
	char unknown0[0xc];
	float radius;
};

// a capsule: its radius and the two ends of its segment
struct s_havok_sphere_capsule_capsule
{
	char unknown0[0xc];
	float radius;
	__m128 ends[2];
};

// three axes and a position
struct s_havok_sphere_capsule_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_sphere_capsule_motion
{
	char unknown0[0x20];
	s_havok_sphere_capsule_transform transform;
};

struct s_havok_sphere_capsule_body
{
	void const *shape;
	long key;
	s_havok_sphere_capsule_motion const *motion;
};

// a point placed by a transform
struct s_havok_sphere_capsule_world_point
{
	__m128 value;

	void set_transformed(s_havok_sphere_capsule_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

struct s_havok_sphere_capsule_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// a contact: its point, with the separation in the fourth lane, its normal,
// and the two sides
struct s_havok_sphere_capsule_contact
{
	__m128 point;
	__m128 normal;
	s_havok_sphere_capsule_body const *a;
	s_havok_sphere_capsule_body const *b;
};

class c_havok_sphere_capsule_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_sphere_capsule_contact const *contact) {}
};

// one over the square root of the low term, refined by a Newton step, in
// all four terms
__forceinline __m128 havok_sphere_capsule_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, 0);
}

// a vector of four copies of a float
inline __m128 havok_sphere_capsule_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a contact kept by its owner: its point, with the distance in the fourth
// lane, its normal, and its id
// a vector, which can be normalized in place
struct s_havok_sphere_capsule_normal
{
	__m128 value;

	__forceinline void scale_to_unit_length()
	{
		__m128 const squared = _mm_mul_ps(value, value);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0xaa), _mm_add_ss(_mm_shuffle_ps(squared, squared, 0x55), squared));
		value = _mm_mul_ps(havok_sphere_capsule_inverse_sqrt(length_squared), value);
	}
};

struct s_havok_sphere_capsule_kept_contact
{
	union
	{
		__m128 position;
		float position_and_distance[4];
	};
	s_havok_sphere_capsule_normal normal;
	unsigned short id;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_sphere_capsule_kept_contacts, s_havok_sphere_capsule_kept_contact);

struct s_havok_sphere_capsule_results
{
	s_havok_sphere_capsule_kept_contacts *contacts;
};





// the contact of a sphere with a capsule, kept while they are within the
// tolerance; when the centre lies on the segment, the normal is one at right
// angles to it
// @retail 0x2f0100
void c_havok_sphere_capsule_agent::process_contacts(void const *a_, void const *b_, void const *input_, s_havok_swapped_contact_collector *collector)
{
	havok_timer_try_append("TtSphereCapsule");
	s_havok_sphere_capsule_body const *a = (s_havok_sphere_capsule_body const *)a_;
	s_havok_sphere_capsule_body const *b = (s_havok_sphere_capsule_body const *)b_;
	s_havok_sphere_capsule_input const *input = (s_havok_sphere_capsule_input const *)input_;
	s_havok_sphere_capsule_results *results = (s_havok_sphere_capsule_results *)collector;
	s_havok_sphere_capsule_kept_contact *contact = &results->contacts->next_slot();
	s_havok_sphere_capsule_sphere const *sphere = (s_havok_sphere_capsule_sphere const *)a->shape;
	s_havok_sphere_capsule_capsule const *capsule = (s_havok_sphere_capsule_capsule const *)b->shape;
	__m128 const *centre = &a->motion->transform.position;
	s_havok_sphere_capsule_world_point ends[2];
	__m128 const *vertex = capsule->ends;
	s_havok_sphere_capsule_transform const *transform = &b->motion->transform;
	s_havok_sphere_capsule_world_point *end = ends;
	for (int count = 2; count != 0; count--)
	{
		end->set_transformed(transform, vertex);
		end++;
		vertex++;
	}
	__m128 nearest;
	havok_segment_find_closest_point(*centre, ends[0].value, ends[1].value, nearest);
	float const radius = sphere->radius + capsule->radius;
	__m128 const offset = _mm_sub_ps(*centre, nearest);
	float const limit = radius + input->tolerance;
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	if (!(distance_squared >= limit * limit))
	{
		float distance;
		if (distance_squared > 0.0f)
		{
			contact->normal.value = offset;
			distance = (float)sqrt(distance_squared);
		}
		else
		{
			distance = 0.0f;
			__m128 axis;
			axis = _mm_sub_ps(ends[1].value, ends[0].value);
			int smallest = 0;
			int first = 1;
			int second = 2;
			float least = fabsf(axis.m128_f32[0]);
			float const y = fabsf(axis.m128_f32[1]);
			float const z = fabsf(axis.m128_f32[2]);
			if (y < least)
			{
				first = 0;
				least = y;
				smallest = 1;
			}
			if (z < least)
			{
				second = smallest;
				smallest = 2;
			}
			float *normal = (float *)&contact->normal;
			normal[smallest] = 0.0f;
			float const negated = -axis.m128_f32[first];
			normal[first] = axis.m128_f32[second];
			normal[second] = negated;
		}
		contact->normal.scale_to_unit_length();
		contact->position = _mm_add_ps(*centre, _mm_mul_ps(havok_sphere_capsule_splat(capsule->radius - distance), contact->normal.value));
		contact->position_and_distance[3] = distance - radius;
		if (id == 0xffff)
		{
			id = owner->add_contact(a, b, input, contact);
		}
		unsigned short held = id;
		if (held != 0xffff)
		{
			contact->id = held;
		}
		else
		{
			results->contacts->size--;
		}
	}
	else
	{
		results->contacts->size--;
		unsigned short held = id;
		if (held != 0xffff)
		{
			owner->release_id(held);
			id = 0xffff;
		}
	}
	havok_timer_try_append("Et");
}
// the contact of a sphere with a capsule, passed on when they are within the
// tolerance; when the centre lies on the segment, the normal is one at right
// angles to it
__forceinline void havok_sphere_capsule_report_contact(void const *a_, void const *b_, void const *input_, void *collector_)
{
	s_havok_sphere_capsule_body const *a = (s_havok_sphere_capsule_body const *)a_;
	s_havok_sphere_capsule_body const *b = (s_havok_sphere_capsule_body const *)b_;
	s_havok_sphere_capsule_input const *input = (s_havok_sphere_capsule_input const *)input_;
	havok_timer_try_append("TtSphereCapsule");
	s_havok_sphere_capsule_sphere const *sphere = (s_havok_sphere_capsule_sphere const *)a->shape;
	s_havok_sphere_capsule_capsule const *capsule = (s_havok_sphere_capsule_capsule const *)b->shape;
	__m128 const *centre = &a->motion->transform.position;
	s_havok_sphere_capsule_contact contact;
	contact.a = a;
	contact.b = b;
	s_havok_sphere_capsule_world_point ends[2];
	__m128 const *vertex = capsule->ends;
	s_havok_sphere_capsule_transform const *transform = &b->motion->transform;
	s_havok_sphere_capsule_world_point *end = ends;
	for (int count = 2; count != 0; count--)
	{
		end->set_transformed(transform, vertex);
		end++;
		vertex++;
	}
	__m128 nearest;
	havok_segment_find_closest_point(*centre, ends[0].value, ends[1].value, nearest);
	float const radius = sphere->radius + capsule->radius;
	__m128 const offset = _mm_sub_ps(*centre, nearest);
	float const limit = radius + input->tolerance;
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	if (!(distance_squared >= limit * limit))
	{
		float distance;
		__m128 direction;
		if (distance_squared > 0.0f)
		{
			distance = (float)sqrt(distance_squared);
			direction = offset;
		}
		else
		{
			distance = 0.0f;
			__m128 axis;
			axis = _mm_sub_ps(ends[1].value, ends[0].value);
			int smallest = 0;
			int first = 1;
			int second = 2;
			float least = fabsf(axis.m128_f32[0]);
			float const y = fabsf(axis.m128_f32[1]);
			float const z = fabsf(axis.m128_f32[2]);
			if (y < least)
			{
				first = 0;
				least = y;
				smallest = 1;
			}
			if (z < least)
			{
				second = smallest;
				smallest = 2;
			}
			float const negated = -axis.m128_f32[first];
			contact.normal.m128_f32[smallest] = 0.0f;
			contact.normal.m128_f32[first] = axis.m128_f32[second];
			contact.normal.m128_f32[second] = negated;
			direction = contact.normal;
		}
		__m128 const squared = _mm_mul_ps(direction, direction);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squared, squared, 0xaa), _mm_add_ss(_mm_shuffle_ps(squared, squared, 0x55), squared));
		contact.normal = _mm_mul_ps(havok_sphere_capsule_inverse_sqrt(length_squared), direction);
		contact.point = _mm_add_ps(*centre, _mm_mul_ps(havok_sphere_capsule_splat(capsule->radius - distance), contact.normal));
		contact.point.m128_f32[3] = distance - radius;
		((c_havok_sphere_capsule_collector *)collector_)->add_contact(&contact);
	}
	havok_timer_try_append("Et");
}



// @retail 0x2f0450
void c_havok_sphere_capsule_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	havok_sphere_capsule_report_contact(a, b, input, collector);
}

// the same as a function
// @retail 0x2f0700
void __cdecl havok_sphere_capsule_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	havok_sphere_capsule_report_contact(a, b, input, collector);
}
// Reports a sphere whose center is closer to the segment of a capsule than the sum of their radii.
// @retail 0x2f09b0
void __cdecl havok_sphere_capsule_penetrations(s_havok_sphere_capsule_body const *a, s_havok_sphere_capsule_body const *b, void const *input, c_havok_capsule_overlap_collector *collector)
{
	havok_timer_try_append("TtSphereCapsule");
	s_havok_sphere_capsule_sphere const *sphere = (s_havok_sphere_capsule_sphere const *)a->shape;
	s_havok_sphere_capsule_capsule const *capsule = (s_havok_sphere_capsule_capsule const *)b->shape;
	__m128 const *centre = &a->motion->transform.position;
	s_havok_sphere_capsule_world_point ends[2];
	__m128 const *vertex = capsule->ends;
	s_havok_sphere_capsule_transform const *transform = &b->motion->transform;
	s_havok_sphere_capsule_world_point *end = ends;
	for (int count = 2; count != 0; count--)
	{
		end->set_transformed(transform, vertex);
		end++;
		vertex++;
	}
	__m128 nearest;
	havok_segment_find_closest_point(*centre, ends[0].value, ends[1].value, nearest);
	float const radius = capsule->radius + sphere->radius;
	__m128 const offset = _mm_sub_ps(nearest, *centre);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	if (distance_squared < radius * radius)
	{
		collector->add_pair(a, b);
	}
	havok_timer_try_append("Et");
}
