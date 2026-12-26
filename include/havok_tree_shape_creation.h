/* The tree shape callbacks prepare an empty description or build a shape from a filled one. */

#ifndef HAVOK_TREE_SHAPE_CREATION_H
#define HAVOK_TREE_SHAPE_CREATION_H

struct c_havok_tree_shape;
struct s_havok_tree_shape_description;

/* The new shape retains both the child collection and the tree used to query it. */
c_havok_tree_shape *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &info);

/* Initializes 12 bytes of caller-supplied storage. All three fields start at zero.
   Supply the child collection and tree code before calling havok_tree_type_create. */
void __cdecl havok_tree_type_init_description(void *memory);

#endif
