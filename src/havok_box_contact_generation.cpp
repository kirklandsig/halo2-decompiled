// @flags /O2 /GL-
// Havok tries box faces and edge pairs in order of decreasing separation, stopping at the first
// usable or already recorded contact. A new contact can lead to more contacts on the facing
// sides of the boxes.
#include <xmmintrin.h>

enum
{
	k_havok_box_manifold_capacity = 8,
	k_havok_box_edge_pair_count = 9,
	k_havok_box_separating_axis_count = 15,
	k_havok_box_full_face_contact_count = 4,
	k_havok_box_max_feature_tries = 8,
	k_havok_box_first_face_axis_last = 2,
	k_havok_box_second_face_axis_last = 5,
	k_havok_box_corner_x_mask = 0x10,
	k_havok_box_corner_y_mask = 0x20,
	k_havok_box_corner_z_mask = 0x40
};

enum e_havok_box_contact_feature_result
{
	_havok_box_contact_feature_none = 0,
	_havok_box_contact_feature_existing = 1,
	_havok_box_contact_feature_new = 2
};

#define k_havok_box_second_face_axis_base 3
#define k_havok_box_edge_pair_axis_base 6
#define k_havok_box_xyz_mask 7
#define k_havok_box_corner_bit_shift 4
// Bit 14 (0x4000) marks an edge pair key; 0x400 is added before the 4-bit shift.
#define k_havok_box_edge_key_flag_shifted 0x400
// Moves a float's sign bit (bit 31) down to bit 11 (0x800).
#define k_havok_box_face_sign_bit_shift 20
#define k_havok_box_face_sign_bit_mask 0x800
#define k_havok_box_edge_distance_scale 0.999f
#define k_havok_box_face_alignment_cosine 0.98f
#define k_havok_box_expand_distance_cap 1.0f
#define k_havok_box_rejected_axis_separation -3.40282347e+38f

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};
static __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

// For each pair of edges (separations 6 to 14), the axis of the first box's edge and of the second's. The
// first table also serves to step from an axis to the next two.
static const long g_havok_first_box_axis_table[k_havok_box_edge_pair_count] = {0, 1, 2, 0, 1, 2, 0, 1, 2};
static const long g_havok_second_box_axis_table[k_havok_box_edge_pair_count] = {0, 0, 0, 1, 1, 1, 2, 2, 2};

struct s_havok_box_feature_result
{
	bool value;

	s_havok_box_feature_result(bool value_)
	{
		value = value_;
	}

	bool is_set() const { return value; }
};

struct s_havok_box_feature_pair;

class c_havok_box_feature_set
{
public:
	s_havok_box_feature_result contains(const s_havok_box_feature_pair *pair) const;
};

// Names the pair of features of a contact, with the id the contact manager gave it. For a corner on a face,
// index is the face's axis (0 to 2 on the first box, 3 to 5 on the second), and corner_or_edge has the corner
// in bits 4 to 6 and bit 11 set when the side of the contact is -1. For two edges, index is 0x4000 with the
// first box's edge and corner_or_edge is the second's: its axis in the low bits and a corner in bits 4 to 6.
// A corner's bit is set for each axis on which it is at the negative end.
struct s_havok_box_feature_key
{
	unsigned short index;
	unsigned short corner_or_edge;
	unsigned short id;
};

// The contacts a manifold holds, how many of them are corners on faces, and how many there are. full says
// that it needs no more.
class c_havok_box_feature_table
{
public:
	char unknown0[0x20];
	s_havok_box_feature_key keys[k_havok_box_manifold_capacity];
	long face_contact_count;
	long count;
	bool full;
};

// A contact that is being tried. For a corner on a face, the points are the corner seen from the first and
// the second box, kind is the face's axis (3 to 5 on the second box), and face_sign is 1 or -1, the direction
// along that axis from the first box to the second. For two edges, kind and second_edge_key name them as the
// feature key does.
struct s_havok_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	char unknown20[0x30 - 0x20];
	float face_sign;
	float separation;
	unsigned short kind;
	unsigned short second_edge_key;
};

