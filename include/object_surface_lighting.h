/* The walk over the units attached to a unit, and to the units its model variant created. */
#ifndef OBJECT_SURFACE_LIGHTING_H
#define OBJECT_SURFACE_LIGHTING_H

/* The state of a walk: root is the object it began at and current the one whose children it is at. A step
   fills in child_index, the child's parent (child_value) and the seat it is in (child_short). */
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
