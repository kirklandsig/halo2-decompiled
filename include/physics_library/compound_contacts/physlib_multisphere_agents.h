/* A multisphere is a shape made of up to eight spheres. Each child agent tests one sphere against the other body.
   The factories create multisphere collision agents for either body order. The standalone queries
   run without a stored agent. When the multisphere comes second, both the swapped agent and the
   standalone queries put it first for the sphere tests. Query collectors restore the original
   order, and the collision step flips the new contact normals. */

#ifndef PHYSLIB_MULTISPHERE_AGENTS_H
#define PHYSLIB_MULTISPHERE_AGENTS_H
#include "physlib_multisphere_dispatch.h"
#include "physlib_flip_collectors.h"
#include "physlib_collision_output.h"

/* The settings of a collision query: the dispatcher that supplies the handlers, the filter, the contact
   distance and the cast settings.
   A cast copies the world query settings and supplies its own tolerance.
   Reversing the cast preserves all four words. */
struct s_physlib_collision_input
{
	s_physlib_dispatch *dispatcher;
	long collision_filter;
	long tolerance; /* Contact distance copied as the bits of a float. */
	long config; /* Pointer to the pair cast's tolerance and iteration settings. */
};

/* A linear cast supplies the query settings, displacement and distance limits.
   Child queries take the address of header.dispatcher so they can look up the sphere handler
   and pass it the full input. s_physlib_swapped_cast_query stores the pointer as a word.
   Both views copy the float bits that s_physlib_linear_cast_input uses for distance tests. */
struct s_physlib_linear_cast_query
{
	s_physlib_collision_input header;
	__m128 displacement; /* Full displacement of the first body. */
	long minimum_approach; /* Float bits. The closing distance along the normal must exceed this value. */
	long extra_tolerance; /* Float bits. The pair cast adds this length to the closest point search tolerance. */
};

/* This agent puts the spheres first for each test and reverses only the new contact normals. */
class c_physlib_multisphere_agent_swapped : public c_physlib_multisphere_agent
{
public:
	c_physlib_multisphere_agent_swapped(
		s_physlib_child_query_body const *other_body, s_physlib_transform_agent_side const *multisphere_body,
		s_physlib_dispatch *const *input, void *manager)
		: c_physlib_multisphere_agent(multisphere_body, other_body, input, manager)
	{
	}

	/* Reports overlapping pairs in the caller's body order. The flipped collector never copies
	   back the caller's early_out flag, so the caller cannot stop the sphere loop. */
	virtual void physlib_multisphere_agent_penetrations(
		s_physlib_transform_agent_side const *other_body, s_physlib_transform_agent_side const *multisphere_body,
		void const *input, void *collector);
	/* Reports closest points and normals in the caller's body order. */
	virtual void physlib_multisphere_agent_closest_points(
		s_physlib_transform_agent_side const *other_body, s_physlib_transform_agent_side const *multisphere_body,
		void const *input, void *collector);

	/* Casts the other body against the multisphere by moving the spheres along the reverse path.
	   The base cast reuses the first stored agent for every sphere it tests. */
	virtual void physlib_multisphere_agent_linear_cast(
		s_physlib_transform_agent_side const *other_body, s_physlib_transform_agent_side const *multisphere_body,
		void const *input, void *collector, void *start_collector);
	/* Appends contacts to the output array and reverses only the normals just added. */
	virtual void physlib_multisphere_agent_collect_contacts(
		s_physlib_transform_agent_side const *other_body, s_physlib_transform_agent_side const *multisphere_body,
		void const *input, void *collision_output);
	virtual void is_swapped(bool *result) { *result = true; }
};

/* Tests each sphere for overlap with the other body and reports pairs in the caller's order.
   The pair collector reverses each hit without passing the stop flag back to the sphere loop. */
void __cdecl physlib_multisphere_query_penetrations_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_dispatch *const *input, c_physlib_collision_body_pair_collector *collector);

/* Finds the closest points between each sphere and the other body. The collector receives the bodies
   and normals in the caller's order. */
void __cdecl physlib_multisphere_query_closest_points_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_dispatch *const *input, c_physlib_collision_point_collector *collector);

/* Cast the other body against the multisphere by moving the spheres along the opposite path.
   The optional start collector receives the initial contacts. */
void __cdecl physlib_multisphere_query_linear_cast_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_linear_cast_query const *input, c_physlib_collision_point_collector *collector,
	c_physlib_collision_point_collector *start_collector);

/* Create a collision agent for a pair with the multisphere first.
   The agent keeps each child agent the dispatcher supplies for a sphere. */
c_physlib_multisphere_agent *__cdecl physlib_multisphere_agent_create(
	s_physlib_transform_agent_side const *multisphere_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *manager);
c_physlib_multisphere_agent *__cdecl physlib_multisphere_agent_create_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_dispatch *const *input, void *manager);

#endif
