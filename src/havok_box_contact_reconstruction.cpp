// @flags /O2 /GL-
// Havok (third-party physics library): a box placed by a transform: the
// absolute difference of two of its axes' rows scaled by each other's half
// extent, and one of its corners from a feature key.
#include "havok_box_corners.h"
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

__declspec(align(16)) const float g_havok_box_contact_sign_table[8][4] = {
	{1.0f, 1.0f, 1.0f, 0.0f},
	{-1.0f, 1.0f, 1.0f, 0.0f},
	{1.0f, -1.0f, 1.0f, 0.0f},
	{-1.0f, -1.0f, 1.0f, 0.0f},
	{1.0f, 1.0f, -1.0f, 0.0f},
	{-1.0f, 1.0f, -1.0f, 0.0f},
	{1.0f, -1.0f, -1.0f, 0.0f},
	{-1.0f, -1.0f, -1.0f, 0.0f},
};

// a vector of four copies of a float
inline __m128 havok_box_broadcast_half_extent(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

struct s_havok_box_vector
{
	__m128 value;

	void set(float x, float y, float z)
	{
		float *components = (float *)&value;
		components[0] = x;
		components[1] = y;
		components[2] = z;
		components[3] = 0.0f;
	}

	void set_product(__m128 const &a, __m128 const &b)
	{
		value = _mm_mul_ps(a, b);
	}
};

class c_havok_edge_axis_projection
{
public:
	char unknown0[0x70];
	__m128 axes[3];
	__m128 position;
	float half_extents[4];

	void havok_box_project_center_offset(__m128 *out, long i, long j) const;
};

// |half_extents[j] * row i - half_extents[i] * row j| of the axes
// @retail 0x305b30
void c_havok_edge_axis_projection::havok_box_project_center_offset(__m128 *out, long i, long j) const
{
	s_havok_box_vector row;
	row.set(axes[0].m128_f32[i], axes[1].m128_f32[i], axes[2].m128_f32[i]);
	__m128 const scaled_i = _mm_mul_ps(havok_box_broadcast_half_extent(half_extents[j]), row.value);
	row.set(axes[0].m128_f32[j], axes[1].m128_f32[j], axes[2].m128_f32[j]);
	__m128 const scaled_j = _mm_mul_ps(havok_box_broadcast_half_extent(half_extents[i]), row.value);
	*out = _mm_sub_ps(scaled_i, scaled_j);
	*out = _mm_and_ps(_mm_sub_ps(scaled_i, scaled_j), *(__m128 const *)absolute_value_mask);
}

// a box's corner key: an id, then a word whose low byte's high nibble picks
// the corner and whose high byte's low nibble is kept in the vertex
struct s_havok_second_corner_key
{
	unsigned short id;
	union
	{
		unsigned short word;
		struct
		{
			unsigned char corner;
			unsigned char flags;
		};
	};
};

struct s_havok_second_box_corner
{
	__m128 world;
	s_havok_box_vector local;
	char unknown20[0x10];
	float tagged_one;
	long field_34;
	unsigned short id;
};

class c_havok_second_corner_decoder
{
public:
	char unknown0[0x30];
	__m128 half_extents;
	char unknown40[0x30];
	__m128 axes[3];
	__m128 position;

	void havok_box_decode_second_corner(s_havok_second_box_corner *out, s_havok_second_corner_key const *key) const;

	// a point placed by the transform
	void place(__m128 *out, __m128 const *point) const
	{
		__m128 const p = _mm_load_ps((float const *)point);
		*out = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(axes[0], _mm_shuffle_ps(p, p, 0x00)),
			_mm_mul_ps(axes[1], _mm_shuffle_ps(p, p, 0x55))),
			_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(p, p, 0xaa)), position));
	}
};

