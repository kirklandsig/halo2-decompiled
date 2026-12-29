// @flags /O2 /Gr
/* Starts a trick of a flying vehicle: a roll to one side or a loop. The vehicle's own physics, the actors
   that drive vehicles and the network event of a trick all start it here. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_record.h"
#include "vehicle_trick_start.h"
#include "simulation_event_senders.h"

// Sets the vehicle's trick, resets its timer and always returns true.
// Zero clears the trick, 1 rolls left, 2 rolls right and 3 loops.
// Requests a network event even when clearing the trick. The event sender decides whether to transmit it.
// @retail 0xf47d0
bool vehicle_start_trick(long vehicle_index, long trick)
{
	s_vehicle_record *vehicle = (s_vehicle_record *)OBJECT_DATUM_AT(vehicle_index);
	vehicle->trick = (byte)trick;
	vehicle->trick_ticks = 0;
	simulation_event_send_vehicle_trick(vehicle_index, trick);
	return true;
}
