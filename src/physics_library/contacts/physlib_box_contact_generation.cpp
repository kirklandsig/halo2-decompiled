// @flags /O2 /GL-
// The physics library finds contacts between two boxes, for the closest-point query and the pair's contact manifold.
// The manifold saves contacts between steps. Each contact joins two features: a face of one box and a corner
// of the other, or an edge of each box.
// Begin at physlib_box_select_contact_feature, the last function, which finds one such pair of features. It has
// fifteen axes to choose from: three face axes of each box and nine cross products of their edges. It tries
// up to eight in order of decreasing separation. Gaps are positive, overlaps negative.
// The overlap test in physlib_box_pair_collision.cpp fills in the separations. It gives nearly parallel edges
// -1e17 so they come late.
// physlib_box_expand_contact_manifold looks for more contacts. physlib_box_update_contact_manifold calls it after
// finding a new pair of features, even if insertion fails. The two functions before it add pairs of edges
// around the touching faces, a step that the game leaves switched off.
#include "physlib_matrix_compare.h"
#include "sphere_box_contact.h"
#include "physlib_box_manifold_entry.h"
#include "physlib_box_contact_candidate.h"
#include "physlib_convex_pair.h"
#include <xmmintrin.h>

enum
{
	k_physlib_box_edge_pair_count = 9,
	k_physlib_box_max_feature_tries = 8,
	k_physlib_box_corner_x_mask = 0x10,
	k_physlib_box_corner_y_mask = 0x20,
	k_physlib_box_corner_z_mask = 0x40
};

#define k_physlib_box_edge_pair_axis_base 6
// Bit 14 (0x4000) marks an edge pair key; 0x400 is added before the 4-bit shift.
#define k_physlib_box_edge_key_flag_shifted 0x400
// Moves a float's sign bit (bit 31) down to bit 11 (0x800).
#define k_physlib_box_face_sign_bit_shift 20
#define k_physlib_box_face_sign_bit_mask 0x800
#define k_physlib_box_edge_distance_scale 0.999f
#define k_physlib_box_face_alignment_cosine 0.98f
#define k_physlib_box_expand_distance_cap 1.0f
#define k_physlib_box_rejected_axis_separation -3.40282347e+38f

// The vector operations use the bits of these four words as a mask for four floats.
static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_mask, k_physlib_float_sign_mask,
	k_physlib_float_sign_mask, k_physlib_float_sign_mask
};
static __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[4] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};

// For each pair of edges (separations 6 to 14), the axis of the first box's edge and of the second's. The
// first table also serves to step from an axis to the next two.
static const long g_physlib_first_box_axis_table[k_physlib_box_edge_pair_count] = {0, 1, 2, 0, 1, 2, 0, 1, 2};
static const long g_physlib_second_box_axis_table[k_physlib_box_edge_pair_count] = {0, 0, 0, 1, 1, 1, 2, 2, 2};

// A scalar view of s_physlib_box_contact_record in physlib_box_contact_insertion.cpp.
// Reading the distance as a separate float keeps the original order of loads.
// Expansion reads the distance from the fourth component of each world point and the normal that follows it.
struct s_physlib_box_contact_separation
{
	float position[3];
	float distance;
	__m128 normal;
	char id_and_padding[0x10];
};

CHECK_SIZE(s_physlib_box_contact_separation, 0x30);
CHECK_OFFSET(s_physlib_box_contact_separation, distance, 0xc);

// Only the data and size at the start of s_physlib_box_contact_array are needed here.
struct s_physlib_box_separation_list
{
	s_physlib_box_contact_separation *data;
	long size;
};

// Whether pairs of edges around two facing faces are tried too. Nothing in the game sets it, so they are not.
bool g_physlib_box_neighbor_edges_enabled;

// Tries to add a new edge pair if its closest points pass the edge contact tests
// and its signed separation is at least 0.999 times minimum_separation.
// @retail 0x3076a0
void c_physlib_box_contact_generator::physlib_box_try_edge_contact(c_physlib_box_feature_table *table, s_physlib_box_feature_key *key, float minimum_separation)
{
	// The feature set compares only the two feature words of each key, ignoring the contact ID.
	if (((c_physlib_box_feature_set *)table)->contains((s_physlib_box_feature_pair const *)key).value)
	{
		return;
	}
	s_physlib_box_contact_candidate feature;
	feature.face_axis_or_first_edge = key->face_axis_or_first_edge;
	feature.second_edge_key = key->corner_or_edge;
	if (!physlib_box_find_edge_contact(&feature).value)
	{
		return;
	}
	if (minimum_separation * k_physlib_box_edge_distance_scale <= feature.separation)
	{
		physlib_box_add_manifold_contact(table, &feature, key);
	}
}

