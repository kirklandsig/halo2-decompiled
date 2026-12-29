/* The tree shape type uses this callback to export the user value, child collection and search tree. */

#ifndef PHYSLIB_TREE_SHAPE_EXPORT_H
#define PHYSLIB_TREE_SHAPE_EXPORT_H

#include "physlib_shape_export.h"

struct s_physlib_tree_shape_values;

/* This view of c_physlib_tree_shape has the three words that export copies: the user value and the child from
   the base, then tree_code, the address of the search tree. s_physlib_tree_shape_values has the same layout as
   s_physlib_tree_shape_description (physlib_tree_shape_creation.h). */
class c_physlib_tree_shape_source_view : public c_physlib_shape_export_view
{
public:
	long tree_code;

	void physlib_tree_shape_get_description(s_physlib_tree_shape_values *out) const;
};

/* Copies the description into out without taking references to the collection or the tree. */
void __cdecl physlib_tree_type_get_description(
	c_physlib_tree_shape_source_view const *object, s_physlib_tree_shape_values *out);

#endif
