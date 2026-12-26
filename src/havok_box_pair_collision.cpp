// @flags /O2 /GL-
// Havok (third-party physics library): the collision query of two boxes. It finds how the boxes lie to each
// other, tests whether any of fifteen axes separates them, and then either finds one contact or keeps the
// manifold of the pair's contacts up to date.
#include <xmmintrin.h>

#define k_havok_vector_xyz_mask 7

enum
{
	k_havok_box_axis_count = 3,
	k_havok_box_pose_column_count = 4,
	k_havok_vector_lane_count = 4,
	k_havok_box_first_face_last_index = 2,
	k_havok_box_second_face_last_index = 5
};

enum e_havok_box_axis
{
	_havok_box_axis_x = 0,
	_havok_box_axis_y = 1,
	_havok_box_axis_z = 2
};

enum e_havok_box_feature_result
{
	_havok_box_feature_none = 0,
	_havok_box_feature_existing = 1,
	_havok_box_feature_new = 2
};

// Sets bits 0, 1 and 2 of the mask when x, y and z of the vector are greater than the threshold.
// @retail 0x305900
void __cdecl havok_vector_threshold_mask(const __m128 *vector, const float *threshold, int *mask)
{
	__m128 limit = _mm_set_ss(*threshold);
	limit = _mm_shuffle_ps(limit, limit, 0);
	*mask = _mm_movemask_ps(_mm_cmpgt_ps(*vector, limit)) & k_havok_vector_xyz_mask;
}

// The first three columns give the box's axes and the fourth gives its world position.
struct s_havok_box_pose
{
	__m128 columns[k_havok_box_pose_column_count];
};

// Turns the vectors into the transform's frame. The position of the transform is not used.
__forceinline void __cdecl havok_box_inverse_rotate_vectors(s_havok_box_pose const *transform, __m128 const *input, __m128 *output, int count)
{
	__m128 c0 = transform->columns[0];
	__m128 c1 = transform->columns[1];
	__m128 c2 = transform->columns[2];
	__m128 c3 = c2;
	_MM_TRANSPOSE4_PS(c0, c1, c2, c3);
	for (; --count >= 0;)
	{
		__m128 const source = *input;
		__m128 const z = _mm_mul_ps(c2, _mm_shuffle_ps(source, source, 0xaa));
		__m128 const y = _mm_mul_ps(c1, _mm_shuffle_ps(source, source, 0x55));
		__m128 const x = _mm_mul_ps(c0, _mm_shuffle_ps(source, source, 0x00));
		*output = _mm_add_ps(_mm_add_ps(x, y), z);
		output++;
		input++;
	}
}

