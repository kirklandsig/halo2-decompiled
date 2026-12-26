// @flags /O2 /GL-
// As bodies move, saved contact points can separate or slide past each other.
// The manifold returns expired IDs to the owner and fills each gap with the last contact.

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_contact_manifold_refresh.h"

enum
{
	k_shuffle_broadcast_x = 0x00,
	k_shuffle_broadcast_y = 0x55,
	k_shuffle_broadcast_z = 0xaa
};

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

struct s_havok_contact_transform
{
	__m128 axes[3];
	__m128 position;

	__m128 apply(__m128 const &point) const
	{
		__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(point, point, k_shuffle_broadcast_z)), position);
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(point, point, k_shuffle_broadcast_y));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(point, point, k_shuffle_broadcast_x));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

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

// The first local point carries a weight. The second carries an ID in the low half of its fourth component.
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

struct s_havok_manifold_contact
{
	s_havok_contact_point local_point_a;
	s_havok_contact_point local_point_b;
	__m128 normal_and_distance;
};

// The fourth component of the world point holds the signed separation.
struct s_havok_world_contact
{
	s_havok_contact_point point;
	__m128 normal;
	unsigned short id;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_world_contact_list, s_havok_world_contact);

class c_havok_contact_id_owner
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void release_id(unsigned short id) {}
};

inline float havok_manifold_sum_xyz(__m128 const &vector)
{
	float sum;
	_mm_store_ss(&sum, _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_broadcast_z),
		_mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_broadcast_y), vector)));
	return sum;
}

inline __m128 havok_manifold_broadcast_distance(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_broadcast_x);
}

// Appends the weighted world point for each contact strictly inside the separation and slide limits.
// The slide test measures the displacement left after removing motion along the normal.
// @retail 0x302eb0
void __cdecl havok_contact_manifold_refresh(s_havok_manifold_body const *body_a, s_havok_manifold_body const *body_b,
	s_havok_manifold_refresh_input const *input, float minimum_distance,
	s_havok_manifold_contact *contacts, int *count, s_havok_world_contact_list **out_list, c_havok_contact_id_owner *ids)
{
	float const slide = input->tolerance->slide;
	float const slide_squared = slide * slide;
	int contact_index = 0;
	s_havok_world_contact_list *world_contacts = *out_list;
	long const initial_world_count = world_contacts->size;
	// Reserve one output slot per saved point and give back one for each rejection below.
	world_contacts->resize(*count + initial_world_count);
	s_havok_world_contact *world_contact = world_contacts->data + initial_world_count;
	s_havok_manifold_contact *contact = contacts;
	for (; contact_index < *count;)
	{
		s_havok_contact_transform const &a_transform = body_a->placement->transform;
		s_havok_contact_transform const &b_transform = body_b->placement->transform;
		__m128 const world_point_a = a_transform.apply(contact->local_point_a.point);
		__m128 const world_point_b = b_transform.apply(contact->local_point_b.point);
		__m128 const normal = contact->normal_and_distance;
		float const distance = havok_manifold_sum_xyz(_mm_mul_ps(_mm_sub_ps(world_point_a, world_point_b), normal));
		__m128 const projected_point_a = _mm_add_ps(world_point_b, _mm_mul_ps(havok_manifold_broadcast_distance(distance), normal));
		__m128 const tangential_offset = _mm_sub_ps(world_point_a, projected_point_a);
		float const slide_distance_squared = havok_manifold_sum_xyz(_mm_mul_ps(tangential_offset, tangential_offset));
		if (distance < input->distance && distance > minimum_distance && slide_distance_squared < slide_squared)
		{
			__m128 const weight = _mm_set_ps1(contact->local_point_a.lanes.weight);
			world_contact->point.point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, weight), world_point_b),
				_mm_mul_ps(weight, world_point_a));
			world_contact->normal = contact->normal_and_distance;
			// In the output point this lane carries the new separation instead of the blend weight.
			world_contact->point.lanes.weight = distance;
			world_contact->id = contact->local_point_b.lanes.id;
			contact_index++;
			contact++;
			world_contact++;
		}
		else
		{
			ids->release_id(contact->local_point_b.lanes.id);
			(*count)--;
			s_havok_manifold_contact const &last_contact = contacts[*count];
			contact->local_point_a.point = last_contact.local_point_a.point;
			contact->local_point_b.point = last_contact.local_point_b.point;
			contact->normal_and_distance = last_contact.normal_and_distance;
			(*out_list)->size--;
		}
	}
}
