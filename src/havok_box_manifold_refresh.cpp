// @flags /O2 /GL-
// Havok (third-party physics library): keeps the contacts of two boxes in line with their shared normal after
// that normal has been found again.
#include <xmmintrin.h>

enum
{
	k_havok_box_manifold_capacity = 8,
	k_havok_box_face_kind_max = 5,
	k_havok_box_normal_cache_min_contacts = 2
};

#define k_havok_box_normal_alignment_cosine 0.95f

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

struct s_havok_box_manifold_entry
{
	unsigned short point_slot;
	unsigned short second;
	unsigned short point_id;
};

// The manifold keeps up to eight contacts and a shared normal in the first box's frame.
// If has_normal is set, local_normal holds that normal in the second box's frame too.
// point_slot is the first word of the feature key. Values 0 to 5 name face axes and count toward face_contact_count.
// The others pair two edges. The is_full flag marks the manifold as complete.
class c_havok_box_contact_manifold
{
public:
	__m128 normal;
	s_havok_turned_direction local_normal;
	s_havok_box_manifold_entry entries[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;
	bool is_full;
	bool has_normal;

	void remove(int index, long first_body, long second_body);
};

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
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void point_removed(unsigned short point_id) {}
};

// The query of a pair of boxes. transform places the first box in the world, and second_transform places the
// second box in the first box's frame.
class c_havok_box_manifold_refresher
{
public:
	long pair_first;
	long pair_second;
	char unknown8[4];
	c_havok_box_contact_listener *listener;
	s_havok_box_contact_buffer **points;
	c_query_transform const *transform;
	char unknown18[0x58];
	c_query_transform second_transform;

	void havok_box_prune_misaligned_contacts(c_havok_box_contact_manifold *contacts);
};

// Drops each contact whose normal is more than about 18 degrees (0.95 is the cosine) from the manifold's
// normal. The last contact takes the place of a dropped one, both in the list and in the manifold. If two
// contacts or more are left, the manifold's normal is then saved in the second box's frame.
// @retail 0x307530
void c_havok_box_manifold_refresher::havok_box_prune_misaligned_contacts(c_havok_box_contact_manifold *contacts)
{
	s_havok_turned_direction manifold_normal;
	manifold_normal.rotate(transform, &contacts->normal);
	int const first_point = (*points)->size - contacts->count;
	int point_index = first_point;
	float alignment;
	for (int i = 0; i < contacts->count;)
	{
		__m128 const product = _mm_mul_ps((*points)->data[point_index].normal.value, manifold_normal.value);
		_mm_store_ss(&alignment, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
			_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
		if (alignment < k_havok_box_normal_alignment_cosine)
		{
			(*points)->data[point_index] = (*points)->data[(*points)->size - 1];
			if (contacts->entries[i].point_slot <= k_havok_box_face_kind_max)
			{
				contacts->face_contact_count--;
			}
			listener->point_removed(contacts->entries[i].point_id);
			contacts->remove(i, pair_first, pair_second);
			(*points)->size--;
			continue;
		}
		i++;
		point_index++;
	}
	if (contacts->count < k_havok_box_normal_cache_min_contacts)
	{
		contacts->has_normal = false;
	}
	else
	{
		contacts->local_normal.inverse_rotate(&second_transform, &contacts->normal);
		contacts->has_normal = true;
	}
}
