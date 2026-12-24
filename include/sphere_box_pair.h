#ifndef SPHERE_BOX_PAIR_H
#define SPHERE_BOX_PAIR_H
// Havok (third-party physics library): the agents that keep the one contact of a sphere and a box, for either
// order of the two sides. index is the number of that contact, or -1 when there is none.
#include "single_contact_pair.h"
#include "havok_agent_queries.h"

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;

// the overlap queries of both agents; value is the address of the collector
class c_havok_sphere_box_overlap
{
public:
	void havok_sphere_box_agent_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, c_havok_sphere_box_overlap_collector *collector);
	void havok_box_sphere_agent_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, long value);
};

// the agent for a sphere and a box, in that order
class c_havok_sphere_box_agent : public c_single_contact_pair
{
public:
	short index;
	explicit c_havok_sphere_box_agent(long value) : c_single_contact_pair(value), index(-1) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_sphere_box_overlap *)this)->havok_sphere_box_agent_penetrations((s_havok_sphere_box_body const *)a, (s_havok_sphere_box_body const *)b, input, (c_havok_sphere_box_overlap_collector *)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_sphere_box_closest_view *)this)->havok_sphere_box_agent_closest(a, b, input, collector);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_sphere_box_update *)this)->havok_sphere_box_agent_update(a, b, input, collector);
	}

protected:
	// the queries of this class, for the agent with the sides swapped
	void havok_sphere_box_agent_closest(void const *a, void const *b, void const *input, void *collector)
	{
		c_havok_sphere_box_agent::get_closest_points(a, b, input, collector);
	}
	void havok_sphere_box_agent_update(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		c_havok_sphere_box_agent::process_contacts(a, b, input, collector);
	}
};

// The agent for a box and a sphere, in that order. It swaps the sides, runs the queries for a sphere and a
// box, and turns the results back.
class c_havok_box_sphere_agent : public c_havok_sphere_box_agent
{
public:
	explicit c_havok_box_sphere_agent(long value) : c_havok_sphere_box_agent(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_sphere_box_overlap *)this)->havok_box_sphere_agent_penetrations((s_havok_sphere_box_body const *)a, (s_havok_sphere_box_body const *)b, input, (long)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector);
};

#endif
