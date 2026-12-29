/* c_physlib_box_box_query finds one contact or updates the pair's saved contacts.
   The transform, overlap, projection, validation and normal routines use different
   views of the same query. To test overlap alone, first call physlib_box_compute_relative_transform
   to put the second box's axes and the offset between centers in the query. */

#ifndef PHYSLIB_BOX_PAIR_QUERY_H
#define PHYSLIB_BOX_PAIR_QUERY_H

#include "physlib_matrix_compare.h"
#include "physlib_box_manifold_entry.h"
#include <xmmintrin.h>

class c_physlib_box_contact_manifold;
struct s_physlib_transform_agent_side;

// The collector receives a world point on the second box and a normal pointing from the second box
// toward the first. The point's fourth component holds the signed separation.
// physlib_box_find_contact writes the point and normal. Its caller sets both body pointers.
struct s_physlib_box_box_contact
{
	__m128 point;
	__m128 normal;
	s_physlib_transform_agent_side const *first_body;
	s_physlib_transform_agent_side const *second_body;
	char unknown28[0x30 - 0x28];
};
CHECK_SIZE(s_physlib_box_box_contact, 0x30);

// Whether physlib_box_find_contact found a contact, 1 or 0.
class c_physlib_box_contact_found
{
public:
	c_physlib_box_contact_found() {}

	char value;
};

struct s_physlib_box_contact_candidate;
class c_physlib_box_contact_owner;
struct s_physlib_box_contact_output;

// The state of one query about two boxes. The seven long fields are addresses: the two bodies, the collision
// input, the contact manager, the contact output and the two world transforms. Only the update of saved
// contacts needs the input, the manager and the output. The other queries pass 0 for them.
// The half extents already include each box's rounding radius. The overlap test compares
// separation against contact_tolerance. first_bounds and second_bounds are the half extents plus
// contact_tolerance. They serve the corner tests.
class c_physlib_box_box_query
{
public:
	long first_body;
	long second_body;
	long collision_input;
	long contact_manager;
	long contact_output;
	long first_transform;
	long second_transform;
	__m128 first_extents;
	__m128 second_extents;
	__m128 first_bounds;
	__m128 second_bounds;
	float contact_tolerance;
	float minimum_length;  // Minimum length of the cross product used for an edge contact.
	// After alignment padding, the workspace holds the relative transform, both center
	// offsets and the separations along the six face axes and nine edge cross products.
	char query_workspace[0x110 - 0x68];

	c_physlib_box_box_query(long first_body_in, long second_body_in, long collision_input_in,
		long contact_manager_in, long contact_output_in,
		long first_transform_in, __m128 const &first_extents_in,
		long second_transform_in, __m128 const &second_extents_in, float contact_tolerance_in);
	void physlib_box_update_contact_manifold(c_physlib_box_contact_manifold *manifold);
	c_physlib_box_contact_found *physlib_box_find_contact(c_physlib_box_contact_found *found, s_physlib_box_box_contact *contact);
	char physlib_box_compute_contact(s_physlib_box_box_contact *contact);
};

enum
{
	k_physlib_box_pair_axis_count = 3,
	k_physlib_box_pose_column_count = 4
};

// The first three columns give the box's axes and the fourth gives its world position.
struct s_physlib_box_pose
{
	__m128 columns[k_physlib_box_pose_column_count];
};

