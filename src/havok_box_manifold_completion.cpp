// @flags /O2 /GL-
// Havok (third-party physics library): decides whether the manifold of a pair of boxes needs more contacts.
// It counts contacts on each edge of both boxes, stopping at two per edge.

enum
{
	k_havok_box_manifold_capacity = 8,
	k_havok_box_min_complete_contacts = 3,
	k_havok_box_complete_face_contacts = 4,
	k_havok_box_first_face_kind_max = 2,
	k_havok_box_face_kind_max = 5
};

enum e_havok_box_axis
{
	_havok_box_axis_x = 0,
	_havok_box_axis_y = 1,
	_havok_box_axis_z = 2
};

#define k_havok_box_edge_axis_mask 0xf
#define k_havok_box_corner_bit_shift 4
#define k_havok_box_axis_x_flag_mask 1
#define k_havok_box_axis_y_flag_mask 2
#define k_havok_box_edge_counter_bits 2
#define k_havok_box_y_edge_base 4
#define k_havok_box_z_edge_base 8
#define k_havok_box_single_edge_count_mask 0x555555

// For a face contact, kind gives the axis (0 to 2 on the first box, 3 to 5 on the second).
// Bits 4 to 6 of key give the other box's corner and bit 11 records the sign along the face axis.
// For two edges, kind has bit 14 set. Both kind and key encode an axis in bits 0 to 3 and a corner
// in bits 4 to 6, for the first and second box respectively.
struct s_havok_box_feature_contact
{
	unsigned short kind;
	unsigned short key;
	unsigned short id;
};

class c_havok_box_completion_flag
{
public:
	char value;
	c_havok_box_completion_flag(bool state) : value(state) {}
	operator bool() const { return value != 0; }
};

class c_havok_box_coverage_manifold
{
public:
	char unknown0[0x20];
	s_havok_box_feature_contact entries[k_havok_box_manifold_capacity];
	long face_contact_count;
	int count;
	c_havok_box_completion_flag done;
	void set_done(c_havok_box_completion_flag state) { done = state; }
};

class c_havok_box_manifold_completion
{
public:
	void havok_box_check_manifold_completion(c_havok_box_coverage_manifold *manifold, long first_flags, long second_flags);
};

// Counts one more contact for an edge. The counters have two bits each and stop at 2. Edges 0 to 3 run along
// x, 4 to 7 along y and 8 to 11 along z.
inline void havok_box_increment_edge_count(long *counters, int edge)
{
	long const one = 1 << (edge * k_havok_box_edge_counter_bits);
	if ((*counters & (one + one)) == 0)
	{
		*counters += one;
	}
}

// Counts the two edges at the corner perpendicular to the selected axis of the corner's own box.
// The edge parallel to that axis does not count.
// @retail 0x3056a0
static void __cdecl havok_box_count_corner_edges(int corner_key, long *counters, int axis)
{
	int const corner_bits = corner_key >> k_havok_box_corner_bit_shift;
	int const x = ~corner_bits & 1;
	int const y = ~((unsigned int)corner_bits >> 1) & 1;
	int const z = ~((unsigned int)corner_bits >> 2) & 1;
	if (axis != _havok_box_axis_x)
	{
		havok_box_increment_edge_count(counters, y + z * 2);
	}
	if (axis != _havok_box_axis_y)
	{
		havok_box_increment_edge_count(counters, x + z * 2 + k_havok_box_y_edge_base);
	}
	if (axis != _havok_box_axis_z)
	{
		havok_box_increment_edge_count(counters, x + y * 2 + k_havok_box_z_edge_base);
	}
}

// Counts a contact for the edge that a key names by its axis and a corner.
// @retail 0x305730
static void __cdecl havok_box_count_edge_contact(int edge_key, long *counters)
{
	int const axis = edge_key & k_havok_box_edge_axis_mask;
	int const corner_bits = edge_key >> k_havok_box_corner_bit_shift;
	int const x = ~corner_bits & 1;
	int const y = ~((unsigned int)corner_bits >> 1) & 1;
	int const z = ~((unsigned int)corner_bits >> 2) & 1;
	if (axis == _havok_box_axis_x)
	{
		havok_box_increment_edge_count(counters, y + z * 2);
	}
	else if (axis == _havok_box_axis_y)
	{
		havok_box_increment_edge_count(counters, x + z * 2 + k_havok_box_y_edge_base);
	}
	else
	{
		havok_box_increment_edge_count(counters, x + y * 2 + k_havok_box_z_edge_base);
	}
}

// Gives the axis that a mask of 0x10, 0x20 or 0x40 stands for.
inline int havok_box_manifold_face_axis(long flags)
{
	int const axis_bits = flags >> k_havok_box_corner_bit_shift;
	if (axis_bits & k_havok_box_axis_x_flag_mask)
	{
		return _havok_box_axis_x;
	}
	return (axis_bits & k_havok_box_axis_y_flag_mask) ? _havok_box_axis_y : _havok_box_axis_z;
}

// Leaves the flag alone below three contacts. Otherwise the manifold is complete if at least four
// contacts are on faces or no edge is counted exactly once. For each box, first_flags or second_flags
// selects the axis closest to the contact normal (0x10 for x, 0x20 for y, 0x40 for z).
// @retail 0x305790
void c_havok_box_manifold_completion::havok_box_check_manifold_completion(c_havok_box_coverage_manifold *manifold, long first_flags, long second_flags)
{
	if (manifold->count < k_havok_box_min_complete_contacts)
	{
		return;
	}
	if (manifold->face_contact_count >= k_havok_box_complete_face_contacts)
	{
		manifold->set_done(true);
		return;
	}
	int const first_axis = havok_box_manifold_face_axis(first_flags);
	int const second_axis = havok_box_manifold_face_axis(second_flags);
	long first_counters = 0;
	long second_counters = 0;
	for (int i = 0; i < manifold->count; i++)
	{
		s_havok_box_feature_contact const *entry = &manifold->entries[i];
		if (entry->kind <= k_havok_box_first_face_kind_max)
		{
			havok_box_count_corner_edges(entry->key, &second_counters, second_axis);
		}
		else if (entry->kind <= k_havok_box_face_kind_max)
		{
			havok_box_count_corner_edges(entry->key, &first_counters, first_axis);
		}
		else
		{
			havok_box_count_edge_contact(entry->kind, &first_counters);
			havok_box_count_edge_contact(entry->key, &second_counters);
		}
	}

	// Each counter stops at binary 10, so its low bit is set only for an edge counted once.
	c_havok_box_completion_flag const reached_once =
		(first_counters & k_havok_box_single_edge_count_mask) > 0 ||
		(second_counters & k_havok_box_single_edge_count_mask) > 0;
	manifold->set_done(!reached_once);
}
