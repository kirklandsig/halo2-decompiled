/* The tree shape type uses this callback to export the user value, child collection and search tree. */

#ifndef HAVOK_TREE_SHAPE_EXPORT_H
#define HAVOK_TREE_SHAPE_EXPORT_H

#include "havok_shape_export.h"

struct s_havok_tree_shape_values;

class c_havok_tree_shape_source_view : public c_havok_shape_export_view
{
public:
	long handle;

	void havok_tree_shape_get_description(s_havok_tree_shape_values *out) const;
};

/* Copies the description into out without taking references to the collection or the tree. */
void __cdecl havok_tree_type_get_description(
	c_havok_tree_shape_source_view const *object, s_havok_tree_shape_values *out);

#endif
