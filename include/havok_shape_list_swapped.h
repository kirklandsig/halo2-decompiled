/* With the shape list as the second body, the agent swaps the pair, queries the list first and turns
   the results back into the caller's order. */

#ifndef HAVOK_SHAPE_LIST_SWAPPED_H
#define HAVOK_SHAPE_LIST_SWAPPED_H

#include "havok_query_flags.h"

struct s_havok_shape_list_side;
struct s_havok_shape_list_dispatch_shape;
struct s_havok_shape_list_query_input;
struct s_havok_shape_list_cast_query;
struct s_havok_shape_list_contact_array;

/* This view of c_havok_shape_list_agent has no virtual methods and no base to match the original's code. */
#define c_havok_shape_list_swapped_view c_havok_shape_list_agent
class c_havok_shape_list_swapped_view
{
public:
	/* Run the child queries and update the child agents when the filter changes.
	   These methods take the list first for either order of the original pair.
	   The list body supplies the shape and placement. The long arguments hold addresses of
	   the other body, the query input, the collectors or the contact array pointer. */
	void havok_shape_list_agent_penetrations(s_havok_shape_list_side const *list_body, long other_body,
		long input, c_havok_shape_list_stop_collector *collector);
	void havok_shape_list_agent_closest_points(s_havok_shape_list_side const *list_body, long other_body,
		long input, long output_collector);
	void havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *list_body, long other, long query,
		long collector, long start_collector);
	void havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *list_body, long other_body,
		long input, long hits);
	void havok_shape_list_agent_update_filter(s_havok_shape_list_side const *list_body,
		s_havok_shape_list_dispatch_shape **other, s_havok_shape_list_query_input const *context);

	/* Test for overlap, find closest points or cast the pair when the list comes second.
	   Swap the bodies for the child query and report hits in the caller's original order.
	   A cast reverses the displacement and converts both moving and initial hits back. */
	void havok_shape_list_agent_penetrations_swapped(long other_body, s_havok_shape_list_side const *list_body,
		long input, long output_collector);
	void havok_shape_list_agent_closest_points_swapped(long other_body,
		s_havok_shape_list_side const *list_body, long input, long output_collector);
	void havok_shape_list_agent_linear_cast_swapped(long other, s_havok_shape_list_side const *list_body,
		s_havok_shape_list_cast_query const *query, long collector, long start_collector);

	/* Appends contacts between the list's children and the other body.
	   It reverses the normals of the new contacts and leaves earlier contacts untouched. */
	void havok_shape_list_agent_collect_contacts_swapped(long other_body,
		s_havok_shape_list_side const *list_body, long input, s_havok_shape_list_contact_array **hits);

	/* Updates the child agents when the collision filter changes.
	   Puts the list first and checks each child against the other body.
	   Creates agents for newly accepted children, refreshes continuing agents
	   and replaces newly rejected agents with the shared empty agent. */
	void havok_shape_list_agent_update_filter_swapped(s_havok_shape_list_dispatch_shape **other,
		s_havok_shape_list_side const *list_body, s_havok_shape_list_query_input const *context);
};
#undef c_havok_shape_list_swapped_view

#endif