struct s_havok_box_face_candidate;
struct s_havok_edge_axis_pair;

class c_havok_box_face_support
{
public:
	void havok_box_first_face_support(s_havok_box_face_candidate *face, int axis) const;
	void havok_box_second_face_support(s_havok_box_face_candidate *face, int axis) const;
};

class c_havok_box_edge_normals
{
public:
	void havok_box_orient_edge_normal(s_havok_edge_axis_pair *out) const;
};

// The axes and position place a box in the world.
struct s_havok_box_coordinate_frame
{
	__m128 axes[3];
	__m128 position;
};

// Only the distance and normal of each saved contact are needed here.
struct s_havok_box_contact_separation
{
	char unknown0[0xc];
	float distance;
	__m128 normal;
	char unknown20[0x10];
};

struct s_havok_box_separation_list
{
	s_havok_box_contact_separation *data;
	long size;
};

class c_havok_box_coverage_manifold;

class c_havok_box_manifold_completion
{
public:
	void havok_box_check_manifold_completion(c_havok_box_coverage_manifold *manifold, long first_flags, long second_flags);
};

// Whether pairs of edges around two facing faces are tried too. Nothing in the game sets it, so they are not.
bool g_havok_box_neighbor_edges_enabled;

// The query of a pair of boxes: the list that contacts are added to, each box's transform and half extents,
// the bounds a corner must lie within to touch a face, the offset from the first box's centre to the second's
// in the frame of each box (first_frame_center_offset and second_frame_center_offset), and the separation along each of the fifteen axes:
// 0 to 2 are the first box's faces, 3 to 5 the second's, and 6 to 14 the pairs of edges.
class c_havok_box_contact_generator
{
public:
	char unknown0[0x10];
	s_havok_box_separation_list **contacts;
	s_havok_box_coordinate_frame const *first_transform;
	s_havok_box_coordinate_frame const *second_transform;
	char unknown1c[0x20 - 0x1c];
	float first_extents[4];
	float second_extents[4];
	__m128 first_bounds;
	__m128 second_bounds;
	char unknown60[0xb0 - 0x60];
	float first_frame_center_offset[4];
	float second_frame_center_offset[4];
	float separations[k_havok_box_separating_axis_count];

	void havok_box_add_manifold_contact(c_havok_box_feature_table *table, s_havok_box_contact_candidate const *feature, s_havok_box_feature_key *key);
	s_havok_box_feature_result havok_box_find_edge_contact(s_havok_box_contact_candidate *feature);
	void havok_box_try_edge_contact(c_havok_box_feature_table *table, s_havok_box_feature_key *key, float distance);
	void havok_box_test_neighboring_edges(c_havok_box_feature_table *table, int first_axis, int second_axis, int first_flip_axis, int second_flip_axis,
		__m128 const *first_direction, __m128 const *second_direction, float distance);
	void havok_box_test_second_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit);
	void havok_box_test_first_corners(c_havok_box_feature_table *table, s_havok_box_feature_key key, unsigned short mask, float limit);
	void havok_box_expand_contact_manifold(c_havok_box_feature_table *table, s_havok_box_feature_key key);
	int havok_box_select_contact_feature(c_havok_box_feature_table *table, s_havok_box_feature_key *key, s_havok_box_contact_candidate *feature);
};

// Tries to add a new edge pair if its closest points pass the edge contact tests and its signed distance
// is at least 0.999 times the given distance.
// @retail 0x3076a0
void c_havok_box_contact_generator::havok_box_try_edge_contact(c_havok_box_feature_table *table, s_havok_box_feature_key *key, float distance)
{
	if (((c_havok_box_feature_set *)table)->contains((s_havok_box_feature_pair const *)key).value)
	{
		return;
	}
	s_havok_box_contact_candidate feature;
	feature.kind = key->index;
	feature.second_edge_key = key->corner_or_edge;
	if (!havok_box_find_edge_contact(&feature).value)
	{
		return;
	}
	if (distance * k_havok_box_edge_distance_scale <= feature.separation)
	{
		havok_box_add_manifold_contact(table, &feature, key);
	}
}

