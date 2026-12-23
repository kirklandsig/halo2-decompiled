// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_14B560.CPP: the players subsystem entries (initialize, dispose,
   initialize for new map, dispose from old map; the table at 0x441084) */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_123b30.h"
#include "data_array.h"
#include "data_iterator.h"
#include "engine_peer.h"
#include "unknown_067e10.h"
#include <string.h>

/* the players globals (0x130 bytes; globals.h views them as s_index_table) */
struct s_players_globals
{
	long unknown00;
	byte unknown04[4];
	short unknown08;
	short unknown0a;
	long field_x9b462b[4];
	long unknown1c[4];
	/* the machines in the game: which are valid, and their addresses */
	dword machine_valid_mask;
	s_machine_address machine_addresses[16];
	bool local_machine_valid;
	s_machine_address local_machine_address;
	byte unknown97;
	long local_machine_index;
	short unknown9c;
	bool unknown9e;
	bool unknown9f;
	long unknowna0;
	short unknowna4;
	byte unknowna6[0xac - 0xa6];
	long unknownac;
	byte unknownb0[0x130 - 0xb0];
};

/* set while a saved game is being restored: the map entries leave the
   players alone */
bool g_4ed39c;

void ai_players_reset(void);

static inline void player_index_array_reset(long *indices)
{
	memset(indices, NONE, 4 * sizeof(long));
}

static inline void players_globals_reset(s_players_globals *globals)
{
	globals->unknown08 = 0;
	globals->unknown0a = 0;
	player_index_array_reset(globals->field_x9b462b);
	player_index_array_reset(globals->unknown1c);
}

// @retail 0x14b4b0
void function_14b4b0(void)
{
	g_4e8c24 = data_new_inlined("players", 0x10, 0x21c, 0, g_510c2c);
	s_players_globals *globals = (s_players_globals *)function_123d40("players globals", "players_global", sizeof(s_players_globals));
	g_4e8c20 = (s_index_table *)globals;
	players_globals_reset(globals);
}

// @retail 0x14b560
void function_14b560(void)
{
	if (g_4e8c24)
	{
		g_4e8c24 = 0;
	}
	if (g_4e8c20)
	{
		g_4e8c20 = 0;
	}
}

// @retail 0x14b580
void function_14b580(void)
{
	if (!g_4ed39c)
	{
		s_players_globals *globals = (s_players_globals *)g_4e8c20;
		s_record_pool *players = g_4e8c24;

		memset(globals, 0, sizeof(s_players_globals));
		players_globals_reset(globals);
		globals->unknowna4 = NONE;
		globals->unknownac = NONE;
		globals->unknown9c = 0;
		players->valid = true;
		record_pool_release_all(players);
		void (*reset_players)(void) = ai_players_reset;
		reset_players();
		((s_players_globals *)g_4e8c20)->local_machine_index = NONE;
	}
}

// @retail 0x14b600
void function_14b600(void)
{
	if (!g_4ed39c)
	{
		g_4e8c24->valid = false;
		void (*reset_players)(void) = ai_players_reset;
		reset_players();

		s_players_globals *globals = (s_players_globals *)g_4e8c20;

		globals->unknown00 = 0;
		players_globals_reset(globals);
	}
}

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* the configuration of a player (0x90 bytes) */
struct s_type_b07538
{
	byte unknown00[0x44];
	char representation_index;
	byte unknown45[0x7c - 0x45];
	char team_index;
	char unknown7d;
	char unknown7e;
	char unknown7f;
	byte unknown80;
	char unknown81;
	byte unknown82[2];
	long unknown84;
	short unknown88;
	short unknown8a;
	long unknown8c;
};

/* the scenario's starting profiles (0x34 bytes each) */
struct s_scenario_starting_profile_view
{
	byte unknown00[0x2c];
	short representation_index;
	byte unknown2e[0x34 - 0x2e];
};

struct s_scenario_starting_profiles_view
{
	byte unknown000[0x100];
	long starting_profile_count;
	s_scenario_starting_profile_view *starting_profiles;
};

/* the globals tag's player representations (0xbc bytes each) */
struct s_player_representation
{
	byte unknown00[0xb4];
	long field_b4;
	long third_person;
};

struct s_globals_representations_view
{
	byte unknown000[0x138];
	long representation_count;
	s_player_representation *representations;
};

/* the appearance of a player (at +0x84 in a player) */
struct s_player_appearance
{
	byte unknown00[4];
	char representation_index;
	byte primary_change;
	byte secondary_change;
	byte flags;
};

/* a player (0x21c bytes) */
struct s_player
{
	short salt;
	union
	{
		struct
		{
			word connected : 1;
			word field_2_2 : 1;
			word unknown : 14;
		} flags;
		word flags_word;
	};
	byte unknown04[0x14 - 0x4];
	s_machine_address machine_address;
	/* the player's machine, and the user and controller it plays with there */
	short machine_index;
	short machine_user_index;
	byte unknown1e[2];
	long machine_controller_index;
	long controller_index;
	short user_index;
	byte unknown2a[2];
	long unit_index;
	long previous_unit_index;
	byte unknown34[0x38 - 0x34];
	dword latched_buttons;
	word latched_flags;
	byte unknown3e;
	char melee_ticks;
	char secondary_melee_ticks;
	byte unknown41[0x84 - 0x41];
	s_player_appearance appearance;
	byte unknown8c[0x17c - 0x8c];
	short field_17c;
	short field_17e;
	byte unknown180[0x184 - 0x180];
	long latched_object_index;
	short latched_node_index;
	byte unknown18a[2];
	long latched_ticks;
	byte unknown190[0x218 - 0x190];
	short unknown218;
	byte unknown21a[2];
};

/* an object header (12 bytes; globals.h's g_4e0300) */
struct s_object_header_entry
{
	byte unknown00[8];
	byte *object;
};

#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

static inline s_player *player_get(long player_index)
{
	return (s_player *)g_4e8c24->data + (player_index & 0xffff);
}

PRIVATE bool player_appearance_get_function_value(long name, s_player_appearance const *appearance, real *value);

/* a copy of the game-has-teams test (0x15eaf0), which retail inlines here */
static inline bool game_has_teams()
{
	bool result = false;

	if (g_55e4d0[g_4e9ae8->engine_index])
		result = g_4e6948->flags184.bit0;

	return result;
}

// @retail 0x14bc80
void player_configuration_verify(s_type_b07538 *configuration)
{
	s_scenario_starting_profiles_view *scenario = (s_scenario_starting_profiles_view *)g_4e0350;
	s_globals_representations_view *globals = (s_globals_representations_view *)g_4e034c;

	if (g_4e6948->state == 1)
	{
		long representation_index = 0;

		for (long i = 0; i < scenario->starting_profile_count; i++)
		{
			s_scenario_starting_profile_view *profile = &scenario->starting_profiles[i];

			if (profile->representation_index != NONE)
			{
				representation_index = profile->representation_index;
				break;
			}
		}
		/* retail stores the team before the representation */
		*(char volatile *)&configuration->team_index = 1;
		*(char volatile *)&configuration->representation_index = (char)representation_index;
	}

	if (configuration->representation_index != NONE)
	{
		configuration->representation_index = PIN(configuration->representation_index, 0, globals->representation_count - 1);
	}
	if (configuration->unknown7e != NONE)
	{
		configuration->unknown7e = PIN(configuration->unknown7e, 0, 0x7f);
	}
	if (configuration->unknown7f != NONE)
	{
		configuration->unknown7f = PIN(configuration->unknown7f, 0, 0x7f);
	}

	if (configuration->unknown84 != NONE && configuration->unknown84 >= 0 && configuration->unknown84 < 16)
	{
		configuration->unknown8c = PIN(configuration->unknown8c, 0, 0x3fffffff);
		configuration->unknown88 = PIN(configuration->unknown88, 0, 0x7f);
		configuration->unknown8a = PIN(configuration->unknown8a, 0, 0x7f);
	}
	else
	{
		configuration->unknown84 = NONE;
		configuration->unknown8c = NONE;
		configuration->unknown8a = NONE;
		configuration->unknown88 = NONE;
	}

	configuration->unknown7d = PIN(configuration->unknown7d, 0, 3);
	if (PIN(configuration->unknown81, 0, 7) != configuration->unknown81)
	{
		configuration->unknown81 = 0;
	}

	if (game_has_teams() && configuration->team_index != NONE && !(g_4e9ae8->wa & (1 << configuration->team_index)))
	{
		configuration->team_index = NONE;
	}
}

// @retail 0x14cca0
bool player_get_function_value(long player_index, long name, real *value)
{
	real result = 0.0f;
	bool found = false;

	if (player_index != NONE)
	{
		s_player *player = &((s_player *)g_4e8c24->data)[player_index & 0xffff];

		found = player_appearance_get_function_value(name, &player->appearance, &result);
	}

	*value = result;
	return found;
}

// @retail 0x14ccf0
PRIVATE bool player_appearance_get_function_value(long name, s_player_appearance const *appearance, real *value)
{
	real result = 0.0f;

	switch (name)
	{
	case 0x0d0005ff:
		result = 1.0f;
		break;
	case 0x170005fa:
		result = (real)appearance->primary_change * 0.015625f;
		break;
	case 0x170005fb:
		result = (real)appearance->secondary_change * 0.03125f;
		break;
	case 0x180005fc:
		if (!(appearance->flags & 1))
		{
			result = 1.0f;
		}
		break;
	case 0x1d0005fd:
		result = (appearance->flags & 2) ? 1.0f : -1.0f;
		break;
	case 0x1d0005fe:
		result = (appearance->flags & 4) ? 1.0f : -1.0f;
		break;
	}

	*value = result;
	return true;
}

