// @flags /O2 /GL- /GX
// Two callbacks of the type descriptor of tree shapes. One prepares an empty description and the other builds
// a shape from a filled one. g_physlib_tree_shape_callback_table in physlib_class_descriptors.cpp lists them.
#include <new>
#include "physlib_shape_descriptions.h"
#include "physlib_shape_base.h"
#include "physlib_reference.h"
#include "physlib_tree_shape_creation.h"

#include "physlib_counted_tree.h"

// The base of the view below, which holds the child collection. No code calls the constructors here.
// The constructor in physlib_tree_shape_construct.cpp retains the same collection through c_shape_reference.
class c_physlib_tree_child_owner : public c_physlib_shape_base
{
public:
	c_physlib_reference_counted *child;

	c_physlib_tree_child_owner(c_physlib_reference_counted *child_) : child(child_)
	{
		child_->reference_count++;
	}
	c_physlib_tree_child_owner(s_physlib_tree_shape_description const &info) : c_physlib_shape_base(info),
		child(info.child)
	{
		child->reference_count++;
	}
};

// This view of c_physlib_tree_shape derives from c_physlib_tree_child_owner to match the original's code.
// The #define gives the view the class name used by the constructor in physlib_tree_shape_construct.cpp.
#define c_physlib_tree_shape_allocation_view c_physlib_tree_shape
struct c_physlib_tree_shape_allocation_view : c_physlib_tree_child_owner
{
	long tree_code;

	PHYSLIB_REFERENCED_NEW(k_physlib_shape_memory_tag)

	c_physlib_tree_shape_allocation_view(s_physlib_tree_shape_description const &info);
	virtual ~c_physlib_tree_shape_allocation_view();
};
#undef c_physlib_tree_shape_allocation_view

// Builds a tree shape from a filled description. The new shape takes a reference to both the child
// collection and the tree used to query it.
// @retail 0x2fdff0
c_physlib_tree_shape *__cdecl physlib_tree_type_create(s_physlib_tree_shape_description const &info)
{
	return new c_physlib_tree_shape(info);
}

struct s_physlib_empty_tree_description : s_physlib_shape_reference_description
{
	long tree_code;

	s_physlib_empty_tree_description() : tree_code(0) {}
};

// Initializes an empty tree shape description in the caller's storage.
// The caller must supply the child collection and the search tree in tree_code before creating
// the shape, since its constructor takes a reference to each.
// @retail 0x2fe050
void __cdecl physlib_tree_type_init_description(void *memory)
{
	new (memory) s_physlib_empty_tree_description();
}
