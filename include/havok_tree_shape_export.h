/* The tree shape type uses this callback to export the user value, child collection and search tree. */

#ifndef HAVOK_TREE_SHAPE_EXPORT_H
#define HAVOK_TREE_SHAPE_EXPORT_H

#include "havok_shape_export.h"

struct s_havok_tree_shape_values;

/* This view of c_havok_tree_shape has the three words that export copies: the user value and the child from
   the base, then tree_code, the address of the search tree. s_havok_tree_shape_values has the same layout as
   s_havok_tree_shape_description (havok_tree_shape_creation.h). */
class c_havok_tree_shape_source_view : public c_havok_shape_export_view
{
public:
	long tree_code;

	void havok_tree_shape_get_description(s_havok_tree_shape_values *out) const;
};

/* Copies the description into out without taking references to the collection or the tree. */
void __cdecl havok_tree_type_get_description(
	c_havok_tree_shape_source_view const *object, s_havok_tree_shape_values *out);

#endif
