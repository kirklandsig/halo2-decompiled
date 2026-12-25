// port/compat/console_results/damage_kind_of_a_melee_hit.cpp: a melee hit's kind reaches the damage data
// (src/unit_object_type.cpp, include/unit_hit.h).

#include "../../../src/unit_object_type.cpp"
#include "check.h"
#include "one_object.h"
#include "damage_kinds.h"

/* the damage a hit on a surface makes, as it is handed on */
static int port_given;

void damage_event_initialize(s_damage_event *data, long)
{
	memset(data, 0, sizeof(*data));
}
void __stdcall object_get_damage_owner(long, s_damage_owner *) {}
short object_find_markers(long, long, s_object_marker *, short, bool)
{
	return 0;
}
void breakable_surface_try_shatter(long, long, s_damage_event *data, long)
{
	port_given = *((byte *)data + 0x84);
}

static void port_test(void)
{
	static s_unit_melee_hit hit;

	port_make_object();
	((s_unit_record *)port_object)->controlling_player = NONE; /* no player: nothing to end */
	hit.object_index = NONE;
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&hit + 0x18) = (byte)kind;
		port_given = -1;
		unit_apply_melee_damage(0, 0, &hit);
		port_arrived(kind, port_given);
	}
	port_check_kinds("the damage data has the hit's kind");
}
