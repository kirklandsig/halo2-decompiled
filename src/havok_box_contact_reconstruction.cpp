// @flags /O2 /GL-
// Havok (third-party physics library): works out the contacts of a pair of boxes from the short keys that
// name them. A key gives a corner of one box and a face of the other, or two edges. The manifold keeps the
// keys and not the points, so its contacts are built again each time it is brought up to date.
#include "havok_box_corners.h"
#include <xmmintrin.h>

enum
{
	k_havok_box_corner_count = 8,
	k_havok_box_manifold_capacity = 8,
	k_havok_box_first_face_axis_last = 2,
	k_havok_box_second_face_axis_last = 5
};

#define k_havok_box_second_face_axis_base 3
#define k_havok_box_xyz_mask 7
#define k_havok_box_corner_row_offset_mask 0xf0
#define k_havok_box_key_flags_shift 8
// Moves bit 3 of the key's flags byte to the IEEE float sign bit (bit 31).
#define k_havok_box_face_sign_to_float_shift 28

static __declspec(align(16)) const unsigned long absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

// The signs of a box's eight corners. The index is the corner's three bits: a set bit means the negative end
// of the x, y or z axis. A row is 16 bytes, so the corner bits 4 to 6 of a key are the row's offset in bytes.
__declspec(align(16)) const float g_havok_box_contact_sign_table[k_havok_box_corner_count][4] = {
	{1.0f, 1.0f, 1.0f, 0.0f},
	{-1.0f, 1.0f, 1.0f, 0.0f},
	{1.0f, -1.0f, 1.0f, 0.0f},
	{-1.0f, -1.0f, 1.0f, 0.0f},
	{1.0f, 1.0f, -1.0f, 0.0f},
	{-1.0f, 1.0f, -1.0f, 0.0f},
	{1.0f, -1.0f, -1.0f, 0.0f},
	{-1.0f, -1.0f, -1.0f, 0.0f},
};

// Copies a float into all four components of a vector.
inline __m128 havok_box_broadcast_center_offset(float value)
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

	void set_product(__m128 const &first, __m128 const &second)
	{
		value = _mm_mul_ps(first, second);
	}
};

// The second box axes and centre are expressed in the first box frame.
class c_havok_edge_axis_projection
{
public:
	char unknown0[0x70];
	__m128 axes[3];
	__m128 position;
	float first_frame_center_offset[4];

	void havok_box_project_center_offset(__m128 *out, long other_axis_0, long other_axis_1) const;
};

// Projects the centre offset onto the cross products of one first-box axis with all three second-box
// axes. The other two axes of the first box are other_axis_0 and other_axis_1. The results are absolute and unnormalized.
// @retail 0x305b30
void c_havok_edge_axis_projection::havok_box_project_center_offset(__m128 *out, long other_axis_0, long other_axis_1) const
{
	s_havok_box_vector row;
	row.set(axes[0].m128_f32[other_axis_0], axes[1].m128_f32[other_axis_0], axes[2].m128_f32[other_axis_0]);
	__m128 const scaled_axis_0 = _mm_mul_ps(havok_box_broadcast_center_offset(first_frame_center_offset[other_axis_1]), row.value);
	row.set(axes[0].m128_f32[other_axis_1], axes[1].m128_f32[other_axis_1], axes[2].m128_f32[other_axis_1]);
	__m128 const scaled_axis_1 = _mm_mul_ps(havok_box_broadcast_center_offset(first_frame_center_offset[other_axis_0]), row.value);
	// The first store to out is there to match the original's code. The caller uses the absolute projections left by
	// the second.
	*out = _mm_sub_ps(scaled_axis_0, scaled_axis_1);
	*out = _mm_and_ps(_mm_sub_ps(scaled_axis_0, scaled_axis_1), *(__m128 const *)absolute_value_mask);
}

// The key pairs a corner of the second box with a face of the first. The face axis is id (0 to 2).
// Bits 4 to 6 of corner select a row of the sign table. Bit 3 of flags records a negative centre
// offset along the face axis from the first box to the second.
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

// A corner of the second box: world is the corner in the first box's frame, local in the second box's own.
// tagged_one is the face's side, 1 or -1.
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

	// Takes a point from the second box's frame to the first's.
	void place(__m128 *out, __m128 const *point) const
	{
		__m128 const local_point = _mm_load_ps((float const *)point);
		*out = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(axes[0], _mm_shuffle_ps(local_point, local_point, 0x00)),
			_mm_mul_ps(axes[1], _mm_shuffle_ps(local_point, local_point, 0x55))),
			_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(local_point, local_point, 0xaa)), position));
	}
};

// Finds the corner of the second box that a key names, in the frames of both boxes. The face's side is made
// by moving the key's sign bit into the sign bit of 1.0.
// @retail 0x305bf0
void c_havok_second_corner_decoder::havok_box_decode_second_corner(s_havok_second_box_corner *out, s_havok_second_corner_key const *key) const
{
	out->id = key->id;
	float face_sign = 1.0f;
	*(long *)&face_sign |= (key->word >> k_havok_box_key_flags_shift) << k_havok_box_face_sign_to_float_shift;
	out->tagged_one = face_sign;
	out->local.set_product(half_extents, *(__m128 const *)((char const *)g_havok_box_contact_sign_table
		+ (key->corner & k_havok_box_corner_row_offset_mask)));
	place(&out->world, &out->local.value);
}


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

