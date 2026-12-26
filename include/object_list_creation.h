/* Making and filling the object lists that scripts work with. */

#ifndef OBJECT_LIST_CREATION_H
#define OBJECT_LIST_CREATION_H

/* Returns an empty list's index. If the pool is full, frees unreferenced lists and tries once more.
   Returns NONE if the retry fails. */
long __fastcall object_list_create(void);

/* Adds an object at the head of a list. The count grows even when there is no free reference left for it. */
void __fastcall object_list_prepend(long list_index, long object_index);

#endif
