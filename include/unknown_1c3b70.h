#ifndef UNKNOWN_1C3B70_H
#define UNKNOWN_1C3B70_H
#include "counted_shape_collection.h"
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

class c_1c5910 : public c_a
{
public:
	long field_8;
	c_havok_reference_counted *field_c;
	virtual ~c_1c5910();
	static void operator delete(void *arg_0)
	{
		g_480118->allocate((long)arg_0, ((c_1c5910 *)arg_0)->flags, 0x22);
	}
};

#endif
