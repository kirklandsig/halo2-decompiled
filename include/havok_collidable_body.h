#ifndef HAVOK_COLLIDABLE_BODY_H
#define HAVOK_COLLIDABLE_BODY_H
// Collision queries use one record for each side of a shape pair.
#include "havok_referenced_objects.h"

// A standalone shape starts with key -1 and no parent. A child can carry a collection key and a
// pointer to its parent record. The shape's transform is at offset 0x20 from the address in placement.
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
