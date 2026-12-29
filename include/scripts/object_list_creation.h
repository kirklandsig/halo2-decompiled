/* Making and filling the object lists that scripts work with. */

#ifndef OBJECT_LIST_CREATION_H
#define OBJECT_LIST_CREATION_H

/* Creates an empty list and returns its index. If the pool is full, frees lists with a reference
   count of zero and tries once more.
   Returns NONE if the retry fails. */
long __fastcall object_list_create(void);

/* Adds an object at the head of a list. All lists share a pool of links to objects.
   If the pool is full, the count still grows but the object is left out.
   The list must exist. If object_list_create returned NONE, the console's code writes far past the pool here
   and the PC version does nothing. */
void __fastcall object_list_prepend(long list_index, long object_index);

#endif
