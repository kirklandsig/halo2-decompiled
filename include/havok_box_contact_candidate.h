#ifndef HAVOK_BOX_CONTACT_CANDIDATE_H
#define HAVOK_BOX_CONTACT_CANDIDATE_H

#include "havok_matrix_compare.h"
#include "havok_box_manifold_entry.h"
#include "layout_checks.h"
#include "havok_query_transform.h"
#include <xmmintrin.h>

/* A candidate describes where two boxes might touch. Start with
   c_havok_box_contact_generator for the search. The two corner decoders recover
   corners from saved keys. The face and edge contact builders turn local points
   and normals into world contacts. These classes view the same query through
   the fields each step needs. The byte arrays in the smaller views span fields
   of the generator that the step skips. Its padding aligns the vectors to 16 bytes.

   A face contact gives one corner in both frames. kind is the face axis (0 to 2 on the first
   box, 3 to 5 on the second). face_sign points from the first center toward the second.

   For edges, havok_box_select_contact_feature starts with the two axis numbers in
   kind and second_edge_key. The point fields give the direction toward the second
   box in each box's frame. The signs perpendicular to each edge select the edge.
   The search reverses those signs for the second box. It starts the first edge
   at its positive end and the second at its negative end. It replaces both axis
   numbers with packed edge keys.
   For a new edge pair the distance test replaces first_point with the closest point
   on the first edge. It sets normal in the first box's frame, pointing from the
   second box toward the first. second_point keeps its direction. */
struct s_havok_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	float separation;
	unsigned short kind;
	unsigned short second_edge_key;
};

struct s_havok_box_face_candidate;
struct s_havok_edge_axis_pair;

// Selects a corner of one box facing a given face of the other.
// When corners reach equally far or nearly equally far toward the face, a small
// bias favors the corner nearer the other box's center. The two routines give
// that corner in both boxes' frames. Both center offsets run from the first
// center to the second, one in each box's frame.
class c_havok_box_face_support
{
public:
	char query_before_first_extents[0x20];
	__m128 first_extents;
	__m128 second_extents;
	char bounds_and_contact_limits[0x30];
	c_query_transform transform; // Places the second box in the first box's frame.
	__m128 first_frame_center_offset;
	__m128 second_frame_center_offset;

	void havok_box_first_face_support(s_havok_box_face_candidate *face, int axis) const;
	void havok_box_second_face_support(s_havok_box_face_candidate *face, int axis) const;
};

CHECK_OFFSET(c_havok_box_face_support, first_extents, 0x20);
CHECK_OFFSET(c_havok_box_face_support, transform, 0x70);
CHECK_OFFSET(c_havok_box_face_support, first_frame_center_offset, 0xb0);
CHECK_OFFSET(c_havok_box_face_support, second_frame_center_offset, 0xc0);
CHECK_SIZE(c_havok_box_face_support, 0xd0);

// Computes the cross product of the two edge axes and writes it in both boxes' frames.
// The result points toward the second box and need not have unit length.
// direction runs from the first center to the second in the first box's frame.
// Its dot product with the cross product selects the sign of the normal.
class c_havok_box_edge_normals
{
public:
	char query_before_relative_transform[0x70];
	__m128 axes[3];
	__m128 position;
	__m128 direction;

	void havok_box_orient_edge_normal(s_havok_edge_axis_pair *edge_pair) const;
};

CHECK_OFFSET(c_havok_box_edge_normals, axes, 0x70);
CHECK_OFFSET(c_havok_box_edge_normals, direction, 0xb0);
CHECK_SIZE(c_havok_box_edge_normals, 0xc0);

struct s_havok_first_box_corner;
struct s_havok_first_corner_key;
struct s_havok_second_box_corner;
struct s_havok_second_corner_key;

// Each decoder uses its own box's half extents to recover a corner from a saved key.
// Both use the second box's axes and position in the first box's frame.
class c_havok_first_corner_decoder
{
public:
	char query_before_first_extents[0x20];
	__m128 half_extents;
	char second_extents_bounds_and_limits[0x40];
	__m128 axes[3];
	__m128 position;

