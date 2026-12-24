#ifndef HAVOK_BSP_RIGID_BODY_H
#define HAVOK_BSP_RIGID_BODY_H
#include "shape_query_base.h"
#include "havok_referenced_objects.h"
#include <stddef.h>
#include "havok_reference.h"
struct c_shape_counted_base : c_a
{
	c_shape_counted_base() { reference_count = 1; }
};

struct referenced_bounds_collection : bounded_shape_collection
{
	referenced_bounds_collection() { reference_count = 1; }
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
		g_havok_memory_allocator->allocate((long)block, ((c_shape_global_owner *)block)->flags, 0x22);
	}
};

struct s_havok_child_wrapper_info;
class c_havok_wrapped_ray_target;

class c_havok_child_shape_wrapper : public c_shape_query_base
{
public:
	union { c_havok_reference_counted *wrapped_shape; c_havok_wrapped_ray_target *target; };
	c_havok_child_shape_wrapper() {}
	explicit c_havok_child_shape_wrapper(s_havok_child_wrapper_info const &info);
	explicit c_havok_child_shape_wrapper(c_havok_reference_counted *child)
		: c_shape_query_base(1)
	{
		user_value = 0;
		wrapped_shape = child;
		child->reference_count++;
	}

	virtual ~c_havok_child_shape_wrapper();
	virtual void *v3();
	virtual long shape_kind() const { return 0x14; }
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	static void *operator new(unsigned int size)
	{
		c_havok_child_shape_wrapper *object = (c_havok_child_shape_wrapper *)g_havok_block_allocator->allocate_block(size, 0x22);
		object->flags = (word)size;
		return object;
	}
	static void *operator new(unsigned int, void *storage) { return storage; }
};

typedef char assert_child_holder_size[(sizeof(c_havok_child_shape_wrapper) == 0x10) ? 1 : -1];
typedef char assert_child_holder_child[(offsetof(c_havok_child_shape_wrapper, wrapped_shape) == 0xc) ? 1 : -1];

#endif
