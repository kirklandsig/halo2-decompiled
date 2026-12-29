// @flags /O2 /GL-
// The physics library tests two boxes for overlap and finds their contacts.
// Start with physlib_box_find_contact for one contact or physlib_box_update_contact_manifold
// to update the pair's saved contacts, called the manifold. Both compute the relative
// transform and use physlib_box_pair_is_overlapping to check up to fifteen directions
// of separation. physlib_vector_threshold_mask reports which components exceed a limit.
// A feature is a face and the opposing corner, or an edge from each box.
// The transform, overlap test and contact builders each see the same query through
// the fields they need.
#include "physlib_matrix_compare.h"
#include "physlib_box_manifold.h"
#include "physlib_box_contact_candidate.h"
#include "sphere_box_contact.h"
#include "physlib_box_pair_query.h"
#include "physlib_convex_pair.h"
#include "physlib_closest_hit_collector.h"
#include <xmmintrin.h>

#define k_physlib_box_parallel_inverse_length_limit 999.99994f
#define k_physlib_box_parallel_separation -1e17f

// Sets bits 0, 1 and 2 of the mask when x, y and z of the vector are greater than the threshold.
// @retail 0x305900
void __cdecl physlib_vector_threshold_mask(const __m128 *vector, const float *threshold, int *mask)
{
	__m128 limit = _mm_set_ss(*threshold);
	limit = _mm_shuffle_ps(limit, limit, k_physlib_splat_x);
	*mask = _mm_movemask_ps(_mm_cmpgt_ps(*vector, limit)) & k_physlib_vector_xyz_mask;
}

// Turns the vectors into the transform's frame. The position of the transform is not used.
__forceinline void __cdecl physlib_box_inverse_rotate_vectors(s_physlib_box_pose const *transform, __m128 const *input, __m128 *output, int count)
{
	__m128 c0 = transform->columns[0];
	__m128 c1 = transform->columns[1];
	__m128 c2 = transform->columns[2];
	__m128 c3 = c2;
	_MM_TRANSPOSE4_PS(c0, c1, c2, c3);
	for (; --count >= 0;)
	{
		__m128 const source = *input;
		__m128 const z = _mm_mul_ps(c2, _mm_shuffle_ps(source, source, k_physlib_splat_z));
		__m128 const y = _mm_mul_ps(c1, _mm_shuffle_ps(source, source, k_physlib_splat_y));
		__m128 const x = _mm_mul_ps(c0, _mm_shuffle_ps(source, source, k_physlib_splat_x));
		*output = _mm_add_ps(_mm_add_ps(x, y), z);
		output++;
		input++;
	}
}

// Finds the second box's transform in the first box's frame, and the offset between the two centers in the
// frame of each box. The tests and the contact search of the pair need this first.
// @retail 0x306400
void c_physlib_box_pair_transform::physlib_box_compute_relative_transform()
{
	physlib_box_inverse_rotate_vectors(first_transform, second_transform->columns, &relative[0].value, k_physlib_box_pose_column_count);
	s_physlib_box_frame_vector first_position;
	first_position.set_inverse_rotated(first_transform, &first_transform->columns[3]);
	first_frame_center_offset.value = relative[3].value;
	s_physlib_box_frame_vector const &position = first_position;
	first_frame_center_offset.subtract(position);
	relative[3].value = first_frame_center_offset.value;
	s_physlib_box_frame_vector const &offset = first_frame_center_offset;
	second_frame_center_offset.set_inverse_rotated((s_physlib_box_pose const *)relative, &offset.value);
}

static __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[k_physlib_box_query_lanes] =
{
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};

// A vector set from three floats, with its fourth component cleared. set takes the components in reverse order, to
// match the original's code. The vector stores x, y, z, 0.
struct s_physlib_box_axis_vector
{
	__m128 value;

	void set(float z, float y, float x)
	{
		float *components = value.m128_f32;
		components[0] = x;
		components[1] = y;
		components[2] = z;
		components[3] = 0.0f;
	}
};