struct s_havok_box_frame_vector
{
	__m128 value;
	__forceinline void subtract(s_havok_box_frame_vector const &other)
	{
		value = _mm_sub_ps(value, other.value);
	}
	__forceinline void set_inverse_rotated(s_havok_box_pose const *transform, __m128 const *direction)
	{
		__m128 c0 = transform->columns[0];
		__m128 c1 = transform->columns[1];
		__m128 c2 = transform->columns[2];
		__m128 c3 = c2;
		_MM_TRANSPOSE4_PS(c0, c1, c2, c3);
		__m128 const source = *direction;
		__m128 const x = _mm_mul_ps(c0, _mm_shuffle_ps(source, source, 0x00));
		__m128 const y = _mm_mul_ps(c1, _mm_shuffle_ps(source, source, 0x55));
		__m128 const z = _mm_mul_ps(c2, _mm_shuffle_ps(source, source, 0xaa));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// The part of the query with the transforms. relative places the second box in the first box's frame. The
// offset from the first box's centre to the second's is first_frame_center_offset in the first box's frame and
// second_frame_center_offset in the second's.
class c_havok_box_pair_transform
{
public:
	char unknown0[0x14];
	s_havok_box_pose const *first_transform;
	s_havok_box_pose const *second_transform;
	char unknown1c[0x54];
	s_havok_box_frame_vector relative[k_havok_box_pose_column_count];
	s_havok_box_frame_vector first_frame_center_offset;
	s_havok_box_frame_vector second_frame_center_offset;

	void havok_box_compute_relative_transform();
};

// Finds the second box's transform in the first box's frame, and the offset between the two centres in the
// frame of each box. The tests and the contact search of the pair need this first.
// @retail 0x306400
void c_havok_box_pair_transform::havok_box_compute_relative_transform()
{
	havok_box_inverse_rotate_vectors(first_transform, second_transform->columns, &relative[0].value, k_havok_box_pose_column_count);
	s_havok_box_frame_vector first_position;
	first_position.set_inverse_rotated(first_transform, &first_transform->columns[3]);
	first_frame_center_offset.value = relative[3].value;
	s_havok_box_frame_vector const &position = first_position;
	first_frame_center_offset.subtract(position);
	relative[3].value = first_frame_center_offset.value;
	s_havok_box_frame_vector const &offset = first_frame_center_offset;
	second_frame_center_offset.set_inverse_rotated((s_havok_box_pose const *)relative, &offset.value);
}

static __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[k_havok_vector_lane_count] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

// Whether two boxes overlap. It is a class to match the original's code, which returns it
// through a hidden pointer.
class c_havok_box_overlap_result
{
public:
	c_havok_box_overlap_result() {}
	c_havok_box_overlap_result(bool value_) : value(value_) {}

	char value;
};

// A vector set from three floats, with its fourth component cleared. set takes the components in reverse order, to
// match the original's code. The vector stores x, y, z, 0.
struct s_havok_box_axis_vector
{
	__m128 value;

	void set(float z, float y, float x)
	{
		float *components = (float *)&value;
		components[0] = x;
		components[1] = y;
		components[2] = z;
		components[3] = 0.0f;
	}
};

// Adds single-precision epsilon to x, y and z before taking reciprocal square roots and clears w.
void __cdecl havok_vector_inverse_sqrt_xyz(float *vector);
// Uses the first replacement value wherever a component of compare exceeds the first value of limit.
void __cdecl havok_vector_replace_above_limit(__m128 *vector, const __m128 *replacement, const __m128 *compare, const __m128 *limit);

// Projects the offset between the centres on the cross products of one axis of the first box with each axis
// of the second, as absolute values. i and j are the other two axes of the first box.
class c_havok_edge_axis_projection
{
public:
	void havok_box_project_center_offset(__m128 *out, long i, long j) const;
};

__forceinline void havok_box_overlap_store_xyz(__m128 const *vector, float *out)
{
	out[0] = vector->m128_f32[0];
	out[1] = vector->m128_f32[1];
	out[2] = vector->m128_f32[2];
}

// The part of the query that tests for overlap: the half extents of both boxes, the distance within which
// they still count as touching (tolerance), and how far apart they are along each of the fifteen axes that
// can separate them. A negative separation is the depth by which they overlap along the axis.
class c_havok_box_box_overlap_view
{
public:
	char unknown0[0x20];
	__m128 first_extents;
	__m128 second_extents;
	char unknown40[0x20];
	float tolerance;
	char unknown64[0xc];
	// These axes describe the second box in the first box's frame.
	__m128 axes[k_havok_box_axis_count];
	__m128 unknowna0;
	// Both offsets point from the first centre to the second, one in each box's frame.
	__m128 first_frame_center_offset;
	__m128 second_frame_center_offset;
	float first_faces[k_havok_box_axis_count];
	float second_faces[k_havok_box_axis_count];
	// The second box's axis selects the row and the first box's axis selects the column.
	float edges[k_havok_box_axis_count][k_havok_box_axis_count];

	c_havok_box_overlap_result havok_box_pair_is_overlapping();
};

// This view starts at second_extents in the same query. Its first_faces receives the separations
// along the first box's axes, and its second_frame_center_offset is used for the next three tests.
// It is used to match the original's code.
struct s_havok_box_face_projections
{
	__m128 second_extents;
	char unknown10[0x80];
	__m128 second_frame_center_offset;
	float first_faces[k_havok_box_axis_count];
};

// Returns true when no axis separates the boxes by more than the tolerance, and stores the separation along
// each axis for the choice of a contact. The axes are the three face normals of each box and the nine cross
// products of their edges.
// @retail 0x306580
c_havok_box_overlap_result c_havok_box_box_overlap_view::havok_box_pair_is_overlapping()
{
	// Nearly parallel edges still take part in the separation test. After that test, a reciprocal
	// length above 999.99994 sets the stored separation to -1e17 to discourage choosing that axis.
	__m128 const parallel_limit = _mm_set_ss(999.99994f);
	__m128 const parallel_separation = _mm_set_ss(-1e17f);
	int separated;
	// Take the absolute values of the second box's axes in the first box's frame.
	__m128 const mask = *(__m128 const *)g_havok_vector_absolute_value_mask;
	__m128 absolute_axes[k_havok_box_axis_count];
	absolute_axes[0] = _mm_and_ps(axes[0], mask);
	absolute_axes[1] = _mm_and_ps(axes[1], mask);
	absolute_axes[2] = _mm_and_ps(axes[2], mask);

	// Project the second box onto the first box's face normals.
	s_havok_box_axis_vector first_reach;
	{
		__m128 const second = second_extents;
		__m128 const z = _mm_mul_ps(absolute_axes[2], _mm_shuffle_ps(second, second, 0xaa));
		__m128 const y = _mm_mul_ps(absolute_axes[1], _mm_shuffle_ps(second, second, 0x55));
		__m128 const x = _mm_mul_ps(absolute_axes[0], _mm_shuffle_ps(second, second, 0x00));
		__m128 const span = _mm_add_ps(_mm_add_ps(_mm_add_ps(x, y), z), first_extents);
		first_reach.value = _mm_sub_ps(
			_mm_and_ps(first_frame_center_offset, *(__m128 const *)g_havok_vector_absolute_value_mask), span);
	}
	float const limit = tolerance;
	havok_vector_threshold_mask(&first_reach.value, &limit, &separated);
	if (separated)
	{
		return c_havok_box_overlap_result(false);
	}
	s_havok_box_face_projections *const view = (s_havok_box_face_projections *)&second_extents;
	view->first_faces[0] = first_reach.value.m128_f32[0];
	view->first_faces[1] = first_reach.value.m128_f32[1];
	view->first_faces[2] = first_reach.value.m128_f32[2];

	// Project the first box onto the second box's face normals.
	{
		s_havok_box_axis_vector reach;
		__m128 const transpose_low_01 = _mm_shuffle_ps(absolute_axes[0], absolute_axes[1], 0x44);
		__m128 const transpose_high_01 = _mm_shuffle_ps(absolute_axes[0], absolute_axes[1], 0xee);
		__m128 const transpose_low_2 = _mm_shuffle_ps(absolute_axes[2], absolute_axes[2], 0x44);
		__m128 const transpose_high_2 = _mm_shuffle_ps(absolute_axes[2], absolute_axes[2], 0xee);
		__m128 const row_0 = _mm_shuffle_ps(transpose_low_01, transpose_low_2, 0x88);
		__m128 const row_1 = _mm_shuffle_ps(transpose_low_01, transpose_low_2, 0xdd);
		__m128 const row_2 = _mm_shuffle_ps(transpose_high_01, transpose_high_2, 0x88);
		__m128 const first = first_extents;
		__m128 const z = _mm_mul_ps(row_2, _mm_shuffle_ps(first, first, 0xaa));
		__m128 const y = _mm_mul_ps(row_1, _mm_shuffle_ps(first, first, 0x55));
		__m128 const x = _mm_mul_ps(row_0, _mm_shuffle_ps(first, first, 0x00));
		__m128 const span = _mm_add_ps(_mm_add_ps(_mm_add_ps(x, y), z), view->second_extents);
		reach.value = _mm_sub_ps(
			_mm_and_ps(view->second_frame_center_offset, *(__m128 const *)g_havok_vector_absolute_value_mask), span);
		havok_vector_threshold_mask(&reach.value, &limit, &separated);
		if (separated)
		{
			return c_havok_box_overlap_result(false);
		}
		havok_box_overlap_store_xyz(&reach.value, second_faces);
	}

	// Each lane belongs to one axis of the second box. For a cross product with the first box's x axis, its squared
	// length is the sum of the squared y and z components, and likewise for y and z. The references and the changing
	// order of the sums are there to match the original's code.
	float const &first_extent_x = first_extents.m128_f32[0];
	s_havok_box_axis_vector squares_x;
	squares_x.set(axes[2].m128_f32[0], axes[1].m128_f32[0], axes[0].m128_f32[0]);
	s_havok_box_axis_vector squares_y;
	squares_y.set(axes[2].m128_f32[1], axes[1].m128_f32[1], axes[0].m128_f32[1]);
	s_havok_box_axis_vector squares_z;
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
		s_havok_box_axis_vector reach;
		((c_havok_edge_axis_projection const *)this)->havok_box_project_center_offset(
			&edge_separation, _havok_box_axis_y, _havok_box_axis_z);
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
		havok_vector_inverse_sqrt_xyz((float *)&inverse_lengths);
		edge_separation = _mm_mul_ps(inverse_lengths, _mm_sub_ps(edge_separation, reach.value));
		havok_vector_threshold_mask(&edge_separation, &tolerance, &separated);
		if (separated)
		{
			return c_havok_box_overlap_result(false);
		}
		havok_vector_replace_above_limit(&edge_separation, &parallel_separation, &inverse_lengths, &parallel_limit);
		edges[0][0] = edge_separation.m128_f32[0];
		edges[1][0] = edge_separation.m128_f32[1];
		edges[2][0] = edge_separation.m128_f32[2];
	}

	// Cross the first box's y axis with each axis of the second box.
	{
		__m128 edge_separation;
		__m128 inverse_lengths;
		s_havok_box_axis_vector reach;
		((c_havok_edge_axis_projection const *)this)->havok_box_project_center_offset(
			&edge_separation, _havok_box_axis_z, _havok_box_axis_x);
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
		havok_vector_inverse_sqrt_xyz((float *)&inverse_lengths);
		edge_separation = _mm_mul_ps(inverse_lengths, _mm_sub_ps(edge_separation, reach.value));
		havok_vector_threshold_mask(&edge_separation, &tolerance, &separated);
		if (separated)
		{
			return c_havok_box_overlap_result(false);
		}
		havok_vector_replace_above_limit(&edge_separation, &parallel_separation, &inverse_lengths, &parallel_limit);
		edges[0][1] = edge_separation.m128_f32[0];
		edges[1][1] = edge_separation.m128_f32[1];
		edges[2][1] = edge_separation.m128_f32[2];
	}

	// Cross the first box's z axis with each axis of the second box.
	{
		__m128 edge_separation;
		__m128 inverse_lengths;
		s_havok_box_axis_vector reach;
		((c_havok_edge_axis_projection const *)this)->havok_box_project_center_offset(
			&edge_separation, _havok_box_axis_x, _havok_box_axis_y);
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
		havok_vector_inverse_sqrt_xyz((float *)&inverse_lengths);
		edge_separation = _mm_mul_ps(inverse_lengths, _mm_sub_ps(edge_separation, reach.value));
		havok_vector_threshold_mask(&edge_separation, &tolerance, &separated);
		if (separated)
		{
			return c_havok_box_overlap_result(false);
		}
		havok_vector_replace_above_limit(&edge_separation, &parallel_separation, &inverse_lengths, &parallel_limit);
		edges[0][2] = edge_separation.m128_f32[0];
		edges[1][2] = edge_separation.m128_f32[1];
		edges[2][2] = edge_separation.m128_f32[2];
	}
	return c_havok_box_overlap_result(true);
}

// The contacts kept for a pair of boxes. is_full says that the manifold needs no more contacts, and has_second_normal
// that its normal is also saved in the second box's frame, which takes two contacts or more.
class c_havok_box_contact_manifold
{
public:
	char unknown0[0x58];
	bool is_full;
	bool has_second_normal;

