// @flags /O2 /GL-
// The physics library rebuilds saved box contacts and computes projections for the overlap test.
// physlib_box_refresh_saved_contacts recovers points from the keys in the manifold, the pair's
// list of contacts. Each key names a corner and a face or two edges. physlib_box_project_center_offset
// projects the center offset onto the axes formed by crossing the two boxes' edge directions.
// The corner and feature records below are views of s_physlib_box_contact_candidate. The key records are
// views of s_physlib_box_manifold_entry.
// The face and edge builders read different fields of the same candidate and key.
// They copy separation as a word into the fourth component of the world point.
#include "physlib_matrix_compare.h"
#include "physlib_growable_array.h"
#include "physlib_box_manifold.h"
#include "physlib_box_contact_candidate.h"
#include "sphere_box_contact.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_box_pair_query.h"
#include "physlib_box_corners.h"
#include <xmmintrin.h>

// Both decoders read the full 16-bit key word and shift out the corner.
// Reading flags directly would narrow the load to one byte.
#define k_physlib_box_key_flags_shift 8
// Moves bit 3 of the key's flags byte to the IEEE float sign bit (bit 31).
#define k_physlib_box_face_sign_to_float_shift 28

static __declspec(align(16)) const unsigned long absolute_value_mask[4] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};

// The signs of a box's eight corners. The index is the corner's three bits: a set bit means the negative end
// of the x, y or z axis. A row is 16 bytes, so the corner bits 4 to 6 of a key are the row's offset in bytes.
__declspec(align(16)) const float g_physlib_box_contact_sign_table[k_physlib_box_sign_count][k_physlib_box_sign_lanes] =
	{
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
inline __m128 physlib_box_broadcast_center_offset(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

struct s_physlib_box_vector
{
	__m128 value;

	void set(float x, float y, float z)
	{
		float *components = value.m128_f32;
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

// Projects the center offset onto the cross products of one first-box axis with all three second-box
// axes. The other two axes of the first box are other_axis_0 and other_axis_1. The results are absolute and unnormalized.
// @retail 0x305b30
void c_physlib_edge_axis_projection::physlib_box_project_center_offset(__m128 *out, long other_axis_0, long other_axis_1) const
{
	s_physlib_box_vector row;
	row.set(axes[0].m128_f32[other_axis_0], axes[1].m128_f32[other_axis_0], axes[2].m128_f32[other_axis_0]);
	__m128 const scaled_axis_0 = _mm_mul_ps(physlib_box_broadcast_center_offset(first_frame_center_offset[other_axis_1]), row.value);
	row.set(axes[0].m128_f32[other_axis_1], axes[1].m128_f32[other_axis_1], axes[2].m128_f32[other_axis_1]);
	__m128 const scaled_axis_1 = _mm_mul_ps(physlib_box_broadcast_center_offset(first_frame_center_offset[other_axis_0]), row.value);
	// The first store to out is there to match the original's code. The caller uses the absolute projections left by
	// the second.
	*out = _mm_sub_ps(scaled_axis_0, scaled_axis_1);
	*out = _mm_and_ps(_mm_sub_ps(scaled_axis_0, scaled_axis_1), *(__m128 const *)absolute_value_mask);
}

// The key pairs a corner of the second box with a face of the first. face_axis runs from 0 to 2.
// Bits 4 to 6 of corner select a row of the sign table. Bit 3 of flags records a negative center
// offset along the face axis from the first box to the second.
struct s_physlib_second_corner_key
{
	unsigned short face_axis;
	union
	{
		unsigned short corner_and_face_sign;
		struct
		{
			unsigned char corner;
			unsigned char flags;
		};
	};
};

// The second box's corner in both frames. face_sign is the side of the first box's face, 1 or -1.
// The decoder leaves separation unset. The caller computes it. Only a contact of two edges uses normal.
struct s_physlib_second_box_corner
{
	__m128 first_point;
	s_physlib_box_vector second_point;
	__m128 normal;
	float face_sign;
	long separation;
	unsigned short face_axis;
};

// Finds the corner of the second box that a key names, in the frames of both boxes. The face's side is made
// by moving the key's sign bit into the sign bit of 1.0.
// @retail 0x305bf0
void c_physlib_second_corner_decoder::physlib_box_decode_second_corner(s_physlib_second_box_corner *out, s_physlib_second_corner_key const *key) const
{
	out->face_axis = key->face_axis;
	float face_sign = 1.0f;
	*(long *)&face_sign |= (key->corner_and_face_sign >> k_physlib_box_key_flags_shift) << k_physlib_box_face_sign_to_float_shift;
	out->face_sign = face_sign;
	out->second_point.set_product(half_extents, *(__m128 const *)((char const *)g_physlib_box_contact_sign_table
		+ (key->corner & k_physlib_box_corner_row_offset_mask)));
	place(&out->first_point, &out->second_point.value);
}


struct s_physlib_second_box_transform
{
	__m128 rotation[3];
	__m128 translation;
};

// The same key with its contact id, for the builder below.
struct s_physlib_first_face_key
{
	unsigned short face_axis;
	unsigned short corner_and_face_sign;
	unsigned short id;
};

// The contact of a corner of the second box with a face of the first. The builder reads the corner in the second
// box's frame, the face's side (1 or -1, in face_sign) and separation, a float that is copied as raw bits.
struct s_physlib_first_face_feature
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	long separation;
};

// Builds a world contact from a corner of the second box and a signed face normal of the first. The normal
// points from the second box toward the first, and the separation goes into the point's fourth component.
// @retail 0x305ca0
void c_physlib_first_face_contact::physlib_box_first_face_contact(s_physlib_first_face_contact *out, s_physlib_first_face_key const *key, s_physlib_first_face_feature const *feature) const
{
	int const index = key->face_axis;
	out->id = key->id;
	s_physlib_second_box_transform const *second_transform = transform;
	__m128 const local_point = feature->second_point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(second_transform->rotation[0], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_x)),
		_mm_mul_ps(second_transform->rotation[1], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_y))),
		_mm_add_ps(_mm_mul_ps(second_transform->rotation[2],
		_mm_shuffle_ps(local_point, local_point, k_physlib_splat_z)), second_transform->translation));
	__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
	__m128 const &direction = directions[index];
	out->normal = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, k_physlib_splat_x), direction);
	((long *)&out->point)[s_physlib_closest_hit::k_physlib_hit_distance_lane] = feature->separation;
}


