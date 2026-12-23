// @flags /O2 /Ob1 /Gr
/* UNKNOWN_0CCD20.CPP: deletes the equipment a unit carries. In its own /Ob1 file (as unknown_0cd660.cpp and
   unknown_0e68c0.cpp): retail calls it out of line from 0x14f820. */

#include "unit_equipment.h"

/* deletes the object +0x238 names */
// @retail 0xccd20
void function_ccd20(long unit_index)
{
	carried_equipment_delete(unit_index);
}
