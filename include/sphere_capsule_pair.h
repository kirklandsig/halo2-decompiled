#ifndef SPHERE_CAPSULE_PAIR_H
#define SPHERE_CAPSULE_PAIR_H
#include "single_contact_pair.h"
#include <stddef.h>

struct body_2f09b0;
class collector_2f09b0;
struct hit_collector_2f88a0;


class indexed_2f00a0 : public c_single_contact_pair
{
public:
	union { short index; unsigned short id; };
	explicit indexed_2f00a0(long value) : c_single_contact_pair(value), index(-1) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		function_2f0b00((body_2f09b0 const *)a, (body_2f09b0 const *)b, input, (collector_2f09b0 *)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
	void function_2f0b00(body_2f09b0 const *a, body_2f09b0 const *b, void const *input, collector_2f09b0 *collector);
	void function_2f0450(void const *a, void const *b, void const *input, void *collector)
	{
		indexed_2f00a0::get_closest_points(a, b, input, collector);
	}
	void function_2f0100(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		indexed_2f00a0::process_contacts(a, b, input, collector);
	}
};

class indexed_2f00d0 : public indexed_2f00a0
{
public:
	explicit indexed_2f00d0(long value) : indexed_2f00a0(value) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		function_2f0b20((body_2f09b0 const *)a, (body_2f09b0 const *)b, input, (collector_2f09b0 *)collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector);
	void function_2f0b20(body_2f09b0 const *a, body_2f09b0 const *b, void const *input, collector_2f09b0 *collector);
};

typedef char assert_sphere_capsule_pair_id[(offsetof(indexed_2f00a0, id) == offsetof(class_2f0070, id)) ? 1 : -1];
typedef char assert_sphere_capsule_pair_size[(sizeof(indexed_2f00a0) == 0x10) ? 1 : -1];
#endif