// The key pairs a corner of the first box with a face of the second. face_axis is 3 plus the number of the axis.
struct s_physlib_first_corner_key
{
	unsigned short face_axis;
	union
	{
		unsigned short corner_and_face_sign;
		struct
		{
			unsigned char corner;
			unsigned char flags;
		};
	};
};

// The first box's corner in both frames. face_sign is 1 or -1. The key saves the sign of the offset
// from the first center to the second along the second box's face axis when the key is made.
// The touched face is on the opposite side of the second box.
// The decoder leaves separation unset. The caller computes it. Only a contact of two edges uses normal.
struct s_physlib_first_box_corner
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	long separation;
	unsigned short face_axis;
};

// Finds the corner of the first box that a key names, in the frames of both boxes. The query holds the
// transform from the second box to the first, so the inverse is used here.
// @retail 0x305d40
void c_physlib_first_corner_decoder::physlib_box_decode_first_corner(s_physlib_first_box_corner *out, s_physlib_first_corner_key const *key) const
{
	out->face_axis = key->face_axis;
	float face_sign = 1.0f;
	*(long *)&face_sign |= (key->corner_and_face_sign >> k_physlib_box_key_flags_shift) << k_physlib_box_face_sign_to_float_shift;
	out->face_sign = face_sign;
	out->first_point = _mm_mul_ps(half_extents, *(__m128 const *)((char const *)g_physlib_box_contact_sign_table
		+ (key->corner & k_physlib_box_corner_row_offset_mask)));
	__m128 const offset_from_second = _mm_sub_ps(out->first_point, position);
	__m128 row0 = axes[0];
	__m128 row1 = axes[1];
	__m128 row2 = axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	out->second_point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(offset_from_second, offset_from_second, k_physlib_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(offset_from_second, offset_from_second, k_physlib_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(offset_from_second, offset_from_second, k_physlib_splat_z)));
}


struct s_physlib_first_box_transform
{
	__m128 rotation[3];
	__m128 translation;
};

// The same key with its contact id, for the builder below.
struct s_physlib_second_face_key
{
	unsigned short face_axis;
	unsigned short corner_and_face_sign;
	unsigned short id;
};

// The contact of a corner of the first box with a face of the second. The builder reads the corner in the first
// box's frame, face_sign (1 or -1) and separation, a float that is copied as raw bits. The contact's normal is the
// second box's face axis multiplied by the negative of face_sign.
struct s_physlib_second_face_feature
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	long separation;
};

struct s_physlib_second_face_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

// Builds a world contact from a corner of the first box and a signed face normal of the second. The normal
// again points from the second box toward the first.
// @retail 0x305e10
void c_physlib_second_face_contact::physlib_box_second_face_contact(s_physlib_second_face_contact *out, s_physlib_second_face_key const *key, s_physlib_second_face_feature const *feature) const
{
	int const index = key->face_axis - k_physlib_box_second_face_axis_base;
	out->id = key->id;
	s_physlib_first_box_transform const *first_transform = transform;
	__m128 const local_point = feature->first_point;
	out->point = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(first_transform->rotation[0], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_x)),
		_mm_mul_ps(first_transform->rotation[1], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_y))),
		_mm_add_ps(_mm_mul_ps(first_transform->rotation[2],
		_mm_shuffle_ps(local_point, local_point, k_physlib_splat_z)), first_transform->translation));
	__m128 const normal_sign = _mm_set_ss(-feature->face_sign);
	__m128 const &direction = directions[index];
	out->normal = _mm_mul_ps(_mm_shuffle_ps(normal_sign, normal_sign, k_physlib_splat_x), direction);
	((long *)&out->point)[s_physlib_closest_hit::k_physlib_hit_distance_lane] = feature->separation;
}

