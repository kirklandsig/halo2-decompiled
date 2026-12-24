// @flags /O2 /Gr
/* VEHICLE_TRICK_START.CPP: starts a vehicle trick on a unit (an outside function
   the vehicle trick event, 0x9fdb0, calls) */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

void __stdcall simulation_event_send_vehicle_trick(long unit_index, long trick);

/* the unit object, as the vehicle trick sees it */
struct s_unit_trick_view
{
	byte unknown000[0x350];
	byte trick;
	byte trick_started;
};

struct s_trick_object_header
{
	byte unknown00[8];
	s_unit_trick_view *object;
};

// Sets the selected trick, resets its elapsed time and sends the trick event.
// @retail 0xf47d0
bool vehicle_start_trick(long unit_index, long trick)
{
	s_unit_trick_view *unit = ((s_trick_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	unit->trick = (byte)trick;
	unit->trick_started = 0;
	simulation_event_send_vehicle_trick(unit_index, trick);
	return true;
}