// Written this way to match the original's code. Every other input selects z.
inline int havok_box_neighbor_flip_axis(int axis)
{
	if (axis == 0)
	{
		return axis;
	}
	return axis == 1 ? 1 : 2;
}

// Tries four pairs of edges: the edge of each box along first_axis and second_axis chosen by the normal
// directions, and the parallel edges reached by flipping along the two other face axes.
// @retail 0x307720
void c_havok_box_contact_generator::havok_box_test_neighboring_edges(c_havok_box_feature_table *table, int first_axis, int second_axis, int first_flip_axis, int second_flip_axis,
	__m128 const *first_direction, __m128 const *second_direction, float distance)
{
	__m128 first_signs = *first_direction;
	__m128 second_signs = *second_direction;
	first_signs.m128_f32[first_axis] = 1.0f;
	second_signs.m128_f32[second_axis] = 1.0f;
	s_havok_box_feature_key key;
	key.index = (unsigned short)((((_mm_movemask_ps(first_signs) & k_havok_box_xyz_mask) + k_havok_box_edge_key_flag_shifted) << k_havok_box_corner_bit_shift) + first_axis);
	key.id = 0;
	key.corner_or_edge = (unsigned short)(((~_mm_movemask_ps(second_signs) & k_havok_box_xyz_mask) << k_havok_box_corner_bit_shift) + second_axis);
	havok_box_try_edge_contact(table, &key, distance);
	unsigned short const first_flip = (unsigned short)(1 << (havok_box_neighbor_flip_axis(first_flip_axis) + k_havok_box_corner_bit_shift));
	int const second_clamped_axis = havok_box_neighbor_flip_axis(second_flip_axis);
	key.index ^= first_flip;
	havok_box_try_edge_contact(table, &key, distance);
	key.corner_or_edge ^= (unsigned short)(1 << (second_clamped_axis + k_havok_box_corner_bit_shift));
	havok_box_try_edge_contact(table, &key, distance);
	key.index ^= first_flip;
	havok_box_try_edge_contact(table, &key, distance);
}

