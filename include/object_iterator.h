/* OBJECT_ITERATOR.H: the iterator over the object table (object_iterator_new, object_advance_walk) */

#ifndef OBJECT_ITERATOR_H
#define OBJECT_ITERATOR_H

#include "base_definitions.h"

struct s_object;

struct s_object_table_cursor
{
	dword type_mask;
	byte flags;
	byte unknown05;
	short index;
	long object_index;
	long signature;
};

void object_iterator_new(s_object_table_cursor *iterator, dword type_mask, byte flags);
s_object *object_advance_walk(s_object_table_cursor *iterator);

#endif
