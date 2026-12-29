// Tests that the game ignores the event of boarding a vehicle if the object that boards cannot sit in a seat.
// The event names two objects, the rider and the vehicle. Only a biped or a vehicle can sit in a seat.

#include "../../../src/network/simulation/simulation_unit_events.cpp"
#include "limits.h"

enum { RIDER = 0, VEHICLE = 1, SEAT = 0 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
static s_object_header_datum headers[2];

/* The entities of the message are the objects of the same number. */
long simulation_entity_get_object(long entity) { return entity; }
bool unit_action_active(long, long) { return false; }
static long asked;
bool unit_request_by_type(long unit_index, long) { asked = unit_index; return true; }

/* Returns true if the game accepts the boarding event and sends a request to the rider.
   The rider already occupies the boarding seat. Its object type is the one under test. */
static bool boards(long type)
{
	static c_unit_board_vehicle_event_definition definition;
	static long entities[] = { RIDER, VEHICLE }, seat = SEAT;
	s_unit_record *unit = UNIT_OBJECT(RIDER);

	headers[RIDER].type = (byte)type;
	unit->object_type = (byte)type;
	unit->parent_index = VEHICLE;
	unit->parent_seat_index = SEAT;
	asked = NONE;
	return definition.apply(NUMBEROF(entities), entities, sizeof(seat), &seat) && asked == RIDER;
}

static void port_test(void)
{
	static s_record_pool objects;
	static s_tag_instance tag;
	static s_unit_definition vehicle;
	static s_unit_seat_definition seats[1];

	for (long i = 0; i < NUMBEROF(headers); i++)
		headers[i].object = (s_object_common_datum *)memory_before_a_wall(sizeof(s_unit_record));
	objects.data = (byte *)headers;
	g_object_headers = &objects;
	headers[VEHICLE].type = _object_kind_vehicle;
	UNIT_OBJECT(VEHICLE)->object_type = _object_kind_vehicle;
	tag.bytes = (byte *)&vehicle;
	g_tag_instances = &tag;
	seats[SEAT].flags.is_boarding_seat = true;
	vehicle.unit.seats.count = 1;
	*(void **)&vehicle.unit.seats.address = seats;

	limit_check(boards(_object_kind_biped), "a biped boards");
	limit_check(!boards(_object_kind_weapon) && asked == NONE, "a weapon does not, and nothing is asked of it");
	limit_check(!boards(_object_kind_projectile) && asked == NONE, "nor does a projectile");
}
