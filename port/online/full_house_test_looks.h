/* port: what everybody sees of a player, in the full house: its name, colours
   and emblem, the weapon in each hand, whether it is camouflaged and whether it
   has an overshield. full_house_test.cpp and full_house_plans_test.cpp include
   this file.

   Start at looks_frame to see what each copy records. For pickups, start at
   finds_host_frame to see where the host puts players and finds_pad to see
   how a local player takes or drops a second weapon.

   In every game each copy writes down when one of these changes there.
   DIR/NAME-looks has four numbers a line: the clock that all copies share, 0, a
   player's number times LOOKS plus what it is about (LOOK_* below), and the
   news. The last line has -1 in the third place, and the clock when the copy
   stopped looking. The script lays the lists side by side.

   Players who only run about seldom find a power-up or a second weapon. With
   PORT_TEST_FINDS 1 the host puts them where such things lie, one player after
   another. A power-up is taken by who touches it. At a weapon that can be held
   beside another the player's own copy holds Y. With PORT_TEST_FINDS 1,
   a player holding two weapons taps Y to drop the second during the first
   FIND_TAP milliseconds of each FIND_KEEP interval. The intervals follow
   the test clock and do not start at pickup. The rest is the game's. The client
   asks for the weapon (simulation_event_request_weapon_pickup). The host checks
   the request and, if it succeeds, gives the player the weapon and tells the others.
   For some of the meetings (full_house_test_hits.h) the host also puts players
   beside second weapons or grenades that stick. The host handles grenade
   pickups by touch. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_LOOKS_H
#define PORT_ONLINE_FULL_HOUSE_TEST_LOOKS_H

#include "equipment.h"
#include "full_house_test_pad.h"
#include "full_house_test_world.h"	/* world_object_at */
#include "items.h"
#include "object_datum.h"
#include "object_dispatch.h"
#include "object_lifecycle.h"
#include "player_datum.h"
#include "tag_links.h"
#include "unit_object_type.h"
#include "unit_record.h"
#include "weapons.h"

enum
{
	LOOK_NAME = 0,			/* a number made from the name, the colours, the emblem and the team */
	LOOK_EMBLEM = 1,		/* the emblem on its body, -1 without one */
	LOOK_WEAPON = 2,		/* what it holds in its first hand (the weapon's tag), -1: nothing, */
	LOOK_SECOND_WEAPON = 3,		/* and in the other */
	LOOK_CAMOUFLAGE = 4,		/* 1: hardly to be seen */
	LOOK_OVERSHIELD = 5,		/* 1: more shield than anybody begins with */
	LOOKS = 6,

	LOOK_NOTES = 20000,		/* the room for lines */
	LOOK_BYTES_PER_LINE = 40,

	/* milliseconds */
	FIND_EVERY = 700,		/* the host puts somebody so often, */
	FIND_REST = 5000,		/* and the same player not again for so long */
	FIND_HOLD = 1200,		/* beside a weapon, hold Y for this part of each test clock cycle, */
	FIND_LET_GO = 300,		/* and release it for the rest */
	FIND_KEEP = 7000,		/* who holds two taps it so often, */
	FIND_TAP = 150,			/* for so long */

	STICKING_GRENADE = 1		/* a unit's second kind of grenade: it sticks to who is hit */
};
static const real FIND_REACH = 0.8f;	/* how close a weapon must be for the test to try a pickup */

static bool finds_asked;		/* PORT_TEST_FINDS */
static struct { unsigned int clock; long about; long value; } look_notes[LOOK_NOTES];
static long look_note_count;
static long look_was[PLAYERS][LOOKS];
static bool look_known;
static unsigned int look_until;		/* the shared clock at the last frame this copy looked at */

/* ---- what a copy sees ---- */

/* the weapon in a unit's first or second hand, or NONE */
static long held_weapon(const s_unit_record *unit, long hand)
{
	long slot = unit ? unit->current_slots[hand] : NONE;
	return slot >= 0 && slot < k_unit_weapon_slot_count ? unit->weapon_object_indices[slot] : NONE;
}

static bool holds_two_weapons(long player)
{
	const s_unit_record *unit = unit_data(player_unit(player, NULL));
	return held_weapon(unit, _unit_hand_primary) != NONE && held_weapon(unit, _unit_hand_offhand) != NONE;
}