	c_havok_box_contact_manifold();
};

// An index from 0 to 2 pairs a face of the first box with a corner of the second.
// Indices 3 to 5 reverse those roles. Higher values identify pairs of edges.
struct s_havok_box_feature_key
{
	unsigned short index;
	unsigned short field_2;
	unsigned short id;
};

// For a face contact, the two points describe the same corner in each box's frame.
// The edge search first uses these two vectors for the normal in each box's frame. For a new edge
// contact it replaces first_point with the closest point on the first edge. kind matches the key's index.
struct s_havok_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	char unknown20[0x38 - 0x20];
	unsigned short kind;
	unsigned short field_3a;
};

class c_havok_box_feature_table;

// The part of the query that finds contacts. havok_box_select_contact_feature returns 2 for a new contact, 1
// when the manifold has it already and 0 when there is none.
class c_havok_box_contact_generator
{
public:
	int havok_box_select_contact_feature(c_havok_box_feature_table *table, s_havok_box_feature_key *key, s_havok_box_contact_candidate *feature);
	void havok_box_add_manifold_contact(c_havok_box_feature_table *table, s_havok_box_contact_candidate const *feature, s_havok_box_feature_key *key);
	void havok_box_expand_contact_manifold(c_havok_box_feature_table *table, s_havok_box_feature_key key);
};

