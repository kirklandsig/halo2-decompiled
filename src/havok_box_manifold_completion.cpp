// @flags /O2 /GL-
// Havok (third-party physics library): whether a manifold of box contacts
// still needs more: two-bit counters, one per box edge, of the contacts at
// the edges of each box's corners, and the manifold marked done when no edge
// was reached once only.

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
	s_havok_box_feature_contact entries[8];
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

// one more for edge `edge`'s two-bit counter, which stops at 2
inline void havok_box_increment_edge_count(long *counters, int edge)
{
	long const one = 1 << (edge * 2);
	if ((*counters & (one + one)) == 0)
	{
		*counters += one;
	}
}

// the edges of a corner along the two or three axes other than `axis`
// @retail 0x3056a0
static void __cdecl havok_box_count_corner_edges(int corner, long *counters, int axis)
{
	int const bits = corner >> 4;
	int const x = ~bits & 1;
	int const y = ~((unsigned int)bits >> 1) & 1;
	int const z = ~((unsigned int)bits >> 2) & 1;
	if (axis != 0)
	{
		havok_box_increment_edge_count(counters, y + z * 2);
	}
	if (axis != 1)
	{
		havok_box_increment_edge_count(counters, x + z * 2 + 4);
	}
	if (axis != 2)
	{
		havok_box_increment_edge_count(counters, x + y * 2 + 8);
	}
}

// the edge of a corner along the axis in its low four bits
// @retail 0x305730
static void __cdecl havok_box_count_edge_contact(int edge_key, long *counters)
{
	int const axis = edge_key & 0xf;
	int const bits = edge_key >> 4;
	int const x = ~bits & 1;
	int const y = ~((unsigned int)bits >> 1) & 1;
	int const z = ~((unsigned int)bits >> 2) & 1;
	if (axis == 0)
	{
		havok_box_increment_edge_count(counters, y + z * 2);
	}
	else if (axis == 1)
	{
		havok_box_increment_edge_count(counters, x + z * 2 + 4);
	}
	else
	{
		havok_box_increment_edge_count(counters, x + y * 2 + 8);
	}
}

// the axis a box's flags name: 0 for bit 4, else 1 for bit 5, else 2
inline int havok_box_manifold_face_axis(long flags)
{
	int const bits = flags >> 4;
	if (bits & 1)
	{
		return 0;
	}
	return (bits & 2) ? 1 : 2;
}

// Marks a manifold of at least three contacts complete if four are on faces or no edge is hit just once.
// @retail 0x305790
void c_havok_box_manifold_completion::havok_box_check_manifold_completion(c_havok_box_coverage_manifold *manifold, long first_flags, long second_flags)
{
	if (manifold->count < 3)
	{
		return;
	}
	if (manifold->face_contact_count >= 4)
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
		if (entry->kind <= 2)
		{
			havok_box_count_corner_edges(entry->key, &second_counters, second_axis);
		}
		else if (entry->kind <= 5)
		{
			havok_box_count_corner_edges(entry->key, &first_counters, first_axis);
		}
		else
		{
			havok_box_count_edge_contact(entry->kind, &first_counters);
			havok_box_count_edge_contact(entry->key, &second_counters);
		}
	}
	c_havok_box_completion_flag const reached_once = (first_counters & 0x555555) > 0 || (second_counters & 0x555555) > 0;
	manifold->set_done(!reached_once);
}
