/* Joins the object types and the types they build on, as a weapon builds on an item, in one list at startup.
   Also calls the handlers of an object's types when placing it or when the game switches to another
   structure, a section of the map. */

#ifndef OBJECT_TYPE_LINKING_H
#define OBJECT_TYPE_LINKING_H

/* Builds g_object_type_list and runs the types' setup in list order.
   Appends each table entry, then each type in its type_hierarchy whose next pointer is still NULL. */
void __fastcall object_type_list_link(void);

/* Tells each of the object's types that a new structure of the map is in use. */
void __fastcall object_dispatch_structure_loaded(long object_index);

/* Tells each of the object's types that the current structure of the map is about to go away. */
void __fastcall object_dispatch_structure_unloading(long object_index);

/* Lets each type adjust the placement before creation. The caller passes the address of the first
   field of s_object_placement_data. A handler can cancel creation by setting tag_index to NONE. */
void __fastcall object_dispatch_adjust_placement(long *placement_tag_index);

#endif
