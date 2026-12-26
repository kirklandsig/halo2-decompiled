/* The vehicle_riders script builds an object list from the riders seated directly on a vehicle. */

#ifndef UNIT_RIDER_LIST_H
#define UNIT_RIDER_LIST_H

/* Prepends each seated biped or vehicle, reversing child order. Returns an empty list for no
   riders and NONE if object_index is NONE or list allocation fails. If the reference pool runs
   out, the list still counts riders it could not store. */
long __fastcall object_list_new_from_riders(long object_index);

#endif