struct s_havok_box_normal_cache;

// It fills four bytes here to match the original's code. Only value is read.
struct s_havok_normal_refresh_result
{
	bool value;
	char unknown1[3];
};

class c_havok_box_normal_test
{
public:
	s_havok_normal_refresh_result havok_box_is_normal_stale(s_havok_box_normal_cache *entry);
};

class c_havok_box_contact_validator
{
public:
	void havok_box_refresh_saved_contacts(c_havok_box_contact_manifold *manifold);
};

class c_havok_box_manifold_refresher
{
public:
	void havok_box_prune_misaligned_contacts(c_havok_box_contact_manifold *contacts);
};

struct s_havok_box_normal_source;

// Whether a contact is new. havok_box_set_manifold_normal takes it and does not use it.
struct s_havok_new_contact_flag
{
	s_havok_new_contact_flag(bool value_) : value(value_) {}
	s_havok_new_contact_flag(s_havok_new_contact_flag const &other) : value(other.value) {}

	bool value;
};

class c_havok_box_normal_builder
{
public:
	void havok_box_set_manifold_normal(__m128 *out, unsigned short const *index, s_havok_box_normal_source const *feature, s_havok_new_contact_flag unused) const;
};

struct s_havok_first_face_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

struct s_havok_first_face_key;
struct s_havok_first_face_feature;

