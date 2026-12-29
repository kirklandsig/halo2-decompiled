/* The fixed body of the level uses one collection for all its collision surfaces.
   The body's shape is the tree that indexes the collection, optionally wrapped as a single child. */

#ifndef PHYSLIB_BSP_RIGID_BODY_H
#define PHYSLIB_BSP_RIGID_BODY_H

#include "physlib_shape_type_names.h"
#include "shape_query_base.h"
#include "physlib_referenced_objects.h"
#include "layout_checks.h"
#include "physlib_reference.h"

enum
{
	k_physlib_level_shape_memory_tag = 0x22
};

/* Surface shapes built in caller storage start with one reference. */
struct c_shape_counted_base : c_physlib_object_base
{
	c_shape_counted_base() { reference_count = 1; }
};

/* The level's surface collection also starts with one reference. A single local box bounds the whole collection. */
struct referenced_bounds_collection : bounded_shape_collection
{
	referenced_bounds_collection() { reference_count = 1; }
};

/* The fixed body groups structure surfaces, geometry instances and placed scenery in one collection. */
struct c_physlib_level_surface_collection : referenced_bounds_collection
{
	c_physlib_level_surface_collection();
	virtual ~c_physlib_level_surface_collection();

	/* Both calls stop at a breakpoint. The collection supplies neither a child count
	   nor a first key. The search tree supplies the starting keys. */
	virtual long child_count() { unsupported_query(); }
	virtual long first_key() const { unsupported_query(); }

	/* Returns the key after an existing structure surface, whole instance or scenery
	   permutation. A permutation selects the geometry for one region of a model.
	   NONE ends the walk and cannot start it. The walk visits those groups in order
	   and skips instances without surfaces. Only the last structure surface is checked
	   for exclusion. The walk does not check whether a key is active, so make_shape
	   can return an empty shape for a key found here. */
	virtual dword next_key(dword key) const;

	/* Builds the child in storage. Inactive keys give an empty shape. */
	virtual void const *make_shape(dword key, void *storage) const;

	void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block,
			((c_physlib_level_surface_collection *)block)->size_and_flags, k_physlib_level_shape_memory_tag);
	}
};

struct s_physlib_child_wrapper_info;
class c_physlib_wrapped_ray_target;

/* The wrapper retains a single child and forwards bounds and ray tests to it. */
class c_physlib_child_shape_wrapper : public c_shape_query_base
{
public:
	union
	{
		c_physlib_reference_counted *wrapped_shape;
		c_physlib_wrapped_ray_target *target;
	};

	/* Leaves the child unset. The fixed body builder must supply it after construction. */
	c_physlib_child_shape_wrapper() {}
	explicit c_physlib_child_shape_wrapper(s_physlib_child_wrapper_info const &description);
	explicit c_physlib_child_shape_wrapper(c_physlib_reference_counted *child)
		: c_shape_query_base(1)
	{
		user_value = 0;
		wrapped_shape = child;
		child->reference_count++;
	}

	virtual ~c_physlib_child_shape_wrapper();
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_child_wrapper; }
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const;
	virtual c_physlib_ray_test_result cast_ray(
		s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *hit) const;

	/* Passes the ray and collector to the child with a new query body. The child body inherits
	   the wrapper's key and placement and points back to the wrapper's body as its parent. */
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	/* Allocates storage for the wrapper. Records the block size in size_and_flags so the
	   allocator can take the block back. */
	static void *operator new(unsigned int size)
	{
		c_physlib_child_shape_wrapper *object = (c_physlib_child_shape_wrapper *)
			g_physlib_block_allocator->allocate_block(size, k_physlib_level_shape_memory_tag);
		object->size_and_flags = (word)size;
		return object;
	}
	static void *operator new(unsigned int, void *storage) { return storage; }
};

CHECK_SIZE(c_physlib_child_shape_wrapper, 0x10);
CHECK_OFFSET(c_physlib_child_shape_wrapper, wrapped_shape, 0xc);

/* Creates the level's fixed body from the level tree and its optional wrapper and stores it in
   g_physlib_bsp_rigid_body. It does not add the body to the world. The body keeps its shape and has no
   object component. */
void __fastcall physlib_bsp_create_fixed_body();

#endif
