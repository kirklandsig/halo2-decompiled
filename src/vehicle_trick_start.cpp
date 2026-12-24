// @flags /O2 /Gr
/* Starts a trick of a flying vehicle: a roll to one side or a loop. The vehicle's own physics, the actors
   that drive vehicles and the network event of a trick all start it here. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

void __stdcall simulation_event_send_vehicle_trick(long unit_index, long trick);

/* The trick fields of a vehicle object. trick_started counts the ticks since the trick began. */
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

// Starts the vehicle's trick and requests a network event. The sender decides whether to transmit it.
// Trick 1 is a roll to the left, 2 a roll to the right and 3 a loop. Always returns true.
// @retail 0xf47d0
bool vehicle_start_trick(long unit_index, long trick)
{
	s_unit_trick_view *unit = ((s_trick_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
	unit->trick = (byte)trick;
	unit->trick_started = 0;
	simulation_event_send_vehicle_trick(unit_index, trick);
	return true;
}