static inline long game_seconds_to_ticks_round(real seconds)
{
	real ticks = g_510c54->field_2_3 * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// @retail 0x14cd80
void players_start_countdown(void)
{
	s_players_globals *globals = (s_players_globals *)g_4e8c20;

	if (!globals->unknown9e)
	{
		globals->unknown9e = true;
		globals->unknown9f = false;
		globals->unknowna0 = game_seconds_to_ticks_round(3.0f);
	}
}

/* what a player's input aims at: a type and an index (8 bytes) */
struct s_player_action_target_reference
{
	long type;
	long index;
};

struct s_player_action_target
{
	s_player_action_target_reference reference;
	long unknown08;
};

/* the block at 0x4c of a player's input (0xc bytes) */
struct s_player_action_unknown4c
{
	word flags;
	byte unknown02[2];
	real unknown04;
	real unknown08;
};

/* the buttons of a player's input as bits */
struct s_player_action_buttons
{
	dword bit0 : 1;
	dword unknown1 : 3;
	dword bit4 : 1;
	dword bit5 : 1;
	dword unknown6 : 10;
	dword bit16 : 1;
	dword bit17 : 1;
	dword unknown18 : 8;
	dword bit26 : 1;
	dword unknown27 : 1;
	dword bit28 : 1;
	dword unknown29 : 3;
};

/* a unit's weapon set: an identifier and the slots of its two weapons */
struct s_unit_weapon_set
{
	short identifier;
	char primary_index;
	char secondary_index;
};

/* the input of a player for one tick (0x5c bytes) */
struct s_player_action
{
	union
	{
		dword buttons;
		s_player_action_buttons button_bits;
	};
	real facing_yaw;
	real facing_pitch;
	real throttle_i;
	real throttle_j;
	real field_14_3;
	real field_18_2;
	union
	{
		struct
		{
			byte unknown1c;
			byte flags1d;
		};
		word flags;
	};
	union
	{
		struct
		{
			short unknown1e;
			char weapon_index;
			char grenade_index;
		};
		s_unit_weapon_set desired_weapons;
	};
	short unknown22;
	short unknown24;
	byte unknown26[2];
	s_player_action_target target;
	long unknown34;
	long unknown38;
	long unknown3c;
	byte unknown40[0x4c - 0x40];
	s_player_action_unknown4c unknown4c;
	byte unknown58[4];
};

static inline void player_action_target_reference_clear(s_player_action_target_reference *reference)
{
	memset(reference, 0, sizeof(s_player_action_target_reference));
}

static inline void player_action_target_clear(s_player_action_target *target)
{
	memset(target, 0, sizeof(s_player_action_target));
	player_action_target_reference_clear(&target->reference);
}

static inline void player_action_unknown4c_clear(s_player_action_unknown4c *value)
{
	value->flags = 0;
	value->unknown04 = 0.0f;
	value->unknown08 = 0.0f;
}

// @retail 0x14d040
void player_action_initialize(s_player_action *action)
{
	memset(action, 0, sizeof(s_player_action));
	action->unknown1e = NONE;
	action->weapon_index = NONE;
	action->grenade_index = NONE;
	action->unknown22 = NONE;
	action->unknown24 = NONE;
	player_action_unknown4c_clear(&action->unknown4c);
	action->unknown34 = NONE;
	action->unknown38 = NONE;
	action->unknown3c = NONE;
	s_player_action_target *target = &action->target;
	player_action_target_clear(target);
	target->reference.index = NONE;
	target->unknown08 = NONE;
}

static inline bool player_action_target_valid(s_player_action_target const *target)
{
	short type;

	if (!target)
	{
		return false;
	}
	type = (short)target->reference.type;
	if (type < 0 || type >= 9)
	{
		return false;
	}
	if (type != 0 && target->reference.index == NONE)
	{
		return false;
	}
	return true;
}

// @retail 0x14d0a0
bool function_14d0a0(s_player_action const *action)
{
	if (!action)
	{
		return false;
	}

	if (!function_x41b793(action->facing_pitch) || !function_x41b793(action->facing_yaw) ||
		!function_x41b793(action->field_14_3) || !function_x41b793(action->field_18_2))
	{
		return false;
	}

	if (!(action->field_14_3 >= 0.0f && action->field_14_3 <= 1.0f))
	{
		return false;
	}

	if (!function_x41b793(action->throttle_i) || !function_x41b793(action->throttle_j))
	{
		return false;
	}

	if (!(action->throttle_i >= -1.0f && action->throttle_i <= 1.0f &&
		action->throttle_j >= -1.0f && action->throttle_j <= 1.0f))
	{
		return false;
	}

	if (action->weapon_index != NONE && (action->weapon_index < 0 || action->weapon_index >= 4))
	{
		return false;
	}
	if (action->grenade_index != NONE && (action->grenade_index < 0 || action->grenade_index >= 4))
	{
		return false;
	}
	if (action->weapon_index != NONE && action->weapon_index == action->grenade_index)
	{
		return false;
	}
	if (action->unknown22 != NONE && (action->unknown22 < 0 || action->unknown22 >= 2))
	{
		return false;
	}
	if (action->unknown24 != NONE && (action->unknown24 < 0 || action->unknown24 >= 4))
	{
		return false;
	}
	if (action->flags1d & 0xfe)
	{
		return false;
	}

	bool valid_values = action->unknown4c.unknown04 >= 0.0f && action->unknown4c.unknown04 <= 1.0f &&
		action->unknown4c.unknown08 >= 0.0f && action->unknown4c.unknown08 <= 1.0f;

	bool active = action->unknown4c.unknown04 != 0.0f || action->unknown4c.unknown08 != 0.0f || (action->unknown4c.flags & 1);

	if (active)
	{
		if (!valid_values || action->unknown34 == NONE)
		{
			return false;
		}
	}
	else if (!valid_values)
	{
		return false;
	}

	s_player_action_target const *target = &action->target;
	if (!target)
		return false;
	short type = (short)target->reference.type;
	if (type < 0 || type >= 9)
		return false;
	if (type != 0 && target->reference.index == NONE)
		return false;
	return true;
}

bool simulation_machine_is_ready(const s_machine_address *address);
void function_b58c0(long index, dword mask);

static inline void player_connection_changed(long player_index)
{
	if (g_55e4d0[g_4e9ae8->engine_index])
	{
		long slot = g_4e9ae8->slots[(short)player_index];

		if (slot != NONE)
		{
			function_b58c0(slot, 0x200);
		}
	}
}

// @retail 0x14d2a0
void players_update_connections(void)
{
	if (g_4e6948->mode != 4)
	{
		s_record_pool_iterator iterator;
		s_player *player;

		iterator.data = g_4e8c24;
		iterator.index = NONE;
		while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			if (player->flags.field_2_2)
			{
				continue;
			}

			bool connected = simulation_machine_is_ready(&player->machine_address);

			if (TEST_FLAG(player->flags_word, 0) != connected)
			{
				SET_FLAG(player->flags_word, 0, connected);
				if (connected)
				{
					c_engine_peer *engine = g_55e4d0[g_4e9ae8->engine_index];
					if (engine)
					{
						engine->p6(iterator.datum_index);
					}
				}
				player_connection_changed(iterator.datum_index);
			}
		}
	}
}

// @retail 0x14dde0
long players_first_active_local_player(void)
{
	s_players_globals *globals = (s_players_globals *)g_4e8c20;
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (globals->field_x9b462b[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* out of line, as retail calls it from 0x1391ed, 0x219ed0 and 0x240820; the callers retail
   inlines it into use local_player_next_inline (globals.h) */
__declspec(noinline) long function_14de10(long index);

// @retail 0x14de10
long function_14de10(long index)
{
	long result = NONE;

	if (index == NONE)
	{
		index = 0;
	}
	else
	{
		index++;
	}

	for (long i = index; i < 4; i++)
	{
		if (((s_players_globals *)g_4e8c20)->field_x9b462b[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// @retail 0x14de50
long player_index_from_absolute_index(long index)
{
	return data_datum_index(g_4e8c24, index);
}

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);

struct s_unit_player_view
{
	byte unknown000[0x13c];
	long player_index;
};

// @retail 0x14de90
long unit_get_player_index(long unit_index)
{
	s_unit_player_view *unit = (s_unit_player_view *)function_badc0(unit_index, 3);

	long player_index = NONE;

	if (unit)
	{
		player_index = unit->player_index;
	}
	return player_index;
}

struct s_unit_flags_view
{
	byte unknown000[0x10a];
	word unknown10a_bit0 : 1;
	word unknown10a_bit1 : 1;
	word unknown10a_bit2 : 1;
	word unknown10a_bit3 : 1;
};

static inline byte *object_get_unchecked(long object_index)
{
	return ((s_object_header_entry *)g_4e0300->data)[object_index & 0xffff].object;
}

// @retail 0x14deb0
bool __stdcall function_14deb0(long *unit_index)
{
	s_record_pool_iterator iterator;
	s_player *player;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE &&
			TEST_FIELD_BIT(((s_unit_flags_view *)object_get_unchecked(player->unit_index))->unknown10a_bit3))
		{
			*unit_index = player->unit_index;
			return true;
		}
	}
	return false;
}

/* the fields of a unit, its vehicle and their root object read below */
struct s_unit_vehicle_view
{
	long definition_index;
	struct
	{
		dword unknown_bits : 18;
		dword bit18 : 1;
	} flags;
	byte unknown08[0x14 - 0x8];
	long parent_index;
	byte unknown18[0xaa - 0x18];
	byte unknownaa;
	byte unknownab[0x348 - 0xab];
	byte unknown348;
	byte unknown349[3];
	byte unknown34c;
};

struct s_vehicle_definition_view
{
	byte unknown000[0x1ec];
	struct
	{
		dword unknown_bits : 6;
		dword bit6 : 1;
	} flags;
};

struct s_tag_instance_view
{
	byte unknown00[8];
	byte *data;
	byte unknown0c[4];
};

/* the object of a player's unit; its read of the unit index stays a load of its own in 0x14df40, apart from the
   walk's read of the same field */
static inline s_unit_vehicle_view *player_unit_object(s_player *player)
{
	return (s_unit_vehicle_view *)object_get_unchecked(player->unit_index);
}

long function_baf40(long object_index);
bool function_e4050(long object_index);

// @retail 0x14df40
bool __stdcall function_14df40(long *unit_index)
{
	s_data_datum_iterator iterator;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_player *player = (s_player *)iterator.datum;

		if (player->unit_index == NONE)
		{
			continue;
		}

		s_unit_vehicle_view *unit_object = player_unit_object(player);
		long current = player->unit_index;
		long root_index = NONE;
		while (current != NONE)
		{
			root_index = current;
			current = ((s_unit_vehicle_view *)object_get_unchecked(root_index))->parent_index;
		}

		if (TEST_FIELD_BIT(((s_unit_vehicle_view *)object_get_unchecked(root_index))->flags.bit18))
		{
			*unit_index = player->unit_index;
			return true;
		}

		if (unit_object->parent_index == NONE)
		{
			if (unit_object->unknownaa == 0)
			{
				if (function_e4050(player->unit_index) || (unit_object->unknown348 & 1))
				{
					*unit_index = player->unit_index;
					return true;
				}
			}
			else if (unit_object->unknownaa == 1 && unit_object->unknown34c > 0)
			{
				*unit_index = player->unit_index;
				return true;
			}
		}
		else
		{
#pragma inline_depth(0)
			s_unit_vehicle_view *vehicle = (s_unit_vehicle_view *)function_badc0(function_baf40(unit_object->parent_index), 2);
#pragma inline_depth()

			if (vehicle &&
				TEST_FIELD_BIT(((s_vehicle_definition_view *)g_4e3b44[vehicle->definition_index & 0xffff].bytes)->flags.bit6) &&
				vehicle->unknown34c > 0)
			{
				*unit_index = unit_object->parent_index;
				return true;
			}
		}
	}
	return false;
}

void function_154d70(s_speed_request *request, s_speed_slot *slot, real scale);

static inline void player_speed_request(short user_index, s_speed_request *request)
{
	long index = user_index;

	if (index != NONE)
	{
		function_154d70(request, &g_510c5c->slots[index], 1.0f);
	}
}

// @retail 0x14ea20
void player_speed_request_14ea20(long player_index)
{
	if (player_index != NONE)
	{
		s_player *player = player_get(player_index);

		if (player->user_index != NONE)
		{
			static short type = 5;
			static real duration = 2.0f;
			static short curve;
			static real amount = 1.0f;
			static real scale;
			static real vector_i = 0.8f;
			static real vector_j;
			static real vector_k = 0.8f;
			s_speed_request request = { 0 };

			request.duration = duration;
			request.curve = curve;
			request.amount = amount;
			request.shake.scale = scale;
			request.shake.vector.i = vector_i;
			request.shake.vector.j = vector_j;
			request.type = type;
			request.priority = 2;
			request.shake.vector.k = vector_k;
			player_speed_request(player->user_index, &request);
		}
	}
}

// @retail 0x14eb10
void player_speed_request_14eb10(long player_index)
{
	if (player_index != NONE)
	{
		s_player *player = player_get(player_index);

		if (player->user_index != NONE)
		{
			static short type = 2;
			static real duration = 2.0f;
			static short curve;
			static real amount = 1.0f;
			static real scale;
			static real vector_i = 0.35f;
			static real vector_j = 0.35f;
			static real vector_k;
			s_speed_request request = { 0 };

			request.duration = duration;
			request.curve = curve;
			request.amount = amount;
			request.shake.scale = scale;
			request.shake.vector.i = vector_i;
			request.shake.vector.j = vector_j;
			request.type = type;
			request.priority = 2;
			request.shake.vector.k = vector_k;
			player_speed_request(player->user_index, &request);
		}
	}
}

// @retail 0x14ec00
void player_speed_request_14ec00(long player_index)
{
	if (player_index != NONE)
	{
		s_player *player = player_get(player_index);

		if (player->user_index != NONE)
		{
			s_speed_request request = { 0 };

			request.duration = 2.0f;
			request.curve = 1;
			request.amount = 0.5f;
			request.shake.scale = 1.0f;
			request.type = 6;
			request.priority = 2;
			request.shake.vector.i = 0.9176470041275024f;
			request.shake.vector.j = 0.9176470041275024f;
			request.shake.vector.k = 0.9176470041275024f;
			player_speed_request(player->user_index, &request);
		}
	}
}

struct s_unit_speed_view
{
	byte unknown000[0x264];
	real value264;
	byte unknown268[0x2b0 - 0x268];
	real value2b0;
};

static inline s_unit_speed_view *player_unit_get(long unit_index)
{
	return (s_unit_speed_view *)((s_object_header_entry *)g_4e0300->data)[unit_index & 0xffff].object;
}

// @retail 0x14ece0
bool function_14ece0(void)
{
	s_record_pool_iterator iterator;
	s_player *player;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE && player_unit_get(player->unit_index)->value2b0 == 1.0f)
		{
			return true;
		}
	}
	return false;
}

// @retail 0x14ed80
bool function_14ed80(void)
{
	s_record_pool_iterator iterator;
	s_player *player;

	iterator.data = g_4e8c24;
	iterator.index = NONE;
	while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE && player_unit_get(player->unit_index)->value264 == 1.0f)
		{
			return true;
		}
	}
	return false;
}