static long look_at_the_weapon(const s_unit_record *unit, long hand)
{
	const byte *weapon = object_data(held_weapon(unit, hand));
	return weapon ? ((const s_object_common_datum *)weapon)->definition_index : NONE;
}

/* a number for the name, the colours, the model, the emblem and the team of a
   player's settings; what is behind the name's end is nobody's to see */
static long look_at_the_settings(const s_player_datum *player)
{
	const dword fnv_offset_basis = 2166136261UL;
	const dword fnv_prime = 16777619UL;
	dword sum = fnv_offset_basis;
	for (long i = 0; i < s_player_datum::k_name_capacity && player->name[i]; i++)
		sum = (sum ^ player->name[i]) * fnv_prime;
	for (long i = 0; i < s_player_datum::k_appearance_size; i++)
		sum = (sum ^ player->appearance[i]) * fnv_prime;
	sum = (sum ^ player->team_byte) * fnv_prime;
	return (long)(sum & 0x7fffffff);
}

/* Return 1 for a fraction greater than over and 0 for one less than under. In
   between return the last answer, was, since two copies do not cross a line in
   the same moment. A was of NONE counts as 0 there. */
static long settled_over(real fraction, real under, real over, long was)
{
	return fraction > over ? 1 : fraction < under ? 0 : was == 1;
}

/* notes what changed in how each player looks here; every copy, each frame */
static void looks_frame(void)
{
	look_until = port_link_test_shared_milliseconds();
	for (long i = 0; g_player_records && i < PLAYERS; i++)
	{
		const s_player_datum *player = (const s_player_datum *)datum_get_absolute_inlined(g_player_records, i);
		const s_unit_record *unit = unit_data(player_unit(i, NULL));
		if (!player)
			continue;
		long now[LOOKS] = {look_at_the_settings(player), NONE, NONE, NONE, NONE, NONE};
		if (unit)
		{
			now[LOOK_EMBLEM] = ((const s_object_common_datum *)unit)->emblem_settings;
			now[LOOK_WEAPON] = look_at_the_weapon(unit, _unit_hand_primary);
			now[LOOK_SECOND_WEAPON] = look_at_the_weapon(unit, _unit_hand_offhand);
			now[LOOK_CAMOUFLAGE] = settled_over(unit->camouflage_strength, 0.3f, 0.7f, look_was[i][LOOK_CAMOUFLAGE]);
			now[LOOK_OVERSHIELD] = settled_over(unit->shield_vitality, 1.02f, 1.2f, look_was[i][LOOK_OVERSHIELD]);
		}
		for (long k = 0; k < LOOKS; k++)
		{
			if ((look_known && look_was[i][k] == now[k]) || look_note_count >= LOOK_NOTES)
				continue;
			look_was[i][k] = now[k];
			auto &note = look_notes[look_note_count];
			note.clock = look_until;
			note.about = i * LOOKS + k;
			note.value = now[k];
			look_note_count++;
		}
	}
	look_known = true;
}

static void looks_anew(void)
{
	look_note_count = 0;
	look_known = false;
	memset(look_was, 0, sizeof(look_was));
}

static void looks_end(const char *directory)
{
	static char text[(LOOK_NOTES + 1) * LOOK_BYTES_PER_LINE];
	char file[1024];
	int at = 0;
	for (long i = 0; i < look_note_count; i++)
		at += sprintf(text + at, "%u 0 %ld %ld\n", look_notes[i].clock, look_notes[i].about, look_notes[i].value);
	at += sprintf(text + at, "%u 0 -1 0\n", look_until);
	path(file, directory, house_file("looks"));
	check(look_note_count < LOOK_NOTES && port_link_test_write(file, text, at) == 0, "and what every player looked like here");
}

/* ---- who finds something ---- */

/* a bit for each kind of thing that somebody may be put at */
enum
{
	FIND_NOTHING = 0,
	FIND_WEAPON = 1,		/* one that can be held beside another */
	FIND_POWER_UP = 2,
	FIND_STICKING_GRENADE = 4
};

/* Return the FIND_ bit of the thing that lies free in this slot of the game's
   table of objects, or FIND_NOTHING. at gets its place in the world, and stays as
   it is for FIND_NOTHING. */