// The corner in the second box's frame, the face's side (1 or -1, in face_sign) and the separation of the
// contact, a float that is copied as raw bits.
struct s_havok_first_face_feature
{
	char pad_0[0x10];
	__m128 point;
	char pad_20[0x10];
	float face_sign;
	long separation;
};

struct s_havok_first_face_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

// The part of a box pair's query with the transforms of the two boxes; directions are the first box's axes in
// the world.
class c_havok_first_face_contact
{
public:
	char pad_0[0x14];
	__m128 *directions;
	s_havok_second_box_transform *transform;

	void havok_box_first_face_contact(s_havok_first_face_contact *out, s_havok_first_face_key const *key, s_havok_first_face_feature const *feature) const;
};

// Builds a world contact from a corner of the second box and a signed face normal of the first. The normal
// points from the second box toward the first, and the separation goes into the point's fourth component.
// @retail 0x305ca0
void c_havok_first_face_contact::havok_box_first_face_contact(s_havok_first_face_contact *out, s_havok_first_face_key const *key, s_havok_first_face_feature const *feature) const
{
	int const index = key->index;
	out->id = key->id;
	s_havok_second_box_transform const *second_transform = transform;
	__m128 const local_point = feature->point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(second_transform->rotation[0], _mm_shuffle_ps(local_point, local_point, 0)),
		_mm_mul_ps(second_transform->rotation[1], _mm_shuffle_ps(local_point, local_point, 0x55))),
		_mm_add_ps(_mm_mul_ps(second_transform->rotation[2], _mm_shuffle_ps(local_point, local_point, 0xaa)),
			second_transform->translation));
	__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
	__m128 const &direction = directions[index];
	out->normal = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, 0), direction);
	((long *)&out->point)[3] = feature->separation;
}


// The key of a corner of the first box on a face of the second. id is 3 plus the face's axis; the rest is as
// in s_havok_second_corner_key.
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

// A corner of the first box: own is the corner in the first box's frame, other in the second box's.
// The sign in tagged_one gives the direction from the first centre to the second along the face axis.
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

// Finds the corner of the first box that a key names, in the frames of both boxes. The query holds the
// transform from the second box to the first, so the inverse is used here.
// @retail 0x305d40
void c_havok_first_corner_decoder::havok_box_decode_first_corner(s_havok_first_box_corner *out, s_havok_first_corner_key const *key) const
{
	out->id = key->id;
	float face_sign = 1.0f;
	*(long *)&face_sign |= (key->word >> k_havok_box_key_flags_shift) << k_havok_box_face_sign_to_float_shift;
	out->tagged_one = face_sign;
	out->own = _mm_mul_ps(half_extents, *(__m128 const *)((char const *)g_havok_box_contact_sign_table
		+ (key->corner & k_havok_box_corner_row_offset_mask)));
	__m128 const offset_from_second = _mm_sub_ps(out->own, position);
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	out->other = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(offset_from_second, offset_from_second, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(offset_from_second, offset_from_second, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(offset_from_second, offset_from_second, 0xaa)));
}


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

// The point is a corner in the first box's frame. The normal is the second box's face axis multiplied
// by the negative of face_sign (1 or -1). The separation is copied as raw bits.
struct s_havok_second_face_feature
{
	__m128 point;
	char pad_10[0x20];
	float face_sign;
	long separation;
};

struct s_havok_second_face_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

// The part of a box pair's query with the transforms of the two boxes; directions are the second box's axes
// in the world.
class c_havok_second_face_contact
{
public:
	char pad_0[0x14];
	s_havok_first_box_transform *transform;
	__m128 *directions;

	void havok_box_second_face_contact(s_havok_second_face_contact *out, s_havok_second_face_key const *key, s_havok_second_face_feature const *feature) const;
};

// Builds a world contact from a corner of the first box and a signed face normal of the second. The normal
// again points from the second box toward the first.
// @retail 0x305e10
void c_havok_second_face_contact::havok_box_second_face_contact(s_havok_second_face_contact *out, s_havok_second_face_key const *key, s_havok_second_face_feature const *feature) const
{
	int const index = key->index - k_havok_box_second_face_axis_base;
	out->id = key->id;
	s_havok_first_box_transform const *first_transform = transform;
	__m128 const local_point = feature->point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->rotation[0], _mm_shuffle_ps(local_point, local_point, 0)),
		_mm_mul_ps(first_transform->rotation[1], _mm_shuffle_ps(local_point, local_point, 0x55))),
		_mm_add_ps(_mm_mul_ps(first_transform->rotation[2], _mm_shuffle_ps(local_point, local_point, 0xaa)),
			first_transform->translation));
	__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
	__m128 const &direction = directions[index];
	out->normal = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, 0), direction);
	((long *)&out->point)[3] = feature->separation;
}