/* two tags of the player's representation (its +0xb4 one and its third-person one), from the clamped,
   multiplayer-remapped representation index; NONE when the index is out of range */
// @retail 0x14f040
void player_get_representation(long player_index, long *field_b4, long *third_person)
{
	long index;
	s_player *player = player_get(player_index);
	long first = NONE;
	long third = NONE;

	if (player->appearance.representation_index < 0)
	{
		index = 0;
	}
	else
	{
		index = player->appearance.representation_index;
		if (index > ((s_globals_representations_view *)g_4e034c)->representation_count - 1)
		{
			index = ((s_globals_representations_view *)g_4e034c)->representation_count - 1;
		}
	}

	if (g_4e6948->state == 2)
	{
		if (index == 0)
		{
			index = 2;
		}
		else if (index == 1)
		{
			index = 3;
		}
	}

	if (index >= 0 && index < ((s_globals_representations_view *)g_4e034c)->representation_count)
	{
		s_player_representation *representation = &((s_globals_representations_view *)g_4e034c)->representations[index];

		first = representation->field_b4;
		third = representation->third_person;
	}

	if (field_b4)
	{
		*field_b4 = first;
	}
	if (third_person)
	{
		*third_person = third;
	}
}

void player_control_set_unit(long player_index, long unit_index);
void function_1682bf(long unit_index, long user_index, long representation_index);

/* this and function_14f270 keep retail's stack arguments (ret 8) when
   declared __stdcall, unlike most functions under LTCG; perhaps because they
   are self-recursive */
// @retail 0x14f190
void __stdcall player_set_local_user(long player_index, long user_index)
{
	s_player *player = &((s_player *)g_4e8c24->data)[player_index & 0xffff];

	if (player->user_index != user_index)
	{
		if (user_index == NONE)
		{
			player_control_set_unit(player->user_index, NONE);
			function_1682bf(NONE, player->user_index, NONE);
			((s_players_globals *)g_4e8c20)->field_x9b462b[player->user_index] = NONE;
			((s_players_globals *)g_4e8c20)->unknown08--;
			player->user_index = NONE;
		}
		else
		{
			player_set_local_user(player_index, NONE);
			player->user_index = (short)user_index;
			((s_players_globals *)g_4e8c20)->field_x9b462b[user_index] = player_index;
			((s_players_globals *)g_4e8c20)->unknown08++;
			player_control_set_unit(player->user_index, player->unit_index);

			long representation_index = player->appearance.representation_index;

			if (g_4e6948->state == 2)
			{
				if (representation_index == 0)
				{
					representation_index = 2;
				}
				else if (representation_index == 1)
				{
					representation_index = 3;
				}
			}
			function_1682bf(player->unit_index, player->user_index, representation_index);
		}
	}
}

// @retail 0x14f270
void __stdcall function_14f270(long player_index, long controller_index)
{
	s_player *player = &((s_player *)g_4e8c24->data)[player_index & 0xffff];

	if (player->controller_index != controller_index)
	{
		if (controller_index == NONE)
		{
			((s_players_globals *)g_4e8c20)->unknown1c[player->controller_index] = NONE;
			((s_players_globals *)g_4e8c20)->unknown0a--;
			player->controller_index = NONE;
		}
		else
		{
			function_14f270(player_index, NONE);
			player->controller_index = controller_index;
			((s_players_globals *)g_4e8c20)->unknown1c[controller_index] = player_index;
			((s_players_globals *)g_4e8c20)->unknown0a++;
		}
	}
}

struct s_location;
struct s_effect_owner;
struct s_tail_traits;
struct s_marker_position_angle;
void marker_record_get_position_and_angle(s_marker_position_angle const *, point3f *, real *);
void function_b75a0(long, point3f const *, vector3f const *, vector3f const *, s_location const *, bool);
void function_b9c60(long, bool);
void function_b7290(long);
bool function_b9d20(long);
void __stdcall function_bef30(long, long, long, long, bool);
void function_b8b70(long);
void __stdcall function_b8540(long);
void function_b7930(void *, long, long, s_effect_owner const *);
long __stdcall function_b7b40(void *);
void __stdcall function_a7870(long);
void function_a7a30(long, dword);
void function_15e970(long);
s_tail_traits *function_1529a0(long);
bool function_152bf0(byte const *, long);
void function_cce00(long, short, bool, bool);
void motion_sensor_reset(long);
void function_153b80(long);
void function_152340(void);
void function_14cad0(long player_index, long unit_index);
long function_14ef00(long player_index, long tag_index, bool deterministic, bool preserve_counter);
bool function_15f330(s_player_appearance const *appearance, short team_index, color3f *colors);
void __stdcall function_16f4b0(void *player);

/* the fields of a player (0x21c bytes) that giving it a unit uses */
struct s_player_spawn_view_14f2e0
{
	short salt;
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word flag9 : 1;
	word flag10 : 1;
	word unknown11 : 5;
	byte unknown04[0x28 - 0x4];
	short user_index;
	byte unknown2a[0x34 - 0x2a];
	long kept_unit_index;
	byte unknown38[0x84 - 0x38];
	s_player_appearance appearance;
	byte unknown8c[0xc0 - 0x8c];
	char team_index;
	byte unknownc1[0x17c - 0xc1];
	short field_17c;
	short field_17e;
	byte unknown180[0x194 - 0x180];
	long field_194;
	long field_198;
};

/* the creation data of a new object (0xc4 bytes; 0xb7930 fills in the defaults) */
struct s_object_creation_14f2e0
{
	byte unknown00[0xc];
	long field_0c;
	byte unknown10[0x1c - 0x10];
	point3f position;
	vector3f forward;
	vector3f up;
	byte unknown40[0x5c - 0x40];
	long player_index;
	byte unknown60[0x64 - 0x60];
	long team_index;
	byte unknown68[0x74 - 0x68];
	dword change_color_mask;
	color3f colors[4];
	dword field_a8;
	byte unknownac[0xc4 - 0xac];
};

/* the scenario's starting profiles and starting locations */
struct s_scenario_spawn_view_14f2e0
{
	byte unknown000[0x12];
	byte flags12;
	byte unknown013[0xf8 - 0x13];
	long starting_profile_count;
	void *starting_profiles;
	long starting_location_count;
	s_scenario_starting_profile_view *starting_locations;
};

static inline s_players_globals *players_globals_14f2e0()
{
	return (s_players_globals *)g_4e8c20;
}

/* gives a player its unit (the unit kept for it, the unit waiting to be
   reused, or a new unit at a starting location) and resets its spawn state */
// @retail 0x14f2e0
bool __stdcall function_14f2e0(long player_index)
{
	s_player_spawn_view_14f2e0 *player = (s_player_spawn_view_14f2e0 *)player_get(player_index);
	bool result = false;
	long unit_index;

	if (g_4e6948->state == 1)
	{
		unit_index = player->kept_unit_index;
		player->kept_unit_index = NONE;
		if (unit_index != NONE)
		{
			if (TEST_FIELD_BIT(((s_unit_flags_view *)object_get_unchecked(unit_index))->unknown10a_bit2))
			{
				function_b8540(unit_index);
			}
			else
			{
				function_b7290(unit_index);
				byte *unit = object_get_unchecked(unit_index);
				if (unit[4] & 1)
				{
					*(dword *)(unit + 4) &= ~1;
					if (function_b9d20(unit_index))
					{
						function_bef30(unit_index, 0, 1, 0, false);
					}
					function_b8b70(unit_index);
				}
				function_14cad0(player_index, unit_index);
				result = true;
			}
		}
	}

	if (!result)
	{
		if (g_4e6948->mode == 4)
		{
			result = true;
		}
		else
		{
			long tag_index = NONE;
			long third_person = NONE;

			player_get_representation(player_index, &tag_index, &third_person);
			short location_index = (short)function_14ef00(player_index, tag_index, true, false);
			if (location_index != NONE && tag_index != NONE)
			{
				s_players_globals *globals = players_globals_14f2e0();
				bool reused = false;

				if (globals->unknownac != NONE && function_badc0(globals->unknownac, 3))
				{
					s_scenario_spawn_view_14f2e0 *scenario = (s_scenario_spawn_view_14f2e0 *)g_4e0350;
					s_marker_position_angle const *location = (s_marker_position_angle const *)&scenario->starting_locations[location_index];
					point3f position;
					real facing;
					vector3f forward;

					marker_record_get_position_and_angle(location, &position, &facing);
					forward.i = (real)cos(facing);
					forward.j = (real)sin(facing);
					forward.k = 0.0f;
					function_b75a0(players_globals_14f2e0()->unknownac, &position, &forward, g_4687b0, NULL, false);
					globals = players_globals_14f2e0();
					function_b9c60(globals->unknownac, false);
					function_b7290(globals->unknownac);
					unit_index = players_globals_14f2e0()->unknownac;
					players_globals_14f2e0()->unknownac = NONE;
					reused = true;
				}
				else
				{
					s_scenario_spawn_view_14f2e0 *scenario = (s_scenario_spawn_view_14f2e0 *)g_4e0350;
					s_marker_position_angle const *location = (s_marker_position_angle const *)&scenario->starting_locations[location_index];
					s_object_creation_14f2e0 creation;
					real facing;
					color3f colors[4];

					function_b7930(&creation, tag_index, NONE, NULL);
					creation.field_0c = third_person;
					marker_record_get_position_and_angle(location, &creation.position, &facing);
					creation.forward.i = (real)cos(facing);
					creation.forward.j = (real)sin(facing);
					creation.forward.k = 0.0f;
					creation.up = *g_4687b0;
					creation.player_index = player_index;
					creation.team_index = player->team_index;
					creation.field_a8 = *(dword *)((byte *)player + 0x89);
					if (function_15f330(&player->appearance, player->team_index, colors))
					{
						creation.change_color_mask |= 0xf;
						memcpy(creation.colors, colors, sizeof(colors));
					}
					unit_index = function_b7b40(&creation);
				}

				if (unit_index != NONE)
				{
					function_14cad0(player_index, unit_index);
					function_a7870(unit_index);
					function_a7a30(unit_index, 0x400);
					if (g_4e6948->state == 2)
					{
						function_15e970(unit_index);
					}
					else if (!reused)
					{
						s_scenario_spawn_view_14f2e0 *scenario = (s_scenario_spawn_view_14f2e0 *)g_4e0350;
						bool initial = !TEST_FIELD_BIT(player->flag3);
						long profile_index = initial ? 1 : 0;
						bool loaded = false;

						if (profile_index > scenario->starting_profile_count - 1)
						{
							profile_index = scenario->starting_profile_count - 1;
						}
						if (!initial && (scenario->flags12 & 0x20))
						{
							s_tail_traits *loadout = function_1529a0(player_index);
							if (loadout)
							{
								loaded = function_152bf0((byte const *)loadout, unit_index);
							}
						}
						if (!loaded && profile_index >= 0 && profile_index < scenario->starting_profile_count)
						{
							function_cce00(unit_index, (short)profile_index, true, initial);
						}
					}
					result = true;
				}
			}
		}
	}

	if (result)
	{
		memset(&player->field_198, 0, sizeof(player->field_198));
		player->flag9 = false;
		player->flag10 = false;
		player->field_17c = 0;
		player->field_17e = 0;
		if (player->user_index != NONE)
		{
			motion_sensor_reset(player->user_index);
		}
		player->field_194 = g_510c54->field_2_3;
		if (player->user_index != NONE)
		{
			function_153b80(player->user_index);
		}
		if (player->user_index != NONE)
		{
			function_16f4b0(&g_4e9bd4[player->user_index]);
		}
		function_152340();
		player->flag3 = false;
	}

	return result;
}