static int find_at(long slot, real *at)
{
	long index;
	byte flags;
	const s_object_common_datum *object = world_object_at(slot, &index, &flags);
	if (!object || object->parent_index != NONE || (flags & k_object_header_pending_deletion))
		return FIND_NOTHING;
	int found = FIND_NOTHING;
	if (object->object_type == _object_kind_weapon)
	{
		if (!(((const s_weapon_firing_view *)object)->item_flags & k_item_carried_flag) && weapon_can_dual_wield(index))
			found = FIND_WEAPON;
	}
	else if (object->object_type == _object_kind_equipment)
	{
		long tag = object->definition_index & k_tag_index_mask;
		const s_pickup_equipment_tag *equipment = (const s_pickup_equipment_tag *)g_tag_instances[tag].bytes;
		short kind = equipment->kind;
		if (kind == _equipment_shield_overcharge || kind == _equipment_camouflage)
			found = FIND_POWER_UP;
		else if (kind == _equipment_grenade && equipment->grenade_type == STICKING_GRENADE)
			found = FIND_STICKING_GRENADE;
	}
	if (found)
	{
		point3f place;
		object_get_world_position(index, &place);
		at[0] = place.x;
		at[1] = place.y;
		at[2] = place.z;
	}
	return found;
}

static long find_slots(void)
{
	return g_object_headers ? g_object_headers->maximum_count : 0;
}

static bool has_sticking_grenades(long player)
{
	const s_unit_record *unit = unit_data(player_unit(player, NULL));
	return unit && unit->grenade_counts[STICKING_GRENADE] > 0;
}

/* The host tries to move a player to the next item of a wanted kind every
   FIND_EVERY milliseconds. It skips dead players, players it recently moved
   and players whose bit is set in busy. For a weapon it also skips anyone
   holding two weapons. For a sticking grenade it skips anyone who has one. */
static void finds_host_frame(dword wanted, dword busy)
{
	static unsigned int last;
	static long last_slot, last_player;
	unsigned int now = port_link_test_milliseconds();
	real at[3];
	if (now - last < FIND_EVERY)
		return;
	last = now;
	int found = FIND_NOTHING;
	for (long k = 0; k < find_slots() && !(found & wanted); k++)
	{
		last_slot = (last_slot + 1) % find_slots();
		found = find_at(last_slot, at);
	}
	for (long k = 1; (found & wanted) && k <= PLAYERS; k++)
	{
		long player = (last_player + k) % PLAYERS;
		if ((busy >> player & 1) || !voice_player_is_alive(player) || (found == FIND_WEAPON && holds_two_weapons(player)) ||
			(found == FIND_STICKING_GRENADE && has_sticking_grenades(player)) ||
			(objective_put_at[player] && now - objective_put_at[player] < FIND_REST) || !objective_put(player, at))
			continue;
		last_player = player;
		return;
	}
}

/* whether a weapon for the other hand lies so near */
static bool weapon_beside(const real *at)
{
	real there[3];
	for (long slot = 0; slot < find_slots(); slot++)
		if (find_at(slot, there) == FIND_WEAPON && separation(at, there) < FIND_REACH)
			return true;
	return false;
}

/* the gamepad of a player beside a weapon that supports dual wielding. It
   stands still and holds Y to try a pickup. A player with two weapons can drop the second. */
static void finds_pad(long local, s_pad_state *pad)
{
	long player = house_local_player(local), parent = NONE;
	unsigned int now = port_link_test_milliseconds();
	real at[3];
	if (player == NONE)
		return;
	if (!voice_player_is_alive(player) || player_unit(player, &parent) == NONE || parent != NONE)
		return;
	if (holds_two_weapons(player))
	{
		if (finds_asked && now % FIND_KEEP < FIND_TAP)
			pad->analog[PAD_SWITCH_WEAPON] = 255;
		return;
	}
	if (!player_unit_position(player, at) || !weapon_beside(at))
		return;
	memset(pad, 0, sizeof(*pad));
	if (now % (FIND_HOLD + FIND_LET_GO) < FIND_HOLD)
		pad->analog[PAD_SWITCH_WEAPON] = 255;
}

#endif
