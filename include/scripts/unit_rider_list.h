/* Builds a script object list of the units seated directly on an object, for the vehicle_riders script. */

#ifndef UNIT_RIDER_LIST_H
#define UNIT_RIDER_LIST_H

/* Creates and returns a new object list of the bipeds and vehicles seated directly on object_index.
   Prepends each rider, reversing child order. Returns an empty list for no riders and NONE if
   object_index is NONE or list allocation fails. If the reference pool runs out, the list still
   counts riders it could not store. */
long __fastcall object_list_new_from_riders(long object_index);

#endif