// Tries corners on both faces when each face axis lies within about 11 degrees of the first contact normal
// in either direction (absolute dot product at least 0.98). Four face contacts make the manifold full.
// @retail 0x307840
void c_havok_box_contact_generator::havok_box_expand_contact_manifold(c_havok_box_feature_table *table, s_havok_box_feature_key key)
{
	int const count = table->count;
	if (count < 1)
	{
		return;
	}
	s_havok_box_separation_list const *contacts = *this->contacts;
	// The last count entries belong to this pair, including the new contact if insertion succeeded.
	long const first_index = contacts->size - count;
	s_havok_box_contact_separation const *const pair_contacts = contacts->data + first_index;
	// The contact normal points from the second box to the first. Reverse it in the first
	// box's frame so each local direction points toward the other box.
	s_havok_box_coordinate_frame const *const first_frame = first_transform;
	s_havok_box_coordinate_frame const *const second_frame = second_transform;
	__m128 const first_x_axis = first_frame->axes[0];
	__m128 const first_z_axis = first_frame->axes[2];
	__m128 const first_xy_low = _mm_shuffle_ps(first_x_axis, first_frame->axes[1], 0x44);
	__m128 const first_z_low = _mm_shuffle_ps(first_z_axis, first_z_axis, 0x44);
	__m128 const second_x_axis = second_frame->axes[0];
	__m128 const second_z_axis = second_frame->axes[2];
	__m128 const second_xy_low = _mm_shuffle_ps(second_x_axis, second_frame->axes[1], 0x44);
	__m128 const second_z_low = _mm_shuffle_ps(second_z_axis, second_z_axis, 0x44);
	__m128 const normal = contacts->data[first_index].normal;
	__m128 const normal_z = _mm_shuffle_ps(normal, normal, 0xaa);
	__m128 const normal_y = _mm_shuffle_ps(normal, normal, 0x55);
	__m128 const normal_x = _mm_shuffle_ps(normal, normal, 0x00);
	__m128 second_local_normal = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_shuffle_ps(second_xy_low, second_z_low, 0x88), normal_x),
		_mm_mul_ps(_mm_shuffle_ps(second_xy_low, second_z_low, 0xdd), normal_y)),
		_mm_mul_ps(_mm_shuffle_ps(_mm_shuffle_ps(second_x_axis, second_frame->axes[1], 0xee), _mm_shuffle_ps(second_z_axis, second_z_axis, 0xee), 0x88), normal_z));
	__m128 first_local_normal = _mm_xor_ps(_mm_add_ps(_mm_add_ps(
		_mm_mul_ps(_mm_shuffle_ps(first_xy_low, first_z_low, 0x88), normal_x),
		_mm_mul_ps(_mm_shuffle_ps(first_xy_low, first_z_low, 0xdd), normal_y)),
		_mm_mul_ps(_mm_shuffle_ps(_mm_shuffle_ps(first_x_axis, first_frame->axes[1], 0xee), _mm_shuffle_ps(first_z_axis, first_z_axis, 0xee), 0x88), normal_z)), *(__m128 const *)g_havok_vector_sign_mask);
	// Pick the face axis of each box most aligned with the normal and stop if either is too tilted.
	__m128 first_size = _mm_and_ps(first_local_normal, *(__m128 const *)g_havok_vector_absolute_value_mask);
	__m128 second_size = _mm_and_ps(second_local_normal, *(__m128 const *)g_havok_vector_absolute_value_mask);
	int first_axis;
	int first_mask;
	if (first_size.m128_f32[0] > first_size.m128_f32[1])
	{
		first_axis = 0;
		first_mask = k_havok_box_corner_x_mask;
	}
	else
	{
		first_axis = 1;
		first_mask = k_havok_box_corner_y_mask;
	}
	if (first_size.m128_f32[2] > first_size.m128_f32[first_axis])
	{
		first_axis = 2;
		first_mask = k_havok_box_corner_z_mask;
	}
	int second_axis;
	int second_mask;
	if (second_size.m128_f32[0] > second_size.m128_f32[1])
	{
		second_axis = 0;
		second_mask = k_havok_box_corner_x_mask;
	}
	else
	{
		second_axis = 1;
		second_mask = k_havok_box_corner_y_mask;
	}
	if (second_size.m128_f32[2] > second_size.m128_f32[second_axis])
	{
		second_axis = 2;
		second_mask = k_havok_box_corner_z_mask;
	}
	if (first_size.m128_f32[first_axis] < k_havok_box_face_alignment_cosine ||
		second_size.m128_f32[second_axis] < k_havok_box_face_alignment_cosine)
	{
		return;
	}
	// Each key combines one box's face axis and side with the opposing corner of the other box.
	// The centre offset selects the side and the local normal signs select the corner.
	float first_side = first_frame_center_offset[first_axis];
	unsigned long const &first_bits = *(unsigned long const *)&first_side;
	key.corner_or_edge = (unsigned short)(((_mm_movemask_ps(second_local_normal) & k_havok_box_xyz_mask) << k_havok_box_corner_bit_shift) | ((first_bits >> k_havok_box_face_sign_bit_shift) & k_havok_box_face_sign_bit_mask));
	float second_side = second_frame_center_offset[second_axis];
	unsigned long const &second_bits = *(unsigned long const *)&second_side;
	s_havok_box_feature_key second_key;
	second_key.id = 0;
	second_key.corner_or_edge = (unsigned short)(((_mm_movemask_ps(first_local_normal) & k_havok_box_xyz_mask) << k_havok_box_corner_bit_shift) | ((second_bits >> k_havok_box_face_sign_bit_shift) & k_havok_box_face_sign_bit_mask));
	key.index = (unsigned short)first_axis;
	second_key.index = (unsigned short)(second_axis + k_havok_box_second_face_axis_base);
	// The corner tests allow one float epsilon below the smallest existing separation, capped at 1.
	float distance = k_havok_box_expand_distance_cap;
	for (int i = 0; i < table->count; i++)
	{
		float const contact_distance = pair_contacts[i].distance;
		if (contact_distance < distance)
		{
			distance = contact_distance;
		}
	}
	// Test nearby corners on both facing faces; four face contacts complete the manifold.
	havok_box_test_second_corners(table, key, (unsigned short)second_mask, distance);
	havok_box_test_first_corners(table, second_key, (unsigned short)first_mask, distance);
	if (table->face_contact_count >= k_havok_box_full_face_contact_count)
	{
		table->full = true;
		return;
	}
	// Optionally test neighboring edge pairs, then check whether edge coverage completes the manifold.
	if (g_havok_box_neighbor_edges_enabled)
	{
		int const first_edge_0 = g_havok_first_box_axis_table[first_axis + 1];
		int const first_edge_1 = g_havok_first_box_axis_table[first_axis + 2];
		int const second_edge_0 = g_havok_first_box_axis_table[second_axis + 1];
		int const second_edge_1 = g_havok_first_box_axis_table[second_axis + 2];
		second_local_normal = _mm_xor_ps(second_local_normal, *(__m128 const *)g_havok_vector_sign_mask);
		havok_box_test_neighboring_edges(table, first_edge_0, second_edge_0, first_edge_1, second_edge_1, &first_local_normal, &second_local_normal, distance);
		havok_box_test_neighboring_edges(table, first_edge_0, second_edge_1, first_edge_1, second_edge_0, &first_local_normal, &second_local_normal, distance);
		havok_box_test_neighboring_edges(table, first_edge_1, second_edge_0, first_edge_0, second_edge_1, &first_local_normal, &second_local_normal, distance);
		havok_box_test_neighboring_edges(table, first_edge_1, second_edge_1, first_edge_0, second_edge_0, &first_local_normal, &second_local_normal, distance);
	}
	((c_havok_box_manifold_completion *)this)->havok_box_check_manifold_completion((c_havok_box_coverage_manifold *)table, first_mask, second_mask);
}

