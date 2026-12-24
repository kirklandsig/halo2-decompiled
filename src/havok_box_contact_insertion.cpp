// @flags /O2 /GL-
// Havok (third-party physics library): adds contacts to the manifold of a pair of boxes, which holds at most
// eight. A contact is a corner of one box on a face of the other, or two crossing edges. The corners around
// one that touches are tried here too.
#include <xmmintrin.h>
#include "havok_growable_array.h"

struct s_havok_box_contact_transform
{
	__m128 rotation[3];
	__m128 translation;
};

// Places a point by a transform.
inline __m128 transform_305f60_apply(s_havok_box_contact_transform const *transform, __m128 const &p)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->rotation[2], _mm_shuffle_ps(p, p, 0xaa)), transform->translation);
	__m128 y = _mm_mul_ps(transform->rotation[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 x = _mm_mul_ps(transform->rotation[0], _mm_shuffle_ps(p, p, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// A contact that is being tried. For a corner on a face, the points are the corner seen from the first and
// the second box, scale is the face's side (1 or -1), and kind is the face's axis: 0 to 2 on the first box, 3
// to 5 on the second.
struct s_havok_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	char unknown20[0x30 - 0x20];
	float scale;
	float distance;
	unsigned short kind;
};

// Names the pair of features of a contact, with the id the contact manager gave it. index is the face's axis
// as in kind above, and above 5 for two edges. corner_or_edge has the corner in bits 4 to 6 (a bit is set for
// each axis on which the corner is at the negative end) and the sign of the face's side in bit 11.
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

ELEMENTS_2D91D0_ALIGNED(s_havok_box_contact_array, s_havok_box_contact_record);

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
	s_havok_box_contact_entry entries[8];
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
	void remove(int index, long a, long b);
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

// The query of a pair of boxes. The bounds are the half extents with the contact distance (radius) added.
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

// The flips of a corner that are tried in turn, each a mask of the corner bits 4 to 6. The last one is 0, the
// corner itself.

extern const unsigned short g_havok_box_corner_flip_table[7];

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

// Adds one contact to the manifold and to the output list, and writes its id into the key. A corner that is
// within the contact distance of a corner contact already held is skipped. The new contact is taken out again
// when its normal is at 90 degrees or more to that of the contact before it, or when it gets no id.
// The positions are read from the start of the output list, whereas havok_box_expand_contact_manifold counts
// back from its end.
// @retail 0x305f60
void c_havok_box_contact_generator::havok_box_add_manifold_contact(c_havok_box_feature_table *table, s_havok_box_contact_candidate const *feature, s_havok_box_feature_key *key)
{
	if (key->index <= 5)
	{
		__m128 point;
		if (key->index <= 2)
		{
			point = transform_305f60_apply(second_transform, feature->second_point);
		}
		else
		{
			point = transform_305f60_apply(first_transform, feature->first_point);
		}
		for (int i = 0; i < table->count; i++)
		{
			if (table->entries[i].first <= 5)
			{
				__m128 offset = _mm_sub_ps(point, (*contacts)->data[i].point);
				__m128 squares = _mm_mul_ps(offset, offset);
				float distance_squared;
				_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
				if (distance_squared <= radius * radius + 1.192092896e-07f)
				{
					return;
				}
			}
		}
	}
	if (table->count >= 8)
	{
		return;
	}
	int index = ((c_havok_box_feature_set *)table)->havok_box_insert_feature_pair(first_body, second_body, (s_havok_box_feature_entry const *)key);
	if (index < 0)
	{
		return;
	}
	s_havok_box_contact_record *contact = &(*contacts)->next_slot();
	int kind = feature->kind;
	if (kind <= 2)
	{
		((c_havok_first_face_contact const *)this)->havok_box_first_face_contact((s_havok_first_face_contact *)contact, (s_havok_first_face_key const *)key, (s_havok_first_face_feature const *)feature);
	}
	else if (kind <= 5)
	{
		((c_havok_second_face_contact const *)this)->havok_box_second_face_contact((s_havok_second_face_contact *)contact, (s_havok_second_face_key const *)key, (s_havok_second_face_feature const *)feature);
	}
	else
	{
		((c_havok_edge_contact_builder const *)this)->havok_box_transform_edge_contact((s_havok_world_edge_contact *)contact, (s_havok_edge_contact_key const *)key, (s_havok_local_edge_contact const *)feature);
	}
	if (table->count > 1)
	{
		s_havok_box_contact_array *list = *contacts;
		__m128 products = _mm_mul_ps(list->data[list->size - 2].normal, contact->normal);
		float dot;
		_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(products, products, 0xaa), _mm_add_ss(_mm_shuffle_ps(products, products, 0x55), products)));
		if (dot <= 0.0f)
		{
			(*contacts)->size--;
			((c_havok_box_contact_manifold *)table)->remove(index, first_body, second_body);
			return;
		}
	}
	unsigned short id = owner->add_contact(first_body, second_body, collision_input, contact);
	table->entries[index].id = id;
	if (id == 0xffff)
	{
		(*contacts)->size--;
		((c_havok_box_contact_manifold *)table)->remove(index, first_body, second_body);
		return;
	}
	key->id = id;
	contact->id = table->entries[index].id;
	if (key->index <= 5)
	{
		table->face_contact_count++;
	}
}

// Tries the corners of the second box around the one in the key against the same face of the first box.
// Flips along the axes in mask (a bit of 0x10, 0x20 or 0x40 for each axis) are left out, so a mask of one
// axis gives the four corners of a face. A corner is added when the manifold does not hold it yet, it is
// inside the first box's bounds, and it is not deeper than limit.
// @retail 0x3061c0
void c_havok_box_contact_generator::havok_box_test_second_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit)
{
	for (int k = 0; k < 7; k++)
	{
		unsigned short const flip = g_havok_box_corner_flip_table[k];
		if ((flip & mask) != 0)
		{
			continue;
		}
		s_havok_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & 0xff0f));
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->entries[i].first == corner.index && table->entries[i].second == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_havok_box_contact_candidate feature;
		((c_havok_second_corner_decoder const *)this)->havok_box_decode_second_corner((s_havok_second_box_corner *)&feature, (s_havok_second_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.first_point, *(__m128 const *)havok_vector_absolute_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, first_bounds)) & 7) != 7)
		{
			continue;
		}
		feature.distance = feature.scale * feature.first_point.m128_f32[feature.kind] - first_extents.m128_f32[feature.kind];
		if (feature.distance >= limit - 1.192092896e-07f)
		{
			havok_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}