// out: the corner the key picks, in the box's frame and placed by its
// transform; 1.0 with the key's high nibble in its top four bits; the id
// @retail 0x305bf0
void c_havok_second_corner_decoder::havok_box_decode_second_corner(s_havok_second_box_corner *out, s_havok_second_corner_key const *key) const
{
	out->id = key->id;
	float tagged = 1.0f;
	*(long *)&tagged |= (key->word >> 8) << 28;
	out->tagged_one = tagged;
	out->local.set_product(half_extents, *(__m128 const *)((char const *)g_havok_box_contact_sign_table + (key->corner & 0xf0)));
	place(&out->world, &out->local.value);
}

// Havok (third-party physics library): a contact from a feature of the
// second object: the feature's point in world space, and the normal made
// from the object's direction for the feature scaled by the reversed
// distance.
#include <xmmintrin.h>

struct s_havok_second_box_transform
{
	__m128 rotation[3];
	__m128 translation;
};

struct s_havok_first_face_key
{
	unsigned short index;
	unsigned short field_2;
	unsigned short id;
};

struct s_havok_first_face_feature
{
	char pad_0[0x10];
	__m128 point;
	char pad_20[0x10];
	float distance;
	long separation;
};

struct s_havok_first_face_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

class c_havok_first_face_contact
{
public:
	char pad_0[0x14];
	__m128 *directions;
	s_havok_second_box_transform *transform;

	void havok_box_first_face_contact(s_havok_first_face_contact *out, s_havok_first_face_key const *key, s_havok_first_face_feature const *feature) const;
};

// Builds a world contact from a corner of the second box and a signed face normal of the first.
// @retail 0x305ca0
void c_havok_first_face_contact::havok_box_first_face_contact(s_havok_first_face_contact *out, s_havok_first_face_key const *key, s_havok_first_face_feature const *feature) const
{
	int const index = key->index;
	out->id = key->id;
	s_havok_second_box_transform const *t = transform;
	__m128 const p = feature->point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(t->rotation[0], _mm_shuffle_ps(p, p, 0)),
		_mm_mul_ps(t->rotation[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_add_ps(_mm_mul_ps(t->rotation[2], _mm_shuffle_ps(p, p, 0xaa)), t->translation));
	__m128 const scalar = _mm_set_ss(-feature->distance);
	__m128 const &direction = directions[index];
	out->normal = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, 0), direction);
	((long *)&out->point)[3] = feature->separation;
}

// Havok (third-party physics library): a corner of one box from a feature
// key, in its own frame and taken into the frame of the other box.
#include "havok_box_corners.h"
#include <xmmintrin.h>

// a box's corner key: an id, then a word whose low byte's high nibble picks
// the corner and whose high byte's low nibble is kept in the vertex
struct s_havok_first_corner_key
{
	unsigned short id;
	union
	{
		unsigned short word;
		struct
		{
			unsigned char corner;
			unsigned char flags;
		};
	};
};

struct s_havok_first_box_corner
{
	__m128 own;
	__m128 other;
	char unknown20[0x10];
	float tagged_one;
	long field_34;
	unsigned short id;
};

class c_havok_first_corner_decoder
{
public:
	char unknown0[0x20];
	__m128 half_extents;
	char unknown30[0x40];
	__m128 axes[3];
	__m128 position;

	void havok_box_decode_first_corner(s_havok_first_box_corner *out, s_havok_first_corner_key const *key) const;
};

// out: the corner the key picks, in the box's frame, and taken into the
// other frame by the inverse of the transform; 1.0 with the key's high nibble
// in its top four bits; the id
// @retail 0x305d40
void c_havok_first_corner_decoder::havok_box_decode_first_corner(s_havok_first_box_corner *out, s_havok_first_corner_key const *key) const
{
	out->id = key->id;
	float tagged = 1.0f;
	*(long *)&tagged |= (key->word >> 8) << 28;
	out->tagged_one = tagged;
	out->own = _mm_mul_ps(half_extents, *(__m128 const *)((char const *)g_havok_box_contact_sign_table + (key->corner & 0xf0)));
	__m128 const d = _mm_sub_ps(out->own, position);
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	out->other = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, 0xaa)));
}

