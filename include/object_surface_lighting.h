#ifndef __UNKNOWN_0D0690_H__
#define __UNKNOWN_0D0690_H__

/* iterating the units riding an object and its riders (object_surface_lighting.cpp) */
struct s_object_child_iterator
{
	long root;
	long current;
	long next;
	long child_value;
	long child_index;
	short child_short;
};

void unit_rider_iterator_begin(s_object_child_iterator *iterator, long object_index);
bool unit_rider_iterator_next(s_object_child_iterator *iterator);

#endif
