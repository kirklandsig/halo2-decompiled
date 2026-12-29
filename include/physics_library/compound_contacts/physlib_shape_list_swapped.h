/* A shape list is a collision shape made of child shapes. Its agent, c_physlib_shape_list_agent, holds one slot
   per child. Each accepted child's agent tests it against the other body. Rejected children share an empty agent.
   The list comes first in these tests.
   With the shape list as the second body, the agent swaps the pair, queries the list first and turns
   the results back into the caller's order. The methods named swapped below do that. */

#ifndef PHYSLIB_SHAPE_LIST_SWAPPED_H
#define PHYSLIB_SHAPE_LIST_SWAPPED_H

#include "physlib_query_flags.h"

struct s_physlib_shape_list_body;
struct s_physlib_shape_list_dispatch_shape;
struct s_physlib_shape_list_query_input;
struct s_physlib_shape_list_cast_query;
struct s_physlib_shape_list_contact_array;

/* This view of c_physlib_shape_list_agent has no virtual methods and no base to match the original's code. */
#define c_physlib_shape_list_swapped_view c_physlib_shape_list_agent
class c_physlib_shape_list_swapped_view
{
public:
	/* Query the child agents in list order. list_body supplies the child shapes and their placement.
	   The long arguments hold addresses of the other body, the query input and the collectors. hits is the address
	   of a pointer to the contact array.
	   penetrations reports overlapping pairs and stops after the child that sets the collector's done flag.
	   The other three queries ask every child. linear_cast sends hits along the path to collector.
	   start_collector receives contacts at the start of the cast, or is zero if the caller wants none. */
	void physlib_shape_list_agent_penetrations(s_physlib_shape_list_body const *list_body, long other_body,
		long input, c_physlib_shape_list_stop_collector *collector);
	void physlib_shape_list_agent_closest_points(s_physlib_shape_list_body const *list_body, long other_body,
		long input, long output_collector);
	void physlib_shape_list_agent_linear_cast(s_physlib_shape_list_body const *list_body, long other, long query,
		long collector, long start_collector);
	void physlib_shape_list_agent_collect_contacts(s_physlib_shape_list_body const *list_body, long other_body,
		long input, long hits);

	/* Checks every child against the current collision filter and updates its agent.
	   An accepted child gets a new agent if its slot holds the shared empty agent. Otherwise its agent stays and
	   is updated. A newly rejected child releases its agent and takes the shared empty agent.
	   A child that remains rejected keeps the shared empty agent.
	   other points to the other body's shape pointer. */
	void physlib_shape_list_agent_update_filter(s_physlib_shape_list_body const *list_body,
		s_physlib_shape_list_dispatch_shape **other, s_physlib_shape_list_query_input const *context);

	/* Query the pair with the list second and report hits in the caller's order.
	   penetrations_swapped tests every child. Its own collector never sets done, even if the caller's collector
	   asks to stop. closest_points_swapped moves each point to the list child and reverses the normal.
	   linear_cast_swapped reverses the displacement and the hit normals. It moves each hit by the original
	   displacement times the fourth component of the position. That component holds the fraction of the path
	   for a moving hit and the signed separation for a contact at the start. */
	void physlib_shape_list_agent_penetrations_swapped(long other_body, s_physlib_shape_list_body const *list_body,
		long input, long output_collector);
	void physlib_shape_list_agent_closest_points_swapped(long other_body,
		s_physlib_shape_list_body const *list_body, long input, long output_collector);
	void physlib_shape_list_agent_linear_cast_swapped(long other, s_physlib_shape_list_body const *list_body,
		s_physlib_shape_list_cast_query const *query, long collector, long start_collector);

	/* Appends contacts between the list's children and the other body.
	   It reverses the normals of the new contacts and leaves earlier contacts untouched. */
	void physlib_shape_list_agent_collect_contacts_swapped(long other_body,
		s_physlib_shape_list_body const *list_body, long input, s_physlib_shape_list_contact_array **hits);

	/* Updates the child agents for a pair with the list second.
	   It passes the list first to physlib_shape_list_agent_update_filter. */
	void physlib_shape_list_agent_update_filter_swapped(s_physlib_shape_list_dispatch_shape **other,
		s_physlib_shape_list_body const *list_body, s_physlib_shape_list_query_input const *context);
};
#undef c_physlib_shape_list_swapped_view

#endif