	void havok_box_decode_first_corner(s_havok_first_box_corner *out, s_havok_first_corner_key const *key) const;
};

CHECK_OFFSET(c_havok_first_corner_decoder, half_extents, 0x20);
CHECK_OFFSET(c_havok_first_corner_decoder, axes, 0x70);
CHECK_OFFSET(c_havok_first_corner_decoder, position, 0xa0);
CHECK_SIZE(c_havok_first_corner_decoder, 0xb0);

class c_havok_second_corner_decoder
{
public:
	char query_before_second_extents[0x30];
	__m128 half_extents;
	char bounds_and_contact_limits[0x30];
	__m128 axes[3];
	__m128 position;

	void havok_box_decode_second_corner(s_havok_second_box_corner *out, s_havok_second_corner_key const *key) const;

	// Takes a point from the second box's frame to the first's.
	void place(__m128 *out, __m128 const *point) const
	{
		__m128 const local_point = _mm_load_ps((float const *)point);
		*out = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(axes[0], _mm_shuffle_ps(local_point, local_point, k_havok_splat_x)),
			_mm_mul_ps(axes[1], _mm_shuffle_ps(local_point, local_point, k_havok_splat_y))),
			_mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(local_point, local_point, k_havok_splat_z)), position));
	}
};

CHECK_OFFSET(c_havok_second_corner_decoder, half_extents, 0x30);
CHECK_OFFSET(c_havok_second_corner_decoder, axes, 0x70);
CHECK_OFFSET(c_havok_second_corner_decoder, position, 0xa0);
CHECK_SIZE(c_havok_second_corner_decoder, 0xb0);

struct s_havok_second_box_transform;
struct s_havok_first_face_contact;
struct s_havok_first_face_key;
struct s_havok_first_face_feature;

// Builds a world contact from a face of the first box and a corner of the second.
// The first box supplies the normal, which points from the second box toward the first.
// The second box's transform places its corner in the world.
class c_havok_first_face_contact
{
public:
	char query_before_transforms[0x14];
	__m128 *directions;
	s_havok_second_box_transform *transform;

	void havok_box_first_face_contact(s_havok_first_face_contact *out, s_havok_first_face_key const *key, s_havok_first_face_feature const *feature) const;
};

CHECK_OFFSET(c_havok_first_face_contact, directions, 0x14);
CHECK_OFFSET(c_havok_first_face_contact, transform, 0x18);
CHECK_SIZE(c_havok_first_face_contact, 0x1c);

struct s_havok_first_box_transform;
struct s_havok_second_face_contact;
struct s_havok_second_face_key;
struct s_havok_second_face_feature;

// Builds a world contact from a face of the second box and a corner of the first.
// The second box supplies the normal, which points from the second box toward the first.
// The first box's transform places its corner in the world.
class c_havok_second_face_contact
{
public:
	char query_before_transforms[0x14];
	s_havok_first_box_transform *transform;
	__m128 *directions;

	void havok_box_second_face_contact(s_havok_second_face_contact *out, s_havok_second_face_key const *key, s_havok_second_face_feature const *feature) const;
};

CHECK_OFFSET(c_havok_second_face_contact, transform, 0x14);
CHECK_OFFSET(c_havok_second_face_contact, directions, 0x18);
CHECK_SIZE(c_havok_second_face_contact, 0x1c);

struct s_havok_world_edge_contact;
struct s_havok_edge_contact_key;
struct s_havok_local_edge_contact;

// The first box's transform takes both the point on its edge and the normal into the world.
class c_havok_edge_contact_builder
{
public:
	char query_before_transforms[0x14];
	c_query_transform *transform;

	void havok_box_transform_edge_contact(s_havok_world_edge_contact *out, s_havok_edge_contact_key const *key, s_havok_local_edge_contact const *feature) const;
};

CHECK_OFFSET(c_havok_edge_contact_builder, transform, 0x14);
CHECK_SIZE(c_havok_edge_contact_builder, 0x18);

enum e_havok_box_contact_feature_result
{
	_havok_box_contact_feature_none = 0,
	_havok_box_contact_feature_existing = 1,
	_havok_box_contact_feature_new = 2
};