/* sets the local machine: the players lose their local users and controllers,
   and the local machine's players take theirs */
// @retail 0x14c880
void players_set_local_machine(s_machine_address const *machine_address)
{
	bool valid = machine_address != NULL;
	long machine_index = NONE;

	if (machine_address != NULL)
	{
		s_players_globals *globals = (s_players_globals *)g_4e8c20;

		{ long i = 0; if (i < 16) { do {
			if (TEST_FLAG(globals->machine_valid_mask, i) &&
				memcmp(machine_address, &globals->machine_addresses[i], sizeof(s_machine_address)) == 0)
			{
				machine_index = i;
			}
		
i++; } while (i < 16); } }
	}

	s_players_globals *globals = (s_players_globals *)g_4e8c20;

	if (valid != globals->local_machine_valid ||
		valid && memcmp(machine_address, &globals->local_machine_address, sizeof(s_machine_address)) != 0 ||
		machine_index != globals->local_machine_index)
	{
		s_record_pool_iterator iterator;
		s_player *player;

		iterator.data = g_4e8c24;
		iterator.index = NONE;
		while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			player_set_local_user(iterator.datum_index, NONE);
			function_14f270(iterator.datum_index, NONE);
		}

		globals = (s_players_globals *)g_4e8c20;
		globals->local_machine_valid = valid;
		globals->local_machine_index = machine_index;
		if (valid)
		{
			globals->local_machine_address = *machine_address;
		}
		else
		{
			memset(&globals->local_machine_address, 0, sizeof(s_machine_address));
		}

		if (globals->local_machine_index != NONE)
		{
			iterator.data = g_4e8c24;
			iterator.index = NONE;
			while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
			{
				if (player->machine_index == ((s_players_globals *)g_4e8c20)->local_machine_index)
				{
					player_set_local_user(iterator.datum_index, player->machine_user_index);
					function_14f270(iterator.datum_index, player->machine_controller_index);
				}
			}
		}
	}
}

/* buttons held since the last tick don't press again, and two flags latch
   their presses and releases */
// @retail 0x14f6f0
void player_action_update_latches(long player_index, s_player_action *action)
{
	s_player *player = player_get(player_index);
	dword buttons = action->buttons;
	bool primary_was_down;
	bool primary_down;
	bool secondary_was_down;
	bool secondary_down;

	action->buttons = buttons & ~player->latched_buttons;
	player->latched_buttons = buttons & 0x16100074;
	primary_down = TEST_FLAG(action->flags, 0);
	secondary_down = TEST_FLAG(action->flags, 4);
	primary_was_down = TEST_FLAG(player->latched_flags, 0);
	secondary_was_down = TEST_FLAG(player->latched_flags, 4);

	SET_FLAG(action->flags, 2, primary_down && !primary_was_down);
	SET_FLAG(action->flags, 3, !primary_down && primary_was_down);
	SET_FLAG(player->latched_flags, 0, primary_down);
	SET_FLAG(action->flags, 6, secondary_down && !secondary_was_down);
	SET_FLAG(action->flags, 7, !secondary_down && secondary_was_down);
	SET_FLAG(player->latched_flags, 4, secondary_down);
	if (TEST_FLAG(player->flags_word, 4))
	{
		action->flags &= ~0xf;
		SET_FLAG(player->flags_word, 4, primary_down);
	}
	if (TEST_FLAG(player->flags_word, 5))
	{
		action->flags &= ~0xf0;
		SET_FLAG(player->flags_word, 5, secondary_down);
	}
}

void function_13ac42(long index);
void __stdcall function_cbf60(long unit_index, bool active);
void function_1584c0(long index);
real function_1588b0(long player_index, long type);
void function_152340(void);

struct s_unit_player_assignment
{
	byte unknown00[0xd4];
	long field_d4;
	byte unknownd8[0xf0 - 0xd8];
	real field_f0;
	byte unknownf4[0x13c - 0xf4];
	long player_index;
	long previous_player_index;
};

/* moves a player to another unit (or to none): unlinks the old unit, links the new one and tells the player's
   controls and first-person view. Each unit is looked up again after the calls for its +0xd4 notification, into a
   pointer whose field is read at each use: a local holding the field's value instead rotates every later scratch
   register by one. */
// @retail 0x14cad0
void function_14cad0(long player_index, long unit_index)
{
	s_player *player = player_get(player_index);
	s_unit_player_assignment *unit;
	if (player->unit_index != unit_index)
	{
		if (player->unit_index != NONE)
		{
			unit = (s_unit_player_assignment *)object_get_unchecked(player->unit_index);
			if (player->user_index != NONE)
			{
				player_control_set_unit(player->user_index, NONE);
				function_1682bf(NONE, player->user_index, NONE);
			}
			unit->player_index = NONE;
			unit->previous_player_index = player_index;
			s_unit_player_assignment *object = (s_unit_player_assignment *)object_get_unchecked(player->unit_index);
			if (object->field_d4 != NONE)
			{
				function_b58c0(object->field_d4, 0x400);
			}
			function_cbf60(player->unit_index, false);
			player->unit_index = NONE;
		}
		if (player->user_index != NONE)
		{
			function_13ac42(player->user_index);
		}
		player->latched_buttons = 0;
		player->latched_flags = 0;
		player->field_17c = 0;
		player->field_17e = 0;
		if (unit_index != NONE)
		{
			unit = (s_unit_player_assignment *)object_get_unchecked(unit_index);
			unit->player_index = player_index;
			unit->previous_player_index = NONE;
			s_unit_player_assignment *object = (s_unit_player_assignment *)object_get_unchecked(unit_index);
			if (object->field_d4 != NONE)
			{
				function_b58c0(object->field_d4, 0x400);
			}
			function_cbf60(unit_index, true);
			player->unit_index = unit_index;
			player->previous_unit_index = NONE;
			if (player->user_index != NONE)
			{
				player_control_set_unit(player->user_index, unit_index);
				long representation = player->appearance.representation_index;
				if (g_4e6948->state == 2)
				{
					if (representation == 0)
					{
						representation = 2;
					}
					else if (representation == 1)
					{
						representation = 3;
					}
				}
				function_1682bf(unit_index, player->user_index, representation);
				function_1584c0(player->user_index);
			}
			if (g_55e4d0[g_4e9ae8->engine_index])
			{
				unit->field_f0 = function_1588b0(player_index, 2);
			}
		}
		function_152340();
	}
}

void function_196470(void);
void function_bb8f0(long player_index);

// @retail 0x14c540
void function_14c540(long player_index)
{
	if (g_4e6948->state == 1)
	{
		for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			if (g_4f55cc[i].player_index == player_index)
			{
				g_4f55cc[i].player_index = NONE;
			}
		}
	}
	function_14cad0(player_index, NONE);
	player_set_local_user(player_index, NONE);
	function_14f270(player_index, NONE);
	record_pool_release(g_4e8c24, player_index);
	if (g_55e4d0[g_4e9ae8->engine_index])
	{
		long slot = g_4e9ae8->slots[(short)player_index];
		if (slot != NONE)
		{
			function_b58c0(slot, 0x7ff);
		}
		function_196470();
	}
	function_bb8f0(player_index);
}


bool function_bacc0(long object_index, long index, point3f const *point);
void __stdcall function_be240(long object_index, dword color_mask, color3f const *colors);
bool function_15f330(s_player_appearance const *appearance, short team_index, color3f *colors);

// @retail 0x14bfc0
void function_14bfc0(long player_index, long object_index)
{
    s_player *player = player_get(player_index);
    byte *object = object_get_unchecked(object_index);
    if ((1 << object[0xaa]) & 3)
        *(short *)(object + 0x138) = (short)*(char *)((byte *)player + 0xc0);
    *(long *)(object + 0x24) = *(long *)((byte *)player + 0x89);
    color3f colors[4];
    if (function_15f330(&player->appearance, (short)*(char *)((byte *)player + 0xc0), colors))
    {
        function_bacc0(object_index, 0, (point3f *)&colors[0]);
        function_bacc0(object_index, 1, (point3f *)&colors[1]);
        function_bacc0(object_index, 2, (point3f *)&colors[2]);
        function_bacc0(object_index, 3, (point3f *)&colors[3]);
    }
    else
        function_be240(object_index, 0, NULL);
}


void function_158000(long previous_index, long player_index);
void ai_player_add(long player_index);
struct s_object_values;
void function_1e9e80(long first, s_object_values *table, long second);
void function_152df0(long player_index);

static inline s_player *player_get_absolute(long index)
{
    s_player *result = NULL;
    s_record_pool *data = g_4e8c24;
    if (index != NONE && index >= 0 && index < data->high_water_index)
    {
        s_player *player = (s_player *)(data->data + data->size * index);
        if (player->salt != 0)
            result = player;
    }
    return result;
}

// @retail 0x14c320
void function_14c320(long first, long second)
{
    long const *first_reference = &first;
    long const *second_reference = &second;
    s_player *first_player = player_get_absolute(*first_reference);
    s_player *second_player = player_get_absolute(*second_reference);
    long first_old = NONE;
    long first_new = NONE;
    long second_old = NONE;
    long second_new = NONE;
    s_player first_copy;
    s_player second_copy;
    if (first_player)
    {
        first_old = data_datum_index(g_4e8c24, *first_reference);
        first_copy = *first_player;
        record_pool_release(g_4e8c24, first_old);
    }
    if (second_player)
    {
        second_old = data_datum_index(g_4e8c24, *second_reference);
        second_copy = *second_player;
        record_pool_release(g_4e8c24, second_old);
    }
    if (first_old != NONE)
    {
        first_new = function_16b990(g_4e8c24, *second_reference);
        s_player *player = player_get(first_new);
        *player = first_copy;
        player->salt = (short)(first_new >> 16);
    }
    if (second_old != NONE)
    {
        second_new = function_16b990(g_4e8c24, *first_reference);
        s_player *player = player_get(second_new);
        *player = second_copy;
        player->salt = (short)(second_new >> 16);
    }
    if (g_55e4d0[g_4e9ae8->engine_index])
        function_1e9e80(*first_reference, (s_object_values *)((byte *)g_4e9ae8 + 0x304), *second_reference);
    if (first_old != NONE)
    {
        function_158000(first_old, first_new);
        if (g_4e6948->state == 1)
        {
            for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
                if (g_4f55cc[i].player_index == first_old)
                    g_4f55cc[i].player_index = NONE;
        }
        ai_player_add(first_new);
    }
    if (second_old != NONE)
    {
        function_158000(second_old, second_new);
        if (g_4e6948->state == 1)
        {
            for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
                if (g_4f55cc[i].player_index == second_old)
                    g_4f55cc[i].player_index = NONE;
        }
        ai_player_add(second_new);
    }
}

