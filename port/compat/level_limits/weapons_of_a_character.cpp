// Tests how a cutscene chooses a weapon from a character's own list. It uses that list when neither a player nor
// the first starting profile supplies a weapon. There is room for four choices.

#include "../../../src/cutscene_player_weapon.cpp"
#include "../network_limits/limits.h"

enum { PLACES = 4, FIRST_WEAPON = 1, WEAPONS = 40 };

s_record_pool *g_object_headers;
s_tag_instance *g_tag_instances;
s_loaded_scenario *g_scenario;
static s_tag_instance tags[FIRST_WEAPON + WEAPONS];
static s_unit_definition *character;
static long chosen, notes;

void port_game_note(char const *) { notes++; }
long __fastcall players_first_active_local_player(void) { return NONE; }
void __fastcall object_placement_set_defaults(void *, long definition, long, s_effect_owner const *)
{
	chosen = definition;
}
long __stdcall object_new_from_placement(void *) { return NONE; }

/* Returns the position of the chosen weapon in a list of count weapons, or NONE if the game chooses none.
   Positions start at zero. The weapon at best outranks the others. If best is NONE, all weapons tie. */
static long weapon_of(long count, long best)
{
	s_tag_reference *weapons = (s_tag_reference *)memory_before_a_wall(count * sizeof(s_tag_reference));

	for (long i = 0; i < count; i++)
	{
		weapons[i].tag_index = FIRST_WEAPON + i;
		((s_weapon_definition *)tags[FIRST_WEAPON + i].bytes)->animation_weapon_class = i == best ? _weapon_class_best : 0;
	}
	character->unit.weapons.count = count;
	*(void **)&character->unit.weapons.address = weapons;
	chosen = NONE;
	notes = 0;
	object_attach_player_weapon(0, 0, 0);
	return chosen == NONE ? NONE : chosen - FIRST_WEAPON;
}

static void port_test(void)
{
	static s_record_pool objects;
	static s_object_header_datum header;

	header.type = _object_kind_biped;
	header.object = (s_object_common_datum *)memory_before_a_wall(sizeof(s_object_common_datum));
	objects.data = (byte *)&header;
	g_object_headers = &objects;
	g_scenario = (s_loaded_scenario *)memory_before_a_wall(sizeof(s_loaded_scenario));
	for (long i = 0; i < WEAPONS; i++)
		tags[FIRST_WEAPON + i].bytes = memory_before_a_wall(sizeof(s_weapon_definition));
	character = (s_unit_definition *)memory_before_a_wall(sizeof(s_unit_definition));
	tags[0].bytes = (byte *)character;
	g_tag_instances = tags;

	limit_check(weapon_of(0, 0) == NONE, "a character without a weapon gets none");
	limit_check(weapon_of(2, 1) == 1 && weapon_of(PLACES, PLACES - 1) == PLACES - 1 && notes == 0,
		"of up to four it gets the best");
	limit_check(weapon_of(PLACES + 1, 2) == 2 && notes == 1, "with five as well, and the game says so");
	limit_check(weapon_of(PLACES + 1, PLACES) == 0, "the fifth is left out, though it is the best");
	limit_check(weapon_of(WEAPONS, NONE) == 0 && notes == 1, "of 40 it gets the first");
}
