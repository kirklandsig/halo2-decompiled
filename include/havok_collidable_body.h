#ifndef HAVOK_COLLIDABLE_BODY_H
#define HAVOK_COLLIDABLE_BODY_H
// Havok (third-party physics library): the record that collision queries take for each of the two sides: a
// shape and where it is.
#include "havok_referenced_objects.h"

// key is the shape's key in the collection it is a child of, or -1 if it stands on its own. placement is the
// address of its placement, with the transform at 0x20, and parent the address of the record of the shape
// it is a part of.
struct s_havok_collidable_body
{
	c_havok_referenced_object *shape;
	long key;
	long placement;
	long parent;

	s_havok_collidable_body(c_havok_referenced_object *shape_) : shape(shape_), placement(0)
	{
		parent = 0;
		key = -1;
	}
};

#endif
