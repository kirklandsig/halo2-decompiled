// Check that reading a teleporter's damage category preserves the whole byte, 0x29.
// The console declares the field as bool, which can make clang retain only the low bit.

#include "../../../src/player_lifecycle.cpp"
#include "check.h"

static void port_test(void)
{
	s_damage_event damage = {};

	*(byte *)&damage.attack_category = k_teleporter_attack_category;
	port_check(damage.attack_category == 0x29, "the category takes more than one bit");
}
