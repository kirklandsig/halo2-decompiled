// @flags /O2 /GL-
// Moves contacts hidden by another contact to the end of the convex welder's array.
// Each entry is a candidate: one convex part of a shape with the contact found there, if any.
// The welder checks candidates against nearer contacts and points already in each part's contact
// manifold, the set of points kept between steps. Hidden candidates stay in the array so the
// welder can still refresh every part's manifold.
// physlib_weld_cull_hidden_contacts tests one contact against the remaining candidates.
#include "physlib_weld_entry.h"

// A swap copies all four components together, including the separation stored in a surface point.
struct s_physlib_weld_vector
{
	__m128 value;

	s_physlib_weld_vector() {}
	s_physlib_weld_vector(s_physlib_weld_vector const &other) : value(other.value) {}

	void operator=(s_physlib_weld_vector const &other)
	{
		value = other.value;
	}
};

// This view of s_physlib_weld_surface uses the swap's vector constructors to match the original's code.
struct s_physlib_weld_surface_view
{
	s_physlib_weld_vector point;
	s_physlib_weld_vector direction;

	s_physlib_weld_surface_view() {}
};

// This view of s_physlib_weld_candidate copies the vectors separately and the pointers as words to match the original's code.
struct s_physlib_weld_candidate_view
{
	s_physlib_weld_vector local_normal;
	s_physlib_weld_vector local_point_a;
	float distance;
	float weight;
	s_physlib_weld_vector local_point_b;
	s_physlib_weld_vector world_normal;
	s_physlib_weld_surface_view surface;
	long agent;
	long child_geometry;
	long shape_key;
	// The welder sets can_be_hidden to 1 for a vertex or edge contact on the child part.
	// Other contacts can hide those candidates but always stay in view themselves.
	char can_be_hidden;
	char has_contact;
};

CHECK_SIZE(s_physlib_weld_surface_view, sizeof(s_physlib_weld_surface));
CHECK_OFFSET(s_physlib_weld_candidate_view, surface, 0x50);
CHECK_SIZE(s_physlib_weld_candidate_view, sizeof(s_physlib_weld_candidate));

// Moves candidates hidden by one contact's ray to the end of the range and returns the new end.
// Only candidates with can_be_hidden set, the vertex and edge contacts, are tested.
// The ray starts at the contact and follows its surface normal.
// The range includes first and excludes end. Hidden entries stay in the array
// at and beyond the returned end index.
// After a swap the loop rechecks the current slot if it is still in range.
// @retail 0x2fa0d0
int c_physlib_contact_welding_test::physlib_weld_cull_hidden_contacts(s_physlib_welding_surface_ray const *ray, s_physlib_weld_range *entries, int first, int end, s_physlib_weld_limits const *limits)
{
	for (int i = first; i < end;)
	{
		s_physlib_weld_candidate_view *data = (s_physlib_weld_candidate_view *)entries->data;
		if (data[i].can_be_hidden == 1 &&
			!physlib_weld_contact_is_visible(ray, &entries->data[i].surface, limits).value)
		{
			s_physlib_weld_candidate_view &last = data[end - 1];
			s_physlib_weld_candidate_view &current = data[i];
			s_physlib_weld_candidate_view hidden(current);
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
