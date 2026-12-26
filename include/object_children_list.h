/* Script lists can include all descendants of an object or just those with a particular definition. */

#ifndef OBJECT_CHILDREN_LIST_H
#define OBJECT_CHILDREN_LIST_H

/* Returns a new list excluding the parent. A definition of NONE accepts every descendant.
   No matches give an empty list. Returns NONE if object_index is NONE or no list is available.
   If the reference pool fills, the list count still grows for matches that could not be linked. */
long __fastcall object_list_from_children(long object_index, long definition_index);

#endif
