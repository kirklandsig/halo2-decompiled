/* UNIT_EQUIPMENT.H: deleting the equipment a unit carries. Retail expands this body in 0xc42e0 and 0xc4880
   (unit_object_type.cpp) and has an out-of-line copy of it, 0xccd20 (unknown_0ccd20.cpp) */

#ifndef UNIT_EQUIPMENT_H
#define UNIT_EQUIPMENT_H

#include "unknown_11c920.h"
#include "globals.h"

struct s_unit_equipment_view
{
	byte unknown000[0x238];
	long equipment_index;
};

struct s_unit_equipment_header
{
	byte unknown00[8];
	s_unit_equipment_view *unit;
};

void __stdcall function_b8540(long object_index);

static inline void carried_equipment_delete(long unit_index)
{
	s_unit_equipment_view *unit = ((s_unit_equipment_header *)g_4e0300->data)[unit_index & 0xffff].unit;

	if (unit->equipment_index != NONE)
	{
		function_b8540(unit->equipment_index);
		unit->equipment_index = NONE;
	}
}

#endif
