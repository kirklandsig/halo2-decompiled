/* The walk over all objects: object_iterator_new starts it, object_advance_walk returns the next object. */

#ifndef OBJECT_ITERATOR_H
#define OBJECT_ITERATOR_H

#include "base_definitions.h"

#define k_object_iterator_signature 0x86868686

struct s_object;

/* The caller keeps this cursor between visits to the object table. */
struct s_object_table_cursor
{
	dword type_mask;    /* one bit per object kind */
	byte flags;         /* all these k_object_header_* flags from object_lifecycle.h must be set */
	byte unknown05;
	short index;        /* next header slot to test */
	long object_index;  /* last match, NONE before the first */
	long signature;
};

/* Starts at the first slot. A zero type mask accepts every kind. */
void object_iterator_new(s_object_table_cursor *iterator, dword type_mask, byte flags);

/* Returns the next matching object or NULL at the end. The last matching index survives the end of the walk. */
s_object *object_advance_walk(s_object_table_cursor *iterator);

#endif
