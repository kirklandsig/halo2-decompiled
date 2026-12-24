// @flags /O2 /GL-
// Havok (third-party physics library): keeping a manifold's contacts up to
// date: each contact's two points are taken into world space by their
// bodies' transforms, and the contact is kept, as a world point between them
// with its distance, while it is near enough and has not slid too far;
// otherwise its id is given back and the last contact takes its place.
#include <xmmintrin.h>
#include "havok_growable_array.h"

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

struct s_havok_contact_transform
{
	__m128 axes[3];
	__m128 position;

	// a point placed by the transform
	__m128 apply(__m128 const &p) const
	{
		__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(p, p, 0xaa)), position);
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(p, p, 0x00));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// where a body sits: two vectors, then its transform
struct s_havok_contact_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_contact_transform transform;
};

struct s_havok_manifold_body
{
	void const *shape;
	long key;
	s_havok_contact_placement const *placement;
};

struct s_havok_contact_slide_limit
{
	long field_0;
	long field_4;
	float slide;
};

struct s_havok_manifold_refresh_input
{
	long field_0;
	long field_4;
	float distance;
	s_havok_contact_slide_limit const *tolerance;
};

// a point whose fourth lane holds a weight, or an id in its low half
union s_havok_contact_point
{
	__m128 point;
	struct
	{
		float xyz[3];
		union
		{
			float weight;
			unsigned short id;
		};
	} lanes;
};

// a contact as kept: a point on each body in its own frame, and the normal
struct s_havok_manifold_contact
{
	s_havok_contact_point first;
	s_havok_contact_point second;
	__m128 normal;
};

// a contact in world space, its distance in the point's fourth lane
struct s_havok_world_contact
{
	s_havok_contact_point point;
	__m128 normal;
	unsigned short id;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_world_contact_list, s_havok_world_contact);

class c_havok_contact_id_owner
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void release_id(unsigned short id) {}
};

// the sum of a vector's first three terms
inline float havok_manifold_sum_xyz(__m128 const &v)
{
	float sum;
	_mm_store_ss(&sum, _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v)));
	return sum;
}

// a vector of four copies of a float
inline __m128 havok_manifold_broadcast_distance(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Appends valid contacts in world space and releases IDs for points outside the separation or slide limits.
// @retail 0x302eb0
void __cdecl havok_contact_manifold_refresh(s_havok_manifold_body const *a, s_havok_manifold_body const *b, s_havok_manifold_refresh_input const *input, float minimum,
	s_havok_manifold_contact *contacts, int *count, s_havok_world_contact_list **out_list, c_havok_contact_id_owner *ids)
{
	float const slide = input->tolerance->slide;
	float const slide_squared = slide * slide;
	int i = 0;
	s_havok_world_contact_list *out = *out_list;
	long const first = out->size;
	out->resize(*count + first);
	s_havok_world_contact *written = out->data + first;
	s_havok_manifold_contact *contact = contacts;
	for (; i < *count;)
	{
		s_havok_contact_transform const &a_transform = a->placement->transform;
		s_havok_contact_transform const &b_transform = b->placement->transform;
		__m128 const on_first = a_transform.apply(contact->first.point);
		__m128 const on_second = b_transform.apply(contact->second.point);
		__m128 const normal = contact->normal;
		float const distance = havok_manifold_sum_xyz(_mm_mul_ps(_mm_sub_ps(on_first, on_second), normal));
		__m128 const along = _mm_add_ps(on_second, _mm_mul_ps(havok_manifold_broadcast_distance(distance), normal));
		__m128 const offset = _mm_sub_ps(on_first, along);
		float const slid = havok_manifold_sum_xyz(_mm_mul_ps(offset, offset));
		if (distance < input->distance && distance > minimum && slid < slide_squared)
		{
			__m128 const weight = _mm_set_ps1(contact->first.lanes.weight);
			written->point.point = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, weight), on_second), _mm_mul_ps(weight, on_first));
			written->normal = contact->normal;
			written->point.lanes.weight = distance;
			written->id = contact->second.lanes.id;
			i++;
			contact++;
			written++;
		}
		else
		{
			ids->release_id(contact->second.lanes.id);
			(*count)--;
			s_havok_manifold_contact const &last = contacts[*count];
			contact->first.point = last.first.point;
			contact->second.point = last.second.point;
			contact->normal = last.normal;
			(*out_list)->size--;
		}
	}
}
