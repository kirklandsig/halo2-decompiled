// @flags /O2 /Gr
/* Tells how far a unit's grenade throw has come. The motion sensor and command scripts ask for it. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_grenade_state.h"

/* The unit as read here. zoom_index is the offset of the unit's actions in the unit, and the grenade state is
   the byte at 0xc in the actions. zoom_levels starts at 0xc, so that the offset finds that byte directly. */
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

// Returns 0 for no throw, 1 when the throw has started, 2 with the grenade in the hand, and 3 once it has
// left the hand (or none could be made), until the throw animation ends.
// @retail 0xe70e0
long unit_action_get_grenade_state(long unit_index)
{
	s_zoom_unit *unit = ((s_zoom_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	return unit->zoom_levels[unit->zoom_index];
}