// The same for the corners of the first box against a face of the second.
// @retail 0x3062e0
void c_havok_box_contact_generator::havok_box_test_first_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit)
{
	for (int k = 0; k < 7; k++)
	{
		unsigned short const flip = g_havok_box_corner_flip_table[k];
		if ((flip & mask) != 0)
		{
			continue;
		}
		s_havok_box_feature_key corner = key;
		corner.corner_or_edge = (unsigned short)((key.corner_or_edge ^ flip) | (corner.corner_or_edge & 0xff0f));
		for (int i = table->count - 1; i >= 0; i--)
		{
			if (table->entries[i].first == corner.index && table->entries[i].second == corner.corner_or_edge)
			{
				goto next;
			}
		}
		s_havok_box_contact_candidate feature;
		((c_havok_first_corner_decoder const *)this)->havok_box_decode_first_corner((s_havok_first_box_corner *)&feature, (s_havok_first_corner_key const *)&corner);
		__m128 const magnitude = _mm_and_ps(feature.second_point, *(__m128 const *)havok_vector_absolute_mask);
		if ((_mm_movemask_ps(_mm_cmplt_ps(magnitude, second_bounds)) & 7) != 7)
		{
			continue;
		}
		int const axis = feature.kind - 3;
		feature.distance = -(feature.scale * feature.second_point.m128_f32[axis]) - second_extents.m128_f32[axis];
		if (feature.distance >= limit - 1.192092896e-07f)
		{
			havok_box_add_manifold_contact(table, &feature, &corner);
		}
next:;
	}
}