// Returns the axis to flip for a neighboring edge. Zero selects x, one selects y
// and every other input selects z. Written this way to match the original's code.
inline int physlib_box_neighbor_flip_axis(int axis)
{
	if (axis == _physlib_box_axis_x)
	{
		return axis;
	}
	return axis == _physlib_box_axis_y ? _physlib_box_axis_y : _physlib_box_axis_z;
}

// Tries all four pairings of the edges selected by the normal directions and their
// parallel neighbors. Each flip axis tells which coordinate to reverse to reach a neighbor.
// @retail 0x307720
void c_physlib_box_contact_generator::physlib_box_test_neighboring_edges(c_physlib_box_feature_table *table, int first_axis, int second_axis, int first_flip_axis, int second_flip_axis,
	__m128 const *first_direction, __m128 const *second_direction, float minimum_separation)
{
	__m128 first_signs = *first_direction;
	__m128 second_signs = *second_direction;
	first_signs.m128_f32[first_axis] = 1.0f;
	second_signs.m128_f32[second_axis] = 1.0f;
	s_physlib_box_feature_key key;
	key.face_axis_or_first_edge = (unsigned short)((((_mm_movemask_ps(first_signs) & k_physlib_vector_xyz_mask) + k_physlib_box_edge_key_flag_shifted) << k_physlib_box_corner_bit_shift) + first_axis);
	key.id = 0;
	key.corner_or_edge = (unsigned short)(((~_mm_movemask_ps(second_signs) & k_physlib_vector_xyz_mask) << k_physlib_box_corner_bit_shift) + second_axis);
	physlib_box_try_edge_contact(table, &key, minimum_separation);
	unsigned short const first_flip = (unsigned short)(1 << (physlib_box_neighbor_flip_axis(first_flip_axis) + k_physlib_box_corner_bit_shift));
	int const second_flip_index = physlib_box_neighbor_flip_axis(second_flip_axis);
	key.face_axis_or_first_edge ^= first_flip;
	physlib_box_try_edge_contact(table, &key, minimum_separation);
	key.corner_or_edge ^= (unsigned short)(1 << (second_flip_index + k_physlib_box_corner_bit_shift));
	physlib_box_try_edge_contact(table, &key, minimum_separation);
	key.face_axis_or_first_edge ^= first_flip;
	physlib_box_try_edge_contact(table, &key, minimum_separation);
}

