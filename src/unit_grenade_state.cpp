// @flags /O2 /Gr
/* UNIT_GRENADE_STATE.CPP: a unit's current zoom level */

#include "base_definitions.h"
#include "globals.h"

struct s_zoom_unit
{
	byte unknown00[0xc];
	char zoom_levels[0x346 - 0xc];
	short zoom_index;
};

struct s_zoom_object_header
{
	byte unknown00[8];
	s_zoom_unit *object;
};

// Returns the grenade throw phase, from idle through preparation, holding and release.
// @retail 0xe70e0
long unit_action_get_grenade_state(long unit_index)
{
	s_zoom_unit *unit = ((s_zoom_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	return unit->zoom_levels[unit->zoom_index];
}