// @retail 0x14c630
void function_14c630(dword valid_mask, s_machine_address const *addresses)
{
    dword const *valid_reference = &valid_mask;
    s_machine_address const *const *addresses_reference = &addresses;
    s_players_globals *globals = (s_players_globals *)g_4e8c20;
    dword old_valid = globals->machine_valid_mask;
    s_machine_address old_addresses[16];
    long remapping[16];
    memcpy(old_addresses, globals->machine_addresses, sizeof(old_addresses));
    memset(remapping, NONE, sizeof(remapping));
    for (long i = 0; i < 16; i++)
    {
        if (TEST_FLAG(old_valid, i))
        {
            for (long j = 0; j < 16; j++)
            {
                if (TEST_FLAG(*valid_reference, j) &&
                    memcmp(&(*addresses_reference)[j], &old_addresses[i], sizeof(s_machine_address)) == 0)
                {
                    remapping[i] = j;
                    break;
                }
            }
        }
    }
    s_record_pool_iterator iterator;
    s_player *player;
    iterator.data = g_4e8c24;
    iterator.index = NONE;
    while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
    {
        if (player->machine_index != NONE && remapping[player->machine_index] == NONE)
            function_152df0(iterator.datum_index);
    }
    globals = (s_players_globals *)g_4e8c20;
    globals->machine_valid_mask = *valid_reference;
    memcpy(globals->machine_addresses, *addresses_reference, sizeof(globals->machine_addresses));
    iterator.data = g_4e8c24;
    iterator.index = NONE;
    while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
    {
        if (player->machine_index != NONE)
        {
            long new_index = remapping[player->machine_index];
            if (new_index != NONE)
                player->machine_index = (short)new_index;
        }
    }
    if (globals->local_machine_valid)
    {
        long machine_index = NONE;
        for (long i = 0; i < 16; i++)
        {
            if (TEST_FLAG(*valid_reference, i) &&
                memcmp(&(*addresses_reference)[i], &globals->local_machine_address, sizeof(s_machine_address)) == 0)
            {
                machine_index = i;
                break;
            }
        }
        if (machine_index != NONE)
        {
            if (globals->local_machine_index == NONE)
                players_set_local_machine(&globals->local_machine_address);
            else
                globals->local_machine_index = machine_index;
        }
    }
}

#include <wchar.h>
void function_158090(long player_index, short old_team);
void function_1582d0(long player_index, short old_team);
void function_1583d0(short old_value, short new_value, long player_index);

void __stdcall function_14be90(long player_index, dword const *configuration);

static __forceinline void player_configuration_apply(long player_index, dword const *configuration)
{
    s_player *player = player_get(player_index);
    s_type_b07538 *current = (s_type_b07538 *)((byte *)player + 0x44);
    s_type_b07538 previous = *current;
    *(s_type_b07538 *)((byte *)player + 0xd4) = *(s_type_b07538 const *)configuration;
    s_type_b07538 verified = *(s_type_b07538 const *)configuration;
    player_configuration_verify(&verified);
    function_158090(player_index, verified.team_index);
    *current = verified;
    wcsncmp((wchar_t const *)&previous, (wchar_t const *)current, 0x20);
    if (previous.team_index != *(char *)((byte *)player + 0xc0))
        function_1582d0(player_index, *(char *)((byte *)player + 0xc0));
    if (previous.unknown7d != *(char *)((byte *)player + 0xc1))
        function_1583d0(previous.unknown7d, *(char *)((byte *)player + 0xc1), player_index);
    if (player->unit_index != NONE)
        function_14bfc0(player_index, player->unit_index);
}

// @retail 0x14be90
void __stdcall function_14be90(long player_index, dword const *configuration)
{
	player_configuration_apply(player_index, configuration);
}

struct s_spawn_influence
{
    point3f point;
    real value0c, value10, value14, value18, value1c;
};
struct s_spawn_influence_list
{
    long count;
    s_spawn_influence influences[0x80];
};
void function_23bc40(long player_index, s_spawn_influence_list *list);
real function_23ba90(point3f const *point, long player_index, bool deterministic,
    s_spawn_influence_list *list, dword *seed);
bool function_23bb70(long tag_index, point3f const *position);

// @retail 0x14ef00
long function_14ef00(long player_index, long tag_index, bool deterministic, bool preserve_counter)
{
    s_player *player = player_get(player_index);
    s_scenario_starting_profiles_view *scenario = (s_scenario_starting_profiles_view *)g_4e0350;
    s_game_options_view *options = g_4e6948;
    short result = NONE;
    real best = -1000.0f;
    dword seed = ((1 << (player_index & 0xffff)) ^ options->id_b ^ options->id_a) + player->unknown218;
    s_spawn_influence_list influences;
    function_23bc40(player_index, &influences);
    for (short index = 0; index < scenario->starting_profile_count; ++index)
    {
        s_scenario_starting_profile_view *profile = &scenario->starting_profiles[index];
        real score = function_23ba90((point3f const *)profile, player_index, deterministic, &influences, &seed);
        if (score > best && function_23bb70(tag_index, (point3f const *)profile))
        {
            result = index;
            best = score;
        }
    }
    if (!preserve_counter && result != NONE)
        ++player->unknown218;
    return result;
}

#include "object_queries.h"
void function_11bed0(s_location *location, point3f const *point);
void function_3f500(long cluster_index);
extern "C" dword __stdcall GetTickCount();
dword g_55e738;

// @retail 0x14f0f0
void function_14f0f0(long player_index)
{
    if (*(short *)((byte *)player_get(player_index) + 0x28) != NONE)
    {
        dword now = GetTickCount();
        if (now > g_55e738)
        {
            long tag_index = NONE;
            player_get_representation(player_index, &tag_index, 0);
            long profile_index = function_14ef00(player_index, tag_index, false, true);
            if (profile_index != NONE)
            {
                s_scenario_starting_profiles_view *scenario = (s_scenario_starting_profiles_view *)g_4e0350;
                s_location location;
                function_11bed0(&location, (point3f const *)&scenario->starting_profiles[profile_index]);
                if (location.cluster_index != NONE)
                    function_3f500(location.cluster_index);
            }
            g_55e738 = now + 250;
        }
    }
}

#pragma pack(push, 2)
struct s_player_creation_record
{
    bool active;
    bool field_2_2;
    short controller_index;
    long value04;
    s_machine_address machine;
    dword key[3];
    byte unknown1a[2];
    dword configuration[0x24];
    byte unknownac[0xe4 - 0xac];
};
#pragma pack(pop)

// score 0 (was 33): matches retail (plain check): the reset of the player's controller is written
// out in the NONE arm, where retail has 0x14f270's reset expanded, and the other arm's call to
// 0x14f270 passes the controller through a local, so the compiler leaves the call out of line as
// retail does instead of specializing it on the literal. Both forms (the written-out reset and the
// one-use local) are retail's code shape and are kept only with this byte match.
// The rounds that led here are kept below.
// score 33 (was 33): retail inlines function_14f270(index, record->value04) here one level (its NONE
// arm inline, its recursive NONE call kept); our link keeps that variable-argument call out of line
// (it inlines only constant-NONE calls), so the tail is written out and differs from +0x1f6.
// Tried: a plain call with an inline declaration of 0x14f270 267; with inline_recursion pragmas or a
// reworded 0x14f270 the call is still kept. Frame 0x10 agrees; the controller reset expands on the
// opposite arm. Caller depth 1/2 33/33; size preference 335; common reset 55; auto-inline off 33;
// global optimization off 395; depth 0 305; common reset with size preference 343. Written in
// function_14f270's arm order, the NONE call in the other arm inlines instead (49).
// Round 199: direct previous-controller comparison on the current partial-helper graph, with
// native current-player fields, requested-field observations and assignment-first arms:
// 33/33/198/198/47/47/195/195. All restored.
// Round 98: plain call 267; with 0x14f270 reading player_get 267; `inline` on 0x14f270's definition
// 267; an old-controller local in 0x14f270, alone/with `inline` 267/267; 0x14f270 __forceinline
// (definition, or a later declaration in this file) MATCHES here but also inlines 0x14c880's
// variable call (278), so it is not kept: retail inlines the call here and not in 0x14c880's loop.
// frame 0x10 and everything up to the controller block agree. Retail inlines
// 0x14f270(index, record->value04) one level here (its NONE arm inline, its recursive (index, NONE)
// call kept), as 0x152f80 also shows; our build keeps every non-loop variable call to 0x14f270 out
// of line and inlines every constant-NONE call, so the written-out block expands on the opposite
// arm, and the index pushed for 0x14f190 sits in EDI where retail has EDX.
// reworded 0x14f270 the call is still kept; written in 0x14f270's arm order 49; common reset 55;
// caller depth 1/2 33/33; size preference 335; auto-inline off 33; global optimization off 395;
// depth 0 305; common reset with size preference 343. Round 199: direct previous-controller
// comparison, native current-player fields, requested-field observations and assignment-first arms
// 33/33/198/198/47/47/195/195. Round 22 (lane 10): a plain call with `inline` on 0x14f270's
// definition 267 (still a call); constant NONE in the NONE arm's call 59 (both arms inline); a
// globals pointer local in the set arm 33; the current controller read in the test 33; the
// requested controller read from the record at each use 198. Round 24 (lane 10): the controller block
// through the earlier player pointer 37; the change test as `controller != old_controller` 33; the requested
// controller read after the current one 38; the set arm's player store after the globals updates 34; the set
// arm first 47 (as the earlier assignment-first arms).
// Round 47: the body reduced to the bare call (diagnostic) still calls 0x14f270, so its refusal
// is 0x14f270's own cost for a variable argument, not this caller's size. With the plain call:
// 0x14f270 with a globals local per arm 267; that plus `inline` 267; through player_get plus
// the locals 267; its arms swapped 267 (0x14f270 itself 15); the locals with the current
// written-out block 33. Retail also expands both calls in 0x152f80 (ours calls the variable one).
// Round 319: Empty-old-controller reset bypass with live old-field reads, install-first
// arm and shared globals receiver, all eight subsets 42 each (650/650 bytes,
// first +0x210). All restored; opposite recursive expansion and requested homes remain.
// Round 33 (m3 lane 11), fast, the plain call each time (0x14c880 and 0x14f270 matched unless
// noted): plain 267; 0x14f270 without its explicit convention 268 (0x14f270 28); 0x14f270 calling
// player_set_local_user instead of itself 268 (0x14c880 then inlines its variable call, 360); a
// bare body holding only the call still calls it (diagnostic); inline_recursion on from 0x14f270
// (diagnostic) 268; 0x14f270 with an early return 267; 0x14f270 with one function-scope globals
// local 267 (0x14f270 36). Our link never inlines a variable-argument
// 0x14f270 into this caller, recursive or not, though 0x14c880 takes a non-recursive one.
// Round 136 (lane 4, retail's address order puts 0x14f190/0x14f270 after this function): 0x14f270 moved to the end of
// the file + the plain call 267; moved with the written block 33; moved right after this function + the plain call 267,
// with `inline` on it 267; 0x14f190 and 0x14f270 both moved after it + the plain call 267 (the variable call stays out
// of line in every order).
// @retail 0x14c090
void __stdcall function_14c090(long index, bool reuse, s_player_creation_record const *record)
{
    byte *player = (byte *)player_get(index);
    long machine_index = NONE;
    if (!record->field_2_2)
    {
        s_players_globals *globals = (s_players_globals *)g_4e8c20;
        for (long i = 0; i < 16; ++i)
        {
            if ((globals->machine_valid_mask & (1 << i)) &&
                memcmp(&record->machine, &globals->machine_addresses[i], sizeof(record->machine)) == 0)
            {
                machine_index = i;
                break;
            }
        }
    }
    s_record_pool_iterator iterator;
    iterator.data = g_4e8c24;
    iterator.index = NONE;
    while (data_iterator_next_inlined(&iterator)) {}
    *(word *)(player + 2) = 0;
    *(long *)(player + 0x10) = NONE;
    if (reuse) *(word *)(player + 2) = 8; else *(word *)(player + 2) = 0;
    memcpy(player + 4, record->key, sizeof(record->key));
    *(short *)(player + 0x1a) = (short)machine_index;
    memcpy(player + 0x14, &record->machine, sizeof(record->machine));
    *(short *)(player + 0x1c) = record->controller_index;
    *(long *)(player + 0x20) = record->value04;
    player[0x3e] = 0;
    *(short *)(player + 0x17e) = 0;
    *(short *)(player + 0x17c) = 0;
    *(long *)(player + 0x194) = 0;
    *(long *)(player + 0x18c) = 0;
    player[0x1a7] = 0;
    *(long *)(player + 0x190) = 0;
    *(short *)(player + 0x28) = NONE;
    *(long *)(player + 0x24) = NONE;
    *(long *)(player + 0x2c) = NONE;
    *(long *)(player + 0x30) = NONE;
    *(long *)(player + 0x34) = NONE;
    *(short *)(player + 0x2a) = NONE;
    *(long *)(player + 0x174) = NONE;
    *(long *)(player + 0x184) = NONE;
    *(short *)(player + 0x188) = NONE;
    *(real *)(player + 0x19c) = 1.0f;
    *(short *)(player + 0x1a4) = NONE;
    *(long *)(player + 0x1a0) = NONE;
    *(long *)(player + 0x1b0) = NONE;
    *(char *)(player + 0x1a8) = NONE;
    short *mark = (short *)(player + 0x1d8);
    long count = 8;
    do
    {
        *mark = NONE;
        mark += 4;
    } while (--count);
    function_14be90(index, record->configuration);
    if (*(short *)(player + 0x1a) != NONE &&
        *(short *)(player + 0x1a) == ((s_players_globals *)g_4e8c20)->local_machine_index)
    {
        player_set_local_user(index, record->controller_index);
        long controller = record->value04;
        byte *current = (byte *)player_get(index);
        long old_controller = *(long *)(current + 0x24);
        if (old_controller != controller)
        {
            if (controller == NONE)
            {
                ((s_players_globals *)g_4e8c20)->unknown1c[old_controller] = NONE;
                --((s_players_globals *)g_4e8c20)->unknown0a;
                *(long *)(current + 0x24) = NONE;
            }
            else
            {
                long none_controller = NONE;
                function_14f270(index, none_controller);
                *(long *)(current + 0x24) = controller;
                ((s_players_globals *)g_4e8c20)->unknown1c[controller] = index;
                ++((s_players_globals *)g_4e8c20)->unknown0a;
            }
        }
    }
    if (record->field_2_2)
    {
        ((s_player *)player)->flags_word |= 2;
        *(long *)(player + 0x10) = g_510c54->game_time;
    }
}


