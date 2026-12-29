/* The capsule and triangle agent keeps the triangle measurements and up to three contact IDs.
   An agent tracks a pair of shapes between physics steps. A capsule is a line segment with a radius.
   The reversed agent restores triangle-first order when reporting a hit. */

#ifndef PHYSLIB_CAPSULE_TRIANGLE_H
#define PHYSLIB_CAPSULE_TRIANGLE_H

#include "physlib_shape_type_names.h"
#include "physlib_agent_queries.h"
#include "shape_pair_queries.h"
#include "layout_checks.h"
#include <xmmintrin.h>
#include "physlib_transform_agent.h"
#include "physlib_triangle_measures.h"

/* Agent creation reads the three local corners. Contact queries also use the triangle's radius. */
struct s_physlib_capsule_query_triangle
{
	enum { k_triangle_corner_count = 3 };

	char shape_header[0xc];
	float radius;
	__m128 vertices[k_triangle_corner_count];
};

/* Computes the inverse length of the edge opposite each corner, in corner order, then twice
   the area and its reciprocal. The calculation assumes a nondegenerate triangle. */
void __cdecl physlib_triangle_get_normalization_factors(__m128 const *vertices, s_physlib_triangle_measures *measures);

enum { k_capsule_triangle_contact_count = 3 };

class c_physlib_three_contact_owner;

/* The cleanup that the capsule pair and capsule-triangle agents share. It releases the contact IDs still in use
   and deletes the agent. This view of both agents deletes through slot zero of the virtual table to match the
   original's code. */
class c_physlib_three_contact_view
{
public:
	virtual ~c_physlib_three_contact_view() {}

	long reference_data; /* Block size and reference count of the agent. */
	c_physlib_three_contact_owner *owner;
	unsigned short ids[k_capsule_triangle_contact_count];

	void physlib_three_contact_agent_cleanup();
};

/* The capsule comes first. The overlap test reports a pair if either of two contacts has negative
   separation. The closest point query reports the smaller separation if it is below tolerance.
   Only the contact update can use all three slots. */
class c_physlib_capsule_triangle_agent : public c_shape_pair_queries
{
public:
	/* The update assigns the IDs and cleanup releases those still in use. Both reach the inherited contact
	   manager through a typed pointer of their own. */
	unsigned short ids[k_capsule_triangle_contact_count];
	s_physlib_triangle_measures measures;

	__forceinline c_physlib_capsule_triangle_agent(s_physlib_capsule_query_triangle const **triangle, long manager) :
		c_shape_pair_queries(manager)
	{
		ids[0] = k_physlib_contact_id_none;
		ids[1] = k_physlib_contact_id_none;
		ids[2] = k_physlib_contact_id_none;
		physlib_triangle_get_normalization_factors((*triangle)->vertices, &measures);
	}
	virtual void get_penetrations(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		((c_physlib_capsule_triangle_overlap *)this)->physlib_capsule_triangle_agent_penetrations(capsule_body,
			triangle_body, input, collector);
	}
	virtual void get_closest_points(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		((c_physlib_capsule_triangle_distance *)this)->physlib_capsule_triangle_agent_closest(capsule_body,
			triangle_body, input, collector);
	}

	/* Updates the pair's contacts and writes the accepted contacts to the output.
	   Each slot keeps its ID while separation stays below tolerance and releases it otherwise.
	   A contact that the manager refuses gets no ID and is left out of the output. */
	virtual void process_contacts(
		void const *capsule_body, void const *triangle_body, void const *input,
		s_physlib_collision_output *output)
	{
		((c_physlib_capsule_triangle_update *)this)->physlib_capsule_triangle_agent_update(capsule_body,
			triangle_body, input, output);
	}
	/* Releases the active IDs and deletes the agent. */
	virtual void cleanup();

protected:
	/* Call the capsule-first implementations directly, bypassing the virtual overrides.
	   c_physlib_triangle_capsule_agent exchanges the two sides before calling these functions. */
	void physlib_capsule_triangle_agent_penetrations(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		c_physlib_capsule_triangle_agent::get_penetrations(capsule_body, triangle_body, input, collector);
	}
	void physlib_capsule_triangle_agent_closest(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		c_physlib_capsule_triangle_agent::get_closest_points(capsule_body, triangle_body, input, collector);
	}
	void physlib_capsule_triangle_agent_update(
		void const *capsule_body, void const *triangle_body, void const *input,
		s_physlib_collision_output *output)
	{
		c_physlib_capsule_triangle_agent::process_contacts(capsule_body, triangle_body, input, output);
	}
};

/* With the triangle first, the closest point query moves the point to the capsule and reverses
   the normal. The contact update reverses only the normals of newly appended contacts. */
class c_physlib_triangle_capsule_agent : public c_physlib_capsule_triangle_agent
{
public:
	__forceinline c_physlib_triangle_capsule_agent(s_physlib_capsule_query_triangle const **triangle, long manager) :
		c_physlib_capsule_triangle_agent(triangle, manager)
	{
	}
	virtual void get_penetrations(
		void const *triangle_body, void const *capsule_body, void const *input, void *collector);
	virtual void get_closest_points(
		void const *triangle_body, void const *capsule_body, void const *input, void *collector);
	virtual void process_contacts(
		void const *triangle_body, void const *capsule_body, void const *input,
		s_physlib_collision_output *output);
};

CHECK_OFFSET(s_physlib_capsule_query_triangle, radius, 0xc);
CHECK_OFFSET(c_physlib_capsule_triangle_agent, ids, 0xc);
CHECK_OFFSET(c_physlib_capsule_triangle_agent, measures, 0x14);
CHECK_SIZE(c_physlib_capsule_triangle_agent, 0x28);

#endif
