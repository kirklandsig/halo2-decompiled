/* The tree shape callbacks prepare an empty description or build a shape from a filled one. */

#ifndef HAVOK_TREE_SHAPE_CREATION_H
#define HAVOK_TREE_SHAPE_CREATION_H

struct c_shape_library_base_a;
struct s_havok_tree_shape_description;
class c_havok_paired_shape_source;
struct s_havok_paired_shape_description;

/* The new shape retains both the child collection and the tree used to query it. */
c_shape_library_base_a *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &info);

/* The caller supplies storage for the description. All three fields start at zero. */
void __cdecl havok_tree_type_init_description(void *memory);

/* A paired shape stores a user value and separate references for bounds and ray tests. */
void __cdecl havok_paired_shape_get_description(
	c_havok_paired_shape_source const *object, s_havok_paired_shape_description *out);

#endif