// Adds single-precision epsilon to x, y and z before taking reciprocal square roots and clears w.
void __cdecl physlib_vector_inverse_sqrt_xyz(float *vector);
// Uses the first replacement value wherever a component of compare exceeds the first value of limit.
void __cdecl physlib_vector_replace_above_limit(__m128 *vector, const __m128 *replacement, const __m128 *compare, const __m128 *limit);

// Copies the three separations without the unused fourth lane.
__forceinline void physlib_box_overlap_store_xyz(__m128 const *vector, float *out)
{
	out[0] = vector->m128_f32[0];
	out[1] = vector->m128_f32[1];
	out[2] = vector->m128_f32[2];
}

// This view starts at second_extents in c_physlib_box_box_overlap_view.
// Its three named fields are the same fields of that class with the same names.
// first_faces receives the separations along the first box's axes.
// second_frame_center_offset supplies the offset for the next three tests.
// The view is used to match the original's code.
struct s_physlib_box_face_projections
{
	__m128 second_extents;
	char unknown10[0x80];
	__m128 second_frame_center_offset;
	float first_faces[k_physlib_box_pair_axis_count];
};

// Returns true when no axis separates the boxes by more than the tolerance.
// The test uses the three face normals of each box and the nine cross products of their edges.
// Success fills all fifteen entries for contact selection. Nearly parallel edges get a large
// negative value after the separation test. Failure can leave the entries incomplete.
// @retail 0x306580
c_physlib_box_overlap_result c_physlib_box_box_overlap_view::physlib_box_pair_is_overlapping()
{
	// Nearly parallel edges still take part in the separation test. After that test, a reciprocal
	// length above 999.99994 sets the stored separation to -1e17 to discourage choosing that axis.
	__m128 const parallel_limit = _mm_set_ss(k_physlib_box_parallel_inverse_length_limit);
	__m128 const parallel_separation = _mm_set_ss(k_physlib_box_parallel_separation);
	int separated;
	// Take the absolute values of the second box's axes in the first box's frame.
	__m128 const mask = *(__m128 const *)g_physlib_vector_absolute_value_mask;
	__m128 absolute_axes[k_physlib_box_pair_axis_count];
	absolute_axes[0] = _mm_and_ps(axes[0], mask);
	absolute_axes[1] = _mm_and_ps(axes[1], mask);
	absolute_axes[2] = _mm_and_ps(axes[2], mask);

	// Project the second box onto the first box's face normals.
	s_physlib_box_axis_vector first_face_separations;
	{
		__m128 const second = second_extents;
		__m128 const z = _mm_mul_ps(absolute_axes[2], _mm_shuffle_ps(second, second, k_physlib_splat_z));
		__m128 const y = _mm_mul_ps(absolute_axes[1], _mm_shuffle_ps(second, second, k_physlib_splat_y));
		__m128 const x = _mm_mul_ps(absolute_axes[0], _mm_shuffle_ps(second, second, k_physlib_splat_x));
		__m128 const span = _mm_add_ps(_mm_add_ps(_mm_add_ps(x, y), z), first_extents);
		first_face_separations.value = _mm_sub_ps(
			_mm_and_ps(first_frame_center_offset, *(__m128 const *)g_physlib_vector_absolute_value_mask), span);
	}
	float const limit = contact_tolerance;
	physlib_vector_threshold_mask(&first_face_separations.value, &limit, &separated);
	if (separated)
	{
		return c_physlib_box_overlap_result(false);
	}
	s_physlib_box_face_projections *const view = (s_physlib_box_face_projections *)&second_extents;
	view->first_faces[0] = first_face_separations.value.m128_f32[0];
	view->first_faces[1] = first_face_separations.value.m128_f32[1];
	view->first_faces[2] = first_face_separations.value.m128_f32[2];

	// Project the first box onto the second box's face normals.
	{
		s_physlib_box_axis_vector second_face_separations;
		__m128 const transpose_low_01 = _mm_shuffle_ps(absolute_axes[0], absolute_axes[1], k_pair_shuffle_xy_pair);
		__m128 const transpose_high_01 = _mm_shuffle_ps(absolute_axes[0], absolute_axes[1], k_pair_shuffle_zw_pair);
		__m128 const transpose_low_2 = _mm_shuffle_ps(absolute_axes[2], absolute_axes[2], k_pair_shuffle_xy_pair);
		__m128 const transpose_high_2 = _mm_shuffle_ps(absolute_axes[2], absolute_axes[2], k_pair_shuffle_zw_pair);
		__m128 const row_0 = _mm_shuffle_ps(transpose_low_01, transpose_low_2, k_pair_shuffle_even_lanes);
		__m128 const row_1 = _mm_shuffle_ps(transpose_low_01, transpose_low_2, k_pair_shuffle_odd_lanes);
		__m128 const row_2 = _mm_shuffle_ps(transpose_high_01, transpose_high_2, k_pair_shuffle_even_lanes);
		__m128 const first = first_extents;
		__m128 const z = _mm_mul_ps(row_2, _mm_shuffle_ps(first, first, k_physlib_splat_z));
		__m128 const y = _mm_mul_ps(row_1, _mm_shuffle_ps(first, first, k_physlib_splat_y));
		__m128 const x = _mm_mul_ps(row_0, _mm_shuffle_ps(first, first, k_physlib_splat_x));
		__m128 const span = _mm_add_ps(_mm_add_ps(_mm_add_ps(x, y), z), view->second_extents);
		second_face_separations.value = _mm_sub_ps(
			_mm_and_ps(view->second_frame_center_offset, *(__m128 const *)g_physlib_vector_absolute_value_mask), span);
		physlib_vector_threshold_mask(&second_face_separations.value, &limit, &separated);
		if (separated)
		{
			return c_physlib_box_overlap_result(false);
		}
		physlib_box_overlap_store_xyz(&second_face_separations.value, second_faces);
	}

	// Each of the first three lanes belongs to one axis of the second box. Crossing that axis
	// with the first box's x axis gives a vector whose squared length is y squared plus z squared.
	// The same rule applies to the other two axes. The references and the changing order of the
	// sums are there to match the original's code.
	float const &first_extent_x = first_extents.m128_f32[0];
	s_physlib_box_axis_vector squares_x;
	squares_x.set(axes[2].m128_f32[0], axes[1].m128_f32[0], axes[0].m128_f32[0]);
	s_physlib_box_axis_vector squares_y;
	squares_y.set(axes[2].m128_f32[1], axes[1].m128_f32[1], axes[0].m128_f32[1]);
	s_physlib_box_axis_vector squares_z;
	float const &second_extent_z = second_extents.m128_f32[2];
	squares_z.set(axes[2].m128_f32[2], axes[1].m128_f32[2], axes[0].m128_f32[2]);
	float const &second_extent_y = second_extents.m128_f32[1];
	squares_x.value = _mm_mul_ps(squares_x.value, squares_x.value);
	squares_y.value = _mm_mul_ps(squares_y.value, squares_y.value);
	squares_z.value = _mm_mul_ps(squares_z.value, squares_z.value);

	// Cross the first box's x axis with each axis of the second box.
	{
		__m128 edge_separation;
		__m128 inverse_lengths;
		s_physlib_box_axis_vector reach;
		((c_physlib_edge_axis_projection const *)this)->physlib_box_project_center_offset(
			&edge_separation, _physlib_box_axis_y, _physlib_box_axis_z);
		__m128 const sum = _mm_add_ps(squares_z.value, squares_y.value);
		__m128 const &total = sum;

		// x, y and z give the combined reach of both boxes along the three unnormalized cross products.
		float y = absolute_axes[0].m128_f32[0] * second_extent_z
			+ absolute_axes[2].m128_f32[0] * second_extents.m128_f32[0]
			+ absolute_axes[1].m128_f32[1] * first_extents.m128_f32[2]
			+ absolute_axes[1].m128_f32[2] * first_extents.m128_f32[1];
		float z = absolute_axes[1].m128_f32[0] * second_extents.m128_f32[0]
			+ absolute_axes[2].m128_f32[1] * first_extents.m128_f32[2]
			+ absolute_axes[2].m128_f32[2] * first_extents.m128_f32[1]
			+ absolute_axes[0].m128_f32[0] * second_extent_y;
		float x = absolute_axes[0].m128_f32[1] * first_extents.m128_f32[2]
			+ absolute_axes[0].m128_f32[2] * first_extents.m128_f32[1]
			+ absolute_axes[1].m128_f32[0] * second_extent_z
			+ absolute_axes[2].m128_f32[0] * second_extent_y;
		reach.set(z, y, x);
		inverse_lengths = total;
		physlib_vector_inverse_sqrt_xyz(inverse_lengths.m128_f32);
		edge_separation = _mm_mul_ps(inverse_lengths, _mm_sub_ps(edge_separation, reach.value));
		physlib_vector_threshold_mask(&edge_separation, &contact_tolerance, &separated);
		if (separated)
		{
			return c_physlib_box_overlap_result(false);
		}
		physlib_vector_replace_above_limit(&edge_separation, &parallel_separation, &inverse_lengths, &parallel_limit);
		edges[0][0] = edge_separation.m128_f32[0];
		edges[1][0] = edge_separation.m128_f32[1];
		edges[2][0] = edge_separation.m128_f32[2];
	}

	// Cross the first box's y axis with each axis of the second box.
	{
		__m128 edge_separation;
		__m128 inverse_lengths;
		s_physlib_box_axis_vector reach;
		((c_physlib_edge_axis_projection const *)this)->physlib_box_project_center_offset(
			&edge_separation, _physlib_box_axis_z, _physlib_box_axis_x);
		float x = absolute_axes[1].m128_f32[1] * second_extent_z
			+ absolute_axes[0].m128_f32[0] * first_extents.m128_f32[2]
			+ absolute_axes[0].m128_f32[2] * first_extent_x
			+ absolute_axes[2].m128_f32[1] * second_extent_y;
		float y = absolute_axes[0].m128_f32[1] * second_extent_z
			+ absolute_axes[2].m128_f32[1] * second_extents.m128_f32[0]
			+ absolute_axes[1].m128_f32[0] * first_extents.m128_f32[2]
			+ absolute_axes[1].m128_f32[2] * first_extent_x;
		float z = absolute_axes[1].m128_f32[1] * second_extents.m128_f32[0]
			+ absolute_axes[2].m128_f32[0] * first_extents.m128_f32[2]
			+ absolute_axes[0].m128_f32[1] * second_extent_y
			+ absolute_axes[2].m128_f32[2] * first_extent_x;
		reach.set(z, y, x);
		inverse_lengths = _mm_add_ps(squares_z.value, squares_x.value);
		physlib_vector_inverse_sqrt_xyz(inverse_lengths.m128_f32);
		edge_separation = _mm_mul_ps(inverse_lengths, _mm_sub_ps(edge_separation, reach.value));
		physlib_vector_threshold_mask(&edge_separation, &contact_tolerance, &separated);
		if (separated)
		{
			return c_physlib_box_overlap_result(false);
		}
		physlib_vector_replace_above_limit(&edge_separation, &parallel_separation, &inverse_lengths, &parallel_limit);
		edges[0][1] = edge_separation.m128_f32[0];
		edges[1][1] = edge_separation.m128_f32[1];
		edges[2][1] = edge_separation.m128_f32[2];
	}

	// Cross the first box's z axis with each axis of the second box.
	{
		__m128 edge_separation;
		__m128 inverse_lengths;
		s_physlib_box_axis_vector reach;
		((c_physlib_edge_axis_projection const *)this)->physlib_box_project_center_offset(
			&edge_separation, _physlib_box_axis_x, _physlib_box_axis_y);
		float x = absolute_axes[1].m128_f32[2] * second_extent_z
			+ absolute_axes[0].m128_f32[0] * first_extents.m128_f32[1]
			+ absolute_axes[0].m128_f32[1] * first_extent_x
			+ absolute_axes[2].m128_f32[2] * second_extent_y;
		float y = absolute_axes[0].m128_f32[2] * second_extent_z
			+ absolute_axes[2].m128_f32[2] * second_extents.m128_f32[0]
			+ absolute_axes[1].m128_f32[0] * first_extents.m128_f32[1]
			+ absolute_axes[1].m128_f32[1] * first_extent_x;
		float z = absolute_axes[1].m128_f32[2] * second_extents.m128_f32[0]
			+ absolute_axes[2].m128_f32[0] * first_extents.m128_f32[1]
			+ absolute_axes[0].m128_f32[2] * second_extent_y
			+ absolute_axes[2].m128_f32[1] * first_extent_x;
		reach.set(z, y, x);
		inverse_lengths = _mm_add_ps(squares_y.value, squares_x.value);
		physlib_vector_inverse_sqrt_xyz(inverse_lengths.m128_f32);
		edge_separation = _mm_mul_ps(inverse_lengths, _mm_sub_ps(edge_separation, reach.value));
		physlib_vector_threshold_mask(&edge_separation, &contact_tolerance, &separated);
		if (separated)
		{
			return c_physlib_box_overlap_result(false);
		}
		physlib_vector_replace_above_limit(&edge_separation, &parallel_separation, &inverse_lengths, &parallel_limit);
		edges[0][2] = edge_separation.m128_f32[0];
		edges[1][2] = edge_separation.m128_f32[1];
		edges[2][2] = edge_separation.m128_f32[2];
	}
	return c_physlib_box_overlap_result(true);
}

