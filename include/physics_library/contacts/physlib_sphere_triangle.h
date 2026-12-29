/* Sphere and triangle agents keep a single contact ID and cache the triangle's
   barycentric terms for repeated queries in either shape order. The terms come from the triangle's edges and
   tell where on the triangle a point lies. */

#ifndef PHYSLIB_SPHERE_TRIANGLE_H
#define PHYSLIB_SPHERE_TRIANGLE_H

#include "single_contact_pair.h"
#include "layout_checks.h"
#include "physlib_shape_type_names.h"
#include <xmmintrin.h>
#include "physlib_triangle_distance_queries.h"
#include "physlib_query_transform.h"

// Both shapes supply a radius. Only the triangle supplies corners.
struct s_physlib_sphere_triangle_test_shape
{
	char shape_header[0xc];
	float radius;
	__m128 corners[k_physlib_triangle_corner_count];
};

struct s_physlib_sphere_triangle_test_body
{
	s_physlib_sphere_triangle_test_shape const *shape;
	long key; /* Child key in the parent shape, -1 for a standalone shape. */
	s_physlib_query_placement const *placement;
	s_physlib_sphere_triangle_test_body const *parent;
};

/* The constructor reads only the triangle's local corners. Queries use s_physlib_sphere_triangle_test_shape
   to read the radius as well. */
struct s_physlib_sphere_query_triangle
{
	char shape_header[0x10]; /* Includes the rounding radius. */
	__m128 corners[k_physlib_triangle_corner_count];
};

/* The pair keeps its contact ID until the gap reaches the tolerance.
   When a sphere touches a surface made of many triangles, the sphere welder (physlib_sphere_contact_welding.cpp)
   keeps such an agent for each triangle nearby and drops contacts that repeat one another. It reads id and
   terms through a view of its own, c_physlib_triangle_part_agent.
   In both constructors, triangle points to the triangle body. Its first field, *triangle, points to the shape.
   contact_owner is the address of the contact manager that assigns contact IDs. */
class c_physlib_sphere_triangle_agent : public c_single_contact_pair
{
public:
	unsigned short id; /* k_physlib_contact_id_none until the owner accepts a contact or after a miss. */
	float terms[k_physlib_triangle_term_count]; /* Computed once from the local corners. */

	__forceinline c_physlib_sphere_triangle_agent(s_physlib_sphere_query_triangle const **triangle,
		long contact_owner) :
		c_single_contact_pair(contact_owner)
	{
		id = k_physlib_contact_id_none;
		physlib_triangle_prepare_barycentric_terms((*triangle)->corners, terms);
	}

	/* Report the pair once on strict overlap. The input tolerance is ignored. */
	virtual void get_penetrations(void const *sphere_body, void const *triangle_body, void const *input,
		void *collector);

	/* Report a point on the rounded triangle for a gap below tolerance. */
	virtual void get_closest_points(void const *sphere_body, void const *triangle_body, void const *query,
		void *collector);

	/* Updates the contact and appends its point to output. A new contact needs an ID from the contact
	   manager. If the manager refuses, the agent removes the point. A miss releases any previous ID. */
	virtual void process_contacts(void const *sphere_body, void const *triangle_body, void const *query,
		s_physlib_collision_output *output);
};

/* The dispatcher uses this agent when the triangle comes first. */
class c_physlib_triangle_sphere_agent : public c_physlib_sphere_triangle_agent
{
public:
	__forceinline c_physlib_triangle_sphere_agent(s_physlib_sphere_query_triangle const **triangle,
		long contact_owner) :
		c_physlib_sphere_triangle_agent(triangle, contact_owner)
	{
	}

	/* Report overlapping pairs in triangle-first order. */
	virtual void get_penetrations(void const *triangle_body, void const *sphere_body, void const *input,
		void *collector);

	/* Move the point to the sphere surface and reverse the normal to face the triangle. */
	virtual void get_closest_points(void const *triangle_body, void const *sphere_body, void const *input,
		void *collector);

	/* Runs the sphere-first contact update and reverses only the normals it adds.
	   The point stays on the triangle. */
	virtual void process_contacts(void const *triangle_body, void const *sphere_body, void const *input,
		s_physlib_collision_output *output);
};

CHECK_OFFSET(c_physlib_sphere_triangle_agent, owner, 0x8);
CHECK_OFFSET(c_physlib_sphere_triangle_agent, id, 0xc);
CHECK_OFFSET(c_physlib_sphere_triangle_agent, terms, 0x10);
CHECK_SIZE(c_physlib_sphere_triangle_agent, 0x20);

#endif
