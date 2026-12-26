// @flags /O2 /GL-
// Havok (third-party physics library): keeps the contacts of two boxes in line with their shared normal after
// that normal has been found again.
#include "havok_matrix_compare.h"
#include "havok_box_manifold.h"
#include <xmmintrin.h>

#define k_havok_box_normal_alignment_cosine 0.95f

struct s_havok_contact_vector
{
	__m128 value;

	s_havok_contact_vector &operator=(s_havok_contact_vector const &other)
	{
		value = other.value;
		return *this;
	}
};

// The fourth component of the world position stores the signed separation at this contact.
struct s_havok_box_contact_point
{
	s_havok_contact_vector position;
	s_havok_contact_vector normal;
	unsigned short id;
	char unknown22[0xe];
};

// The list that contacts are added to. Those of the current pair are at its end.
struct s_havok_box_contact_buffer
{
	s_havok_box_contact_point *data;
	int size;
};

// The contact manager receives the ID of each discarded contact.
class c_havok_box_contact_listener
{
public:
	// Only the removal call is used here. The first two methods mark the manager's
	// destructor and add_contact positions without their full signatures.
	virtual void destructor_slot() {}
	virtual void add_contact_slot() {}
	virtual void point_removed(unsigned short point_id) {}
};

// Drops each contact whose normal is more than about 18 degrees (0.95 is the cosine) from the manifold's
// normal. The last contact takes the place of a dropped one, both in the list and in the manifold. If two
// contacts or more are left, the manifold's normal is then saved in the second box's frame.
// @retail 0x307530
void c_havok_box_manifold_refresher::havok_box_prune_misaligned_contacts(c_havok_box_contact_manifold *contacts)
{
	s_havok_turned_direction manifold_normal;
	manifold_normal.rotate(transform, (__m128 const *)&contacts->normal);
	int const first_point = (*points)->size - contacts->count;
	int point_index = first_point;
	float alignment;
	for (int i = 0; i < contacts->count;)
	{
		__m128 const product = _mm_mul_ps((*points)->data[point_index].normal.value, manifold_normal.value);
		_mm_store_ss(&alignment, _mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_z),
			_mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_y), product)));
		if (alignment < k_havok_box_normal_alignment_cosine)
		{
			(*points)->data[point_index] = (*points)->data[(*points)->size - 1];
			if (contacts->entries[i].first <= k_havok_box_second_face_axis_last)
			{
				contacts->face_contact_count--;
			}
			listener->point_removed(contacts->entries[i].contact_id);
			contacts->remove(i, pair_first, pair_second);
			(*points)->size--;
			continue;
		}
		i++;
		point_index++;
	}
	if (contacts->count < k_havok_box_normal_cache_min_contacts)
	{
		contacts->has_second_normal = false;
	}
	else
	{
		((s_havok_turned_direction *)&contacts->local_normal)->inverse_rotate(&second_transform, (__m128 const *)&contacts->normal);
		contacts->has_second_normal = true;
	}
}