// Looks for more contacts where the two boxes lie face to face. It tests the corners of each box's facing
// side against the facing side of the other. It does so only if the pair has a contact and each box has a
// face axis within about 11 degrees of the pair's first contact normal in either direction.
// The absolute dot product must be at least 0.98.
// Four face contacts complete the manifold even with free slots.
// @retail 0x307840
void c_physlib_box_contact_generator::physlib_box_expand_contact_manifold(c_physlib_box_feature_table *table, s_physlib_box_feature_key key)
{
	int const count = table->count;
	if (count < 1)
	{
		return;
	}
	s_physlib_box_separation_list const *contacts = (s_physlib_box_separation_list const *)*this->contacts;
	// The last count entries belong to this pair, including the new contact if insertion succeeded.
	long const first_index = contacts->size - count;
	s_physlib_box_contact_separation const *const pair_contacts = contacts->data + first_index;
	// The contact normal points from the second box to the first. Reverse it in the first
	// box's frame so each local direction points toward the other box.
	s_physlib_box_contact_transform const *const first_frame = first_transform;
	s_physlib_box_contact_transform const *const second_frame = second_transform;
	// The shuffles gather rows of each rotation so the products apply its inverse.
	__m128 const first_x_axis = first_frame->rotation[0];
	__m128 const first_z_axis = first_frame->rotation[2];
	__m128 const first_xy_low = _mm_shuffle_ps(first_x_axis, first_frame->rotation[1], k_pair_shuffle_xy_pair);
	__m128 const first_z_low = _mm_shuffle_ps(first_z_axis, first_z_axis, k_pair_shuffle_xy_pair);
	__m128 const second_x_axis = second_frame->rotation[0];
	__m128 const second_z_axis = second_frame->rotation[2];
	__m128 const second_xy_low = _mm_shuffle_ps(second_x_axis, second_frame->rotation[1], k_pair_shuffle_xy_pair);
	__m128 const second_z_low = _mm_shuffle_ps(second_z_axis, second_z_axis, k_pair_shuffle_xy_pair);
	__m128 const normal = contacts->data[first_index].normal;
	__m128 const normal_z = _mm_shuffle_ps(normal, normal, k_physlib_splat_z);
	__m128 const normal_y = _mm_shuffle_ps(normal, normal, k_physlib_splat_y);
	__m128 const normal_x = _mm_shuffle_ps(normal, normal, k_physlib_splat_x);
	__m128 second_local_normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_shuffle_ps(second_xy_low, second_z_low, k_pair_shuffle_even_lanes), normal_x),
		_mm_mul_ps(_mm_shuffle_ps(second_xy_low, second_z_low, k_pair_shuffle_odd_lanes), normal_y)),
		_mm_mul_ps(_mm_shuffle_ps(
			_mm_shuffle_ps(second_x_axis, second_frame->rotation[1], k_pair_shuffle_zw_pair),
			_mm_shuffle_ps(second_z_axis, second_z_axis, k_pair_shuffle_zw_pair),
			k_pair_shuffle_even_lanes), normal_z));
	__m128 first_local_normal = _mm_xor_ps(_mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_shuffle_ps(first_xy_low, first_z_low, k_pair_shuffle_even_lanes), normal_x),
		_mm_mul_ps(_mm_shuffle_ps(first_xy_low, first_z_low, k_pair_shuffle_odd_lanes), normal_y)),
		_mm_mul_ps(_mm_shuffle_ps(
			_mm_shuffle_ps(first_x_axis, first_frame->rotation[1], k_pair_shuffle_zw_pair),
			_mm_shuffle_ps(first_z_axis, first_z_axis, k_pair_shuffle_zw_pair),
			k_pair_shuffle_even_lanes), normal_z)), *(__m128 const *)g_physlib_vector_sign_mask);
	// Pick the face axis of each box most aligned with the normal and stop if either is too tilted.
	__m128 first_abs_normal = _mm_and_ps(first_local_normal, *(__m128 const *)g_physlib_vector_absolute_value_mask);
	__m128 second_abs_normal = _mm_and_ps(second_local_normal, *(__m128 const *)g_physlib_vector_absolute_value_mask);
	int first_axis;
	int first_fixed_coordinate_mask;
	if (first_abs_normal.m128_f32[0] > first_abs_normal.m128_f32[1])
	{
		first_axis = 0;
		first_fixed_coordinate_mask = k_physlib_box_corner_x_mask;
	}
	else
	{
		first_axis = 1;
		first_fixed_coordinate_mask = k_physlib_box_corner_y_mask;
	}
	if (first_abs_normal.m128_f32[2] > first_abs_normal.m128_f32[first_axis])
	{
		first_axis = 2;
		first_fixed_coordinate_mask = k_physlib_box_corner_z_mask;
	}
	int second_axis;
	int second_fixed_coordinate_mask;
	if (second_abs_normal.m128_f32[0] > second_abs_normal.m128_f32[1])
	{
		second_axis = 0;
		second_fixed_coordinate_mask = k_physlib_box_corner_x_mask;
	}
	else
	{
		second_axis = 1;
		second_fixed_coordinate_mask = k_physlib_box_corner_y_mask;
	}
	if (second_abs_normal.m128_f32[2] > second_abs_normal.m128_f32[second_axis])
	{
		second_axis = 2;
		second_fixed_coordinate_mask = k_physlib_box_corner_z_mask;
	}
	if (first_abs_normal.m128_f32[first_axis] < k_physlib_box_face_alignment_cosine ||
		second_abs_normal.m128_f32[second_axis] < k_physlib_box_face_alignment_cosine)
	{
		return;
	}
	// Each key combines one box's face axis and side with the opposing corner of the other box.
	// The center offset selects the side and the local normal signs select the corner.
	float first_side = first_frame_center_offset[first_axis];
	unsigned long const &first_bits = *(unsigned long const *)&first_side;
	key.corner_or_edge = (unsigned short)(((_mm_movemask_ps(second_local_normal) & k_physlib_vector_xyz_mask) << k_physlib_box_corner_bit_shift) | ((first_bits >> k_physlib_box_face_sign_bit_shift) & k_physlib_box_face_sign_bit_mask));
	float second_side = second_frame_center_offset[second_axis];
	unsigned long const &second_bits = *(unsigned long const *)&second_side;
	s_physlib_box_feature_key second_key;
	second_key.id = 0;
	second_key.corner_or_edge = (unsigned short)(((_mm_movemask_ps(first_local_normal) & k_physlib_vector_xyz_mask) << k_physlib_box_corner_bit_shift) | ((second_bits >> k_physlib_box_face_sign_bit_shift) & k_physlib_box_face_sign_bit_mask));
	key.face_axis_or_first_edge = (unsigned short)first_axis;
	second_key.face_axis_or_first_edge = (unsigned short)(second_axis + k_physlib_box_second_face_axis_base);
	// The corner tests allow one float epsilon below the smallest existing separation, capped at 1.
	float minimum_separation = k_physlib_box_expand_distance_cap;
	for (int i = 0; i < table->count; i++)
	{
		float const contact_distance = pair_contacts[i].distance;
		if (contact_distance < minimum_separation)
		{
			minimum_separation = contact_distance;
		}
	}
	// Test nearby corners on both facing faces; four face contacts complete the manifold.
	physlib_box_test_second_corners(table, key, (unsigned short)second_fixed_coordinate_mask, minimum_separation);
	physlib_box_test_first_corners(table, second_key, (unsigned short)first_fixed_coordinate_mask, minimum_separation);
	if (table->face_contact_count >= k_physlib_box_complete_face_contacts)
	{
		table->full = true;
		return;
	}
	// If enabled, try pairs of edges around the two faces. The last call then tests for completion:
	// with at least three contacts, the manifold is complete if no edge has exactly one contact.
	if (g_physlib_box_neighbor_edges_enabled)
	{
		int const first_edge_0 = g_physlib_first_box_axis_table[first_axis + 1];
		int const first_edge_1 = g_physlib_first_box_axis_table[first_axis + 2];
		int const second_edge_0 = g_physlib_first_box_axis_table[second_axis + 1];
		int const second_edge_1 = g_physlib_first_box_axis_table[second_axis + 2];
		second_local_normal = _mm_xor_ps(second_local_normal, *(__m128 const *)g_physlib_vector_sign_mask);
		physlib_box_test_neighboring_edges(table, first_edge_0, second_edge_0, first_edge_1, second_edge_1, &first_local_normal, &second_local_normal, minimum_separation);
		physlib_box_test_neighboring_edges(table, first_edge_0, second_edge_1, first_edge_1, second_edge_0, &first_local_normal, &second_local_normal, minimum_separation);
		physlib_box_test_neighboring_edges(table, first_edge_1, second_edge_0, first_edge_0, second_edge_1, &first_local_normal, &second_local_normal, minimum_separation);
		physlib_box_test_neighboring_edges(table, first_edge_1, second_edge_1, first_edge_0, second_edge_0, &first_local_normal, &second_local_normal, minimum_separation);
	}
	((c_physlib_box_manifold_completion *)this)->physlib_box_check_manifold_completion((c_physlib_box_coverage_manifold *)table, first_fixed_coordinate_mask, second_fixed_coordinate_mask);
}