class c_havok_first_face_contact
{
public:
	void havok_box_first_face_contact(s_havok_first_face_contact *out, s_havok_first_face_key const *key, s_havok_first_face_feature const *feature) const;
};

struct s_havok_second_face_contact;
struct s_havok_second_face_key;
struct s_havok_second_face_feature;

class c_havok_second_face_contact
{
public:
	void havok_box_second_face_contact(s_havok_second_face_contact *out, s_havok_second_face_key const *key, s_havok_second_face_feature const *feature) const;
};

struct s_havok_world_edge_contact;
struct s_havok_edge_contact_key;
struct s_havok_local_edge_contact;

class c_havok_edge_contact_builder
{
public:
	void havok_box_transform_edge_contact(s_havok_world_edge_contact *out, s_havok_edge_contact_key const *key, s_havok_local_edge_contact const *feature) const;
};

// The fourth component of the world point holds the signed separation at the contact.
struct s_havok_box_box_contact
{
	__m128 point;
	__m128 normal;
};

class c_havok_box_contact_found
{
public:
	c_havok_box_contact_found() {}

	char value;
};

class c_havok_box_box_query
{
public:
	void havok_box_update_contact_manifold(c_havok_box_contact_manifold *manifold);
	c_havok_box_contact_found *havok_box_find_deepest_contact(c_havok_box_contact_found *found, s_havok_box_box_contact *contact);
	char havok_box_compute_deepest_contact(s_havok_box_box_contact *contact);
};

