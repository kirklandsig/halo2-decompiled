#ifndef SPHERE_BOX_PAIR_H
#define SPHERE_BOX_PAIR_H
#include "single_contact_pair.h"
#include "pair_agents_2eab70.h"

struct body_2f23c0;
class collector_2f23c0;
class agent_2f2500
{
public:
	void function_2f2500(body_2f23c0 const *a, body_2f23c0 const *b, void const *input, collector_2f23c0 *collector);
	void function_2f2520(body_2f23c0 const *a, body_2f23c0 const *b, void const *input, long value);
};

class indexed_2f1b20 : public c_single_contact_pair
{
public:
	short index;
	explicit indexed_2f1b20(long value) : c_single_contact_pair(value), index(-1) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((agent_2f2500 *)this)->function_2f2500((body_2f23c0 const *)a, (body_2f23c0 const *)b, input, (collector_2f23c0 *)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((class_2f1ea0 *)this)->function_2f1ea0(a, b, input, collector);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2f1b80 *)this)->function_2f1b80(a, b, input, collector);
	}

protected:
	void function_2f1ea0(void const *a, void const *b, void const *input, void *collector)
	{
		indexed_2f1b20::get_closest_points(a, b, input, collector);
	}
	void function_2f1b80(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		indexed_2f1b20::process_contacts(a, b, input, collector);
	}
};

class indexed_2f1b50 : public indexed_2f1b20
{
public:
	explicit indexed_2f1b50(long value) : indexed_2f1b20(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((agent_2f2500 *)this)->function_2f2520((body_2f23c0 const *)a, (body_2f23c0 const *)b, input, (long)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
};

#endif
