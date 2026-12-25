/* Making and filling the object lists that scripts work with. */

#ifndef OBJECT_LIST_CREATION_H
#define OBJECT_LIST_CREATION_H

/* Creates an empty list. When there is no room it frees lists held by no script variable and tries once
   more. */
long __fastcall object_list_create(void);

/* Adds an object at the head of a list. The count grows even when there is no free reference left for it. */
void __fastcall object_list_prepend(long list_index, long object_index);

#endif
