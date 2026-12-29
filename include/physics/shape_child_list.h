/* A list groups child shapes into one collision shape. Each child's index serves as its key
   for ray tests and other queries on the list. */

#ifndef SHAPE_CHILD_LIST_H
#define SHAPE_CHILD_LIST_H

#include "counted_shape_collection.h"
#include "physlib_shape_type_names.h"
#include "impacts.h"
#include "layout_checks.h"

enum
{
	k_inline_shape_children = 4
};

struct s_vehicle_sphere_set_child;

/* The stored key names a shape by type and index in the physics model. Loading replaces it with
   the shape's address and clears the filter. Queries use the child's position in the list as their key. */
struct s_list_child
{
	union
	{
		s_physics_model_element_key key;
		void *shape;
	};
	long filter; /* collision filter for this child */
};

/* The bounds query reads the resolved child as a shape that can supply its box. */
struct s_physlib_child_bounds_view
{
	c_physlib_collection_child_shape const *shape;
	long filter; /* collision filter for this child */
};

/* Loading and bounding the list use two views of the same entries. */
struct s_physlib_child_bounds_array
{
	union
	{
		s_list_child *data;
		s_physlib_child_bounds_view const *bounds_entries;
	};
	long count;
	dword capacity; /* includes the ownership flag in the high bit */

	s_physlib_child_bounds_view const &operator[](long index) const { return bounds_entries[index]; }
};

/* The box that get_bounds writes. */
typedef s_physlib_shape_collection_bounds s_physlib_shape_list_bounds;

/* The start of a list shape. Its user value, a number for the game's own use (shape_user_value.h),
   starts at zero. */
struct s_physlib_list_shape_base : c_physlib_shape_collection
{
	s_physlib_list_shape_base() : user_value(0) {}
	long user_value;
};

/* The list looks up both the shape address and its filter by child index. */
struct s_physlib_indexed_child_shape
{
	void const *child_shape;
	long collision_filter;
};

/* A physics model uses the inline entries if the capacity is at most k_inline_shape_children.
   Larger lists share the model's separate array of children. The high bit of capacity_and_flags
   means the list does not own the memory and is excluded from the capacity. */
struct s_shape_child_storage
{
	union
	{
		s_physlib_child_bounds_array children;
		s_list_child *initial_children;
		struct
		{
			union
			{
				s_physlib_indexed_child_shape *entries;
				s_vehicle_sphere_set_child *sphere_set_children;
			};
			long count;
			dword capacity_and_flags;
		};
	};
	s_shape_child_storage() {}
	s_shape_child_storage(s_list_child *list) : initial_children(list) {}
};

/* A list stored in a physics model or vehicle definition. Vehicle lists point to sets of friction spheres. */
class c_physlib_shape_list : public s_physlib_list_shape_base, public s_shape_child_storage
{
public:
	using s_shape_child_storage::count;
	s_list_child inline_children[k_inline_shape_children];

	c_physlib_shape_list() {}
	c_physlib_shape_list(s_list_child *list) : s_shape_child_storage(list) {}
	c_physlib_shape_list(s_vehicle_sphere_set_child *list, long count);

	virtual void *get_type_descriptor();
	/* Returns the list shape kind, which distinguishes a list from the other collections. */
	virtual long shape_kind() const { return _physlib_shape_type_list; }

	/* Writes one box around the transformed boxes of all children, each grown by tolerance.
	   The list must contain at least one child, since the first child's box is the starting value. */
	virtual void get_bounds(__m128 const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const;

	/* Return the first and next child keys, which are child indices from zero. next_key returns NONE after the last
	   child. */
	virtual long first_key() const { return 0; }
	virtual dword next_key(dword index) const { return next((int)index); }

	/* Returns the child shape at an index. It exists already, so the caller's storage stays untouched. */
	virtual void const *make_shape(dword index, void *storage) const;

	/* Returns the collision filter of the child at an index, the same key as for the shape. */
	virtual long get_child_collision_filter(long index) const;

	/* Returns the child shape at an index, like make_shape but without storage. */
	virtual void const *physlib_shape_list_get_child(long index) const;

	/* Does nothing. Nothing in the game shows what its argument is. */
	virtual void unused_callback(long unused) {}

	/* Returns the next child index, or NONE after the last child. */
	int next(int index) const;
};

/* The tag owns this list. Deleting it separately triggers a breakpoint. */
struct c_physics_model_shape_list : c_physlib_shape_list
{
	c_physics_model_shape_list() { reference_count = c_bsp_surface_collection::k_tag_shape_reference_count; }
	c_physics_model_shape_list(s_list_child *list) : c_physlib_shape_list(list)
	{
		reference_count = c_bsp_surface_collection::k_tag_shape_reference_count;
	}
	c_physics_model_shape_list(s_vehicle_sphere_set_child *list, long count);
	virtual ~c_physics_model_shape_list();
	virtual long child_count();
};

CHECK_SIZE(c_physics_model_shape_list, 0x38);

#endif