// Starts with an empty manifold and tries up to eight axes in order of decreasing separation.
// For a face of the second box or a pair of edges, subtracts the signed separation times the normal
// from the point on the first box to get the point on the second.
__forceinline char c_havok_box_box_query::havok_box_compute_deepest_contact(s_havok_box_box_contact *contact)
{
	char result = 0;
	long w_component = 3;
	c_havok_box_contact_manifold manifold;
	s_havok_box_feature_key key;
	s_havok_box_contact_candidate feature;
	key.id = 0;
	((c_havok_box_pair_transform *)this)->havok_box_compute_relative_transform();
	if (((c_havok_box_box_overlap_view *)this)->havok_box_pair_is_overlapping().value)
	{
		if (((c_havok_box_contact_generator *)this)->havok_box_select_contact_feature(
			(c_havok_box_feature_table *)&manifold, &key, &feature) == _havok_box_feature_new)
		{
			result = 1;
			s_havok_first_face_contact deepest;
			int const kind = feature.kind;
			if (kind <= k_havok_box_first_face_last_index)
			{
				((c_havok_first_face_contact *)this)->havok_box_first_face_contact(
					&deepest, (s_havok_first_face_key const *)&key, (s_havok_first_face_feature const *)&feature);
			}
			else if (kind <= k_havok_box_second_face_last_index)
			{
				((c_havok_second_face_contact *)this)->havok_box_second_face_contact(
					(s_havok_second_face_contact *)&deepest, (s_havok_second_face_key const *)&key,
					(s_havok_second_face_feature const *)&feature);
			}
			else
			{
				((c_havok_edge_contact_builder *)this)->havok_box_transform_edge_contact(
					(s_havok_world_edge_contact *)&deepest, (s_havok_edge_contact_key const *)&key,
					(s_havok_local_edge_contact const *)&feature);
			}
			if (key.index > k_havok_box_first_face_last_index)
			{
				float const negated_separation = -deepest.point.m128_f32[w_component];
				__m128 separation_offset = _mm_set_ss(negated_separation);
				separation_offset = _mm_shuffle_ps(separation_offset, separation_offset, 0);
				deepest.point = _mm_add_ps(deepest.point, _mm_mul_ps(separation_offset, deepest.normal));
			}
			contact->normal = deepest.normal;
			contact->point = deepest.point;
			contact->point.m128_f32[w_component] = deepest.point.m128_f32[w_component];
		}
		else
		{
			return 0;
		}
	}
	return result;
}

// Finds the deepest contact of the boxes, if they are within the tolerance of each other. The contact is not
// written when there is none.
// @retail 0x307f90
c_havok_box_contact_found *c_havok_box_box_query::havok_box_find_deepest_contact(c_havok_box_contact_found *found, s_havok_box_box_contact *contact)
{
	found->value = havok_box_compute_deepest_contact(contact);
	return found;
}

// Refreshes saved contacts and skips the search if the manifold is complete and its normal still holds.
// If the normal is stale, either an existing or a new feature sends the search result to the normal builder.
// Only a pair with a saved normal in the second box's frame is checked for misaligned contacts.
// @retail 0x3080a0
void c_havok_box_box_query::havok_box_update_contact_manifold(c_havok_box_contact_manifold *manifold)
{
	((c_havok_box_pair_transform *)this)->havok_box_compute_relative_transform();
	((c_havok_box_contact_validator *)this)->havok_box_refresh_saved_contacts(manifold);
	s_havok_normal_refresh_result const is_normal_stale =
		((c_havok_box_normal_test *)this)->havok_box_is_normal_stale((s_havok_box_normal_cache *)manifold);
	if (manifold->is_full && !is_normal_stale.value)
	{
		return;
	}
	if (!((c_havok_box_box_overlap_view *)this)->havok_box_pair_is_overlapping().value)
	{
		return;
	}
	s_havok_box_feature_key key;
	s_havok_box_contact_candidate feature;
	key.id = 0;
	int const feature_result = ((c_havok_box_contact_generator *)this)->havok_box_select_contact_feature(
		(c_havok_box_feature_table *)manifold, &key, &feature);
	if (is_normal_stale.value && feature_result)
	{
		((c_havok_box_normal_builder *)this)->havok_box_set_manifold_normal(
			(__m128 *)manifold, &key.index, (s_havok_box_normal_source const *)&feature,
			s_havok_new_contact_flag(feature_result == _havok_box_feature_new));
		if (manifold->has_second_normal)
		{
			((c_havok_box_manifold_refresher *)this)->havok_box_prune_misaligned_contacts(manifold);
		}
	}

	// Expansion also runs if the manifold or the contact manager refuses the new contact.
	if (feature_result == _havok_box_feature_new)
	{
		((c_havok_box_contact_generator *)this)->havok_box_add_manifold_contact((c_havok_box_feature_table *)manifold, &feature, &key);
		((c_havok_box_contact_generator *)this)->havok_box_expand_contact_manifold((c_havok_box_feature_table *)manifold, key);
	}
}
