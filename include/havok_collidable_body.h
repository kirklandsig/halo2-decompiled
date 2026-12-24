#ifndef COLLIDABLE_STATE_30B340_H
#define COLLIDABLE_STATE_30B340_H
// Shared shape record, independently reconstructed from its retail callers.
#include "reference_counted_2d88a0.h"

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
