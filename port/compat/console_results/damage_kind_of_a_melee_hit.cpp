// Checks that a melee hit on a breakable surface passes the entire damage kind byte to the shatter code.

#include "../../../src/unit_object_type.cpp"
#include "check.h"
#include "one_object.h"
#include "damage_kinds.h"

/* Capture the damage byte passed to breakable_surface_try_shatter. */
static int port_captured_kind;

void damage_event_initialize(s_damage_event *data, long)
{
	memset(data, 0, sizeof(*data));
}
void __stdcall object_get_damage_owner(long, s_damage_owner *) {}
short object_find_markers(long, long, s_object_marker *markers, short, bool)
{
	/* Even on a miss the game reads the fallback position of the first marker. */
	markers[0].matrix.position = {};
	return 0;
}
void breakable_surface_try_shatter(long, long, s_damage_event *data, long)
{
	port_captured_kind = data->attack_category;
}

static void port_test(void)
{
	static s_unit_melee_hit hit;

	port_make_object();
	((s_unit_record *)port_object)->controlling_player = NONE; /* Skip the player's camouflage update. */
	hit.object_index = NONE;
	for (int kind = 0; kind < 256; kind++)
	{
		*(byte *)&hit.damage_reporting_type = (byte)kind;
		port_captured_kind = -1;
		unit_apply_melee_damage(0, 0, &hit);
		port_arrived(kind, port_captured_kind);
	}
	port_check_kinds("the damage data has the hit's kind");
}
