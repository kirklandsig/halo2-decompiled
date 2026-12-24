#ifndef HAVOK_MULTISPHERE_AGENTS_H
#define HAVOK_MULTISPHERE_AGENTS_H
// Havok (third-party physics library): the multisphere agent used with the
// two bodies the other way round. It is built with the bodies swapped, and
// the contacts its collision step adds have their normals flipped back.
#include "havok_multisphere_dispatch.h"
#include "havok_flip_collectors.h"

// the input of a query: the dispatcher first
struct s_havok_collision_input
{
	s_havok_dispatch *dispatcher;
	long unknown04;
	long unknown08;
	long unknown0c;
};

// the input of a linear cast: a query's input, then the path cast along
struct s_havok_linear_cast_query
{
	s_havok_collision_input collision;
	__m128 path;
	long minimum_approach;
	long path_length;
};

// a contact added by a collision step: a point, its normal and the rest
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

// the output a collision step adds its contacts to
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
	// the queries with the bodies swapped and the collector flipped
	// (retail 0x2e8ce0, 0x2e8d40, 0x2e8e90)
	virtual void havok_multisphere_agent_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void havok_multisphere_agent_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void havok_multisphere_agent_linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector);
	// the collision step with the bodies swapped (retail 0x2e8da0)
	virtual void havok_multisphere_agent_collect_contacts(s_havok_child_query_body const *a, void const *b, void const *input, void *collector);
	virtual void is_symmetric(bool *result) { *result = true; }
};

void __cdecl havok_multisphere_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector);
void __cdecl havok_multisphere_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector);
void __cdecl havok_multisphere_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector);

c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager);
#endif
