// @flags /O2 /GL-
// The convex welder checks candidates against nearer contacts and points already in each
// part's contact manifold. Hidden candidates move to the end of the array so the welder
// can still refresh every part's manifold.
#include <xmmintrin.h>

struct s_havok_welded_contact_answer
{
	char value;

	s_havok_welded_contact_answer(bool value_) : value((char)value_) {}
};

struct s_havok_welding_surface_ray
{
	__m128 start;
	__m128 direction;
};

struct s_havok_weld_limits;

// A swap copies all four components together, including the separation stored in a surface point.
struct s_havok_weld_vector
{
	__m128 value;

	s_havok_weld_vector() {}
	s_havok_weld_vector(s_havok_weld_vector const &other) : value(other.value) {}

	void operator=(s_havok_weld_vector const &other)
	{
		value = other.value;
	}
};

struct s_havok_weld_surface
{
	s_havok_weld_vector point;
	s_havok_weld_vector direction;

	s_havok_weld_surface() {}
};

// Culling swaps whole candidates using vector copies. The convex welder groups the first
// four vectors and two floats as a contact and reads the agent and child geometry as pointers.
struct s_havok_weld_candidate
{
	s_havok_weld_vector local_normal;
	s_havok_weld_vector local_point_a;
	float distance;
	float weight;
	s_havok_weld_vector local_point_b;
	s_havok_weld_vector world_normal;
	s_havok_weld_surface surface;
	long agent;
	long child_geometry;
	long shape_key;
	// The welder sets is_weldable to 1 for a vertex or edge contact on the child part.
	// Other contacts can hide those candidates but cannot themselves be culled.
	char is_weldable;
	char has_contact;
};

struct s_havok_weld_range
{
	s_havok_weld_candidate *data;
};

class c_havok_contact_welding_test
{
public:
	s_havok_welded_contact_answer havok_weld_contact_is_visible(s_havok_welding_surface_ray const *ray, s_havok_weld_surface const *surface, s_havok_weld_limits const *limits);
	int havok_weld_cull_hidden_contacts(s_havok_welding_surface_ray const *ray, s_havok_weld_range *entries, int first, int end, s_havok_weld_limits const *limits);
};

// The range starts at first and excludes end. The return value is the new end index.
// After a swap the loop rechecks the current slot if it is still in range.
// @retail 0x2fa0d0
int c_havok_contact_welding_test::havok_weld_cull_hidden_contacts(s_havok_welding_surface_ray const *ray, s_havok_weld_range *entries, int first, int end, s_havok_weld_limits const *limits)
{
	for (int i = first; i < end;)
	{
		s_havok_weld_candidate *data = entries->data;
		if (data[i].is_weldable == 1 && !havok_weld_contact_is_visible(ray, &data[i].surface, limits).value)
		{
			s_havok_weld_candidate &last = data[end - 1];
			s_havok_weld_candidate &current = data[i];
			s_havok_weld_candidate hidden(current);
			current = last;
			last = hidden;
			end--;
		}
		else
		{
			i++;
		}
	}
	return end;
}
