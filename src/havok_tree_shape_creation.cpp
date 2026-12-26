// @flags /O2 /GL- /GX
// The tree shape callbacks prepare an empty description or build a shape from a filled one.
#include <new>
#include "havok_shape_base.h"
#include "havok_reference.h"
#include "havok_tree_shape_creation.h"

#include "havok_counted_tree.h"

// The factory uses the allocator on c_havok_tree_shape. The constructor in havok_tree_shape_construct.cpp
// uses c_shape_reference to retain the same child collection.
class c_havok_tree_child_owner : public c_havok_shape_base
{
public:
	c_havok_reference_counted *child;

	c_havok_tree_child_owner(c_havok_reference_counted *child_) : child(child_)
	{
		child_->reference_count++;
	}
	c_havok_tree_child_owner(s_havok_tree_shape_description const &info) : c_havok_shape_base(info), child(info.child)
	{
		child->reference_count++;
	}
};

struct c_havok_tree_shape : c_havok_tree_child_owner
{
	long handle;

	HAVOK_REFERENCED_NEW(0x22)

	c_havok_tree_shape(s_havok_tree_shape_description const &info);
	virtual ~c_havok_tree_shape();
};

// The new shape retains both the child collection and the tree used to query it.
// @retail 0x2fdff0
c_havok_tree_shape *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &info)
{
	return new c_havok_tree_shape(info);
}

struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_empty_shape_pair : s_havok_shape_description
{
	long child;

	s_havok_empty_shape_pair();
};

struct s_havok_empty_tree_description : s_havok_empty_shape_pair
{
	long handle;

	s_havok_empty_tree_description() : handle(0) {}
};

// All three fields start at zero. The caller must supply the child collection and tree code
// before creating the shape, since its constructor takes a reference to each.
// @retail 0x2fe050
void __cdecl havok_tree_type_init_description(void *memory)
{
	new (memory) s_havok_empty_tree_description();
}
