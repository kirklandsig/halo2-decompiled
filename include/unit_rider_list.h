/* Lists the units that ride an object, for the script function behind hs_evaluate_vehicle_riders. */

#ifndef UNIT_RIDER_LIST_H
#define UNIT_RIDER_LIST_H

/* Makes a new object list of the units (object types 0 and 1) that sit in the seats of an object. Units
   that ride on those are not listed. Returns NONE without an object or when no list is free. */
long __fastcall object_list_new_from_riders(long object_index);

#endif
