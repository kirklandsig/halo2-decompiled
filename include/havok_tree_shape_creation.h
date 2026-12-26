/* The tree shape callbacks prepare an empty description or build a shape from a filled one. */

#ifndef HAVOK_TREE_SHAPE_CREATION_H
#define HAVOK_TREE_SHAPE_CREATION_H

#include "havok_shape_base.h"
#include "layout_checks.h"

struct c_havok_tree_shape;
class c_havok_reference_counted;

/* The factory reads the middle word as a collection pointer. The default callback sets it to zero
   and the export callback copies it, both as a long. */
struct s_havok_tree_shape_description : s_havok_shape_description_header
{
	c_havok_reference_counted *child;
	long handle;
};

CHECK_SIZE(s_havok_tree_shape_description, 12);
CHECK_OFFSET(s_havok_tree_shape_description, handle, 8);

/* Returns a new tree shape built from the description. The shape retains both the child collection
   and the tree used to query it. */
c_havok_tree_shape *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &info);

/* Initializes an empty tree shape description in the caller's storage. It needs 12 bytes.
   All three fields start at zero. Supply the child collection and tree code before calling
   havok_tree_type_create. */
void __cdecl havok_tree_type_init_description(void *memory);

#endif
