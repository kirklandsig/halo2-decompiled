/* Joins the object types and the types they build on, as a weapon builds on an item, in one list at startup.
   Also calls the handlers of an object's types when placing it or switching map structures. */

#ifndef OBJECT_TYPE_LINKING_H
#define OBJECT_TYPE_LINKING_H

/* Builds g_object_type_list from the table of types and each one's type_hierarchy, then runs the types' setup
   in list order. Appends each table entry and any handlers whose next pointer is still NULL. */
void __fastcall object_type_list_link(void);

/* Tells each of the object's types that a new structure of the map is in use. */
void __fastcall object_dispatch_structure_loaded(long object_index);

/* Tells each of the object's types that the current structure of the map is about to go away. */
void __fastcall object_dispatch_structure_unloading(long object_index);

/* Lets each type of an object that is about to be created change its placement, which starts with its tag. */
void __fastcall object_dispatch_adjust_placement(long *placement);

#endif
