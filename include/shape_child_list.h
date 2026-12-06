#ifndef SHAPE_CHILD_LIST_H
#define SHAPE_CHILD_LIST_H

#include "shape_collection_2fbcc0.h"
#include "impacts.h"

struct s_205550;
struct s_list_child
{
	union { s_physics_model_shape_key key; void *shape; };
	long filter;
};

struct child_2fc120
{
	part_2fbcc0 const *shape;
	long filter;
};

struct list_bounds_entries_2fc120
{
	union { s_list_child *data; child_2fc120 const *bounds_entries; };
	long count;
	dword capacity;

	child_2fc120 const &operator[](long index) const { return bounds_entries[index]; }
};

typedef bounds_2fbcc0 aabb_2fc120;

// A child array can occupy the four inline entries or point to external storage.
struct list_shape_owner_2fc120 : container_2fbcc0
{
	list_shape_owner_2fc120() : field_8(0) {}
	long field_8;
};

struct list_entry_2fc1d0
{
	void const *value;
	long field_4;
};

struct s_shape_child_storage
{
	union
	{
		list_bounds_entries_2fc120 children;
		s_list_child *initial_children;
		struct
		{
			union { list_entry_2fc1d0 *entries; s_205550 *field_c; };
			union { long child_count; long field_10; long count; };
			dword field_14;
		};
	};
	s_shape_child_storage() {}
	s_shape_child_storage(s_list_child *list) : initial_children(list) {}
};

class list_shape_2fc120 : public list_shape_owner_2fc120, public s_shape_child_storage
{
public:
	using s_shape_child_storage::child_count;
	s_list_child inline_children[4];

	list_shape_2fc120() {}
	list_shape_2fc120(s_list_child *list) : s_shape_child_storage(list) {}
	list_shape_2fc120(s_205550 *list, long count);

	virtual void *v3();
	virtual long slot_5() const { return 10; }
	virtual void get_bounds(__m128 const *transform, float tolerance, bounds_2fbcc0 *out) const;
	virtual long first_key() const { return 0; }
	virtual dword next_key(dword index) const { return next((int)index); }
	virtual void const *make_shape(dword index, void *storage) const;
	virtual long slot_14(long index) const;
	virtual void const *function_2fc1f0(long index) const;
	virtual void slot_16(long) {}

	int next(int index) const;
};

struct c_1ea9a0 : list_shape_2fc120
{
	c_1ea9a0() { unknown06 = 0x80; }
	c_1ea9a0(s_list_child *list) : list_shape_2fc120(list) { unknown06 = 0x80; }
	c_1ea9a0(s_205550 *list, long count);
	virtual ~c_1ea9a0();
	virtual long child_count();
};

typedef char assert_child_list_1ea9a0_size[sizeof(c_1ea9a0) == 0x38 ? 1 : -1];

#endif
