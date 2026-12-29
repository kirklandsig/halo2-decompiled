/* These classes find the places where two boxes touch. Start with c_physlib_box_contact_generator
   at the end of this file for the search. A key identifies the face and corner or pair of
   edges that touch. The two corner decoders recover corners from saved keys. The face and
   edge contact builders turn local points and normals into world contacts.

   All these classes view the same object, the c_physlib_box_box_query in physlib_box_pair_query.h,
   through the fields each step needs. The byte arrays in the smaller views span fields
   of the generator that the step skips. Its padding aligns the vectors to 16 bytes. */

#ifndef PHYSLIB_BOX_CONTACT_CANDIDATE_H
#define PHYSLIB_BOX_CONTACT_CANDIDATE_H

#include "physlib_matrix_compare.h"
#include "physlib_box_manifold_entry.h"
#include "layout_checks.h"
#include "physlib_query_transform.h"
#include <xmmintrin.h>

/* A candidate describes where two boxes might touch. The search fills it and the contact
   builders read it.

   A face contact gives one corner in both frames, the local coordinates of each box.
   face_axis_or_first_edge is the face axis (0 to 2 on the first box, 3 to 5 on the second). For a new
   contact, face_sign is the sign of the center offset from first to second along
   that axis, with zero counting as positive. Saved contacts recover it from the key.

   In the edge search, face_axis_or_first_edge and second_edge_key start as axis numbers and become
   packed keys, the two feature words of s_physlib_box_manifold_entry (physlib_box_manifold_entry.h).
   The point fields hold the axes' cross product in both frames, reversed if it points
   away from the second center. Parallel axes give zero. For each edge the signs of
   the two components perpendicular to its axis select a starting corner, with the
   signs reversed for the second box. The first edge starts at its positive end,
   the second at its negative.
   On success the distance test replaces first_point with the closest point on the first
   edge and sets normal from second to first in the first box's frame. */
struct s_physlib_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	float separation;
	unsigned short face_axis_or_first_edge;
	unsigned short second_edge_key;
};

struct s_physlib_box_face_candidate;
struct s_physlib_edge_axis_pair;

// Selects a corner facing a given face of the other box and gives it in both frames.
// Each component of the face axis in the corner's frame gets a bias of 0.00001
// before its sign selects a side. The bias favors the side nearer the other box's
// center when the component is close to zero. Both center offsets run from the
// first center to the second, one in each box's frame.
// physlib_box_first_face_support takes a face of the first box and selects a corner of the second.
// physlib_box_second_face_support takes a face of the second box and selects a corner of the first.
// axis is 0 to 2 in both. The second function stores axis + 3 in the candidate.
class c_physlib_box_face_support
{
public:
	char query_before_first_extents[0x20];
	__m128 first_extents;
	__m128 second_extents;
	char bounds_and_contact_limits[0x30];
	c_query_transform transform; // Places the second box in the first box's frame.
	__m128 first_frame_center_offset;
	__m128 second_frame_center_offset;

	void physlib_box_first_face_support(s_physlib_box_face_candidate *face, int axis) const;
	void physlib_box_second_face_support(s_physlib_box_face_candidate *face, int axis) const;
};

CHECK_OFFSET(c_physlib_box_face_support, first_extents, 0x20);
CHECK_OFFSET(c_physlib_box_face_support, transform, 0x70);
CHECK_OFFSET(c_physlib_box_face_support, first_frame_center_offset, 0xb0);
CHECK_OFFSET(c_physlib_box_face_support, second_frame_center_offset, 0xc0);
CHECK_SIZE(c_physlib_box_face_support, 0xd0);

// Gives the unnormalized cross product of the edge axes in both frames.
// Reverses it if its dot product with first_frame_center_offset is negative. The
// offset runs from the first center to the second in the first box's frame.
class c_physlib_box_edge_normals
{
public:
	char query_before_relative_transform[0x70];
	__m128 axes[k_physlib_query_axis_count];
	__m128 position;
	__m128 first_frame_center_offset;

	void physlib_box_orient_edge_normal(s_physlib_edge_axis_pair *edge_pair) const;
};