// Selects a face and corner or two edges in order of decreasing separation.
// Returns _physlib_box_contact_feature_new, _physlib_box_contact_feature_existing for a pair that the manifold
// already has, or _physlib_box_contact_feature_none after eight failed attempts.
// Only new contacts get a separation. Only new edge pairs get a normal.
// @retail 0x307c40
int c_physlib_box_contact_generator::physlib_box_select_contact_feature(c_physlib_box_feature_table *table, s_physlib_box_feature_key *key, s_physlib_box_contact_candidate *feature)
{
	int tries = k_physlib_box_max_feature_tries;
	for (;;)
	{
		// Pick the separating axis with the largest remaining separation.
		float best_separation = separations[0];
		int best_axis = 0;
		for (int i = 1; i < k_physlib_box_separating_axis_count; i++)
		{
			if (best_separation < separations[i])
			{
				best_separation = separations[i];
				best_axis = i;
			}
		}
		// Each case checks the saved keys directly to match the original's code.
		// Axes 0 to 2: test a face of box 1 against the opposing corner of box 2.
		if (best_axis <= k_physlib_box_first_face_axis_last)
		{
			key->face_axis_or_first_edge = (unsigned short)best_axis;
			((c_physlib_box_face_support const *)this)->physlib_box_first_face_support((s_physlib_box_face_candidate *)feature, best_axis);
			float const face_sign = feature->face_sign;
			unsigned short const corner_key = (unsigned short)(((_mm_movemask_ps(feature->second_point) & k_physlib_vector_xyz_mask) << k_physlib_box_corner_bit_shift) | ((*(unsigned long const *)&face_sign >> k_physlib_box_face_sign_bit_shift) & k_physlib_box_face_sign_bit_mask));
			key->corner_or_edge = corner_key;
			for (int j = table->count - 1; j >= 0; j--)
			{
				if (table->keys[j].face_axis_or_first_edge == key->face_axis_or_first_edge && table->keys[j].corner_or_edge == corner_key)
				{
					return _physlib_box_contact_feature_existing;
				}
			}
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature->first_point, *(__m128 const *)g_physlib_vector_absolute_value_mask),
				first_bounds)) & k_physlib_vector_xyz_mask) == k_physlib_vector_xyz_mask)
			{
				int const axis = feature->face_axis_or_first_edge;
				feature->separation = feature->first_point.m128_f32[axis] * feature->face_sign - first_extents.m128_f32[axis];
				return _physlib_box_contact_feature_new;
			}
		}
		// Axes 3 to 5: test a face of box 2 against the opposing corner of box 1.
		else if (best_axis <= k_physlib_box_second_face_axis_last)
		{
			key->face_axis_or_first_edge = (unsigned short)best_axis;
			((c_physlib_box_face_support const *)this)->physlib_box_second_face_support((s_physlib_box_face_candidate *)feature, best_axis - k_physlib_box_second_face_axis_base);
			float const face_sign = feature->face_sign;
			unsigned short const corner_key = (unsigned short)(((_mm_movemask_ps(feature->first_point) & k_physlib_vector_xyz_mask) << k_physlib_box_corner_bit_shift) | ((*(unsigned long const *)&face_sign >> k_physlib_box_face_sign_bit_shift) & k_physlib_box_face_sign_bit_mask));
			key->corner_or_edge = corner_key;
			for (int j = table->count - 1; j >= 0; j--)
			{
				if (table->keys[j].face_axis_or_first_edge == key->face_axis_or_first_edge && table->keys[j].corner_or_edge == corner_key)
				{
					return _physlib_box_contact_feature_existing;
				}
			}
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature->second_point, *(__m128 const *)g_physlib_vector_absolute_value_mask),
				second_bounds)) & k_physlib_vector_xyz_mask) == k_physlib_vector_xyz_mask)
			{
				int const axis = feature->face_axis_or_first_edge - k_physlib_box_second_face_axis_base;
				feature->separation = -(feature->second_point.m128_f32[axis] * feature->face_sign) - second_extents.m128_f32[axis];
				return _physlib_box_contact_feature_new;
			}
		}
		// Axes 6 to 14 use opposite signs of the oriented cross product to select the edges.
		// Start the first edge at its positive end and the second at its negative end.
		else
		{
			feature->face_axis_or_first_edge = (unsigned short)g_physlib_first_box_axis_table[best_axis - k_physlib_box_edge_pair_axis_base];
			feature->second_edge_key = (unsigned short)g_physlib_second_box_axis_table[best_axis - k_physlib_box_edge_pair_axis_base];
			((c_physlib_box_edge_normals const *)this)->physlib_box_orient_edge_normal((s_physlib_edge_axis_pair *)feature);
			int const second_box_axis = feature->second_edge_key;
			int const first_box_axis = feature->face_axis_or_first_edge;
			__m128 first_normal = feature->first_point;
			__m128 second_normal = feature->second_point;
			first_normal.m128_f32[first_box_axis] = 1.0f;
			second_normal.m128_f32[second_box_axis] = 1.0f;
			key->face_axis_or_first_edge = (unsigned short)((((_mm_movemask_ps(first_normal) & k_physlib_vector_xyz_mask) + k_physlib_box_edge_key_flag_shifted) << k_physlib_box_corner_bit_shift) + first_box_axis);
			key->corner_or_edge = (unsigned short)(((~_mm_movemask_ps(second_normal) & k_physlib_vector_xyz_mask) << k_physlib_box_corner_bit_shift) + second_box_axis);
			feature->face_axis_or_first_edge = key->face_axis_or_first_edge;
			feature->second_edge_key = key->corner_or_edge;
			for (int j = table->count - 1; j >= 0; j--)
			{
				if (table->keys[j].face_axis_or_first_edge == key->face_axis_or_first_edge && table->keys[j].corner_or_edge == key->corner_or_edge)
				{
					return _physlib_box_contact_feature_existing;
				}
			}
			s_physlib_box_feature_result const found = physlib_box_find_edge_contact(feature);
			if (found.is_set())
			{
				return _physlib_box_contact_feature_new;
			}
		}
		// Mark this axis as tried and continue until eight axes have failed.
		separations[best_axis] = k_physlib_box_rejected_axis_separation;
		if (--tries <= 0)
		{
			return _physlib_box_contact_feature_none;
		}
	}
}
