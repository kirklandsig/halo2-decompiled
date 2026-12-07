#ifndef PARTS_AGENT_2F8FF0_H
#define PARTS_AGENT_2F8FF0_H
// Havok (third-party physics library): the object kept for a pair of shapes
// whose first holds a number of parts (constructor 0x2f8ff0).
#include "pair_agent_allocation.h"
#include "sized_reference_a9ef0.h"
#include "pair_agent_2ed170.h"
#include "growable_array_2d91d0.h"
#include "pair_agents_2eab70.h"
#include "pair_symmetry.h"
#include <stddef.h>

struct parts_shape_2f8ff0
{
	char field_0[0x14];
	long part_count;
};

struct parts_description_2f8ff0
{
	parts_shape_2f8ff0 const *shape;
};

struct part_2f8ff0
{
	char flag;
	char field_1[3];
};

// an array that starts out in the room for four parts held inside it
struct parts_2f8ff0
{
	ELEMENTS_2D91D0_MEMBERS(part_2f8ff0)
	part_2f8ff0 embedded[4];

	parts_2f8ff0()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	~parts_2f8ff0()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_memory_2d88a0->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(part_2f8ff0), 0x12);
		}
	}
};

#include "ray_part_queries.h"

class c_ray_pair_storage : public c_sized_reference_a9ef0
{
public:
	PAIR_AGENT_ALLOCATION()
	explicit c_ray_pair_storage(long value) : c_sized_reference_a9ef0(referenced_2d88a0::preserve_reference()), field_8(value) {}
	long field_8;
};

class parts_agent_2f8ff0 : public c_ray_pair_storage
{
public:
	parts_2f8ff0 parts;

	parts_agent_2f8ff0(parts_description_2f8ff0 const *description, typed_2ed170 **other, dispatcher_2ed170 **dispatcher, long arg_3);
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(body_2f89b0 const *a, body_2f89b0 const *b, void const *input, collector_2f89b0 *collector)
	{
		((rays_convex_2f89b0 *)this)->function_2f89b0(a, b, input, collector);
	}
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((class_2fec10 *)this)->function_2fec10(a, b, input, collector, start);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2f90a0 *)this)->function_2f90a0(a, b, input, collector);
	}
	virtual void cleanup() { ((class_2f8970 *)this)->function_2f8970(); }
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input)
	{
		((class_2fec10 *)this)->function_2dae30(a, b, input);
	}

protected:
	void function_2f89b0(body_2f89b0 const *a, body_2f89b0 const *b, void const *input, collector_2f89b0 *collector)
	{
		parts_agent_2f8ff0::get_closest_points(a, b, input, collector);
	}
};

// the object with the two shapes the other way round
class swapped_parts_agent_2f9660 : public parts_agent_2f8ff0
{
public:
	swapped_parts_agent_2f9660(typed_2ed170 **other, parts_description_2f8ff0 const *description, dispatcher_2ed170 **dispatcher, long arg_3) :
		parts_agent_2f8ff0(description, other, dispatcher, arg_3)
	{
	}

	virtual void get_closest_points(body_2f89b0 const *a, body_2f89b0 const *b, void const *input, collector_2f89b0 *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((class_2fec10 *)this)->function_2f9530(a, b, input, collector, start);
	}
	virtual void process_contacts(void const *a, void const *b, void const *input, hit_collector_2f88a0 *collector)
	{
		((class_2f90a0 *)this)->function_2f94a0(a, b, input, collector);
	}
	virtual void is_symmetric(bool *result) { query_31bc80::function_31bc80(result); }
};

typedef char assert_parts_agent_length[(sizeof(parts_agent_2f8ff0) == 0x28) ? 1 : -1];
typedef char assert_parts_agent_entries[(offsetof(parts_agent_2f8ff0, parts) == offsetof(class_2f90a0, entries)) ? 1 : -1];
typedef char assert_parts_agent_entry[(sizeof(part_2f8ff0) == sizeof(contact_entry_2f90a0)) ? 1 : -1];
#endif
