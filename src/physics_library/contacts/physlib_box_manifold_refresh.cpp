// @flags /O2 /GL-
// Keeps the contacts of two boxes in line with their shared normal after that normal has been found again.
#include "physlib_matrix_compare.h"
#include "physlib_box_manifold.h"
#include <xmmintrin.h>

#define k_physlib_box_normal_alignment_cosine 0.95f

struct s_physlib_contact_vector
{
	__m128 value;

	s_physlib_contact_vector &operator=(s_physlib_contact_vector const &other)
	{
		value = other.value;
		return *this;
	}
};

// The fourth component of the world position stores the signed separation at this contact.
struct s_physlib_box_contact_point
{
	s_physlib_contact_vector position;
	s_physlib_contact_vector normal;
	unsigned short id;
	char unknown22[0xe];
};

// The list that contacts are added to. Those of the current pair are at its end.
struct s_physlib_box_contact_buffer
{
	s_physlib_box_contact_point *data;
	int size;
};

// Drops each contact whose normal is more than about 18 degrees (0.95 is the cosine) from the manifold's
// normal. The last contact takes the place of a dropped one, both in the list and in the manifold. If two
// contacts or more are left, the manifold's normal is then saved in the second box's frame.
// @retail 0x307530
void c_physlib_box_manifold_refresher::physlib_box_prune_misaligned_contacts(c_physlib_box_contact_manifold *manifold)
{
	s_physlib_turned_direction manifold_normal;
	manifold_normal.rotate(first_transform, (__m128 const *)&manifold->normal);
	int const first_point = (*contact_output)->size - manifold->count;
	int point_index = first_point;
	float alignment;
	for (int i = 0; i < manifold->count;)
	{
		__m128 const product = _mm_mul_ps((*contact_output)->data[point_index].normal.value, manifold_normal.value);
		_mm_store_ss(&alignment, _mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_z),
			_mm_add_ss(_mm_shuffle_ps(product, product, k_physlib_splat_y), product)));
		if (alignment < k_physlib_box_normal_alignment_cosine)
		{
			(*contact_output)->data[point_index] = (*contact_output)->data[(*contact_output)->size - 1];
			if (manifold->entries[i].face_axis_or_first_edge <= k_physlib_box_second_face_axis_last)
			{
				manifold->face_contact_count--;
			}
			contact_manager->release_id(manifold->entries[i].contact_id);
			manifold->remove(i, first_body, second_body);
			(*contact_output)->size--;
			continue;
		}
		i++;
		point_index++;
	}
	if (manifold->count < k_physlib_box_normal_cache_min_contacts)
	{
		manifold->has_second_normal = false;
	}
	else
	{
		((s_physlib_turned_direction *)&manifold->local_normal)->inverse_rotate(&relative_transform, (__m128 const *)&manifold->normal);
		manifold->has_second_normal = true;
	}
}
