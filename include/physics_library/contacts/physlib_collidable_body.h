/* The shape and placement a world object supplies to collision queries. */

#ifndef PHYSLIB_COLLIDABLE_BODY_H
#define PHYSLIB_COLLIDABLE_BODY_H

#include "physlib_referenced_objects.h"

/* One side of a pair. Children share the placement of their collection.
   s_physlib_list_child_body and s_physlib_collection_query_side use the same four words
   but declare the parent as a pointer to the corresponding body type. */
struct s_physlib_collidable_body
{
	c_physlib_referenced_object *shape;
	long key; // Child key in the parent collection, NONE for a standalone shape
	long placement; // Address of the placement, with the transform at +0x20
	long parent; // Address of the parent body, zero at the root

	s_physlib_collidable_body(c_physlib_referenced_object *shape_) : shape(shape_), placement(0)
	{
		parent = 0;
		key = -1;
	}
};

#endif
