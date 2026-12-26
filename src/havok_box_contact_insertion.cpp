// @flags /O2 /GL-
// Havok (third-party physics library): adds contacts to the manifold of a pair of boxes, which holds at most
// eight. A contact pairs a corner with a face or one edge with another. Nearby corners are tried here too.
#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_triangle_distance_queries.h"

enum
{
	k_havok_box_manifold_capacity = 8,
	k_havok_box_first_face_axis_last = 2,
	k_havok_box_second_face_axis_last = 5,
	k_havok_box_invalid_contact_id = 0xffff,
	k_havok_box_corner_flip_count = 7
};

#define k_havok_box_second_face_axis_base 3
#define k_havok_box_xyz_mask 7
#define k_havok_box_non_corner_bits_mask 0xff0f
#define k_havok_box_float_epsilon 1.192092896e-07f

struct s_havok_box_contact_transform
{
	__m128 rotation[3];
	__m128 translation;
};

// Takes a corner from its own box's frame into the world.
inline __m128 havok_box_corner_to_world(s_havok_box_contact_transform const *transform, __m128 const &point)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->rotation[2], _mm_shuffle_ps(point, point, 0xaa)), transform->translation);
	__m128 y = _mm_mul_ps(transform->rotation[1], _mm_shuffle_ps(point, point, 0x55));
	__m128 x = _mm_mul_ps(transform->rotation[0], _mm_shuffle_ps(point, point, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// A contact that is being tried. For a corner on a face, the points are the corner seen from the first and
// the second box. The sign in scale gives the direction from the first centre to the second along the
// face axis. The axis number in kind is 0 to 2 on the first box or 3 to 5 on the second.
struct s_havok_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	char unknown20[0x30 - 0x20];
	float scale;
	float distance;
	unsigned short kind;
};

// For a face contact, index is the face axis and bit 11 of corner_or_edge records a negative scale.
// Bits 4 to 6 mark the axes on which the corner is at the negative end. For an edge pair, index holds
// the first edge with bit 14 set and corner_or_edge holds the second edge.
struct s_havok_box_feature_key
{
	unsigned short index;
	unsigned short corner_or_edge;
	unsigned short id;
};

// A contact in the world; the fourth component of point is the distance.
struct s_havok_box_contact_record
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_box_contact_array, s_havok_box_contact_record);

struct s_havok_box_contact_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short id;
};

// The manifold of the pair: its contacts, how many of them are corners on faces, and how many there are.
class c_havok_box_feature_table
{
public:
	char unknown0[0x20];
	s_havok_box_contact_entry entries[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;
};

struct s_havok_box_feature_entry;

class c_havok_box_feature_set
{
public:
	int havok_box_insert_feature_pair(long first_body, long second_body, const s_havok_box_feature_entry *entry);
};

class c_havok_box_contact_manifold
{
public:
	void remove(int index, long first_body, long second_body);
};

// The contact manager. add_contact returns the id of the new contact, or 0xffff when it refuses it.
class c_havok_box_contact_allocator
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(long first, long second, long collision_input, s_havok_box_contact_record *contact) { return 0; }
};

struct s_havok_first_face_contact;
struct s_havok_first_face_key;
struct s_havok_first_face_feature;
struct s_havok_second_face_contact;
struct s_havok_second_face_key;
struct s_havok_second_face_feature;
struct s_havok_world_edge_contact;
struct s_havok_edge_contact_key;
struct s_havok_local_edge_contact;

class c_havok_first_face_contact
{
public:
	void havok_box_first_face_contact(s_havok_first_face_contact *out, s_havok_first_face_key const *key, s_havok_first_face_feature const *feature) const;
};

class c_havok_second_face_contact
{
public:
	void havok_box_second_face_contact(s_havok_second_face_contact *out, s_havok_second_face_key const *key, s_havok_second_face_feature const *feature) const;
};

class c_havok_edge_contact_builder
{
public:
	void havok_box_transform_edge_contact(s_havok_world_edge_contact *out, s_havok_edge_contact_key const *key, s_havok_local_edge_contact const *feature) const;
};

