// @flags /O2 /GL-
// Havok (third-party physics library): keeps the contacts of two boxes in line with their shared normal after
// that normal has been found again.
#include <xmmintrin.h>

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

// The contacts kept for a pair of boxes: their shared normal in the first box's frame and in the second box's
// frame (local_normal), and up to eight entries. An entry with a point_slot of 5 or less is a corner on a
// face, and face_contact_count counts these; the others are pairs of crossing edges. changed says that the
// manifold needs no more contacts, and has_normal that local_normal is valid.
class c_havok_box_contact_manifold
{
public:
	__m128 normal;
	s_havok_turned_direction local_normal;
	s_havok_box_manifold_entry entries[8];
	long face_contact_count;
	int count;
	bool changed;
	bool has_normal;

	void remove(int index, long a, long b);
};

// a vector whose assignment copies all four components at once
struct s_havok_contact_vector
{
	__m128 value;

	s_havok_contact_vector &operator=(s_havok_contact_vector const &other)
	{
		value = other.value;
		return *this;
	}
};

// a contact in the world; the fourth component of position is the distance between the boxes there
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

// the contact manager, which is told when a contact is dropped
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
		_mm_store_ss(&alignment, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
		if (alignment < 0.95f)
		{
			(*points)->data[point_index] = (*points)->data[(*points)->size - 1];
			if (contacts->entries[i].point_slot <= 5)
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
	if (contacts->count < 2)
	{
		contacts->has_normal = false;
	}
	else
	{
		contacts->local_normal.inverse_rotate(&second_transform, &contacts->normal);
		contacts->has_normal = true;
	}
}
