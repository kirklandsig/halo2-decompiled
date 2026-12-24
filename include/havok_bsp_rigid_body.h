#ifndef UNKNOWN_1C3B70_H
#define UNKNOWN_1C3B70_H
#include "shape_query_base.h"
#include "reference_counted_2d88a0.h"
#include <stddef.h>
#include "havok_reference.h"
struct c_shape_counted_base : c_a
{
	c_shape_counted_base() { unknown06 = 1; }
};

struct referenced_bounds_collection : bounded_shape_collection
{
	referenced_bounds_collection() { unknown06 = 1; }
};

struct c_shape_global_owner : referenced_bounds_collection
{
	c_shape_global_owner();
	virtual ~c_shape_global_owner();
	virtual long child_count() { unsupported_query(); }
	virtual long first_key() const { unsupported_query(); }
	virtual dword next_key(dword key) const;
	virtual void const *make_shape(dword key, void *storage) const;

	void operator delete(void *block)
	{
		g_480118->allocate((long)block, ((c_shape_global_owner *)block)->flags, 0x22);
	}
};

struct info_2fc040;
class class_2fc080_target;

class c_1c5910 : public c_shape_query_base
{
public:
	union { c_havok_reference_counted *field_c; class_2fc080_target *target; };
	c_1c5910() {}
	explicit c_1c5910(info_2fc040 const &info);
	explicit c_1c5910(c_havok_reference_counted *child)
		: c_shape_query_base(1)
	{
		field_8 = 0;
		field_c = child;
		child->reference_count++;
	}

	virtual ~c_1c5910();
	virtual void *v3();
	virtual long shape_kind() const { return 0x14; }
	virtual void get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const;
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *hit) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	static void *operator new(unsigned int size)
	{
		c_1c5910 *object = (c_1c5910 *)g_memory_2d88a0->allocate_block(size, 0x22);
		object->flags = (word)size;
		return object;
	}
	static void *operator new(unsigned int, void *storage) { return storage; }
};

typedef char assert_child_holder_size[(sizeof(c_1c5910) == 0x10) ? 1 : -1];
typedef char assert_child_holder_child[(offsetof(c_1c5910, field_c) == 0xc) ? 1 : -1];

#endif