// Havok (third-party physics library): a contact from a feature of the
// first object: the feature's point in world space, and the normal made from
// the other object's direction for the feature (numbered after the first
// three) scaled by the reversed distance.
#include <xmmintrin.h>

struct s_havok_first_box_transform
{
	__m128 rotation[3];
	__m128 translation;
};

struct s_havok_second_face_key
{
	unsigned short index;
	unsigned short field_2;
	unsigned short id;
};

struct s_havok_second_face_feature
{
	__m128 point;
	char pad_10[0x20];
	float distance;
	long separation;
};

struct s_havok_second_face_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

class c_havok_second_face_contact
{
public:
	char pad_0[0x14];
	s_havok_first_box_transform *transform;
	__m128 *directions;

	void havok_box_second_face_contact(s_havok_second_face_contact *out, s_havok_second_face_key const *key, s_havok_second_face_feature const *feature) const;
};

// Builds a world contact from a corner of the first box and a signed face normal of the second.
// @retail 0x305e10
void c_havok_second_face_contact::havok_box_second_face_contact(s_havok_second_face_contact *out, s_havok_second_face_key const *key, s_havok_second_face_feature const *feature) const
{
	int const index = key->index - 3;
	out->id = key->id;
	s_havok_first_box_transform const *t = transform;
	__m128 const p = feature->point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(t->rotation[0], _mm_shuffle_ps(p, p, 0)),
		_mm_mul_ps(t->rotation[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_add_ps(_mm_mul_ps(t->rotation[2], _mm_shuffle_ps(p, p, 0xaa)), t->translation));
	__m128 const scalar = _mm_set_ss(-feature->distance);
	__m128 const &direction = directions[index];
	out->normal = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, 0), direction);
	((long *)&out->point)[3] = feature->separation;
}

// Havok (third-party physics library): bringing a box pair's kept contacts
// up to date: each kept feature (a corner of one box against a face of the
// other, or two edges) is worked out again, and passed on as a contact while
// it still lies within the bounds; otherwise its id goes back to the owner
// and it leaves the manifold.
#include <xmmintrin.h>
#include "havok_growable_array.h"

static __declspec(align(16)) const unsigned long havok_vector_absolute_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

// a manifold of up to eight contacts (0x308180)
class c_havok_box_contact_manifold
{
public:
	char unknown0[0x20];
	s_havok_box_manifold_entry entries[8];
	long face_contact_count;
	int count;
	bool changed;

	void remove(int index, long a, long b);
};

// the closest points of two features, a scale, their distance, and the
// features' keys
struct s_havok_reconstructed_box_feature
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float scale;
	float distance;
	unsigned short kind;
	unsigned short second_edge_key;
};

struct s_havok_box_feature_result
{
	bool value;
};

struct s_havok_second_box_corner;
struct s_havok_second_corner_key;
struct s_havok_first_box_corner;
struct s_havok_first_corner_key;
struct s_havok_first_face_contact;
struct s_havok_first_face_key;
struct s_havok_first_face_feature;
struct s_havok_second_face_contact;
struct s_havok_second_face_key;
struct s_havok_second_face_feature;
struct s_havok_world_edge_contact;
struct s_havok_edge_contact_key;
struct s_havok_local_edge_contact;
struct s_havok_box_contact_candidate;

class c_havok_edge_contact_builder
{
public:
	void havok_box_transform_edge_contact(s_havok_world_edge_contact *out, s_havok_edge_contact_key const *key, s_havok_local_edge_contact const *feature) const;
};

class c_havok_box_contact_generator
{
public:
	s_havok_box_feature_result havok_box_find_edge_contact(s_havok_box_contact_candidate *feature);
};

struct s_havok_refreshed_box_contact
{
	char unknown0[0x30];
};

ELEMENTS_2D91D0_ALIGNED(s_havok_retained_box_contacts, s_havok_refreshed_box_contact);