#include "havok_growable_array.h"

static __declspec(align(16)) const unsigned long havok_vector_absolute_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

struct s_havok_box_manifold_entry
{
	unsigned short first;
	unsigned short second;
	unsigned short contact_id;
};

// A manifold of up to eight contacts. face_contact_count is the number of them that are a corner on a face.
class c_havok_box_contact_manifold
{
public:
	char cached_normals[0x20];
	s_havok_box_manifold_entry entries[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;
	bool is_full;

	void remove(int index, long first_body, long second_body);
};

// A contact worked out from its key. For a corner on a face, the points are the corner in the first and the
// second box's frame. The sign in face_sign gives the direction from the first centre to the second along
// the face axis. The axis number in kind is 0 to 2 on the first box or 3 to 5 on the second.
// For two edges, kind and second_edge_key name the edges.
struct s_havok_reconstructed_box_feature
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	float separation;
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

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_retained_box_contacts, s_havok_refreshed_box_contact);

struct s_havok_box_contact_output
{
	s_havok_retained_box_contacts *contacts;
};

// The contact manager, which takes back the ids of contacts that end.
class c_havok_box_contact_owner
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void release_id(unsigned short id) {}
};

// The query of a pair of boxes: their half extents, and the bounds a corner must stay within to be kept (the
// half extents with the contact distance added).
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

// Builds each contact of the manifold again and adds it to the output while it is still in range. Otherwise
// its id is released and the last contact of the manifold takes its place, so i does not advance then.
// @retail 0x3072f0
void c_havok_box_contact_validator::havok_box_refresh_saved_contacts(c_havok_box_contact_manifold *manifold)
{
	for (int i = 0; i < manifold->count;)
	{
		s_havok_box_manifold_entry *entry = &manifold->entries[i];
		unsigned short const kind = entry->first;
		int const type = kind;
		// First-box face against second-box corner.
		if (type <= k_havok_box_first_face_axis_last)
		{
			s_havok_reconstructed_box_feature feature;
			((c_havok_second_corner_decoder const *)this)->havok_box_decode_second_corner(
				(s_havok_second_box_corner *)&feature, (s_havok_second_corner_key const *)entry);
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature.first_point, *(__m128 const *)havok_vector_absolute_mask), first_bounds))
				& k_havok_box_xyz_mask) != k_havok_box_xyz_mask)
			{
				goto drop;
			}
			int const axis = feature.kind;
			feature.separation = feature.face_sign * feature.first_point.m128_f32[axis] - first_extents.m128_f32[axis];
			s_havok_refreshed_box_contact *contact = &results->contacts->next_slot();
			((c_havok_first_face_contact const *)this)->havok_box_first_face_contact(
				(s_havok_first_face_contact *)contact, (s_havok_first_face_key const *)entry,
				(s_havok_first_face_feature const *)&feature);
			i++;
			continue;
		}
		// Second-box face against first-box corner.
		else if (type <= k_havok_box_second_face_axis_last)
		{
			s_havok_reconstructed_box_feature feature;
			((c_havok_first_corner_decoder const *)this)->havok_box_decode_first_corner(
				(s_havok_first_box_corner *)&feature, (s_havok_first_corner_key const *)entry);
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature.second_point, *(__m128 const *)havok_vector_absolute_mask), second_bounds))
				& k_havok_box_xyz_mask) != k_havok_box_xyz_mask)
			{
				goto drop;
			}
			int const axis = feature.kind - k_havok_box_second_face_axis_base;
			feature.separation = -(feature.face_sign * feature.second_point.m128_f32[axis]) - second_extents.m128_f32[axis];
			s_havok_refreshed_box_contact *contact = &results->contacts->next_slot();
			((c_havok_second_face_contact const *)this)->havok_box_second_face_contact(
				(s_havok_second_face_contact *)contact, (s_havok_second_face_key const *)entry,
				(s_havok_second_face_feature const *)&feature);
			i++;
			continue;
		}
		// Edge of first box against edge of second box.
		else
		{
			s_havok_reconstructed_box_feature feature;
			feature.kind = kind;
			feature.second_edge_key = entry->second;
			if (((c_havok_box_contact_generator *)this)->havok_box_find_edge_contact((s_havok_box_contact_candidate *)&feature).value)
			{
				s_havok_refreshed_box_contact *contact = &results->contacts->next_slot();
				((c_havok_edge_contact_builder const *)this)->havok_box_transform_edge_contact(
					(s_havok_world_edge_contact *)contact, (s_havok_edge_contact_key const *)entry,
					(s_havok_local_edge_contact const *)&feature);
				i++;
				continue;
			}
			else
			{
				goto drop;
			}
		}
	drop:
		// Release the contact id and remove the entry; the last entry moves into slot i.
		if (entry->first <= k_havok_box_second_face_axis_last)
		{
			manifold->face_contact_count--;
		}
		owner->release_id(manifold->entries[i].contact_id);
		manifold->remove(i, first_body, second_body);
	}
}
