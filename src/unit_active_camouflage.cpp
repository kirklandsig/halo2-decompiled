// @flags /O2 /arch:SSE /Gr
/* Ends the active camouflage of a unit, for scripts, for actors, and for players whose time with it is up. */

#include "base_definitions.h"
#include "globals.h"

/* the fields of a unit that its camouflage uses; rate is how much the camouflage changes per second */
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

static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// Makes a camouflaged unit fade back into view and marks the change for the network. Flags 3 and 4 keep up
// the camouflage and its extended form. The fade takes four seconds at a rate of 1, half as long at 2.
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