// Tries up to eight axes in order of decreasing separation. Returns 2 for a new contact, 1 for a pair
// already in the manifold or 0 if all attempts fail. Each failed axis gets the lowest finite float.
// @retail 0x307c40
int c_havok_box_contact_generator::havok_box_select_contact_feature(c_havok_box_feature_table *table, s_havok_box_feature_key *key, s_havok_box_contact_candidate *feature)
{
	int tries = k_havok_box_max_feature_tries;
	for (;;)
	{
		// Pick the separating axis with the largest remaining separation.
		float best_separation = separations[0];
		int best_axis = 0;
		for (int i = 1; i < k_havok_box_separating_axis_count; i++)
		{
			if (best_separation < separations[i])
			{
				best_separation = separations[i];
				best_axis = i;
			}
		}
		// Axes 0 to 2: test a face of box 1 against the opposing corner of box 2.
		if (best_axis <= k_havok_box_first_face_axis_last)
		{
			key->index = (unsigned short)best_axis;
			((c_havok_box_face_support const *)this)->havok_box_first_face_support((s_havok_box_face_candidate *)feature, best_axis);
			float const face_sign = feature->face_sign;
			unsigned short const corner_key = (unsigned short)(((_mm_movemask_ps(feature->second_point) & k_havok_box_xyz_mask) << k_havok_box_corner_bit_shift) | ((*(unsigned long const *)&face_sign >> k_havok_box_face_sign_bit_shift) & k_havok_box_face_sign_bit_mask));
			key->corner_or_edge = corner_key;
			for (int j = table->count - 1; j >= 0; j--)
			{
				if (table->keys[j].index == key->index && table->keys[j].corner_or_edge == corner_key)
				{
					return _havok_box_contact_feature_existing;
				}
			}
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature->first_point, *(__m128 const *)g_havok_vector_absolute_value_mask),
				first_bounds)) & k_havok_box_xyz_mask) == k_havok_box_xyz_mask)
			{
				int const axis = feature->kind;
				feature->separation = feature->first_point.m128_f32[axis] * feature->face_sign - first_extents[axis];
				return _havok_box_contact_feature_new;
			}
		}
		// Axes 3 to 5: test a face of box 2 against the opposing corner of box 1.
		else if (best_axis <= k_havok_box_second_face_axis_last)
		{
			key->index = (unsigned short)best_axis;
			((c_havok_box_face_support const *)this)->havok_box_second_face_support((s_havok_box_face_candidate *)feature, best_axis - k_havok_box_second_face_axis_base);
			float const face_sign = feature->face_sign;
			unsigned short const corner_key = (unsigned short)(((_mm_movemask_ps(feature->first_point) & k_havok_box_xyz_mask) << k_havok_box_corner_bit_shift) | ((*(unsigned long const *)&face_sign >> k_havok_box_face_sign_bit_shift) & k_havok_box_face_sign_bit_mask));
			key->corner_or_edge = corner_key;
			for (int j = table->count - 1; j >= 0; j--)
			{
				if (table->keys[j].index == key->index && table->keys[j].corner_or_edge == corner_key)
				{
					return _havok_box_contact_feature_existing;
				}
			}
			if ((_mm_movemask_ps(_mm_cmplt_ps(
				_mm_and_ps(feature->second_point, *(__m128 const *)g_havok_vector_absolute_value_mask),
				second_bounds)) & k_havok_box_xyz_mask) == k_havok_box_xyz_mask)
			{
				int const axis = feature->kind - k_havok_box_second_face_axis_base;
				feature->separation = -(feature->second_point.m128_f32[axis] * feature->face_sign) - second_extents[axis];
				return _havok_box_contact_feature_new;
			}
		}
		// For axes 6 to 14, the candidate starts with two axis numbers. The normal routine
		// writes directions into the point fields. Their signs select the two edge keys
		// that replace the axis numbers before the closest-point test.
		else
		{
			feature->kind = (unsigned short)g_havok_first_box_axis_table[best_axis - k_havok_box_edge_pair_axis_base];
			feature->second_edge_key = (unsigned short)g_havok_second_box_axis_table[best_axis - k_havok_box_edge_pair_axis_base];
			((c_havok_box_edge_normals const *)this)->havok_box_orient_edge_normal((s_havok_edge_axis_pair *)feature);
			int const second_box_axis = feature->second_edge_key;
			int const first_box_axis = feature->kind;
			__m128 first_normal = feature->first_point;
			__m128 second_normal = feature->second_point;
			first_normal.m128_f32[first_box_axis] = 1.0f;
			second_normal.m128_f32[second_box_axis] = 1.0f;
			key->index = (unsigned short)((((_mm_movemask_ps(first_normal) & k_havok_box_xyz_mask) + k_havok_box_edge_key_flag_shifted) << k_havok_box_corner_bit_shift) + first_box_axis);
			key->corner_or_edge = (unsigned short)(((~_mm_movemask_ps(second_normal) & k_havok_box_xyz_mask) << k_havok_box_corner_bit_shift) + second_box_axis);
			feature->kind = key->index;
			feature->second_edge_key = key->corner_or_edge;
			for (int j = table->count - 1; j >= 0; j--)
			{
				if (table->keys[j].index == key->index && table->keys[j].corner_or_edge == key->corner_or_edge)
				{
					return _havok_box_contact_feature_existing;
				}
			}
			s_havok_box_feature_result const found = havok_box_find_edge_contact(feature);
			if (found.is_set())
			{
				return _havok_box_contact_feature_new;
			}
		}
		// Mark this axis as tried and continue until eight axes have failed.
		separations[best_axis] = k_havok_box_rejected_axis_separation;
		if (--tries <= 0)
		{
			return _havok_box_contact_feature_none;
		}
	}
}
