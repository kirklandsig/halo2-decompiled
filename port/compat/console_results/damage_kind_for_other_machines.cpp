// Checks that the melee damage event prepared for the host preserves every bit of the hit's damage kind and modifier.

#include "../../../src/object_attachment.cpp"
#include "check.h"
#include "one_object.h"
#include "damage_kinds.h"

s_network_configuration g_network_configuration; /* an event's time to live is read from it */
static int port_captured_kind; /* The damage byte captured by simulation_event_send_excluding_player. */

bool simulation_unit_is_local_on_client(long, long)
{
	return true;
}
void __stdcall simulation_event_send_excluding_player(long, long, long, long, long, void const *data, long)
{
	port_captured_kind = ((s_unit_melee_damage_event_data const *)data)->kind_and_modifier;
}

static void port_test(void)
{
	static s_unit_melee_hit hit;

	hit.object_index = NONE; /* A surface hit skips the lookup of a replicated target object. */
	for (int kind = 0; kind < 256; kind++)
	{
		*(byte *)&hit.damage_reporting_type = (byte)kind;
		port_captured_kind = -1;
		simulation_event_request_melee_damage(0, &hit, 0);
		port_arrived(kind, port_captured_kind);
	}
	port_check_kinds("the event has the hit's kind");
}