// A vector in the frame of one of the two boxes.
struct s_physlib_box_frame_vector
{
	__m128 value;
	__forceinline void subtract(s_physlib_box_frame_vector const &other)
	{
		value = _mm_sub_ps(value, other.value);
	}
	__forceinline void set_inverse_rotated(s_physlib_box_pose const *transform, __m128 const *direction)
	{
		__m128 c0 = transform->columns[0];
		__m128 c1 = transform->columns[1];
		__m128 c2 = transform->columns[2];
		__m128 c3 = c2;
		_MM_TRANSPOSE4_PS(c0, c1, c2, c3);
		__m128 const source = *direction;
		__m128 const x = _mm_mul_ps(c0, _mm_shuffle_ps(source, source, k_physlib_splat_x));
		__m128 const y = _mm_mul_ps(c1, _mm_shuffle_ps(source, source, k_physlib_splat_y));
		__m128 const z = _mm_mul_ps(c2, _mm_shuffle_ps(source, source, k_physlib_splat_z));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// In a box pair query, relative places the second box in the first box's frame.
// Both offsets point from the first center to the second, one in each box's frame.
class c_physlib_box_pair_transform
{
public:
	char query_before_transforms[0x14];
	s_physlib_box_pose const *first_transform;
	s_physlib_box_pose const *second_transform;
	char extents_bounds_and_limits[0x54];
	s_physlib_box_frame_vector relative[k_physlib_box_pose_column_count];
	s_physlib_box_frame_vector first_frame_center_offset;
	s_physlib_box_frame_vector second_frame_center_offset;

	void physlib_box_compute_relative_transform();
};

// Whether two boxes overlap. It is a class to match the original's code, which returns it
// through a hidden pointer.
class c_physlib_box_overlap_result
{
public:
	c_physlib_box_overlap_result() {}
	c_physlib_box_overlap_result(bool value_) : value(value_) {}

	char value;
};

// The boxes count as touching if the separation along all fifteen axes is at most contact_tolerance.
// The magnitude of a negative separation gives the depth of overlap along that axis.
// After testing nearly parallel edges, the query stores -1e17 in place of their separation
// to discourage the contact search from choosing that axis.
class c_physlib_box_box_overlap_view
{
public:
	char query_before_first_extents[0x20];
	__m128 first_extents;
	__m128 second_extents;
	char bounds_before_tolerance[0x20];
	float contact_tolerance;
	float minimum_length;
	char padding_before_axes[8];
	// These axes describe the second box in the first box's frame.
	__m128 axes[k_physlib_box_pair_axis_count];
	__m128 position;
	// Both offsets point from the first center to the second, one in each box's frame.
	__m128 first_frame_center_offset;
	__m128 second_frame_center_offset;
	float first_faces[k_physlib_box_pair_axis_count];
	float second_faces[k_physlib_box_pair_axis_count];
	// The second box's axis selects the row and the first box's axis selects the column.
	float edges[k_physlib_box_pair_axis_count][k_physlib_box_pair_axis_count];

	c_physlib_box_overlap_result physlib_box_pair_is_overlapping();
};

// Projects the offset between centers onto the cross products of one axis of the first
// box with all three axes of the second. The second box's axes and center are in the
// first box's frame. other_axis_0 and other_axis_1 name the two remaining axes of the
// first box. The three results are absolute values before normalization.
class c_physlib_edge_axis_projection
{
public:
	char query_before_relative_transform[0x70];
	__m128 axes[k_physlib_box_pair_axis_count];
	__m128 position;
	float first_frame_center_offset[4];

	void physlib_box_project_center_offset(__m128 *out, long other_axis_0, long other_axis_1) const;
};

// Rebuilds the contacts saved in a manifold. Those that still hold go to the output. The others leave the
// manifold, and their IDs go back to the contact manager.
// A corner stays in contact while it lies inside the other box's half extents plus the contact tolerance.
// A pair of edges must pass physlib_box_find_edge_contact again.
class c_physlib_box_contact_validator
{
public:
	long first_body;
	long second_body;
	long collision_input;
	c_physlib_box_contact_owner *contact_manager;
	s_physlib_box_contact_output *contact_output;
	char transforms_before_extents[0x20 - 0x14];
	__m128 first_extents;
	__m128 second_extents;
	__m128 first_bounds;
	__m128 second_bounds;

	void physlib_box_refresh_saved_contacts(c_physlib_box_contact_manifold *manifold);
};

// All three contact builders use this layout. For a face of the first box, the point lies on the
// second box. Otherwise it lies on the first. The normal points from the second box toward the first.
// Both are in world space. The point's fourth component holds the separation.
struct s_physlib_first_face_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

// Tells physlib_box_set_manifold_normal whether the contact is new. The function ignores the flag and chooses the
// same normal either way.
struct s_physlib_new_contact_flag
{
	s_physlib_new_contact_flag(bool value_) : value(value_) {}
	s_physlib_new_contact_flag(s_physlib_new_contact_flag const &other) : value(other.value) {}

	bool value;
};

// Sets the shared normal of a manifold, in the first box's frame, from the feature that the search found.
// The normal points from the second box toward the first. For a face, index points to the first
// word of the key, which selects the axis. The face sign determines its direction.
// For two edges the builder ignores index and copies feature->normal, which the search leaves
// unset for an edge pair already in the manifold.
// The second box's axes in the first box's frame start at +0x70 in the query. axes_by_face starts earlier so
// that the number of a face can index it.
// The first three slots span the expanded bounds and tolerances. Only indices 3 to 5 are axes.
class c_physlib_box_normal_builder
{
public:
	char query_before_bounds[0x40];
	__m128 axes_by_face[k_physlib_box_second_face_axis_last + 1];

	void physlib_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_physlib_box_contact_candidate const *feature, s_physlib_new_contact_flag is_new_contact) const;
};

#endif
