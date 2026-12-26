// port/compat/console_results/teleporter_damage_kind.cpp: the kind of a teleporter's damage, 0x29, stands in a byte
// that the console's build calls a bool (src/player_lifecycle.cpp). This compiler may keep the lowest bit alone.

#include "../../../src/player_lifecycle.cpp"
#include "check.h"

static void port_test(void)
{
	s_damage_event damage = {};

	*(byte *)&damage.attack_category = k_teleporter_attack_category;
	port_check(damage.attack_category == 0x29, "the category takes more than one bit");
}
