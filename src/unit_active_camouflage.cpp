// @flags /O2 /arch:SSE /Gr
/* UNIT_ACTIVE_CAMOUFLAGE.CPP: ending a unit's timed state (an outside function lane
   A's unit script functions need) */

#include "base_definitions.h"
#include "globals.h"

struct s_unit_camouflage_view
{
	byte unknown000[0xd4];
	long network_object_handle;
	byte unknown0d8[0x134 - 0xd8];
	dword flags;
	byte unknown138[0x2b8 - 0x138];
	real rate;
};

struct s_unit_camouflage_header
{
	byte unknown00[8];
	s_unit_camouflage_view *object;
};

#define UNIT_GET_0D0E00(index) (((s_unit_camouflage_header *)g_object_headers->data)[(index) & 0xffff].object)

void simulation_entity_mark_changed(long index, dword mask);

/* sets or clears one bit of a flags word */
static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// Clears the camouflage flags, sets the fade rate and marks the change for replication.
// @retail 0xd0e00
void unit_end_active_camouflage(long unit_index, real rate)
{
	s_unit_camouflage_view *unit = UNIT_GET_0D0E00(unit_index);
	flags_set_bit(&unit->flags, 3, false);
	flags_set_bit(&unit->flags, 4, false);
	unit->rate = rate * 0.25f;

	unit = UNIT_GET_0D0E00(unit_index);
	if (unit->network_object_handle != NONE)
		simulation_entity_mark_changed(unit->network_object_handle, 0x800000);
}
