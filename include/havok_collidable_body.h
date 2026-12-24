#ifndef HAVOK_COLLIDABLE_BODY_H
#define HAVOK_COLLIDABLE_BODY_H
// Shared shape record, independently reconstructed from its retail callers.
#include "havok_referenced_objects.h"

// the shape, a key (-1 when built) and two words
struct s_havok_collidable_body
{
	c_havok_referenced_object *shape;
	long key;
	long placement;
	long field_c;

	s_havok_collidable_body(c_havok_referenced_object *shape_) : shape(shape_), placement(0)
	{
		field_c = 0;
		key = -1;
	}
};

#endif