#include "unit_requests.h"
#include "object_tag_definitions.h"
#include <math.h>
#include "unknown_11cc90.h"
struct s_target_candidate;
bool function_151c10(long, s_target_candidate *);
bool function_151c90(long, s_target_candidate *);
bool function_151940(long, bool, s_target_candidate *);
bool function_151aa0(long, bool);
bool function_151b80(long, bool);
bool function_0c7070(long);
void function_a9390(long);
void function_a8dd0(long);
void function_1628f0(long, char);
void function_151ea0(long, long);
void function_ccd20(long);
real function_10f690(long, real *);
bool function_1012c0(long);
bool function_101300(long);
bool function_101340(long);
bool function_101160(long);
bool function_101240(long);
bool unit_animation_control_channel_playing(long);
bool function_cc3c0(long);
bool function_e4050(long);
s_object *function_bae20(long, dword);
point3f *function_b9dd0(long, point3f *);

#include "unknown_1e1f20.h"
#include "units.h"

/* the item flags of a weapon's definition read below */
struct s_weapon_definition_flags_view
{
	byte unknown000[0x12c];
	dword unknown0 : 3;
	dword flag3 : 1;
	dword unknown4 : 8;
	dword flag12 : 1;
	dword unknown13 : 19;
};

/* a weapon a unit holds */
struct s_held_weapon
{
	long definition_index;
};

#define HELD_WEAPON_DEFINITION(object) \
	((s_weapon_definition_flags_view *)g_4e3b44[((s_held_weapon *)(object))->definition_index & 0xffff].bytes)

/* the unit fields 0x14f820 reads */
struct s_acting_unit
{
	long definition_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	byte unknown018[0xaa - 0x18];
	byte type;
	byte unknown0ab[0x1c8 - 0xab];
	long target_object_index;
	byte unknown1cc[0x1e4 - 0x1cc];
	real unknown1e4;
	byte unknown1e8[0x1fc - 0x1e8];
	short seat_index;
	byte unknown1fe[0x212 - 0x1fe];
	char current_weapon_index;
	char next_weapon_index;
	s_unit_weapon_set wanted_weapons;
	byte unknown218[0x238 - 0x218];
	long equipment_index;
	byte unknown23c[0x240 - 0x23c];
	char grenade_type;
};

/* the globals tag's player control block */
struct s_player_control_settings
{
	byte unknown00[0x20];
	real ready_seconds;
	real rest_seconds;
	real rest_decay;
	byte unknown2c[4];
	real minimum_throttle;
	real maximum_throttle_angle;
};

/* the view entries of g_4ed284 (0x94 bytes from +0x14) */
struct s_player_view_entry
{
	byte unknown00[0x28];
	short index;
	byte unknown2a[0x8e - 0x2a];
	bool flag8e;
	bool flag8f;
	byte unknown90[0x94 - 0x90];
};

struct s_player_view_globals
{
	byte unknown00[0x14];
	s_player_view_entry entries[4];
};

static __forceinline void player_clear_weapon_view(s_player *player)
{
	short user_index = player->user_index;

	if (user_index != NONE)
	{
		s_player_view_entry *view = &((s_player_view_globals *)g_4ed284)->entries[user_index];

		if (view->flag8e)
			view->flag8f = true;
		view->index = NONE;
	}
}
static __forceinline long player_round_ticks(real value)
{
    long result;
    __asm { fld value }
    __asm { fistp result }
    return result;
}
// @retail 0x14f820
void __stdcall function_14f820(long player_index, long unit_index, s_player_action *action)
{
	s_player *player = player_get(player_index);
	s_acting_unit *unit = (s_acting_unit *)object_get_unchecked(unit_index);

	if ((action->flags & 4) && function_151c10(player_index, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x10;
		action->flags &= ~4;
	}
	if ((action->flags & 2) && function_151c90(player_index, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x10;
		action->flags &= ~2;
	}
	if ((action->flags & 2) && function_151940(player_index, true, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x10;
		action->flags &= ~2;
	}
	if ((action->flags & 0x20) && function_151940(player_index, false, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x20;
		player_clear_weapon_view(record);
		action->flags &= ~2;
	}
	if ((action->flags & 0x80) && (function_151aa0(player_index, false) || function_151b80(player_index, false)))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x20;
		player_clear_weapon_view(record);
		action->flags &= ~0x80;
	}
	if ((action->flags & 4) &&
		(unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index) != NONE ||
		 unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->next_weapon_index) != NONE))
	{
		action->buttons |= 0x10000000;
		function_a8dd0(unit_index);
		action->flags &= ~4;
	}

	if (unit->parent_index != NONE && unit->seat_index != NONE)
	{
		s_acting_unit *parent = (s_acting_unit *)object_get_unchecked(unit->parent_index);
		s_unit_definition *definition = (s_unit_definition *)g_4e3b44[parent->definition_index & 0xffff].bytes;
		s_unit_seat_definition const *seat = &((s_unit_seat_definition const *)definition->unit.seats.address)[unit->seat_index];

		if (TEST_FIELD_BIT(seat->flags.bit11) && !function_0c7070(unit_index) &&
			(g_4e6948->mode == 4 || !function_e68c0(unit_index, 0x1f)) &&
			(action->buttons & 0x4000000))
		{
			function_e68c0(unit_index, 0x16);
		}
		if ((action->flags & 6) && (!function_0c7070(unit_index) || !(function_10f690(unit_index, NULL) < 1.0f)))
		{
			bool accepted = true;

			if (g_4e6948->mode == 4)
				function_a9390(unit_index);
			else
				accepted = function_e68c0(unit_index, 0x1d);
			if (accepted)
			{
				s_player *record = player_get(player_index);
				record->flags_word |= 0x10;
				action->flags &= ~6;
			}
		}
	}

	if (g_4e6948->state == 2)
	{
		if (action->buttons & 0x80)
			function_1628f0(player_index, 5);
		if (action->buttons & 0x100)
			function_1628f0(player_index, 4);
	}
	if ((action->buttons & 0x10) && unit->equipment_index != NONE)
	{
		function_151ea0(player_index, unit->equipment_index);
		function_ccd20(unit_index);
	}

	if ((action->buttons & 0x20) || (action->buttons & 0x40))
	{
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
		bool lunge = false;
		bool reset_ticks = false;
		bool allowed = false;

		if ((action->buttons & 0x40) && weapon_index != NONE)
		{
			if (function_1012c0(weapon_index))
			{
				if (unit->unknown1e4 >= 1.0f && function_bae20(unit->target_object_index, 3))
				{
					point3f position;
					point3f target_position;

					function_b9dd0(unit->target_object_index, &target_position);
					function_b9dd0(unit_index, &position);
					vector3f delta;
					vector3d_from_points3d(&target_position, &position, &delta);
					if (length_sq3f(&delta) > 0.9f * 0.9f)
					{
						lunge = true;
						reset_ticks = true;
					}
				}
				allowed = player->melee_ticks <= 0 && unit->current_weapon_index == unit->wanted_weapons.primary_index;
			}
			else if (function_101300(weapon_index))
				allowed = true;
		}
		else if (action->buttons & 0x20)
		{
			if (player->secondary_melee_ticks <= 0 && (!function_1012c0(weapon_index) || player->melee_ticks <= 0))
				allowed = true;
		}
		if (allowed)
		{
			s_unit_request request;
			long target_index = NONE;

			if (function_bae20(action->target.unknown08, 3))
				target_index = action->target.unknown08;
			memset(&request, 0, sizeof(request));
			request.type = 0x1b;
			request.type1b.mode = lunge ? 2 : 1;
			request.type1b.target_index = target_index;
			if (function_e6900(unit_index, &request) && reset_ticks)
				player->melee_ticks = (char)game_seconds_to_ticks_round(1.1f);
		}
	}

	if (unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index) != NONE &&
		TEST_FIELD_BIT(HELD_WEAPON_DEFINITION(object_get_unchecked(
			unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index)))->flag12))
	{
		action->buttons &= ~0x4000000;
	}
	if (action->buttons & 0x4000000)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x16;
		function_e6900(unit_index, &request);
	}

	s_object_header_entry *headers = (s_object_header_entry *)g_4e0300->data;
	s_acting_unit *held = (s_acting_unit *)headers[unit_index & 0xffff].object;

	if (held->current_weapon_index != NONE && held->next_weapon_index != NONE)
	{
		action->desired_weapons = unit->wanted_weapons;
	}
	else
	{
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);

		if (weapon_index != NONE && TEST_FIELD_BIT(HELD_WEAPON_DEFINITION(headers[weapon_index & 0xffff].object)->flag3))
		{
			action->desired_weapons = unit->wanted_weapons;
			if (action->buttons & 0x4010000)
				function_151b80(player_index, true);
		}
	}

	if (unit->parent_index == NONE && g_4e6948->state != 2)
	{
		s_player_control_settings *settings = *(s_player_control_settings **)((byte *)g_4e034c + 0xf4);
		bool moving = false;
		long ready_ticks = game_seconds_to_ticks_round(settings->ready_seconds);
		long rest_ticks = game_seconds_to_ticks_round(settings->rest_seconds);
		real decay = settings->rest_decay;
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
		bool weapon_occupied = false;

		if (weapon_index != NONE)
			weapon_occupied = function_101340(weapon_index);

		real angle = (real)atan2(action->throttle_j, action->throttle_i);
		real magnitude = magnitude2d((vector2f const *)&action->throttle_i);

		if (magnitude > settings->minimum_throttle &&
			angle > -settings->maximum_throttle_angle * 0.017453292f &&
			angle < settings->maximum_throttle_angle * 0.017453292f)
		{
			moving = true;
		}

		real idle = (real)player->field_17e * decay;

		if ((real)player->field_17c - idle < 0.0f)
		{
			player->field_17e = 0;
			player->field_17c = 0;
		}
		else if ((real)player->field_17c - idle >= (real)(rest_ticks + ready_ticks))
		{
			player->field_17e = 0;
			player->field_17c = (short)(rest_ticks + ready_ticks);
		}

		bool active = unit_animation_control_channel_playing(unit_index) |
			(action->unknown24 != unit->grenade_type) |
			TEST_FIELD_BIT(action->button_bits.bit28) | TEST_FIELD_BIT(action->button_bits.bit0);
		bool busy = function_cc3c0(unit_index) |
			TEST_FIELD_BIT(action->button_bits.bit26) | TEST_FIELD_BIT(action->button_bits.bit17) | TEST_FIELD_BIT(action->button_bits.bit16) |
			TEST_FIELD_BIT(action->button_bits.bit5) | TEST_FIELD_BIT(action->button_bits.bit4) | TEST_FIELD_BIT(action->button_bits.bit0) | weapon_occupied;

		if (active || busy)
		{
			long ticks = player->field_17c - player_round_ticks((real)player->field_17e * decay);

			player->field_17c = (short)(ticks < 0 ? 0 : ticks);
			player->field_17e = 0;
			if (active)
				player->field_17c = (short)(player->field_17c > ready_ticks ? ready_ticks : player->field_17c);
			if (busy)
				player->field_17c = 0;
		}
		if (unit->type != 0 || !function_e4050(unit_index))
		{
			if (moving)
				player->field_17c++;
			else
				player->field_17e++;
		}
	}
	else
	{
		player->field_17c = 0;
		player->field_17e = 0;
	}

	long primary_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
	long secondary_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->next_weapon_index);

	if ((primary_index != NONE && function_101160(primary_index)) || (secondary_index != NONE && function_101160(secondary_index)))
	{
		if (action->unknown34 != NONE && !(action->unknown4c.flags & 1))
		{
			player->latched_object_index = action->unknown34;
			player->latched_node_index = (short)action->unknown38;
			player->latched_ticks = 0;
		}
		else if (player->latched_object_index != NONE)
		{
			player->latched_ticks++;
			if ((real)player->latched_ticks * g_510c54->rate > 5.0f)
			{
				player->latched_object_index = NONE;
				player->latched_node_index = NONE;
				player->latched_ticks = 0;
			}
		}
	}
	else
	{
		player->latched_object_index = NONE;
		player->latched_node_index = NONE;
		player->latched_ticks = 0;
	}
}