CHECK_OFFSET(c_physlib_box_edge_normals, axes, 0x70);
CHECK_OFFSET(c_physlib_box_edge_normals, first_frame_center_offset, 0xb0);
CHECK_SIZE(c_physlib_box_edge_normals, 0xc0);

struct s_physlib_first_box_corner;
struct s_physlib_first_corner_key;
struct s_physlib_second_box_corner;
struct s_physlib_second_corner_key;

// Each decoder uses its own box's half extents to recover a corner from a saved key.
// Both use the second box's axes and position in the first box's frame.
class c_physlib_first_corner_decoder
{
public:
	char query_before_first_extents[0x20];
	__m128 half_extents;
	char second_extents_bounds_and_limits[0x40];
	__m128 axes[k_physlib_query_axis_count];
	__m128 position;

	void physlib_box_decode_first_corner(s_physlib_first_box_corner *out, s_physlib_first_corner_key const *key) const;
};

CHECK_OFFSET(c_physlib_first_corner_decoder, half_extents, 0x20);
CHECK_OFFSET(c_physlib_first_corner_decoder, axes, 0x70);
CHECK_OFFSET(c_physlib_first_corner_decoder, position, 0xa0);
CHECK_SIZE(c_physlib_first_corner_decoder, 0xb0);

class c_physlib_second_corner_decoder
{
public:
	char query_before_second_extents[0x30];
	__m128 half_extents;
	char bounds_and_contact_limits[0x30];
	__m128 axes[k_physlib_query_axis_count];
	__m128 position;

	void physlib_box_decode_second_corner(s_physlib_second_box_corner *out,
		s_physlib_second_corner_key const *key) const;

	// Takes a point from the second box's frame to the first's.
	void place(__m128 *out, __m128 const *point) const
	{
		// The aligned load takes the address of the vector's first float.
		__m128 const local_point = _mm_load_ps((float const *)point);
		*out = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(axes[0], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_x)),
			_mm_mul_ps(axes[1], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_y))),
			_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_z)), position));
	}
};

CHECK_OFFSET(c_physlib_second_corner_decoder, half_extents, 0x30);
CHECK_OFFSET(c_physlib_second_corner_decoder, axes, 0x70);
CHECK_OFFSET(c_physlib_second_corner_decoder, position, 0xa0);
CHECK_SIZE(c_physlib_second_corner_decoder, 0xb0);

struct s_physlib_second_box_transform;
struct s_physlib_first_face_contact;
struct s_physlib_first_face_key;
struct s_physlib_first_face_feature;

// Builds a world contact from a face of the first box and a corner of the second.
// The first box supplies the normal, which points from the second box toward the first.
// The second box's transform places its corner in the world.
class c_physlib_first_face_contact
{
public:
	char query_before_transforms[0x14];
	__m128 *directions; // The first box's transform. It starts with the axes that its faces point along.
	s_physlib_second_box_transform *transform;

	void physlib_box_first_face_contact(s_physlib_first_face_contact *out, s_physlib_first_face_key const *key, s_physlib_first_face_feature const *feature) const;
};

CHECK_OFFSET(c_physlib_first_face_contact, directions, 0x14);
CHECK_OFFSET(c_physlib_first_face_contact, transform, 0x18);
CHECK_SIZE(c_physlib_first_face_contact, 0x1c);

struct s_physlib_first_box_transform;
struct s_physlib_second_face_contact;
struct s_physlib_second_face_key;
struct s_physlib_second_face_feature;

// Builds a world contact from a face of the second box and a corner of the first.
// The second box supplies the normal, which points from the second box toward the first.
// The first box's transform places its corner in the world.
class c_physlib_second_face_contact
{
public:
	char query_before_transforms[0x14];
	s_physlib_first_box_transform *transform;
	__m128 *directions; // The second box's transform, used in the same way.

	void physlib_box_second_face_contact(s_physlib_second_face_contact *out, s_physlib_second_face_key const *key, s_physlib_second_face_feature const *feature) const;
};

CHECK_OFFSET(c_physlib_second_face_contact, transform, 0x14);
CHECK_OFFSET(c_physlib_second_face_contact, directions, 0x18);
CHECK_SIZE(c_physlib_second_face_contact, 0x1c);

