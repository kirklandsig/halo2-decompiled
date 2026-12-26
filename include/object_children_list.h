/* Script lists can include all descendants of an object or just those with a particular definition. */

#ifndef OBJECT_CHILDREN_LIST_H
#define OBJECT_CHILDREN_LIST_H

/* Returns a new list excluding the parent. A definition of NONE accepts every descendant.
   Returns NONE for a missing parent or if no list is available. */
long __fastcall object_list_from_children(long object_index, long definition_index);

#endif
