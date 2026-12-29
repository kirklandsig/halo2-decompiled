/* Two callbacks of the type descriptor of tree shapes. One prepares an empty description and the other
   builds a shape from a filled one. */

#ifndef PHYSLIB_TREE_SHAPE_CREATION_H
#define PHYSLIB_TREE_SHAPE_CREATION_H

#include "physlib_shape_base.h"
#include "layout_checks.h"

struct c_physlib_tree_shape;
class c_physlib_reference_counted;

/* The description of a tree shape: the user value, the child collection and the search tree.
   tree_code is the address of the tree: its header and the commands that a search follows (physlib_tree_commands.h).
   The factory reads child as a pointer to the collection. The default callback sets it to zero
   and the export callback copies it, both as a long. */
struct s_physlib_tree_shape_description : s_physlib_shape_description_header
{
	c_physlib_reference_counted *child;
	long tree_code;
};

CHECK_SIZE(s_physlib_tree_shape_description, 12);
CHECK_OFFSET(s_physlib_tree_shape_description, tree_code, 8);

/* Returns a new tree shape built from the description. The shape retains both the child collection
   and the tree used to query it. */
c_physlib_tree_shape *__cdecl physlib_tree_type_create(s_physlib_tree_shape_description const &info);

/* Initializes an empty tree shape description in the caller's storage. It needs 12 bytes.
   All three fields start at zero. Supply the child collection and tree code before calling
   physlib_tree_type_create. */
void __cdecl physlib_tree_type_init_description(void *memory);

#endif
