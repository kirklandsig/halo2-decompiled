/* Records for the convex welder's list of contacts, and the two tests that find and move hidden ones.
   The welder looks for a contact on each nearby part that passes the filter and uses a convex or swept
   pair agent. It compares the contacts in the container's coordinates to discard those hidden by other parts.
   Each entry of the list has two views. s_physlib_weld_entry_block copies it as words and
   s_physlib_weld_candidate has typed fields. */

#ifndef PHYSLIB_WELD_ENTRY_H
#define PHYSLIB_WELD_ENTRY_H

#include "physlib_query_transform.h"
#include "layout_checks.h"

/* The welder keeps one entry per convex pair it tests. Even a miss needs an entry so the welder
   can refresh the part's old contacts. The copy stores the floats and pointers of
   s_physlib_weld_candidate as words. Only entries with has_contact set have a surface. */
struct s_physlib_weld_entry_block
{
	__m128 local_normal;
	__m128 local_point_a;
	/* distance is the signed separation of the contact. weight places the contact between the two points, from
	   0 at local_point_b to 1 at local_point_a after conversion to world space. Both scalars hold float bits.
	   local_normal and local_point_a are in the first body's frame. local_point_b is in the
	   second body's frame. */
	long distance;
	long weight;
	__m128 local_point_b;
	__m128 world_normal;
	/* The first three components locate the contact on the child. The fourth holds the separation. */
	__m128 surface_point;
	/* The world normal rotated into the container's frame. */
	__m128 surface_direction;
	/* Pointers to the part agent and its child shape. Copies share both objects. */
	long agent;
	long child_geometry;
	long shape_key;
	/* Set for a vertex or edge contact on the child part. Only such a contact can be hidden by another. */
	bool can_be_hidden;
	bool has_contact;

	/* Copy the geometry and flags without acquiring new references. */
	s_physlib_weld_entry_block(s_physlib_weld_entry_block const &other);
};

// This view of s_physlib_turned_direction holds both points and directions.
// It copies all four lanes explicitly to match the original's code.
struct s_physlib_turned_direction_view
{
	__m128 value;

	s_physlib_turned_direction_view() {}
	s_physlib_turned_direction_view(s_physlib_turned_direction_view const &other) : value(other.value) {}
	void operator=(s_physlib_turned_direction_view const &other)
	{
		value = other.value;
	}
	float &operator()(int index)
	{
		return value.m128_f32[index];
	}
};

/* A part supplies the contact in the two local frames and the normal in world space. */
struct s_physlib_convex_part_contact
{
	s_physlib_turned_direction_view local_normal;
	s_physlib_turned_direction_view local_point_a;
	float distance;
	float weight;
	s_physlib_turned_direction_view local_point_b;
	s_physlib_turned_direction_view world_normal;
};

/* The surface lies in the container's frame. The fourth component of point holds the separation. */
struct s_physlib_weld_surface
{
	s_physlib_turned_direction_view point;
	s_physlib_turned_direction_view direction;
};

class c_physlib_weld_part_agent;
class c_physlib_weld_shape;

/* One entry of the welder's list with typed fields. can_be_hidden is set for a vertex or edge contact on the
   child part. Every other contact stays in view, but can still hide those. */
struct s_physlib_weld_candidate
{
	s_physlib_convex_part_contact contact;
	s_physlib_weld_surface surface;
	c_physlib_weld_part_agent *agent;
	c_physlib_weld_shape const *child_geometry;
	long shape_key;
	char can_be_hidden;
	char has_contact;
};

CHECK_OFFSET(s_physlib_weld_candidate, surface, 0x50);
CHECK_OFFSET(s_physlib_weld_candidate, agent, 0x70);
CHECK_SIZE(s_physlib_weld_candidate, 0x80);

/* This view of c_physlib_weld_entry_array has only the pointer to its entries. The caller of the culling
   function passes the first and end index separately. Culling swaps hidden candidates to the end of that range. */
struct s_physlib_weld_range
{
	s_physlib_weld_candidate *data;
};

/* One contact's surface point and normal form the ray that tests the other contacts. */
struct s_physlib_welding_surface_ray
{
	__m128 start;
	__m128 direction;
};

struct s_physlib_welded_contact_answer
{
	char value;

	s_physlib_welded_contact_answer(bool value_) : value((char)value_) {}
};

/* The limits of the first test below, a view of the world's collision settings
   (physlib_weld_contact_visibility.cpp). */
struct s_physlib_weld_limits;

class c_physlib_contact_welding_test
{
public:
	/* Returns true if the contact at surface stays visible from the contact that forms the ray.
	   A separation below -0.1 always keeps it visible. Otherwise the ray hides it if the normals'
	   dot product is below the alignment limit and the signed distance along the ray is at most
	   the plane tolerance. */
	s_physlib_welded_contact_answer physlib_weld_contact_is_visible(s_physlib_welding_surface_ray const *ray,
		s_physlib_weld_surface const *surface, s_physlib_weld_limits const *limits);

	/* Moves hidden contacts to the end of the range and returns the new end index. */
	int physlib_weld_cull_hidden_contacts(s_physlib_welding_surface_ray const *ray, s_physlib_weld_range *entries,
		int first, int end, s_physlib_weld_limits const *limits);
};

#endif
