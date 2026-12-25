// @flags /O2 /arch:SSE /Gr
/* Ends the active camouflage of a unit, for scripts, for actors, and for players whose time with it is up. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_active_camouflage.h"
#include "simulation_entity_create.h"

/* The stored rate is the change in camouflage strength per second. */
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

static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// Clears bits 3 and 4 and marks the change for the network if the unit has a network object.
// From full strength, unit_camouflage_update fades camouflage out in four seconds at rate 1
// or two at rate 2. Extended camouflage fades out in three seconds regardless of rate.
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