#include "unknown_157450.h"
#include "unknown_03d380.h"
struct s_effect_owner;
struct s_tail_traits;
struct s_marker_position_angle { point3f position; real angle; };
void marker_record_get_position_and_angle(s_marker_position_angle const *, point3f *, real *);
void function_b75a0(long, point3f const *, vector3f const *, vector3f const *, s_location const *, bool);
void function_b9c60(long, bool);
void function_b7290(long);
bool function_b9d20(long);
void __stdcall function_bef30(long, long, long, long, bool);
void function_b8b70(long);
void __stdcall function_b8540(long);
void function_b7930(void *, long, long, s_effect_owner const *);
long __stdcall function_b7b40(void *);
void __stdcall function_a7870(long);
void function_a7a30(long, dword);
void function_15e970(long);
s_tail_traits *function_1529a0(long);
bool function_152bf0(byte const *, long);
void function_cce00(long, short, bool, bool);
void motion_sensor_reset(long);
void function_153b80(long);
void function_152340(void);

// Disabled: retail reset requires an array-element address prohibited by the shared-global rule.
#if 0
// Retail 0x14f2e0; arg_9b462b exposes the required local-player storage binding.
bool __stdcall function_14f2e0(long player_index, s_player_4e9bd4 *arg_9b462b)
{
    byte *player = (byte *)player_get(player_index);
    bool reused = false;
    long unit_index = NONE;
    if (g_4e6948->state == 1)
    {
        unit_index = *(long *)(player + 0x34);
        *(long *)(player + 0x34) = NONE;
        if (unit_index != NONE)
        {
            byte *unit = object_get_unchecked(unit_index);
            if (unit[0x10a] & 4)
            {
                function_b8540(unit_index);
                unit_index = NONE;
            }
            else
            {
                function_b7290(unit_index);
                unit = object_get_unchecked(unit_index);
                if (*(dword *)(unit + 4) & 1)
                {
                    *(dword *)(unit + 4) &= ~1;
                    if (function_b9d20(unit_index)) function_bef30(unit_index, 0, 1, 0, false);
                    function_b8b70(unit_index);
                }
                function_14cad0(player_index, unit_index);
                goto initialized;
            }
        }
    }
    if (g_4e6948->mode != 4)
    {
        long local_287b6e_2 = NONE, tag = NONE;
        player_get_representation(player_index, &local_287b6e_2, &tag);
        short spawn = (short)function_14ef00(player_index, tag, true, false);
        if (spawn == NONE || tag == NONE) return false;
        s_players_globals *globals = (s_players_globals *)g_4e8c20;
        s_marker_position_angle *marker = (s_marker_position_angle *)(*(byte **)((byte *)g_4e0350 + 0x104) + spawn*0x34);
        if (globals->unknownac != NONE && function_badc0(globals->unknownac, 3))
        {
            point3f position;
            real angle;
            marker_record_get_position_and_angle(marker, &position, &angle);
            vector3f forward = {(real)cos(angle), (real)sin(angle), 0.0f};
            function_b75a0(globals->unknownac, &position, &forward, g_4687b0, NULL, false);
            globals = (s_players_globals *)g_4e8c20;
            function_b9c60(globals->unknownac, false);
            function_b7290(globals->unknownac);
            globals = (s_players_globals *)g_4e8c20;
            unit_index = globals->unknownac;
            globals->unknownac = NONE;
            reused = true;
        }
        else
        {
            byte creation[0xc4];
            function_b7930(creation, tag, NONE, NULL);
            *(long *)(creation + 0xc) = local_287b6e_2;
            real angle;
            marker_record_get_position_and_angle(marker, (point3f *)(creation + 0x1c), &angle);
            ((vector3f *)(creation + 0x28))->i = (real)cos(angle);
            ((vector3f *)(creation + 0x28))->j = (real)sin(angle);
            ((vector3f *)(creation + 0x28))->k = 0.0f;
            *(vector3f *)(creation + 0x34) = *g_4687b0;
            *(long *)(creation + 0x5c) = player_index;
            *(long *)(creation + 0x64) = *(signed char *)(player + 0xc0);
            *(long *)(creation + 0xa8) = *(long *)(player + 0x89);
            color3f colors[4];
            if (function_15f330(&player_get(player_index)->appearance, *(signed char *)(player + 0xc0), colors))
            {
                *(dword *)(creation + 0x74) |= 0xf;
                memcpy(creation + 0x78, colors, sizeof(colors));
            }
            unit_index = function_b7b40(creation);
        }
        if (unit_index == NONE) return false;
        function_14cad0(player_index, unit_index);
        function_a7870(unit_index);
        function_a7a30(unit_index, 0x400);
        if (g_4e6948->state == 2) function_15e970(unit_index);
        else if (!reused)
        {
            byte *scenario = (byte *)g_4e0350;
            bool initial = (player[2] & 8) == 0;
            long profile = initial ? 1 : 0;
            if (profile > *(long *)(scenario + 0xf8)-1) profile = *(long *)(scenario + 0xf8)-1;
            bool loadout = false;
            if (!initial && (scenario[0x12] & 0x20))
            {
                s_tail_traits *traits = function_1529a0(player_index);
                if (traits) loadout = function_152bf0((byte const *)traits, unit_index);
            }
            if (!loadout && profile >= 0 && profile < *(long *)(scenario + 0xf8))
                function_cce00(unit_index, (short)profile, true, initial);
        }
    }
initialized:
    *(long *)(player + 0x198) = 0;
    player[3] &= 0xf9;
    *(short *)(player + 0x17c) = 0;
    *(short *)(player + 0x17e) = 0;
    short user = *(short *)(player + 0x28);
    if (user != NONE) motion_sensor_reset(user);
    *(long *)(player + 0x194) = g_510c54->field_2_3;
    user = *(short *)(player + 0x28);
    if (user != NONE) function_153b80(user);
    user = *(short *)(player + 0x28);
    if (user != NONE) function_16f4b0(arg_9b462b + user);
    function_152340();
    player[2] &= ~8;
    return true;
}
#endif
bool __stdcall function_14f2e0(long player_index);

bool __stdcall function_cc170(long *);
bool function_1ca670(void);
bool function_13cb40(void);
bool function_14e970(long, long, point3f const *);
struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;

/* data_datum_iterator_next (0x6b380), which retail inlines into function_14cdd0's first loop. The element's
   address has a local of its own: retail computes it in a scratch register and copies it into the datum's register at
   the end of the found arm, which keeps the address arithmetic out of the datum's range (the unit then outranks the
   datum for the first callee-saved register). */
static inline bool player_datum_iterator_next(s_data_datum_iterator *iterator)
{
    s_record_pool *data = iterator->data;
    long index = function_16bc00(data, iterator->index + 1);
    byte *datum;

    if (index != NONE)
    {
        byte *address = data->data + data->size * index;
        iterator->index = index;
        iterator->datum_index = (*(short *)address << 16) | index;
        datum = address;
    }
    else
    {
        iterator->index = data->maximum_count;
        iterator->datum_index = NONE;
        datum = 0;
    }
    iterator->datum = datum;
    return datum != 0;
}

// @retail 0x14cdd0
void function_14cdd0(void)
{
    s_players_globals *globals = (s_players_globals *)g_4e8c20;
    globals->unknown9c = 0;
    if (globals->unknowna0 > 0 && !function_13cb40()) --globals->unknowna0;
    if (!globals->unknown9e) return;
    if (function_13cb40()) globals->unknown9c = 2;
    else if (!globals->unknown9f)
    {
        if (globals->unknowna0 > 0) globals->unknown9c = 3;
        else if (g_4e6948->flag1121) globals->unknown9c = 8;
        else
        {
            long value;
            if (function_cc170(&value)) globals->unknown9c = 4;
            else if (function_1ca670()) globals->unknown9c = 5;
        }
    }
    if (globals->unknown9c != 0) return;
    long last_unit = NONE;
    point3f last_position;
    s_data_datum_iterator iterator;
    iterator.data = g_4e8c24;
    iterator.index = NONE;
    iterator.datum_index = NONE;
    while (player_datum_iterator_next(&iterator))
    {
        s_player *player = (s_player *)iterator.datum;
        long unit = player->unit_index;
        if (unit == NONE) continue;
        long root = unit;
        for (long current = unit; current != NONE; current = *(long *)(object_get_unchecked(current) + 0x14)) root = current;
        bool busy = false;
        if (root == unit)
        {
            if (function_badc0(unit, 1)) busy = function_e4050(unit);
        }
        else
        {
            byte *vehicle = (byte *)function_badc0(root, 2);
            if (vehicle) busy = vehicle[0x34c] > 0;
        }
        if (!busy)
        {
            byte *unit_object = object_get_unchecked(player->unit_index);
            last_unit = player->unit_index;
            last_position = *(point3f *)(unit_object + 0x30);
        }
        else ((s_players_globals *)g_4e8c20)->unknown9c = 6;
    }
    if (last_unit != NONE)
    {
        bool failed = false;
        iterator.data = g_4e8c24;
        iterator.index = NONE;
        iterator.datum_index = NONE;
        while (data_datum_iterator_next(&iterator))
        {
            s_player *player = (s_player *)iterator.datum;
            if (!(player->flags_word & 2) && (player->flags_word & 1) && player->unit_index == NONE)
            {
                long index = iterator.datum_index;
                if (!function_14f2e0(index) || !function_14e970(index, last_unit, &last_position)) failed = true;
            }
        }
        if (failed) return;
        ((s_players_globals *)g_4e8c20)->unknown9e = false;
    }
}

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

/* a damage event (0x88 bytes) */
struct s_type_1e6529
{
	long definition_index;
	union
	{
		byte unknown04[4];
		dword flags;
	};
	s_damage_owner owner;
	long unknown14;
	long unknown18;
	long unknown1c;
	short unknown20;
	short unknown22;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real unknown54;
	real unknown58;
	real unknown5c;
	real distance;
	real distance_scale;
	bool in_unknown_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real unknown78;
	short unknown7c;
	short unknown7e;
	byte unknown80[4];
	bool unknown84;
	byte unknown85[3];
};