struct s_physlib_world_edge_contact;
struct s_physlib_edge_contact_key;
struct s_physlib_local_edge_contact;

// The first box's transform takes both the point on its edge and the normal into the world.
class c_physlib_edge_contact_builder
{
public:
	char query_before_transforms[0x14];
	c_query_transform *transform;

	void physlib_box_transform_edge_contact(s_physlib_world_edge_contact *out, s_physlib_edge_contact_key const *key, s_physlib_local_edge_contact const *feature) const;
};

CHECK_OFFSET(c_physlib_edge_contact_builder, transform, 0x14);
CHECK_SIZE(c_physlib_edge_contact_builder, 0x18);

// What physlib_box_select_contact_feature found.
enum e_physlib_box_contact_feature_result
{
	_physlib_box_contact_feature_none = 0,
	_physlib_box_contact_feature_existing = 1,
	_physlib_box_contact_feature_new = 2
};

enum { k_physlib_box_separating_axis_count = 15 };

// Where a box is in the world: its three axes and its center.
struct s_physlib_box_contact_transform
{
	__m128 rotation[k_physlib_matrix_columns];
	__m128 translation;
};

class c_physlib_box_contact_allocator;
struct s_physlib_box_contact_array;

// Finds box contacts and can save them in the pair's manifold between steps.
// The manifold stores up to eight pairs of touching features and their contact IDs.
// Each pair identifies a face and the opposite corner or one edge of each box.
// Positive separation means a gap, negative separation an overlap.
// The box pair query supplies the two world transforms and half extents including the rounding radii.
// Adding the contact tolerance to the extents gives the bounds for testing corners.
class c_physlib_box_contact_generator
{
public:
	// The two bodies and the collision input are held as addresses.
	long first_body;
	long second_body;
	long collision_input;
	c_physlib_box_contact_allocator *owner;
	s_physlib_box_contact_array **contacts; // The collision output, which starts with the address of its contact list.
	s_physlib_box_contact_transform const *first_transform;
	s_physlib_box_contact_transform const *second_transform;
	char padding_before_first_extents[0x20 - 0x1c];
	__m128 first_extents;
	__m128 second_extents;
	__m128 first_bounds;
	__m128 second_bounds;
	float contact_tolerance;

	// The cross product of half the first edge and the full second edge must be at least this long.
	// The query sets the limit to 0.01, so both edge lengths affect the test for parallel edges.
	float minimum_length;
	char padding_before_relative_transform[0x70 - 0x68];

	// The second box in the first box's frame, then the offset between centers in each frame.
	__m128 axes[k_physlib_query_axis_count];
	__m128 position;
	float first_frame_center_offset[k_physlib_matrix_lane_count];
	float second_frame_center_offset[k_physlib_matrix_lane_count];

	// The first three axes belong to the first box's faces, the next three to the second's.
	// The last nine are cross products of the boxes' edge directions.
	float separations[k_physlib_box_separating_axis_count];

	// Tries to add a contact to the manifold and output list. Success writes its ID into key.
	// Duplicate features, nearby face contacts and a manifold with eight entries block insertion.
	// The face proximity test starts at output index zero and can include another pair's points.
	// A normal change of 90 degrees or more or a refused ID undoes insertion and clears full.
	void physlib_box_add_manifold_contact(c_physlib_box_feature_table *table, s_physlib_box_contact_candidate const *feature, s_physlib_box_feature_key *key);

	// Returns true if the closest points on the edges in face_axis_or_first_edge and second_edge_key
	// form a contact.
	// Each packed key names an axis and a starting corner. Each point must be more than
	// g_physlib_box_edge_epsilon times its edge length from either end. The cross product
	// must meet minimum_length and separation must be at most contact_tolerance.
	// Success sets first_point, normal and separation and leaves second_point unchanged.
	// Failure returns false and leaves the candidate unchanged.
	s_physlib_box_feature_result physlib_box_find_edge_contact(s_physlib_box_contact_candidate *feature);

