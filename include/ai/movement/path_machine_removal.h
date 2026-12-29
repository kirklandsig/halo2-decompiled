/* Takes a deleted machine out of the table that binds pathfinding data to the nodes of objects. */

#ifndef PATH_MACHINE_REMOVAL_H
#define PATH_MACHINE_REMOVAL_H

/* Clears every path node binding of the object if it is a machine (_object_kind_machine). */
void __fastcall path_on_machine_deleted(long object_index);

#endif
