/* Two callbacks of the type descriptor of tree shapes. One prepares an empty description and the other
   builds a shape from a filled one. */

#ifndef HAVOK_TREE_SHAPE_CREATION_H
#define HAVOK_TREE_SHAPE_CREATION_H

#include "havok_shape_base.h"
#include "layout_checks.h"

struct c_havok_tree_shape;
class c_havok_reference_counted;

/* The description of a tree shape: the user value, the child collection and the search tree.
   tree_code is the address of the tree: its header and the commands that a search follows (havok_tree_commands.h).
   The factory reads child as a pointer to the collection. The default callback sets it to zero
   and the export callback copies it, both as a long. */
struct s_havok_tree_shape_description : s_havok_shape_description_header
{
	c_havok_reference_counted *child;
	long tree_code;
};

CHECK_SIZE(s_havok_tree_shape_description, 12);
CHECK_OFFSET(s_havok_tree_shape_description, tree_code, 8);

/* Returns a new tree shape built from the description. The shape retains both the child collection
   and the tree used to query it. */
c_havok_tree_shape *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &info);

/* Initializes an empty tree shape description in the caller's storage. It needs 12 bytes.
   All three fields start at zero. Supply the child collection and tree code before calling
   havok_tree_type_create. */
void __cdecl havok_tree_type_init_description(void *memory);

#endif
