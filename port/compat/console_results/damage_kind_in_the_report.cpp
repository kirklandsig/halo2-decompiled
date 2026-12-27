// Checks that an object's damage report preserves the damage kind and its two-bit modifier.

#include "../../../src/damage.cpp"
#include "check.h"
#include "one_object.h"
#include "damage_kinds.h"

static void port_test(void)
{
	static s_damage_event data;
	static s_damage_region_accumulator accumulator;
	static s_damage_report report;

	port_make_object();
	/* Skip the unit reaction and creature death callbacks. */
	((s_damage_object *)port_object)->type = _object_kind_projectile;
	for (int kind = 0; kind < 256; kind++)
	{
		data.attack_category = (byte)kind;
		damage_build_object_report(&data, &accumulator, &report, 0);
		port_arrived(kind, report.damage_kind);
	}
	port_check_kinds("the report has the damage's kind and its two flags");
}
