// Check that reading a teleporter's damage category preserves the whole byte. A blocked teleporter writes
// _damage_blocked_teleporter, which is 0x29.
// The console declares the field as bool, which can make clang retain only the low bit.

#include "../../../src/players/player_lifecycle.cpp"
#include "check.h"

static void port_test(void)
{
	s_damage_event damage = {};

	*(byte *)&damage.damage_kind = _damage_blocked_teleporter;
	port_check(damage.damage_kind == 0x29, "the damage kind takes more than one bit");
}
