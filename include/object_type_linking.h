/* The table of the 13 object types: finding the type of a tag, linking the types and the types they build
   on in one list at startup, and calling the functions the types have for three events. */

#ifndef OBJECT_TYPE_LINKING_H
#define OBJECT_TYPE_LINKING_H

/* Appends each table entry and any handlers whose next pointer is still NULL, then runs setup in list
   order. */
void __fastcall object_type_list_link(void);

/* Tells each of the object's types that a new structure of the map is in use. */
void __fastcall object_dispatch_structure_loaded(long object_index);

/* Tells each of the object's types that the current structure of the map is about to go away. */
void __fastcall object_dispatch_structure_unloading(long object_index);

/* Lets each type of an object that is about to be created change its placement, which starts with its tag. */
void __fastcall object_dispatch_adjust_placement(long *placement);

#endif
