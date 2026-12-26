/* Sphere and triangle agents keep a single contact ID and cache the triangle's
   barycentric terms for repeated queries in either shape order. */

#ifndef HAVOK_SPHERE_TRIANGLE_H
#define HAVOK_SPHERE_TRIANGLE_H

#include "single_contact_pair.h"
#include "layout_checks.h"
#include "havok_shape_type_names.h"
#include <xmmintrin.h>
#include "havok_triangle_distance_queries.h"

// Both shapes supply a radius. Only the triangle supplies corners.
struct s_havok_sphere_triangle_test_shape
{
	char unknown0[0xc];
	float radius;
	__m128 corners[k_havok_triangle_corner_count];
};

struct s_havok_sphere_triangle_test_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_sphere_triangle_test_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_test_transform transform;
};

struct s_havok_sphere_triangle_test_body
{
	s_havok_sphere_triangle_test_shape const *shape;
	long key;
	s_havok_sphere_triangle_test_placement const *placement;
	s_havok_sphere_triangle_test_body const *parent;
};

struct s_havok_sphere_triangle_test_input
{
	void *dispatcher;
	void *filter;
	float tolerance;
};

/* The sphere agent reads the corners in the triangle frame. */
struct s_havok_sphere_query_triangle
{
	char shape_header[0x10]; /* Includes the rounding radius. */
	__m128 corners[k_havok_triangle_corner_count];
};

/* The pair keeps its contact ID until the gap reaches the tolerance.
   The welder uses c_havok_triangle_part_agent to handle other part types too. */
class c_havok_sphere_triangle_agent : public c_single_contact_pair
{
public:
	unsigned short id; /* k_havok_contact_id_none until the owner accepts a contact or after a miss. */
	float terms[k_havok_triangle_term_count]; /* Computed once from the local corners. */

	__forceinline c_havok_sphere_triangle_agent(s_havok_sphere_query_triangle const **triangle,
		long contact_owner) :
		c_single_contact_pair(contact_owner)
	{
		id = k_havok_contact_id_none;
		havok_triangle_prepare_barycentric_terms((*triangle)->corners, terms);
	}

	/* Report the pair once on strict overlap. The input tolerance is ignored. */
	virtual void get_penetrations(void const *sphere_body, void const *triangle_body, void const *input,
		void *collector);

	/* Report a point on the rounded triangle for a gap below tolerance. */
	virtual void get_closest_points(void const *sphere_body, void const *triangle_body, void const *query,
		void *collector);

	/* Keeps the point only if the owner accepts it. A miss releases any previous ID. */
	virtual void process_contacts(void const *sphere_body, void const *triangle_body, void const *query,
		s_havok_collision_output *collector);
};

/* The dispatcher uses this agent when the triangle comes first. */
class c_havok_triangle_sphere_agent : public c_havok_sphere_triangle_agent
{
public:
	__forceinline c_havok_triangle_sphere_agent(s_havok_sphere_query_triangle const **triangle,
		long contact_owner) :
		c_havok_sphere_triangle_agent(triangle, contact_owner)
	{
	}

	/* Report overlapping pairs in triangle-first order. */
	virtual void get_penetrations(void const *triangle_body, void const *sphere_body, void const *input,
		void *collector);

	/* Move the point to the sphere surface and reverse the normal to face the triangle. */
	virtual void get_closest_points(void const *triangle_body, void const *sphere_body, void const *input,
		void *collector);

	/* Reverse only the normals appended by this pair. */
	virtual void process_contacts(void const *triangle_body, void const *sphere_body, void const *input,
		s_havok_collision_output *collector);
};

CHECK_OFFSET(c_havok_sphere_triangle_agent, owner, 0x8);
CHECK_OFFSET(c_havok_sphere_triangle_agent, id, 0xc);
CHECK_OFFSET(c_havok_sphere_triangle_agent, terms, 0x10);
CHECK_SIZE(c_havok_sphere_triangle_agent, 0x20);

#endif
