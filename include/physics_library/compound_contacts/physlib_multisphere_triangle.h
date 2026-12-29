/* Collision agents for a multisphere (up to eight spheres in one shape) and a triangle. They keep a contact ID
   for each sphere and cache the triangle's barycentric terms, the edge and area measures that turn a point
   into weights for the three corners. The overlap query reports the pair once on the first overlap.
   The closest point query reports one point per sphere below tolerance. Contact updates append
   accepted points to a list shared by all pairs. */

#ifndef PHYSLIB_MULTISPHERE_TRIANGLE_H
#define PHYSLIB_MULTISPHERE_TRIANGLE_H

#include "physlib_agent_queries.h"
#include "shape_pair_queries.h"
#include "layout_checks.h"
#include "physlib_shape_type_names.h"
#include <xmmintrin.h>
#include "physlib_triangle_distance_queries.h"

/* The triangle shape as the agents below read it. The corners are in the triangle's own frame. */
struct s_physlib_multisphere_triangle_corners
{
	char shape_header[0x10]; /* Includes the rounding radius. */
	__m128 corners[k_physlib_triangle_corner_count];
};

/* The agent keeps one contact per sphere as long as the gap stays below tolerance.
   c_physlib_multisphere_update_view accesses the same slots through a typed contact owner. */
class c_physlib_multisphere_triangle_agent : public c_shape_pair_queries
{
public:
	float terms[k_physlib_triangle_term_count]; /* Computed once from the local corners. */

	/* Sphere i uses slot sphere_count - 1 - i. An unused slot holds k_physlib_contact_id_none. */
	unsigned short contact_ids[k_physlib_multisphere_capacity];

	/* The first word of the triangle's body is the address of its shape.
	   manager is the address of the pair's contact manager. */
	__forceinline c_physlib_multisphere_triangle_agent(s_physlib_multisphere_triangle_corners const **triangle_body,
		long manager) :
		c_shape_pair_queries(manager)
	{
		for (int i = 0; i < k_physlib_multisphere_capacity; i++)
		{
			contact_ids[i] = k_physlib_contact_id_none;
		}
		physlib_triangle_prepare_barycentric_terms((*triangle_body)->corners, terms);
	}

	/* Report the pair once on strict overlap. The input tolerance is ignored. */
	virtual void get_penetrations(void const *multisphere_body, void const *triangle_body, void const *input,
		void *collector);

	/* Report a world point on the rounded triangle for each gap below tolerance. Its fourth component holds the signed gap. */
	virtual void get_closest_points(void const *multisphere_body, void const *triangle_body, void const *input,
		void *collector);

	/* Updates the contact of each sphere and appends its point on the sphere surface to the output.
	   A new contact is dropped if the contact manager gives it no ID. */
	virtual void process_contacts(void const *multisphere_body, void const *triangle_body, void const *input,
		s_physlib_collision_output *output)
	{
		((c_physlib_multisphere_update_view *)this)->physlib_multisphere_triangle_agent_update(multisphere_body,
			triangle_body, input, output);
	}

	/* Release all live IDs and delete the agent. */
	virtual void cleanup();

protected:
	/* Run the overlap test, closest point query and contact update with the multisphere first.
	   The triangle-first agent calls these helpers directly to avoid dispatching back to its own methods. */
	void physlib_multisphere_triangle_test_overlap(void const *multisphere_body, void const *triangle_body,
		void const *input, void *collector)
	{
		c_physlib_multisphere_triangle_agent::get_penetrations(multisphere_body, triangle_body, input,
			collector);
	}
	void physlib_multisphere_triangle_get_closest_points(void const *multisphere_body, void const *triangle_body,
		void const *input, void *collector)
	{
		c_physlib_multisphere_triangle_agent::get_closest_points(multisphere_body, triangle_body, input,
			collector);
	}
	void physlib_multisphere_triangle_agent_update(void const *multisphere_body, void const *triangle_body,
		void const *input, s_physlib_collision_output *output)
	{
		c_physlib_multisphere_triangle_agent::process_contacts(multisphere_body, triangle_body, input,
			output);
	}
};

/* This agent handles pairs with the triangle first. */
class c_physlib_triangle_multisphere_agent : public c_physlib_multisphere_triangle_agent
{
public:
	__forceinline c_physlib_triangle_multisphere_agent(s_physlib_multisphere_triangle_corners const **triangle_body,
		long manager) :
		c_physlib_multisphere_triangle_agent(triangle_body, manager)
	{
	}

	/* Report the pair once on the first overlap, with the triangle first. */
	virtual void get_penetrations(void const *triangle_body, void const *multisphere_body, void const *input,
		void *collector);

	/* Move each closest point to the sphere surface and reverse its normal. */
	virtual void get_closest_points(void const *triangle_body, void const *multisphere_body, void const *input,
		void *collector);

	/* Update the sphere contacts with the triangle and reverse only the normals appended by this pair. */
	virtual void process_contacts(void const *triangle_body, void const *multisphere_body, void const *input,
		s_physlib_collision_output *output);
};

CHECK_LAYOUT(offsetof(c_physlib_multisphere_triangle_agent, terms) ==
	offsetof(c_physlib_multisphere_update_view, terms));
CHECK_LAYOUT(offsetof(c_physlib_multisphere_triangle_agent, contact_ids) == offsetof(c_physlib_multisphere_update_view, contact_ids));
CHECK_SIZE(c_physlib_multisphere_triangle_agent, sizeof(c_physlib_multisphere_update_view));

#endif