#include "game_engine_events.h"
#include "effects.h"
void function_d6660(s_type_1e6529 *, long);
void __stdcall object_get_damage_owner(long, s_damage_owner *);
void __stdcall function_d7b80(s_type_1e6529 *, long, short, short, short, vector3f const *);
bool __stdcall function_cc460(long);
void function_b7360(long);
void function_153cd0(long);
void function_153bd0(long, real);
void function_1521d0(long);
bool function_11c470(long, point3f const *);
bool function_11c5b0(long object_index, long trigger_volume_index);
void function_12b850(short);
void __stdcall function_1508e0(long);
void function_1e6bd0(long);

struct s_player_update_iterator
{
    byte *current;
    s_record_pool_iterator cursor;
};

struct s_unit_flags_14d8b0
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word bit3 : 1;
	word bit4 : 1;
	word bit5 : 1;
	word bit6 : 1;
	word bit7 : 1;
	word bit8 : 1;
};

/* each player's per-tick update. The expired-ticks arm ends with the body of function_153cd0 (the
   player's rumble entry cleared through one entry pointer): retail expands it there and calls it out
   of line in the timer arm; with a call at both places our link inlines neither or both. */
// @retail 0x14d8b0
void function_14d8b0(void)
{
    byte *player;
    s_player_update_iterator iterator = { NULL, { g_4e8c24, NONE, NONE } };
    while ((player = iterator.current = data_iterator_next_inlined(&iterator.cursor)) != NULL)
    {
        long index = iterator.cursor.datum_index;
        if (((s_player *)player)->flags_word & 0x2000)
        {
            byte *globals = *(byte **)((byte *)g_4e034c + 0x134);
            long effect = *(long *)(globals + 0xb4);
            long unit = *(long *)(player + 0x2c);
            if (unit != 0 && effect != NONE) function_176780(effect, (s_effect_owner const *)NULL, unit, 0.0f, 0.0f, NULL, NULL);
            player[3] &= ~0x20;
        }
        long unit = *(long *)(player + 0x2c);
        if (unit != NONE && g_4e6948->mode != 4)
        {
            long counter;
            if (((g_510c54->game_time + (short)index) % 16 == 0 || player[0x3e]) && function_cc460(unit))
            {
                counter = player[0x3e] + 1;
                if (counter > 254) counter = 254;
            }
            else counter = 0;
            player[0x3e] = (byte)counter;
            long limit = player_round_ticks((real)g_510c54->field_2_3 * 0.5f);
            if (player[0x3e] > limit)
            {
                unit = *(long *)(player + 0x2c);
                if (unit != NONE)
                {
                    s_unit_flags_14d8b0 *flags = (s_unit_flags_14d8b0 *)(object_get_unchecked(unit) + 0x10a);
                    flags->bit5 = true;
                    function_b7360(unit);
                }
            }
        }
        else player[0x3e] = 0;
        long &ticks = *(long *)(player + 0x16c);
        if ((player[2] & 4) && (unit = *(long *)(player + 0x2c)) != NONE)
        {
            s_game_time_globals *time_globals = g_510c54;
            ++ticks;
            real time = time_globals->rate * (real)ticks;
            if (time_globals->rate * (real)ticks >= 3.0f)
            {
                if (!TEST_FIELD_BIT(((s_unit_flags_14d8b0 *)(object_get_unchecked(unit) + 0x10a))->bit5))
                {
                    if (g_4e6948->mode != 4)
                    {
                        s_event event;
                        game_engine_event_initialize_inline(&event, 0, 0x2e);
                        event.effect_player_index = index;
                        function_a7c50(&event);
                        function_19eb30(&event);
                        {
                            s_type_1e6529 damage;
                            damage.unknown7c = NONE;
                            function_d6660(&damage, *(long *)(*(byte **)((byte *)g_4e034c + 0x144) + 0x28));
                            *(byte *)&damage.unknown84 = 0x29;
                            damage.flags |= 4;
                            object_get_damage_owner(*(long *)(player + 0x2c), &damage.owner);
                            function_d7b80(&damage, *(long *)(player + 0x2c), NONE, NONE, NONE, NULL);
                        }
                    }
                    function_153cd0(index);
                }
            }
            else function_153bd0(*(short *)(player + 0x28), time * 0.3333333432674408f);
            if (g_4e6948->mode != 4) player[2] &= ~4;
        }
        else if (ticks > 0 && --ticks == 0)
        {
            if (game_engine_get())
            {
                long slot = function_xaee93d()->slots[(short)index];
                if (slot != NONE) function_b58c0(slot, 8);
            }
            long user = player_get(index)->user_index;
            if (user != NONE)
            {
                s_speed_table_entry *entry = g_502120->entries + user;
                entry->value80 = 0.0f;
                entry->value84 = 0.0f;
            }
        }
        if (*(signed char *)(player + 0x3f) > 0) --player[0x3f];
        if (*(signed char *)(player + 0x40) > 0) --player[0x40];
        if (g_4e6948->mode != 4)
        {
            if (*(short *)(player + 0x180) > 0 && --*(short *)(player + 0x180) == 0)
            {
                player[3] &= ~8;
                if (game_engine_get())
                {
                    long slot = function_xaee93d()->slots[(short)index];
                    if (slot != NONE) function_b58c0(slot, 0x100);
                }
            }
        }
        if (*(long *)(player + 0x2c) != NONE) function_1521d0(index);
        unit = *(long *)(player + 0x2c);
        if (unit != NONE)
        {
            long root = unit;
            for (long current = unit; current != NONE; current = *(long *)(object_get_unchecked(current) + 0x14)) root = current;
            if (!(bool)((*(dword *)(object_get_unchecked(root) + 4) >> 18) & 1))
            {
                byte *scenario = (byte *)g_4e0350;
                for (short trigger = 0; trigger < *(long *)(scenario + 0x130); ++trigger)
                {
                    byte *volume = *(byte **)(scenario + 0x134) + trigger*0xe;
                    if (*(short *)(volume + 2) == g_4686c4)
                    {
                        if (function_11c5b0(*(long *)(player + 0x2c), *(short *)volume))
                        {
                            byte *globals = (byte *)g_4e8c20;
                            *(short *)(globals + 0xa4) = trigger;
                            *(short *)(globals + 0xa6) = 0;
                            *(long *)(globals + 0xa8) = index;
                            function_12b850(*(short *)(volume + 4));
                        }
                    }
                }
            }
        }
        function_1508e0(index);
        if (*(short *)(player + 0x28) != NONE) function_1e6bd0(index);
    }
    byte *globals = (byte *)g_4e8c20;
    if (*(long *)(globals + 0xa8) != NONE && ++*(short *)(globals + 0xa6) > 12)
    {
        *(long *)(globals + 0xa8) = NONE;
        *(short *)(globals + 0xa6) = 0;
    }
}

bool function_15dd40(long);
void function_15ed60(void);
void function_14f0f0(long);
bool function_138820(void);
bool function_1388a0(void);
struct s_request_source;
void function_1e6b00(long, s_request_source *);
void function_1505f0(long, long, byte const *);
void function_150790(long);
bool function_163b60(void);
bool function_162c50(long, long *);
__declspec(noinline) bool function_2259f0(long);
void function_2259a0(long);
void function_a9400(long, long);
void game_engine_boot_player(long);
#include "main_globals.h"

// @retail 0x14d3a0
void __stdcall function_14d3a0(byte const *input)
{
    byte const *const *input_reference = &input;
    players_update_connections();
    long pending[16];
    long count = 0;
    s_player_update_iterator iterator;
    iterator.cursor.data = g_4e8c24; iterator.cursor.index = NONE; iterator.cursor.datum_index = NONE;
    byte *player;
    while ((player = iterator.current = data_iterator_next_inlined(&iterator.cursor)) != NULL)
    {
        long index = iterator.cursor.datum_index;
        word flags = *(word *)(player + 2);
        if ((flags & 2) || !(flags & 1) || *(long *)(player + 0x2c) != NONE) continue;
        if (g_4e6948->state == 2)
        {
            if (g_4e6948->mode != 4 && function_15dd40(index)) pending[count++] = index;
            else function_14f0f0(index);
        }
        else if (g_4e6948->state == 1 && g_4e6948->mode != 4)
        {
            if (flags & 8) function_14f2e0(index);
            else if (function_138820() && function_1388a0()) players_start_countdown();
        }
    }
    while (count > 0)
    {
        long selected = 0;
        if (count > 1)
        {
            g_4e7408->unknown0 = g_4e7408->unknown0 * 1664525 + 1013904223;
            selected = (long)(g_4e7408->unknown0 >> 16) % count;
        }
        long index = pending[selected];
        if (function_15dd40(index))
        {
            function_14f2e0(index);
            function_15ed60();
        }
        else
        {
            player = (byte *)player_get(index);
            if (player[2] & 8)
                *(long *)(player + 0x164) = player_round_ticks((real)*(long *)((byte *)g_4e6948 + 0x1bc) * (real)g_510c54->field_2_3);
        }
        if (selected != count-1) pending[selected] = pending[count-1];
        --count;
    }
    function_14cdd0();
    iterator.cursor.data = g_4e8c24; iterator.cursor.index = NONE; iterator.cursor.datum_index = NONE;
    while ((player = iterator.current = data_iterator_next_inlined(&iterator.cursor)) != NULL)
    {
        long unit = *(long *)(player + 0x2c);
        if (unit == NONE) unit = *(long *)(player + 0x30);
        if (unit == NONE) continue;
        long root = NONE;
        for (long current = unit; current != NONE; current = *(long *)(object_get_unchecked(current) + 0x14)) root = current;
        byte *root_object = object_get_unchecked(root);
        if (*(short *)(root_object + 0x2c) != NONE) *(short *)(player + 0x2a) = *(short *)(root_object + 0x2c);
    }
    iterator.cursor.data = g_4e8c24; iterator.cursor.index = NONE; iterator.cursor.datum_index = NONE;
    while ((player = iterator.current = data_iterator_next_inlined(&iterator.cursor)) != NULL)
    {
        long index = iterator.cursor.datum_index;
        long absolute = index & 0xffff;
        byte const *source = *input_reference;
        if (!(*(dword *)(source + 8) & (1 << absolute))) continue;
        s_player_action const *action = (s_player_action const *)(source + 0xc + absolute*0x5c);
        if (!function_14d0a0(action) || !action) continue;
        long unit = *(long *)(player + 0x2c);
        byte *object = NULL;
        if (unit != NONE) object = object_get_unchecked(unit);
        if (unit != NONE && (*(dword *)(object + 0x134) & 1))
        {
            byte *game = (byte *)g_510c50;
            if (action->flags & 0x100)
            {
                byte reset = game[6];
                if (reset && game[0x22]) reset = !function_163b60();
                if (reset)
                {
                    main_globals.switch_structure_bsp = false;
                    main_globals.save_map = false;
                    main_globals.unknown72 = true;
                }
            }
            byte *globals = (byte *)g_4e8c20;
            if (!globals[6])
            {
                s_player_action current = *action;
                if (globals[7] && player_get(index)->user_index != NONE)
                {
                    dword yaw = *(dword *)&current.facing_yaw, pitch = *(dword *)&current.facing_pitch;
                    player_action_initialize(&current);
                    *(dword *)&current.facing_yaw = yaw; *(dword *)&current.facing_pitch = pitch;
                }
                player_action_update_latches(index, &current);
                function_1e6b00(index, (s_request_source *)&current);
                function_14f820(index, *(long *)(player + 0x2c), &current);
                function_1505f0(index, *(long *)(player + 0x2c), (byte const *)&current);
            }
            else if (*(long *)(object + 0x12c) == NONE) function_150790(*(long *)(player + 0x2c));
        }
        else if (*(short *)(player + 0x28) != NONE)
        {
            long spectated;
            if (function_162c50(index, &spectated) && function_2259f0(index))
            {
                word &flags = *(word *)(player + 2);
                if (action->flags & 2)
                {
                    if (!(flags & 0x200) && (flags & 0x400))
                    {
                        flags |= 0x200;
                        function_2259a0(index);
                        if (g_4e6948->mode == 4) function_a9400(spectated, index);
                        else game_engine_boot_player(spectated);
                    }
                    player[3] &= ~4;
                }
                else flags = (flags & 0xfdff) | 0x400;
            }
        }
    }
}