// The half extents already include each box's rounding radius. The query adds the contact tolerance
// (radius here) to those extents to get the bounds for testing corners.
class c_havok_box_contact_generator
{
public:
	long first_body;
	long second_body;
	long collision_input;
	c_havok_box_contact_allocator *owner;
	s_havok_box_contact_array **contacts;
	s_havok_box_contact_transform const *first_transform;
	s_havok_box_contact_transform const *second_transform;
	char unknown1c[0x20 - 0x1c];
	__m128 first_extents;
	__m128 second_extents;
	__m128 first_bounds;
	__m128 second_bounds;
	float radius;

	void havok_box_add_manifold_contact(c_havok_box_feature_table *table, s_havok_box_contact_candidate const *feature, s_havok_box_feature_key *key);
	void havok_box_test_second_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit);
	void havok_box_test_first_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit);
};


// Clears the sign bits of a vector's components.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

struct s_havok_second_box_corner;
struct s_havok_second_corner_key;
struct s_havok_first_box_corner;
struct s_havok_first_corner_key;

class c_havok_second_corner_decoder
{
public:
	void havok_box_decode_second_corner(s_havok_second_box_corner *out, s_havok_second_corner_key const *key) const;
};

class c_havok_first_corner_decoder
{
public:
	void havok_box_decode_first_corner(s_havok_first_box_corner *out, s_havok_first_corner_key const *key) const;
};

// Adds a contact to the manifold and output list and writes its id into the key. It removes the new
// contact if its normal differs from the preceding normal by 90 degrees or more or if it gets no id.
// @retail 0x305f60
void c_havok_box_contact_generator::havok_box_add_manifold_contact(c_havok_box_feature_table *table, s_havok_box_contact_candidate const *feature, s_havok_box_feature_key *key)
{
	// Compare a new face contact with the output points at the indices of the saved face contacts.
	if (key->index <= k_havok_box_second_face_axis_last)
	{
		__m128 point;
		if (key->index <= k_havok_box_first_face_axis_last)
		{
			point = havok_box_corner_to_world(second_transform, feature->second_point);
		}
		else
		{
			point = havok_box_corner_to_world(first_transform, feature->first_point);
		}
		// The distance check uses positions from the start of the output list.
		// The function havok_box_expand_contact_manifold counts back from the end instead.
		// A squared distance within one float epsilon above the squared contact radius still counts as close.
		for (int i = 0; i < table->count; i++)
		{
			if (table->entries[i].first <= k_havok_box_second_face_axis_last)
			{
				__m128 offset = _mm_sub_ps(point, (*contacts)->data[i].point);
				__m128 squares = _mm_mul_ps(offset, offset);
				float distance_squared;
				_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
					_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
				if (distance_squared <= radius * radius + k_havok_box_float_epsilon)
				{
					return;
				}
			}
		}
	}
	// Insert the feature pair into the manifold if there is room and it is not already present.
	if (table->count >= k_havok_box_manifold_capacity)
	{
		return;
	}
	int index = ((c_havok_box_feature_set *)table)->havok_box_insert_feature_pair(
		first_body, second_body, (s_havok_box_feature_entry const *)key);
	if (index < 0)
	{
		return;
	}
	// Build the world-space contact point and normal in the next slot of the output list.
	s_havok_box_contact_record *contact = &(*contacts)->next_slot();
	int kind = feature->kind;
	if (kind <= k_havok_box_first_face_axis_last)
	{
		((c_havok_first_face_contact const *)this)->havok_box_first_face_contact(
			(s_havok_first_face_contact *)contact, (s_havok_first_face_key const *)key,
			(s_havok_first_face_feature const *)feature);
	}
	else if (kind <= k_havok_box_second_face_axis_last)
	{
		((c_havok_second_face_contact const *)this)->havok_box_second_face_contact(
			(s_havok_second_face_contact *)contact, (s_havok_second_face_key const *)key,
			(s_havok_second_face_feature const *)feature);
	}
	else
	{
		((c_havok_edge_contact_builder const *)this)->havok_box_transform_edge_contact(
			(s_havok_world_edge_contact *)contact, (s_havok_edge_contact_key const *)key,
			(s_havok_local_edge_contact const *)feature);
	}
	// Drop the contact if its normal faces 90 degrees or more away from the preceding contact's normal.
	if (table->count > 1)
	{
		s_havok_box_contact_array *list = *contacts;
		__m128 products = _mm_mul_ps(list->data[list->size - 2].normal, contact->normal);
		float dot;
		_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(products, products, 0xaa),
			_mm_add_ss(_mm_shuffle_ps(products, products, 0x55), products)));
		if (dot <= 0.0f)
		{
			(*contacts)->size--;
			((c_havok_box_contact_manifold *)table)->remove(index, first_body, second_body);
			return;
		}
	}
	// Register the contact with the contact manager and record its id, rolling back if refused.
	unsigned short id = owner->add_contact(first_body, second_body, collision_input, contact);
	table->entries[index].id = id;
	if (id == k_havok_box_invalid_contact_id)
	{
		(*contacts)->size--;
		((c_havok_box_contact_manifold *)table)->remove(index, first_body, second_body);
		return;
	}
	key->id = id;
	contact->id = table->entries[index].id;
	if (key->index <= k_havok_box_second_face_axis_last)
	{
		table->face_contact_count++;
	}
}

