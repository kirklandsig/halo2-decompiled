// port/compat/console_results/damage_kind_for_other_machines.cpp: the event that other machines are told of a melee
// hit with has the hit's kind (src/object_attachment.cpp).

#include "../../../src/object_attachment.cpp"
#include "check.h"
#include "one_object.h"
#include "damage_kinds.h"

s_network_configuration g_network_configuration; /* an event's time to live is read from it */
static int port_given;

bool simulation_unit_is_local_on_client(long, long)
{
	return true;
}
void __stdcall simulation_event_send_excluding_player(long, long, long, long, long, void const *data, long)
{
	port_given = *((byte const *)data + 0x18);
}

static void port_test(void)
{
	static s_unit_melee_hit hit;

	hit.object_index = NONE;
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&hit + 0x18) = (byte)kind;
		port_given = -1;
		simulation_event_request_melee_damage(0, &hit, 0);
		port_arrived(kind, port_given);
	}
	port_check_kinds("the event has the hit's kind");
}