struct s_havok_box_contact_output
{
	s_havok_retained_box_contacts *contacts;
};

class c_havok_box_contact_owner
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void release_id(unsigned short id) {}
};

// a pair of boxes: their half extents and the bounds a kept feature must
// stay within
class c_havok_box_contact_validator
{
public:
	long first_body;
	long second_body;
	long field_8;
	c_havok_box_contact_owner *owner;
	s_havok_box_contact_output *results;
	char unknown14[0x20 - 0x14];
	__m128 first_extents;
	__m128 second_extents;
	__m128 first_bounds;
	__m128 second_bounds;

	void havok_box_refresh_saved_contacts(c_havok_box_contact_manifold *manifold);
};

// Rebuilds saved contacts, emits those still in range and releases the IDs of discarded contacts.
// @retail 0x3072f0
void c_havok_box_contact_validator::havok_box_refresh_saved_contacts(c_havok_box_contact_manifold *manifold)
{
	for (int i = 0; i < manifold->count;)
	{
		s_havok_box_manifold_entry *entry = &manifold->entries[i];
		unsigned short const kind = entry->first;
		int const type = kind;
		if (type <= 2)
		{
			s_havok_reconstructed_box_feature feature;
			((c_havok_second_corner_decoder const *)this)->havok_box_decode_second_corner((s_havok_second_box_corner *)&feature, (s_havok_second_corner_key const *)entry);
			if ((_mm_movemask_ps(_mm_cmplt_ps(_mm_and_ps(feature.first_point, *(__m128 const *)havok_vector_absolute_mask), first_bounds)) & 7) != 7)
			{
				goto drop;
			}
			int const axis = feature.kind;
			feature.distance = feature.scale * feature.first_point.m128_f32[axis] - first_extents.m128_f32[axis];
			s_havok_refreshed_box_contact *contact = &results->contacts->next_slot();
			((c_havok_first_face_contact const *)this)->havok_box_first_face_contact((s_havok_first_face_contact *)contact, (s_havok_first_face_key const *)entry, (s_havok_first_face_feature const *)&feature);
			i++;
			continue;
		}
		else if (type <= 5)
		{
			s_havok_reconstructed_box_feature feature;
			((c_havok_first_corner_decoder const *)this)->havok_box_decode_first_corner((s_havok_first_box_corner *)&feature, (s_havok_first_corner_key const *)entry);
			if ((_mm_movemask_ps(_mm_cmplt_ps(_mm_and_ps(feature.second_point, *(__m128 const *)havok_vector_absolute_mask), second_bounds)) & 7) != 7)
			{
				goto drop;
			}
			int const axis = feature.kind - 3;
			feature.distance = -(feature.scale * feature.second_point.m128_f32[axis]) - second_extents.m128_f32[axis];
			s_havok_refreshed_box_contact *contact = &results->contacts->next_slot();
			((c_havok_second_face_contact const *)this)->havok_box_second_face_contact((s_havok_second_face_contact *)contact, (s_havok_second_face_key const *)entry, (s_havok_second_face_feature const *)&feature);
			i++;
			continue;
		}
		else
		{
			s_havok_reconstructed_box_feature feature;
			feature.kind = kind;
			feature.second_edge_key = entry->second;
			if (((c_havok_box_contact_generator *)this)->havok_box_find_edge_contact((s_havok_box_contact_candidate *)&feature).value)
			{
				s_havok_refreshed_box_contact *contact = &results->contacts->next_slot();
				((c_havok_edge_contact_builder const *)this)->havok_box_transform_edge_contact((s_havok_world_edge_contact *)contact, (s_havok_edge_contact_key const *)entry, (s_havok_local_edge_contact const *)&feature);
				i++;
				continue;
			}
			else
			{
				goto drop;
			}
		}
	drop:
		if (entry->first <= 5)
		{
			manifold->face_contact_count--;
		}
		owner->release_id(manifold->entries[i].contact_id);
		manifold->remove(i, first_body, second_body);
	}
}
