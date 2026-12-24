#ifndef SHAPE_CHILD_LIST_H
#define SHAPE_CHILD_LIST_H

#include "havok_shape_collection.h"
#include "impacts.h"

struct s_vehicle_sphere_set_child;
struct s_list_child
{
	union { s_physics_model_shape_key key; void *shape; };
	long filter;
};

struct s_havok_child_bounds_view
{
	c_havok_collection_child_shape const *shape;
	long filter;
};

struct s_havok_child_bounds_array
{
	union { s_list_child *data; s_havok_child_bounds_view const *bounds_entries; };
	long count;
	dword capacity;

	s_havok_child_bounds_view const &operator[](long index) const { return bounds_entries[index]; }
};

typedef s_havok_shape_collection_bounds s_havok_shape_list_bounds;

// A child array can occupy the four inline entries or point to external storage.
struct s_havok_list_shape_base : c_havok_shape_collection
{
	s_havok_list_shape_base() : user_value(0) {}
	long user_value;
};

struct s_havok_indexed_child_shape
{
	void const *value;
	long collision_filter;
};

struct s_shape_child_storage
{
	union
	{
		s_havok_child_bounds_array children;
		s_list_child *initial_children;
		struct
		{
			union { s_havok_indexed_child_shape *entries; s_vehicle_sphere_set_child *sphere_set_children; };
			union { long child_count; long shape_count; long count; };
			dword capacity_and_flags;
		};
	};
	s_shape_child_storage() {}
	s_shape_child_storage(s_list_child *list) : initial_children(list) {}
};

class c_havok_shape_list : public s_havok_list_shape_base, public s_shape_child_storage
{
public:
	using s_shape_child_storage::child_count;
	s_list_child inline_children[4];

	c_havok_shape_list() {}
	c_havok_shape_list(s_list_child *list) : s_shape_child_storage(list) {}
	c_havok_shape_list(s_vehicle_sphere_set_child *list, long count);

	virtual void *v3();
	virtual long slot_5() const { return 10; }
	virtual void get_bounds(__m128 const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;
	virtual long first_key() const { return 0; }
	virtual dword next_key(dword index) const { return next((int)index); }
	virtual void const *make_shape(dword index, void *storage) const;
	virtual long slot_14(long index) const;
	virtual void const *havok_shape_list_get_child(long index) const;
	virtual void slot_16(long) {}

	int next(int index) const;
};

struct c_physics_model_shape_list : c_havok_shape_list
{
	c_physics_model_shape_list() { reference_count = 0x80; }
	c_physics_model_shape_list(s_list_child *list) : c_havok_shape_list(list) { reference_count = 0x80; }
	c_physics_model_shape_list(s_vehicle_sphere_set_child *list, long count);
	virtual ~c_physics_model_shape_list();
	virtual long child_count();
};

typedef char assert_child_list_1ea9a0_size[sizeof(c_physics_model_shape_list) == 0x38 ? 1 : -1];

#endif