// The values of absolute_value_mask once more. physlib_box_refresh_saved_contacts reads this copy.
static __declspec(align(16)) const unsigned long physlib_vector_absolute_mask[4] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};

struct s_physlib_refreshed_box_contact
{
	__m128 point;  // The fourth component holds the signed separation.
	__m128 normal;
	unsigned short id;
};

CHECK_OFFSET(s_physlib_refreshed_box_contact, id, 0x20);
CHECK_SIZE(s_physlib_refreshed_box_contact, 0x30);

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_retained_box_contacts, s_physlib_refreshed_box_contact);

// The output of a collision step starts with a pointer to the list that contacts are added to.
struct s_physlib_box_contact_output
{
	s_physlib_retained_box_contacts *contacts;
};

// Rebuilds each saved contact and adds it to the output if it still passes its test. A corner must lie
// strictly inside the other box's bounds expanded by the contact tolerance. Two edges must pass
// physlib_box_find_edge_contact again.
// If the test fails, the contact's id is released and the last entry takes its place, so i does not advance.
// @retail 0x3072f0
void c_physlib_box_contact_validator::physlib_box_refresh_saved_contacts(c_physlib_box_contact_manifold *manifold)
{
	for (int i = 0; i < manifold->count;)
	{
		s_physlib_box_manifold_entry *entry = &manifold->entries[i];
		unsigned short const face_axis_or_first_edge = entry->face_axis_or_first_edge;
		int const type = face_axis_or_first_edge;
		// First-box face against second-box corner.
		if (type <= k_physlib_box_first_face_axis_last)
		{
			s_physlib_box_contact_candidate feature;
			((c_physlib_second_corner_decoder const *)this)->physlib_box_decode_second_corner(
				(s_physlib_second_box_corner *)&feature, (s_physlib_second_corner_key const *)entry);
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature.first_point, *(__m128 const *)physlib_vector_absolute_mask), first_bounds))
				& k_physlib_vector_xyz_mask) != k_physlib_vector_xyz_mask)
			{
				goto drop;
			}
			int const axis = feature.face_axis_or_first_edge;
			feature.separation = feature.face_sign * feature.first_point.m128_f32[axis] - first_extents.m128_f32[axis];
			s_physlib_refreshed_box_contact *contact = &contact_output->contacts->next_slot();
			((c_physlib_first_face_contact const *)this)->physlib_box_first_face_contact(
				(s_physlib_first_face_contact *)contact, (s_physlib_first_face_key const *)entry,
				(s_physlib_first_face_feature const *)&feature);
			i++;
			continue;
		}
		// Second-box face against first-box corner.
		else if (type <= k_physlib_box_second_face_axis_last)
		{
			s_physlib_box_contact_candidate feature;
			((c_physlib_first_corner_decoder const *)this)->physlib_box_decode_first_corner(
				(s_physlib_first_box_corner *)&feature, (s_physlib_first_corner_key const *)entry);
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature.second_point, *(__m128 const *)physlib_vector_absolute_mask), second_bounds))
				& k_physlib_vector_xyz_mask) != k_physlib_vector_xyz_mask)
			{
				goto drop;
			}
			int const axis = feature.face_axis_or_first_edge - k_physlib_box_second_face_axis_base;
			feature.separation = -(feature.face_sign * feature.second_point.m128_f32[axis]) - second_extents.m128_f32[axis];
			s_physlib_refreshed_box_contact *contact = &contact_output->contacts->next_slot();
			((c_physlib_second_face_contact const *)this)->physlib_box_second_face_contact(
				(s_physlib_second_face_contact *)contact, (s_physlib_second_face_key const *)entry,
				(s_physlib_second_face_feature const *)&feature);
			i++;
			continue;
		}
		// Edge of first box against edge of second box.
		else
		{
			s_physlib_box_contact_candidate feature;
			feature.face_axis_or_first_edge = face_axis_or_first_edge;
			feature.second_edge_key = entry->corner_or_edge;
			if (((c_physlib_box_contact_generator *)this)->physlib_box_find_edge_contact(&feature).value)
			{
				s_physlib_refreshed_box_contact *contact = &contact_output->contacts->next_slot();
				((c_physlib_edge_contact_builder const *)this)->physlib_box_transform_edge_contact(
					(s_physlib_world_edge_contact *)contact, (s_physlib_edge_contact_key const *)entry,
					(s_physlib_local_edge_contact const *)&feature);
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
		if (entry->face_axis_or_first_edge <= k_physlib_box_second_face_axis_last)
		{
			manifold->face_contact_count--;
		}
		contact_manager->release_id(manifold->entries[i].contact_id);
		manifold->remove(i, first_body, second_body);
	}
}
