/* The capsule and triangle agent keeps the triangle measurements and up to three contact IDs.
   The reversed agent restores triangle-first order when reporting a hit. */

#ifndef HAVOK_CAPSULE_TRIANGLE_H
#define HAVOK_CAPSULE_TRIANGLE_H

#include "havok_agent_queries.h"
#include "shape_pair_queries.h"
#include "layout_checks.h"
#include <xmmintrin.h>
#include "havok_transform_agent.h"
#include "havok_triangle_measures.h"

/* The agent reads only the three local corners of the triangle shape. */
struct s_havok_capsule_query_triangle
{
	enum { k_triangle_corner_count = 3 };

	char field_0[0x10];
	__m128 vertices[k_triangle_corner_count];
};

/* Computes inverse edge lengths, twice the area and its reciprocal from the corners. */
void __cdecl havok_triangle_get_normalization_factors(__m128 const *vertices, s_havok_triangle_measures *measures);

/* The capsule comes first. The contact manager supplies IDs as contacts appear. */
class c_havok_capsule_triangle_agent : public c_shape_pair_queries
{
public:
	enum { k_invalid_contact_id = 0xffff };

	unsigned short first_contact_id;
	unsigned short second_contact_id;
	unsigned short third_contact_id;
	s_havok_triangle_measures measures;

	__forceinline c_havok_capsule_triangle_agent(s_havok_capsule_query_triangle const **triangle, long manager) :
		c_shape_pair_queries(manager)
	{
		first_contact_id = k_invalid_contact_id;
		second_contact_id = k_invalid_contact_id;
		third_contact_id = k_invalid_contact_id;
		havok_triangle_get_normalization_factors((*triangle)->vertices, &measures);
	}
	virtual void get_penetrations(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		((c_havok_capsule_triangle_overlap *)this)->havok_capsule_triangle_agent_penetrations(capsule_body,
			triangle_body, input, collector);
	}
	virtual void get_closest_points(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		((c_havok_capsule_triangle_distance *)this)->havok_capsule_triangle_agent_closest(capsule_body,
			triangle_body, input, collector);
	}
	virtual void process_contacts(
		void const *capsule_body, void const *triangle_body, void const *input,
		s_havok_collision_output *collector)
	{
		((c_havok_capsule_triangle_update *)this)->havok_capsule_triangle_agent_update(capsule_body,
			triangle_body, input, collector);
	}
	/* Releases the active IDs and deletes the agent. */
	virtual void cleanup();

protected:
	/* The same queries for c_havok_triangle_capsule_agent, which overrides the virtual functions and calls
	   these with the two sides exchanged. */
	void havok_capsule_triangle_agent_penetrations(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		c_havok_capsule_triangle_agent::get_penetrations(capsule_body, triangle_body, input, collector);
	}
	void havok_capsule_triangle_agent_closest(
		void const *capsule_body, void const *triangle_body, void const *input, void *collector)
	{
		c_havok_capsule_triangle_agent::get_closest_points(capsule_body, triangle_body, input, collector);
	}
	void havok_capsule_triangle_agent_update(
		void const *capsule_body, void const *triangle_body, void const *input,
		s_havok_collision_output *collector)
	{
		c_havok_capsule_triangle_agent::process_contacts(capsule_body, triangle_body, input, collector);
	}
};

/* The agent of a triangle and a capsule, in that order. Its queries exchange the two sides and turn the
   results back. */
class c_havok_triangle_capsule_agent : public c_havok_capsule_triangle_agent
{
public:
	__forceinline c_havok_triangle_capsule_agent(s_havok_capsule_query_triangle const **triangle, long manager) :
		c_havok_capsule_triangle_agent(triangle, manager)
	{
	}
	virtual void get_penetrations(
		void const *triangle_body, void const *capsule_body, void const *input, void *collector);
	virtual void get_closest_points(
		void const *triangle_body, void const *capsule_body, void const *input, void *collector);
	virtual void process_contacts(
		void const *triangle_body, void const *capsule_body, void const *input,
		s_havok_collision_output *collector);
};

CHECK_OFFSET(c_havok_capsule_triangle_agent, measures, 0x14);
CHECK_SIZE(c_havok_capsule_triangle_agent, 0x28);

#endif