// Tests corners of the second box against the same face of the first. Each mask bit (0x10, 0x20 or 0x40)
// holds one coordinate fixed. The flip table includes zero, so the four corners include the starting
// corner. The caller supplies the smallest saved separation capped at 1 as limit. A new corner must
// lie strictly inside the bounds and have separation at least limit minus one float epsilon.
// @retail 0x3061c0
void c_havok_box_contact_generator::havok_box_test_second_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit)
{
	for (int k = 0; k < k_havok_box_corner_flip_count; k++)
	{
		unsigned short const flip = g_havok_box_corner_flip_table[k];
		if ((flip & mask) != 0)
		{
			continue;
		}
		s_havok_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & k_havok_box_non_corner_bits_mask));
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->entries[i].first == corner.index && table->entries[i].second == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_havok_box_contact_candidate feature;
		((c_havok_second_corner_decoder const *)this)->havok_box_decode_second_corner(
			(s_havok_second_box_corner *)&feature, (s_havok_second_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.first_point, *(__m128 const *)havok_vector_absolute_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, first_bounds)) & k_havok_box_xyz_mask) != k_havok_box_xyz_mask)
		{
			continue;
		}
		feature.distance = feature.scale * feature.first_point.m128_f32[feature.kind] - first_extents.m128_f32[feature.kind];
		if (feature.distance >= limit - k_havok_box_float_epsilon)
		{
			havok_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}

// Tests the first box's corners against a face of the second using the same mask and separation limit.
// @retail 0x3062e0
void c_havok_box_contact_generator::havok_box_test_first_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit)
{
	for (int k = 0; k < k_havok_box_corner_flip_count; k++)
	{
		unsigned short const flip = g_havok_box_corner_flip_table[k];
		if ((flip & mask) != 0)
		{
			continue;
		}
		s_havok_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & k_havok_box_non_corner_bits_mask));
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->entries[i].first == corner.index && table->entries[i].second == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_havok_box_contact_candidate feature;
		((c_havok_first_corner_decoder const *)this)->havok_box_decode_first_corner(
			(s_havok_first_box_corner *)&feature, (s_havok_first_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.second_point, *(__m128 const *)havok_vector_absolute_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, second_bounds)) & k_havok_box_xyz_mask) != k_havok_box_xyz_mask)
		{
			continue;
		}
		int const axis = feature.kind - k_havok_box_second_face_axis_base;
		feature.distance = -(feature.scale * feature.second_point.m128_f32[axis]) - second_extents.m128_f32[axis];
		if (feature.distance >= limit - k_havok_box_float_epsilon)
		{
			havok_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}