// Returns 1 and writes the world point on the second box and the contact normal on success.
// Failure returns 0 and leaves the contact untouched. The search starts with an empty
// manifold and tries up to eight axes in order of decreasing separation.
// For a face of the second box or a pair of edges, subtracts the signed separation times the normal
// from the point on the first box to get the point on the second.
__forceinline char c_physlib_box_box_query::physlib_box_compute_contact(s_physlib_box_box_contact *contact)
{
	char result = 0;
	long w_component = s_physlib_closest_hit::k_physlib_hit_distance_lane;
	c_physlib_box_contact_manifold manifold;
	s_physlib_box_feature_key key;
	s_physlib_box_contact_candidate feature;
	key.id = 0;
	((c_physlib_box_pair_transform *)this)->physlib_box_compute_relative_transform();
	if (((c_physlib_box_box_overlap_view *)this)->physlib_box_pair_is_overlapping().value)
	{
		if (((c_physlib_box_contact_generator *)this)->physlib_box_select_contact_feature(
			(c_physlib_box_feature_table *)&manifold, &key, &feature) == _physlib_box_contact_feature_new)
		{
			result = 1;
			// All three builders use the same layout. The point's fourth lane holds separation.
			s_physlib_first_face_contact selected_contact;
			int const face_axis_or_first_edge = feature.face_axis_or_first_edge;
			if (face_axis_or_first_edge <= k_physlib_box_first_face_axis_last)
			{
				((c_physlib_first_face_contact *)this)->physlib_box_first_face_contact(
					&selected_contact, (s_physlib_first_face_key const *)&key, (s_physlib_first_face_feature const *)&feature);
			}
			else if (face_axis_or_first_edge <= k_physlib_box_second_face_axis_last)
			{
				((c_physlib_second_face_contact *)this)->physlib_box_second_face_contact(
					(s_physlib_second_face_contact *)&selected_contact, (s_physlib_second_face_key const *)&key,
					(s_physlib_second_face_feature const *)&feature);
			}
			else
			{
				((c_physlib_edge_contact_builder *)this)->physlib_box_transform_edge_contact(
					(s_physlib_world_edge_contact *)&selected_contact, (s_physlib_edge_contact_key const *)&key,
					(s_physlib_local_edge_contact const *)&feature);
			}
			if (key.face_axis_or_first_edge > k_physlib_box_first_face_axis_last)
			{
				float const negated_separation = -selected_contact.point.m128_f32[w_component];
				__m128 separation_offset = _mm_set_ss(negated_separation);
				separation_offset = _mm_shuffle_ps(separation_offset, separation_offset, k_physlib_splat_x);
				selected_contact.point = _mm_add_ps(selected_contact.point, _mm_mul_ps(separation_offset, selected_contact.normal));
			}
			contact->normal = selected_contact.normal;
			contact->point = selected_contact.point;
			contact->point.m128_f32[w_component] = selected_contact.point.m128_f32[w_component];
		}
		else
		{
			return 0;
		}
	}
	return result;
}