	// Tries to add an edge pair absent from the manifold. It must pass the edge contact tests
	// and have a signed separation of at least 0.999 times minimum_separation.
	void physlib_box_try_edge_contact(c_physlib_box_feature_table *table, s_physlib_box_feature_key *key, float minimum_separation);

	// Tries all four pairings of the selected edges and their parallel neighbors.
	// Direction signs select the edges, reversed for the second box. Each flip axis
	// selects the coordinate to reverse for the neighbor.
	void physlib_box_test_neighboring_edges(c_physlib_box_feature_table *table, int first_axis, int second_axis, int first_flip_axis, int second_flip_axis,
		__m128 const *first_direction, __m128 const *second_direction, float minimum_separation);

	// Tests corners of the named box against a face of the other box and tries to add each corner that
	// passes to the manifold and output list. key names the face and one of the corners.
	// Each bit in fixed_coordinate_mask holds one corner coordinate fixed (0x10 for x, 0x20 for y, 0x40 for z).
	// A new corner must lie strictly inside the bounds and have separation at least
	// minimum_separation minus one float epsilon.
	void physlib_box_test_second_corners(c_physlib_box_feature_table *table, s_physlib_box_feature_key key,
		unsigned short fixed_coordinate_mask, float minimum_separation);
	void physlib_box_test_first_corners(c_physlib_box_feature_table *table, s_physlib_box_feature_key key,
		unsigned short fixed_coordinate_mask, float minimum_separation);

	// Looks for more contacts on the facing sides. The pair's contacts must come last
	// in the output. Each box needs a face axis within about 11 degrees of the pair's
	// first contact normal in either direction. Both corner searches use the pair's
	// smallest initial separation, capped at 1, as minimum_separation.
	// After both corner searches, four or more face contacts mark the manifold full and end the search.
	// Otherwise, after optional edge tests, three or more contacts suffice if no edge has exactly one contact.
	void physlib_box_expand_contact_manifold(c_physlib_box_feature_table *table, s_physlib_box_feature_key key);

	// Selects a face and corner or two edges in order of decreasing separation.
	// Returns _physlib_box_contact_feature_new, _physlib_box_contact_feature_existing or, after eight
	// failures, _physlib_box_contact_feature_none.
	// Overwrites rejected separations and leaves the last feature in key without changing its ID.
	// Only new contacts get a separation. Only new edge pairs get a normal.
	// An existing contact has the corner and face_sign or just the edge keys and cross
	// products. The normal builder can still copy the unset normal for a saved edge pair.
	// On failure the last candidate describes a rejected feature.
	int physlib_box_select_contact_feature(c_physlib_box_feature_table *table, s_physlib_box_feature_key *key, s_physlib_box_contact_candidate *feature);
};

CHECK_OFFSET(c_physlib_box_contact_generator, owner, 0xc);
CHECK_OFFSET(c_physlib_box_contact_generator, contacts, 0x10);
CHECK_OFFSET(c_physlib_box_contact_generator, first_transform, 0x14);
CHECK_OFFSET(c_physlib_box_contact_generator, second_transform, 0x18);
CHECK_OFFSET(c_physlib_box_contact_generator, first_extents, 0x20);
CHECK_OFFSET(c_physlib_box_contact_generator, second_extents, 0x30);
CHECK_OFFSET(c_physlib_box_contact_generator, first_bounds, 0x40);
CHECK_OFFSET(c_physlib_box_contact_generator, second_bounds, 0x50);
CHECK_OFFSET(c_physlib_box_contact_generator, contact_tolerance, 0x60);
CHECK_OFFSET(c_physlib_box_contact_generator, minimum_length, 0x64);
CHECK_OFFSET(c_physlib_box_contact_generator, axes, 0x70);
CHECK_OFFSET(c_physlib_box_contact_generator, position, 0xa0);
CHECK_OFFSET(c_physlib_box_contact_generator, first_frame_center_offset, 0xb0);
CHECK_OFFSET(c_physlib_box_contact_generator, second_frame_center_offset, 0xc0);
CHECK_OFFSET(c_physlib_box_contact_generator, separations, 0xd0);
CHECK_SIZE(c_physlib_box_contact_generator, 0x110);

#endif
