// When the second body is a multisphere, the agent swaps the bodies for collision tests.
// Query collectors restore the original order, and the collision step flips the new contact normals.

#ifndef HAVOK_MULTISPHERE_AGENTS_H
#define HAVOK_MULTISPHERE_AGENTS_H
#include "havok_multisphere_dispatch.h"
#include "havok_flip_collectors.h"

struct s_havok_collision_input
{
	s_havok_dispatch *dispatcher;
	long unknown04;
	long unknown08;
	long unknown0c;
};

// The cast extends the collision input with the path along which the first body moves.
struct s_havok_linear_cast_query
{
	s_havok_collision_input collision;
	__m128 path;
	long minimum_approach;
	long path_length;
};

struct s_havok_agent_contact_point
{
	__m128 position;
	__m128 normal;
	long unknown20[4];
};

struct s_havok_agent_contact_points
{
	s_havok_agent_contact_point *data;
	long count;
};

struct s_havok_collision_output
{
	s_havok_agent_contact_points *points;
};

class c_havok_symmetric_multisphere_agent : public c_havok_multisphere_agent
{
public:
	c_havok_symmetric_multisphere_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
		: c_havok_multisphere_agent(b, a, input, manager)
	{
	}
	virtual void havok_multisphere_agent_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void havok_multisphere_agent_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void havok_multisphere_agent_linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	virtual void havok_multisphere_agent_collect_contacts(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void is_symmetric(bool *result) { *result = true; }
};

void __cdecl havok_multisphere_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector);
void __cdecl havok_multisphere_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector);
void __cdecl havok_multisphere_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector);

c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
#endif