enum { k_havok_box_separating_axis_count = 15 };

struct s_havok_box_contact_transform
{
	__m128 rotation[3];
	__m128 translation;
};

class c_havok_box_contact_allocator;
struct s_havok_box_contact_array;

// The box pair query supplies the two world transforms and half extents including the rounding radii.
// Adding the contact tolerance to the extents gives the bounds for testing corners.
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

	// The second box in the first box's frame, then the offset between centres in each frame.
	__m128 axes[3];
	__m128 position;
	float first_frame_center_offset[4];
	float second_frame_center_offset[4];

	// The first three axes belong to the first box's faces, the next three to the second's.
	// The last nine are cross products of the boxes' edge directions.
	float separations[k_havok_box_separating_axis_count];

	void havok_box_add_manifold_contact(c_havok_box_feature_table *table, s_havok_box_contact_candidate const *feature, s_havok_box_feature_key *key);
	// Returns true if the closest points lie inside both edges away from their ends,
	// the cross product meets minimum_length and the separation is at most contact_tolerance.
	// On success, writes first_point, normal and separation. Leaves second_point unchanged.
	s_havok_box_feature_result havok_box_find_edge_contact(s_havok_box_contact_candidate *feature);
	void havok_box_try_edge_contact(c_havok_box_feature_table *table, s_havok_box_feature_key *key, float distance);
	void havok_box_test_neighboring_edges(c_havok_box_feature_table *table, int first_axis, int second_axis, int first_flip_axis, int second_flip_axis,
		__m128 const *first_direction, __m128 const *second_direction, float distance);
	// Tests corners of the named box against a face of the other box.
	// Each bit in fixed_coordinate_mask holds one corner coordinate fixed (0x10 for x, 0x20 for y, 0x40 for z).
	// A new corner must lie strictly inside the bounds and have separation at least
	// minimum_separation minus one float epsilon.
	void havok_box_test_second_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key,
		unsigned short fixed_coordinate_mask, float minimum_separation);
	void havok_box_test_first_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key,
		unsigned short fixed_coordinate_mask, float minimum_separation);
	void havok_box_expand_contact_manifold(c_havok_box_feature_table *table, s_havok_box_feature_key key);

	// Selects a face and corner or two edges and writes both feature words of the key.
	// Tries axes in order of decreasing separation. Returns 2 for a new contact or 1 for
	// an existing contact. After eight failed attempts it returns 0 without trying the remaining axes.
	// The search leaves key->id unchanged even when it finds an existing contact.
	// An existing contact leaves separation unset. An existing edge pair also leaves normal unset.
	int havok_box_select_contact_feature(c_havok_box_feature_table *table, s_havok_box_feature_key *key, s_havok_box_contact_candidate *feature);
};

CHECK_OFFSET(c_havok_box_contact_generator, owner, 0xc);
CHECK_OFFSET(c_havok_box_contact_generator, contacts, 0x10);
CHECK_OFFSET(c_havok_box_contact_generator, first_transform, 0x14);
CHECK_OFFSET(c_havok_box_contact_generator, second_transform, 0x18);
CHECK_OFFSET(c_havok_box_contact_generator, first_extents, 0x20);
CHECK_OFFSET(c_havok_box_contact_generator, second_extents, 0x30);
CHECK_OFFSET(c_havok_box_contact_generator, first_bounds, 0x40);
CHECK_OFFSET(c_havok_box_contact_generator, second_bounds, 0x50);
CHECK_OFFSET(c_havok_box_contact_generator, contact_tolerance, 0x60);
CHECK_OFFSET(c_havok_box_contact_generator, minimum_length, 0x64);
CHECK_OFFSET(c_havok_box_contact_generator, axes, 0x70);
CHECK_OFFSET(c_havok_box_contact_generator, position, 0xa0);
CHECK_OFFSET(c_havok_box_contact_generator, first_frame_center_offset, 0xb0);
CHECK_OFFSET(c_havok_box_contact_generator, second_frame_center_offset, 0xc0);
CHECK_OFFSET(c_havok_box_contact_generator, separations, 0xd0);
CHECK_SIZE(c_havok_box_contact_generator, 0x110);

#endif