// Finds a contact within tolerance and sets found->value to 1 on success or 0 on failure.
// The search tries axes in order of decreasing separation and takes the first contact it finds.
// Failure leaves contact untouched. The function returns found in either case.
// @retail 0x307f90
c_physlib_box_contact_found *c_physlib_box_box_query::physlib_box_find_contact(c_physlib_box_contact_found *found, s_physlib_box_box_contact *contact)
{
	found->value = physlib_box_compute_contact(contact);
	return found;
}

// Updates the pair's saved contacts. It rebuilds those that still touch and drops the others. Then it searches for
// a new contact, unless the manifold is complete and its normal still holds or the boxes fail the overlap test.
// If the normal is stale and the search finds a feature, new or already saved, the normal is set again.
// Contacts that disagree with it are then dropped, but only if the manifold also holds a normal in the
// second box's frame.
// Last, if the feature is new, it tries to add the contact and looks for more on the facing sides.
// @retail 0x3080a0
void c_physlib_box_box_query::physlib_box_update_contact_manifold(c_physlib_box_contact_manifold *manifold)
{
	((c_physlib_box_pair_transform *)this)->physlib_box_compute_relative_transform();
	((c_physlib_box_contact_validator *)this)->physlib_box_refresh_saved_contacts(manifold);
	s_physlib_normal_refresh_result const is_normal_stale =
		((c_physlib_box_normal_test *)this)->physlib_box_is_normal_stale((s_physlib_box_normal_cache *)manifold);
	if (manifold->is_full && !is_normal_stale.value)
	{
		return;
	}
	if (!((c_physlib_box_box_overlap_view *)this)->physlib_box_pair_is_overlapping().value)
	{
		return;
	}
	s_physlib_box_feature_key key;
	s_physlib_box_contact_candidate feature;
	key.id = 0;
	int const feature_result = ((c_physlib_box_contact_generator *)this)->physlib_box_select_contact_feature(
		(c_physlib_box_feature_table *)manifold, &key, &feature);
	if (is_normal_stale.value && feature_result)
	{
		// For an existing edge pair the search skips the distance test, leaving feature.normal unset, as in the original.
		// The builder takes a vector pointer to the four floats of the packed normal.
		((c_physlib_box_normal_builder *)this)->physlib_box_set_manifold_normal(
			(__m128 *)&manifold->normal, &key.face_axis_or_first_edge, &feature,
			s_physlib_new_contact_flag(feature_result == _physlib_box_contact_feature_new));
		if (manifold->has_second_normal)
		{
			((c_physlib_box_manifold_refresher *)this)->physlib_box_prune_misaligned_contacts(manifold);
		}
	}

	// Try to add the new contact, then look for more contacts on the facing sides.
	// This search still runs if insertion fails and the manifold has contacts left.
	if (feature_result == _physlib_box_contact_feature_new)
	{
		((c_physlib_box_contact_generator *)this)->physlib_box_add_manifold_contact((c_physlib_box_feature_table *)manifold, &feature, &key);
		((c_physlib_box_contact_generator *)this)->physlib_box_expand_contact_manifold((c_physlib_box_feature_table *)manifold, key);
	}
}
