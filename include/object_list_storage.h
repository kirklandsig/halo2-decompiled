/* The storage of the object lists that level scripts work with. All lists take their links to objects from one
   shared pool. */

#ifndef OBJECT_LIST_STORAGE_H
#define OBJECT_LIST_STORAGE_H

#include "base_definitions.h"

/* Counts entries whose objects have not depleted their body vitality. A list index of NONE gives zero. */
short __fastcall object_list_get_survivor_count(long list_index);

/* Allocates the pools for 48 script object lists and the 128 references they share. */
void __fastcall object_list_allocate_pools(void);

/* Removes the first reference to an object, decreases the list count and reports whether it was found. */
bool __fastcall object_list_erase_reference(long list_index, long object_index);

/* Frees every list that no script variable holds, with its references. */
void __fastcall object_lists_garbage_collect(void);

#endif
