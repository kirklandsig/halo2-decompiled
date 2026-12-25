// port/compat/console_results/damage_kind_in_the_report.cpp: the damage report keeps the damage data's kind
// (src/damage.cpp).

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
	((s_damage_object *)port_object)->type = 5; /* neither a unit nor a creature: nobody else is told */
	for (int kind = 0; kind < 256; kind++)
	{
		*((byte *)&data + 0x84) = (byte)kind;
		damage_build_object_report(&data, &accumulator, &report, 0);
		port_arrived(kind, *(byte *)&report);
	}
	port_check_kinds("the report has the damage's kind and its two flags");
}
