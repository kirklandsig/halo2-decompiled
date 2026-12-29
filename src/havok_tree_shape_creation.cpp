// @flags /O2 /GL- /GX
// Two callbacks of the type descriptor of tree shapes. One prepares an empty description and the other builds
// a shape from a filled one. g_havok_tree_shape_callback_table in havok_class_descriptors.cpp lists them.
#include <new>
#include "havok_shape_descriptions.h"
#include "havok_shape_base.h"
#include "havok_reference.h"
#include "havok_tree_shape_creation.h"

#include "havok_counted_tree.h"

// The base of the view below, which holds the child collection. No code calls the constructors here.
// The constructor in havok_tree_shape_construct.cpp retains the same collection through c_shape_reference.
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

// This view of c_havok_tree_shape derives from c_havok_tree_child_owner to match the original's code.
// The #define gives the view the class name used by the constructor in havok_tree_shape_construct.cpp.
#define c_havok_tree_shape_allocation_view c_havok_tree_shape
struct c_havok_tree_shape_allocation_view : c_havok_tree_child_owner
{
	long tree_code;

	HAVOK_REFERENCED_NEW(k_havok_shape_memory_tag)

	c_havok_tree_shape_allocation_view(s_havok_tree_shape_description const &info);
	virtual ~c_havok_tree_shape_allocation_view();
};
#undef c_havok_tree_shape_allocation_view

// Builds a tree shape from a filled description. The new shape takes a reference to both the child
// collection and the tree used to query it.
// @retail 0x2fdff0
c_havok_tree_shape *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &info)
{
	return new c_havok_tree_shape(info);
}

struct s_havok_empty_tree_description : s_havok_shape_reference_description
{
	long tree_code;

	s_havok_empty_tree_description() : tree_code(0) {}
};

// Initializes an empty tree shape description in the caller's storage.
// The caller must supply the child collection and the search tree in tree_code before creating
// the shape, since its constructor takes a reference to each.
// @retail 0x2fe050
void __cdecl havok_tree_type_init_description(void *memory)
{
	new (memory) s_havok_empty_tree_description();
}
