/* The walk over all objects: object_iterator_new starts it, object_advance_walk returns the next object. */

#ifndef OBJECT_ITERATOR_H
#define OBJECT_ITERATOR_H

#include "base_definitions.h"

struct s_object;

#define k_object_iterator_signature 0x86868686

/* The state of a walk. It returns objects whose type has its bit in type_mask (1 << type; a mask of 0 stands
   for all types) and whose header has all the given flags. index is the next header to look at, object_index
   the object returned last. */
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
