#ifndef SPHERE_CAPSULE_PAIR_H
#define SPHERE_CAPSULE_PAIR_H
// Havok (third-party physics library): the agents that keep the one contact of a sphere and a capsule, for
// either order of the two sides. index is the number of that contact, or -1 when there is none.
#include "single_contact_pair.h"
#include "havok_pair_collector.h"
#include <stddef.h>

struct s_havok_swapped_contact_collector;

// the agent for a sphere and a capsule, in that order
class c_havok_sphere_capsule_agent : public c_single_contact_pair
{
public:
	union { short index; unsigned short id; };
	explicit c_havok_sphere_capsule_agent(long value) : c_single_contact_pair(value), index(-1) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		havok_sphere_capsule_agent_penetrations((s_havok_sphere_capsule_body const *)a, (s_havok_sphere_capsule_body const *)b, input, (c_havok_capsule_overlap_collector *)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
	void havok_sphere_capsule_agent_penetrations(s_havok_sphere_capsule_body const *a, s_havok_sphere_capsule_body const *b, void const *input, c_havok_capsule_overlap_collector *collector);
	// the queries of this class, for the agent with the sides swapped
	void havok_sphere_capsule_query_contact(void const *a, void const *b, void const *input, void *collector)
	{
		c_havok_sphere_capsule_agent::get_closest_points(a, b, input, collector);
	}
	void havok_sphere_capsule_update_contact(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		c_havok_sphere_capsule_agent::process_contacts(a, b, input, collector);
	}
};

// The agent for a capsule and a sphere, in that order. It swaps the sides, runs the queries for a sphere and
// a capsule, and turns the results back.
class c_havok_capsule_sphere_agent : public c_havok_sphere_capsule_agent
{
public:
	explicit c_havok_capsule_sphere_agent(long value) : c_havok_sphere_capsule_agent(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		havok_capsule_sphere_agent_penetrations((s_havok_sphere_capsule_body const *)a, (s_havok_sphere_capsule_body const *)b, input, (c_havok_capsule_overlap_collector *)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
	void havok_capsule_sphere_agent_penetrations(s_havok_sphere_capsule_body const *a, s_havok_sphere_capsule_body const *b, void const *input, c_havok_capsule_overlap_collector *collector);
};

typedef char assert_sphere_capsule_pair_id[(offsetof(c_havok_sphere_capsule_agent, id) == offsetof(c_havok_single_contact_view, id)) ? 1 : -1];
typedef char assert_sphere_capsule_pair_size[(sizeof(c_havok_sphere_capsule_agent) == 0x10) ? 1 : -1];
#endif
