// Check the damage kind in an object's damage report. Both flag bits must survive along with the six bits of the
// kind.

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
	((s_damage_object *)port_object)->type = 5; /* Skip the unit reaction and creature death callbacks. */
	for (int kind = 0; kind < 256; kind++)
	{
		*(byte *)&data.attack_category = (byte)kind;
		damage_build_object_report(&data, &accumulator, &report, 0);
		port_arrived(kind, report.damage_kind);
	}
	port_check_kinds("the report has the damage's kind and its two flags");
}
