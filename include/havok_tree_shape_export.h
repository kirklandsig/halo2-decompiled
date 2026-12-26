/* The tree shape type uses this callback to export the user value, child collection and tree code. */

#ifndef HAVOK_TREE_SHAPE_EXPORT_H
#define HAVOK_TREE_SHAPE_EXPORT_H

class c_havok_tree_shape_source_view;
struct s_havok_tree_shape_values;

/* Copies the description into out without taking references to the collection or the tree. */
void __cdecl havok_tree_type_get_description(
	c_havok_tree_shape_source_view const *object, s_havok_tree_shape_values *out);

#endif
