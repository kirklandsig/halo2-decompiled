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
	byte unknown3e[0x84 - 0x3e];
	s_player_appearance appearance;
	byte unknown8c[0x17c - 0x8c];
	short field_17c;
	short field_17e;
	byte unknown180[0x218 - 0x180];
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

/* the input of a player for one tick (0x5c bytes) */
struct s_player_action
{
	dword buttons;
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
	short unknown1e;
	char weapon_index;
	char grenade_index;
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
bool function_151940(long, s_target_candidate *, bool);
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
bool unit_animation_control_channel_playing(long);
bool function_cc3c0(long);
bool function_e4050(long);
s_object *function_bae20(long, dword);
point3f *function_b9dd0(long, point3f *);

static __forceinline long player_current_weapon(long unit_index, long hand)
{
    byte *unit = object_get_unchecked(unit_index);
    short slot = *(signed char *)(unit + 0x212 + hand);
    return slot == NONE ? NONE : *(long *)(unit + 0x218 + slot*4);
}
static __forceinline void player_clear_weapon_view(s_player *record)
{
    short user = record->user_index;
    if (user != NONE)
    {
        byte *view = (byte *)g_4ed284 + user*0x94 + 0x14;
        if (view[0x8e]) view[0x8f] = true;
        *(short *)(view + 0x28) = NONE;
    }
}
static __forceinline long player_round_ticks(real value)
{
    long result;
    __asm { fld value }
    __asm { fistp result }
    return result;
}
// score 649 (was 658; earlier 669; 743 before m3 lane 13 r217; 816 before M3 lane GB r115: retail's two weapon lookups before the `0x12c` test, the existing `game_seconds_to_ticks_round` at the three tick conversions and the existing `function_10f690` for the base channel's time, 2655/2740 B; m3 lane 13 r217: one request local per request type, 2754/2740 B; m3 lane 2 r215: the first melee arm's `allowed` assigned from its two tests, 2748/2740 B; m3 lane 8 r305: the idle and rest counters read and written as fields at each use, 2740/2740 B): frame 0x6c versus retail 0x74 and selective call expansion remain (BLOCKED-BY 0xccd20 and 0xe68c0's file flags).
// Earlier 816 (was 686; m3 lane 6 r304: body unchanged, 0x151b80 now matches and is called at both sites as in retail, 2621 B; w5g: the three flag tests as shift-and-test, retail's `shr; test r8, 1`; earlier 693, 703 before GC r9).
// Earlier header line (703, was 703; 701 before round 218): 703 at 2742 bytes in round 218's baseline with the body unchanged (701 at 2740 before); frame 0x4c versus retail 0x74 and selective call expansion remain.
// MiniMax E (11-20): no new form, no lower score (703): retail holds two separate request homes (the 0x1b request at esp+0x44 and the 0x16 request at esp+0x64) where this build shares one, so retail's frame is 0x74 against our 0x4c; giving the 0x16 request its own local reproduces retail's request setup but leaves the frame 8 bytes short and scores 806.
// MiniMax H (11-20): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, and 0xccd20 and the first 0x151b80 call are still expanded here.
// MiniMax S (11-20): no new form, no lower score (701): the frame is 0x4c against retail's 0x74, so retail's larger set of locals is missing and the actions, the flags word and the request copies sit at other offsets.
// MiniMax C (11-19): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74 and this build
// still expands the 0xccd20 call and the first 0x151b80 call that retail keeps out of line; both callees live in
// files this lane may not edit, so the body stands.
// MiniMax A (11-19): no new form, no lower score (701): retail still calls 0x151b80 where this build inlines it, the frame is still 0x4c against retail's 0x74, and the loop's index scratch is still in EBX where retail keeps it in ESI; the body is unchanged. BLOCKED-BY 0x151b80's inlining decision in src/unknown_1502e0.cpp.
// MiniMax R run 92 (11-17): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, and
// this build still expands the 0xccd20 call and the first 0x151b80 call that retail keeps out of line; both callees
// live in files this lane may not edit.
// MiniMax C (11-16): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74; the 0xccd20
// call and the first 0x151b80 call are still expanded here where retail calls them, and both callees live in other
// files that this lane may not edit.
// MiniMax E (11-16): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, and this build inlines 0xccd20 and the first 0x151b80 call where retail calls them; both callees live in other files.
// MiniMax I (11-16): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74 - retail
// holds two request homes and eight bytes more of small homes than this build's one request home - and the
// 0xccd20 and 0x151b80 calls this build expands are still expanded here; giving the 0x16 request its own
// workspace measures 804 at 2842 bytes, so the single workspace stands.
// MiniMax C (11-15): no new form, no lower score (701): the body stands as found.
// MiniMax H (11-14): no new form, no lower score (701): retail's locals run from +0x10 to +0x83, with the
// two request homes at +0x44..+0x83 and the small homes at +0x14..+0x43, so retail holds two request
// workspaces and eight bytes more of small homes than this build's one workspace and +0x2c; the body is
// unchanged.
// MiniMax C (11-11): no new form, no lower score (701); the first 0x151b80 call is still expanded here where retail calls it, and the definitions of 0x151b80, 0x151940 and 0xccd20 are in other files that this lane may not edit.
// MiniMax E (11-11): no new form, no lower score (701): the frame is still 0x4c against retail's
// 0x74, and the two calls this build expands are still expanded here.
// MiniMax H (11-11): the lengths agree (2740 bytes); only the frame and the register set differ; no new form, no lower score.
// MiniMax C (11-11): no new form, no lower score (701): the length agrees (2740 bytes); the frame is
// still 0x4c against retail's 0x74 and the first 0x151b80 call is still expanded here where retail calls
// it, and the definitions of 0x151b80, 0x151940 and 0xccd20 are in other files.
// MiniMax G (11-12): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, our link-time inlining still expands the 0x151b80 and 0xccd20 calls that retail makes out of line, and retail's two request homes are still one here.
// MiniMax G (11-18): no new form, no lower score (701): the length agrees (2740 bytes) but the frame is still 0x4c against retail's 0x74, our
// link-time inlining still expands the 0x151b80 and 0xccd20 calls that retail keeps out of line, and retail's two request homes are still one
// here; the definitions of those callees sit in files this lane may not edit.
// MiniMax H (11-18): no new form, no lower score (701): the length agrees (2740 bytes), but the frame is still 0x4c
// against retail's 0x74, our link-time inlining still expands the 0x151b80 and 0xccd20 calls that retail keeps out
// of line, and retail's two separate request homes are still one here; those callees sit in other files.
// MiniMax S (11-10): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, the first 0x151b80 call is still expanded here, and retail's two separate request homes are still one here.
// MiniMax H (11-06): no new form, no lower score - retail's frame is 0x74 with two separate request homes and
// its first 0x151b80 stays a call, while ours has one request home and LTCG expands that call into the body;
// two separate request locals score 804 and 792.
// MiniMax h (11-04): no new form, no lower score; the frame stays 0x4c against retail's 0x74 (two request workspaces reach 0x6c).
// Walk against retail 0x14f820-0x1502d1 (f1A, r709, statement by statement, every block incl. the six flag sites,
// seat/animation-progress test, lunge distance and its z,y,x order, request words 0x1b/0x16, idle/rest clamp, both
// activity masks 0x10000001 / 0x4030031, target latch): no behaviour difference found; fields, offsets, condition
// directions, constants (1.0, 0.81, 1.1, 5.0, +-0.017453) and callee arguments all agree. Retail evidence that fixes
// the form: each of the six player flag stores is `or byte [eax+edi+2],n; add eax,edi` (the player POINTER is
// formed and the next read is through it: `mov ax,[eax+0x28]` in the two view clears). `s_player *entry =
// player_get(i)` at all six sites with the view clear taking that entry gives those instructions but 701 at 2720
// bytes (retail 2740), so it is not kept; at the first site only 698.
// Retail also stores `moving = 0` (esp+0x13) before the atan2 and sets 1 only inside the nested tests; the plain
// `bool moving = false; if (a && b && c) moving = true;` gives that shape but scored 701 (not kept, flag form).
// The view clear in retail is `mov edx,[g]; movsx ecx,ax; imul; lea eax,[ecx+edx+0x14]; mov cl,[eax+0x8e]` (pointer
// first); every spelling (struct entry, helper taking the entry, base then index) folds the read into
// `[edx+eax+0xa2]` as matched 0x1520f0 does: 701 each.
// The tick cast written at each of the two uses (retail converts twice) 702.
// Round 439: parent/tag/seat one-use intermediary elision in all seven subsets 701 each;
// complete graph with all three target field-reference lifetimes at receiver acquisition 701.
// Original entire body restored; every field observation and protected call boundary retained.
// At 775: the first 0x151b80 call's boolean argument passed through a named local; the
// call was no longer expanded, the body shrank to 2636 bytes and the score rose. Reverted; the frame
// and the two expanded calls remain the blocker.
// At 701: frame 0x4c versus 0x74 and selective call expansion remain.
// Earlier: frame 0x4c versus 0x74; request/pointer homes and call expansion remain.
// frame 0x4c versus 0x74; request/pointer homes and call expansion differ.
// Frame 0x4c versus 0x74; request/pointer homes and selective expansion remain.
// Slot helper ordinary inline 723; view helper ordinary inline 812; sentinel result join 710;
// absent-slot exit 701; word hand selector 701.
// Earlier: frame 0x4c versus 0x74; request/pointer homes and call expansion differ.
// Frame pointer 816; native input fields 701; native player cooldown fields 701;
// direct permission result 707; combined native fields and direct result 707.
// Native unit view 701; candidate reference 701; request at dispatch 701;
// native activity results 707; native permission 701. Original body kept.
// Cooldown scalar names 701; rest-first clamp stores 706; gated idle cap 705;
// separate melee button tests 709; target-age store before test 701.
// Frame 0x4c versus 0x74 and selective expansion remain. Entry request clear 722; native request reset 862; mode-derived acceptance 714; query-derived readiness 711; ordered parented counter reset 701 (fast).
// Branch-local separate requests 804; live movement fields 701; joined cooldown clamp 707;
// non-primary melee arm first 701; target completion returns 701.
// Earlier: Frame 0x4c versus 0x74 and selective expansion remain. Entry request clear 722; native request reset 862; mode-derived acceptance 714; query-derived readiness 711; ordered parented counter reset 701 (fast).
// Clamped idle local 704; explicit cooldown scale locals 701; hoisted unit pointer 713;
// inlined candidate pointer 708; two request workspaces 804; permuter 697 but a false match
// (swapped callee arguments and byte/short volatile type stores, all wrong against retail),
// its neutral remainder 701. Original body kept.
// Round 214: Shared rounding 735; complete lunge/movement/both squared results 701 each;
// shared rounding with either/both squared results and the renamed request 735 each.
// Native view-helper input with two-use latch/view player receivers 700 (one-point gain rejected).
// Original helper, complete body and includes restored; frame 0x4c/0x74 and call expansion remain.
// Round 235: Native seat bitfield, existing weapon-flag query, both, actual player latch fields, paired
// latch/metadata and complete native receiver forms 707/707/715/701/707/707/715/715. Original metadata,
// declarations, player fields and body restored.
// Complete player/unit/both field observations 1153/772/1221; each with separate
// request records 1207/860/1332; both receivers with entry point outputs 1221;
// with separate requests and entry points 1332. Original receiver/request/point graph restored.
// Round 280: both cooldown outputs in short result carriers 713; earlier field
// bindings 713; with activity-bound result 727, earlier bindings 727. Full-width
// output carriers 718, earlier bindings 718; with activity-bound result 728,
// earlier bindings 728. Original field/result lifetimes and stores restored.
// Round 415: activity/decay/both/clock observations 723/715/702/702; activity-clock/decay-clock/all
// 724/714/703; complete settings receiver 715; complete duration helper/both plus melee 702/702;
// both activity result accumulators alone/with direct inputs 723/709; two real function-scope
// requests with direct decay/decay-clock recover frame 0x74 at 2813/2812 bytes, scores 778/777.
// Original body restored.
// Round 433: Repeated unit/player/both absolute slots at getter inputs, shared/separate requests;
// both slots with direct decay and either request extent; late unit-slot acquisition and native
// unsigned word slot domains; fast 764/769/825/827/871/923/792/856/765/745/745/827.
// Original body and existing helper restored.
// Round 47: retail fills two 0x20-byte requests (types 0x1b and 0x16 at +0x44/+0x64) where
// ours reuses one, and retail calls 0x151b80 at both sites and 0xccd20 out of line, where ours
// expands the first 0x151b80 (constant false) and 0xccd20 (retail expands 0xccd20 at its other
// two callers; its callee 0xb8540 is a stub here). Block-scoped requests 804 (frame 0x6c, 2842
// bytes, not packed); two function-scope requests 804; the lunge cooldown through the file's
// game_seconds_to_ticks_round 701; that with two requests 804; the 0x80 test nested 701.
// Round 239: complementary readiness/admission/lunge ownership, seven nonempty
// subsets and the complete byte graph, all eight 701. Original producers, request
// storage, fields, call tuples and complete body restored; frame remains 0x4c.
// Round 244: complete native action/button lvalues and readonly unit receiver,
// seven subsets all 701; complete graph with candidate addresses at each call
// 708. Original reference carriers, candidate, receiver and complete body restored.
// Round 50 (lane 1, fast): noinline on this file's declarations of 0x151b80/0xccd20 701 (ignored under
// LTCG; BLOCKED-BY 0x151b80 and 0xccd20 expansion). Retail tests seat bit 11 and definition bits 12 and 3
// as `shr reg,n; test reg8,1` and builds both activity bools branch-free (`|` of bits 28,0 and
// 26,17,16,5,4,0 gives its exact shr/or chains); scored (difflib aligned, base 708): bit 11 707 (705),
// bit 12 704 (707), bit 3 707 (684), all three 720 (686), activity bools with `|` 719 (596), all 739
// (575). Positional scoring rejects them while the early expansion shifts the listing; retail's
// branch-free `ticks < 0 ? 0 : ticks` (sets/dec/and) and `cmovne` are further leads.
// Round 53 (not kept, a positional rise; aligned counts from a difflib alignment, base 708): applied together, a typed
// input struct, the candidate address at each call, block-scoped player pointers with bitfield flags, 0x1502e0's view
// entry form and two function-scope requests give retail's frame 0x74 and prologue, first difference +0x81. With retail's
// branch-free activity bytes, seat test on the fields, NONE-initialised target: aligned 374 (648 at 2713 bytes). The split
// lookup in the weapon helper (`unit = get; slot = *(get + 0x212 + hand)`) gives retail's pool-data reloads: aligned 102.
// 0x10f690(unit, NULL) for the animation time inlines; two lunge flags and per-arm staged `allowed`: aligned 90, 705 at
// 2764 bytes (24 over retail, so the listing stays shifted). Blockers: the first 0x151b80 expands (retail calls it; a constant local
// at the call keeps it out, about 110 bytes, a reverted form; without it 844 at 2874 bytes): BLOCKED-BY 0x151b80 (unmatched,
// another lane's file). 0xccd20 expands, +32 bytes: pragma 737, a real 0xb8540 (diagnostic) 686, local argument 686, nested
// test 686. Mask 0xfffd needs ESI where the candidate address takes it: named mask 705, const mask 705, nested test 705,
// array or byte-array candidate 705, reference, pointer and plain word forms 705. Weapon helper through 0xcbd50 705 (aligned
// 185, loads merge); 0xcd660 718 (stays out of line); named data read at the top 705; forty-eight dead reads 705.
// Round 49 (m3 lane 15, fast): the lunge set by `if (distance > 0.81f) lunge = true;` 704 (2733 bytes; retail's
// `mov bl, 1` with no clearing arm, but the listing shifts); the offsets declared x, y, z 701 (same code); both 704;
// that with the sum written x, y, z 704 (same code: ours still subtracts x first, retail z first); the offset through
// the existing vector3d_from_points3d and length_sq3f 704.
// Permuter, 30 minutes (11-06): 686 only with the player and object getters written out, a volatile, and call
// arguments swapped (player_current_weapon, function_e68c0). Not kept.
// Round 78 (m3 lane 1, fast; control 701): the 0x80 site's call result named 701; its clear as `actions &= ~0x80`
// 701; its test on the input byte 701; `allowed` declared before `lunge` 701; `progress < 1.0f` 701;
// re-measured: the 0x80 test nested 701, the candidate address at each call 708 (2742 bytes).
// Round 70 (m3 lane 13, fast): both weapon-view clears through the existing 0x1520f0 (retail inlines it at both) 812
// (2626 bytes: our LTCG keeps 0x1520f0 a call and still expands the first 0x151b80); with 0x1520f0's volatile dropped 812
// (0x1520f0 then 13); only the 0x80 site's clear through it 770; the 0x80 site as a result chain 701; the six player flag
// sets as byte stores at +2 719 (2746 bytes).
// MiniMax C (11-09): score 701 (was 701): the frame is still 0x4c against retail's 0x74 (retail keeps
// two separate request homes and calls 0x151b80 and 0xccd20 out of line, ours has one request home
// and LTCG expands those calls). Untouched this round.
// MiniMax R (11-10): no new form, no lower score (701): our link-time inlining still expands the two callees
// that retail calls, and the frame is 0x4c against retail's 0x74.
// Round 71 (m3 lane 15, fast; control 701): the animation progress through the existing 0x10f690(unit, NULL) 704
// (2743 bytes; it inlines, both blocker calls still expand); re-measured on the current body: the 0xccd20 site as
// two nested tests 701 (still expands; round 53's 686 was on its own base); the six player flag sets through the file's player bitfield view 701 (same code). Retail evaluates the primary weapon
// twice after the lunge block (a test, then a fresh unit lookup for the definition bit): that form 734 (2767 bytes;
// register-masked aligned 267 -> 240); the primary-hand reads through the existing header getter
// unit_get_current_weapon 708 (2726; masked 261); both 713 (2752; masked 231, the closest structure so far). Retail
// reloads the header data and the unit for every weapon read (two in a row at the target latch); ours shares one
// lookup. The two expansions retail does not have still decide the frame and length: BLOCKED-BY 0x151b80 (Avoid file)
// and 0xccd20 (contributor).
// MiniMax G (11-13): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, and
// this build inlines 0xccd20 and the first 0x151b80 call where retail calls them; those callees' inline
// eligibility is fixed in other files, so the body stands.
// Round 101 (m3 lane 1, fast; control 701): 0x151b80's only caller is this function, and retail passes constants at
// both calls (`xor cl, cl`, `mov cl, 1`). Diagnostic `inline_depth(0)` around the 0x80 site (reverted): the first
// 0x151b80 stays a call, 775 at 2636 bytes; 0xccd20 still expands and the second 0x151b80 stays a call (so not a
// simple per-caller inline budget); without the expansion our own code is 104 bytes short of retail's. Activity tail:
// `idle = (short)(ticks < 0 ? 0 : ticks)` 701; with `if (first_activity) idle = (short)(idle > first ? first : idle)`
// 700 (retail's exact `mov ecx, 0; sets cl; dec ecx; and ecx, edi` and `cmp; cmovg`; gain 1, not kept); the clamp
// alone 702 (2741 bytes); both with the activity bools as `|` of `(bool)((activity >> n) & 1)` 714 (2743 bytes;
// retail's exact shr/or chains, but first_activity spills and the buttons word takes EBX where retail has ESI); the
// `|` bools alone 719 (round 50's form re-measured).
// MiniMax S (11-15): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, and this build
// still inlines 0xccd20 and the first 0x151b80 call where retail calls them; both callees live in other files. The
// activity tail spelled as a clamp gives 700 (retail's exact compare and cmovg, a gain of one), the clamp alone gives
// 702 at 2741 bytes, and the activity words as `|` of shifted bools give 714 at 2743 bytes, so none of them is kept.
// Earlier at 701 (was 701): unchanged that round: the frame is still 0x4c against retail's 0x74, and this build inlines
// 0xccd20 and the first 0x151b80 call where retail calls them.
// MiniMax E (11-17): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74; the permuter's best variant (700) used a flag set by one test and read by the next, a comparison written as `!= 0` and an argument swap, all ruled out.
// Earlier at 701 (was 701): unchanged that round: the frame is 0x4c against retail's 0x74, and 0xccd20 and the first
// 0x151b80 call are still expanded here where retail calls them; both callees live in other files.
// MiniMax I (11-17): no new form, no lower score (701): the frame is still 0x4c against retail's 0x74, and this
// build still expands 0xccd20 and the first 0x151b80 call where retail calls them; both callees live in other files.
// M3 lane 4 r215 (fast, control 701; aligned/masked = difflib-aligned exact/register-masked counts, control 450/166): BLOCKED-BY
// 0x151b80 (unmatched, 17; its file is another lane's this round). Retail passes constants at both 0x151b80 calls (`xor cl, cl`,
// `mov cl, 1`) and expands neither; ours expands the first. Diagnostic, not kept (a local holding a constant): the first call's
// false through a named bool with each request declared in its own block gives 676 at 2735 B, frame 0x6c (retail 0x74), aligned
// 421, masked 151, and exactly retail's 33 calls; what is left there: the candidate `input + 0x28` held in ESI where retail
// recomputes it at each call and keeps the 0xfffd mask in ESI, EBX pushed late, the scaled unit index not kept in EBX.
// A noinline redeclaration of 0x151b80/0xccd20 in this file changes nothing (701: LTCG ignores it). Trials: each request
// in its own block 804 (2842 B; listed); with the 0x80 test as its own block around the `||` 804 (still expanded); with the
// candidate written as `input + 0x28` at each of its four uses 810; the 0x80 block's `a || b` in a named bool 701 (same
// code, still expanded), with the block requests 804.
// M3 lane 5 r211 (fast with 0x151b80, 0x151aa0, 0x151940; control 701). Lead for the flag decision (diagnostic, not kept):
// 0x151b80's file built /Ob1 keeps both 0x151b80 calls out of line, and 0xccd20 then stays a call too (our 33 calls are
// retail's 33): 775 at 2636 B; with each request in its own block 676 (2735 B, frame 0x6c), with the candidate written
// as `input + 0x28` at each call as well 698 (2742 B). 0x151b80 itself differs from retail only by an ESI/EDI swap, so
// its own form is not what keeps retail from expanding it. Source trials on main: the `0x151aa0 || 0x151b80` pair
// through a forceinline wrapper taking `primary` 701 (same code: the constant still reaches the inliner); the six flag
// sets through the file's SET_FLAG(..., true) 701 (same code); only the 0x16 request in its own block 804 (2842 B); the
// flag sets through the `player` pointer fetched at entry 807 (2643 B).
// M3 lane 11 r124 (fast, control 701): the last request site (zero the request, type 0x16, send) is the existing no-argument
// request function 0xe68c0 written out, and retail's second request home (+0x64) is that function's own local expanded here; the
// function already calls 0xe68c0 at three other places. `function_e68c0(0x16, unit_index)` there 727 at 2696 B (frame 0x4c): this
// build keeps it a call where retail expands it, BLOCKED-BY 0xe68c0 (a contributor's /Ob1 file, a build-flag question, with
// 0x151b80 and 0xccd20 as before). With that call: the 0x1b request declared in its own block 727 (same code); the decay read
// from the settings at each use 735 (2703 B, frame 0x54: eight more bytes, so retail's 0x74 is this frame plus the expanded
// request); the tick scale read at each use as well 736 (2702 B). Diagnostic, reverted at once: a file-local inline copy of 0xe68c0
// at the last site 804 at 2842 B, frame 0x6c, the same instructions as two function-scope requests (the listed 804), and the first
// 0x151b80 call is still expanded, so that expansion does not follow from the caller's size.
// M3 lane 1 r133 (fast with 0x151b80, 0x151aa0, 0x151940, 0x14f2e0, 0x14e970; control 701; aligned = difflib count of equal
// rows with registers masked, 552 at the control). Retail evidence at the six flag sets: `or byte ptr [eax + edi + 2], N`
// is followed by `add eax, edi` (the player pointer formed, unused at the four 0x10 sets), and at the two 0x20 sets the
// expanded 0x1520f0 body reads the user index through that pointer (`mov ax, [eax + 0x28]`) with no second load of the
// pool's data. Ours forms a dead `lea eax, [.. + edi + 2]` and reloads the data for the view clear. Not kept (no gain in
// the count while the frame and the expansions stand): each flag set through a named player pointer in its own block
// (`s_player *flagged = player_get(player_index); flagged->flags_word |= N;`) 702 (2732 B; retail's `or`/`add` pairs at
// the four 0x10 sets; aligned 552); that with the view-clear helper taking the pointer at the 0x20 sets 701 (2720 B: no
// reload, as retail, but the view lookup then reads +0xa2 ahead of forming the view address as 0x1520f0 itself does;
// aligned 531); that with the candidate written `input + 0x28` at each call 705 (2722 B, aligned 556, the closest
// opening so far); the function-scope `player` reassigned at each set 725 (2746 B); the candidate at each call alone
// 708 (2742 B, re-measure, aligned 554). With those forms ours is 18 to 20 bytes short of retail, so the present equal
// length hides that many bytes owed to the blockers (0x151b80 and 0xccd20 expanded here, 0xe68c0 not). Left in the
// opening on the 705 form: retail keeps the unit's scaled index in EBX (pushed at entry, stored to its own home) and the
// 0xfffd mask in ESI; ours keeps the mask in EBX. BLOCKED-BY 0x151b80, 0xccd20 and 0xe68c0 as before.
// M3 lane 2 r117 (fast with 0x151b80, 0x151aa0, 0x151940, 0x14f2e0, 0x14e970; control 701, aligned 708,
// register-masked 270): `idle = rest = 0;` in the negative arm 701 (same code); one function-scope `weapon` for the
// 0x60 block and the read after it 701 (same code); the parent and the seat tested on the fields with both locals read
// inside the block 701 (aligned 694); the +0x214 read of the two-slot arm through `current` 703 (2736 B); the latch's
// node stored ahead of its target 702 (2741 B). `inline` on 0xe4050's definition (diagnostic, full check) leaves this
// function unchanged. BLOCKED-BY 0x151b80, 0xccd20 and 0xe68c0 as before.
// M3 lane 6 r218 (fast with 0x151b80, 0x151aa0, 0x151940, 0x14f2e0, 0x14e970; control 703 at 2742 B, 34 calls against
// retail's 33). The link-time inliner compares a callee's size with a limit that follows how often it estimates the call
// site runs, and a test in front of a site lowers that estimate even when the test itself folds away (0xd6c80 in round
// 218's report). Diagnostics on that, none kept (a test that repeats the one before it, and the function does not match):
// `(actions & 0x80) && (actions & 0x80) &&` at the 0x80 site 775 at 2636 B with retail's 33 calls (the first 0x151b80 and
// 0xccd20 both stay calls: the state earlier rounds reached only with the callee's file flags or a pragma); two repeats
// 775 (same code); `if (buttons & 0x10)` again inside the 0x10 block 720 (2714 B, 34 calls: 0xccd20 a call, the first
// 0x151b80 still expanded); both 858 (2573 B, 33 calls); the 0x80 repeat with each request declared in its own block 676
// (2735 B, frame 0x6c: round 215's lead without a constant-holding local); that with the candidate written `input +
// 0x28` at each call 698 (2742 B); the 0x80 repeat with the last request through the existing 0xe68c0 819 (2592 B). So
// both wrong expansions follow from the 0x80 site's estimate; what retail's source has in front of that site is not
// known. On the 676 form: the six flag sets through a named player pointer in its own block 726 (2713 B), with the
// candidate at each call as well 683 (2730 B); the 0x10 block reading the unit through a fresh lookup 677 (2736 B); the
// parent and seat read through fresh lookups 696 (2732 B); both 688 (2740 B, retail's length). BLOCKED-BY 0xe68c0
// (expanded at the last site in retail) as before.
// M3 lane 4 r244 (h2m fast; control 703; body unchanged). Inline-cost reading (one-object link-time build of this file with
// the objects of 0x151b80, 0xccd20 and 0xe68c0, threshold search; the build uses 81): 0xe68c0 is never expanded, even at 400,
// because its file is built /Ob1 (a contributor file), so retail's expansion of it at the last site (its second request home,
// frame 0x74) cannot happen in this build: BLOCKED-BY 0xe68c0's file flags. The first 0x151b80 site expands from 56 (the
// second from 100) and 0xccd20 from 64; there the 0x80 test nested or repeated changes neither at 81. Trials: the 0x80 site
// as `if (actions & 0x80) { bool dropped = ... || ...; if (dropped) ... }` 703; the 0xccd20 site nested under
// `if (buttons & 0x10)` 703; both 703 (34 calls still); the last request through the existing 0xe68c0 725 (2698 B, a call).
// M3 lane 16 r176 (H2M_FAST with 0x151b80, 0x151aa0, 0x151940, 0x14f2e0 and 0x14e970, unchanged each run; control 703):
// the attack target as `long target = NONE; if (function_bae20(input[+0x30], 3)) target = input[+0x30];` 699 (2740 B:
// retail's `or edi, -1; call; test eax, eax; cmovne edi, esi`, a gain of four, under the bar), with the input word in a
// named local 699, as one conditional initialiser 707 (2746 B), with the activity clamp and `cmovg` forms of round 101
// 699; the lunge count as `(short)(lunge + 1)` 699 (2740 B), with the target form 700; `1.0f > progress` written
// `progress < 1.0f` 703; the lunge distance summed x, y, z 703; the first 4-bit clear as a word mask 704. Still
// BLOCKED-BY 0xe68c0 (its /Ob1 file keeps the last request out of line), 0x151b80 and 0xccd20.
// M3 lane 8 r228 (H2M_FAST with 0x151b80 (5), 0x151aa0 (43), 0x151940, 0x14f2e0 and 0x14e970; control 703): the
// 0x212/0x213 slot test through the entry `unit` pointer 702 (2736 B); `player` and `unit` initialised at their
// declarations 703 (same code); the idle block's parent test on `parent_index` 704 (2744 B); the +0x238 object named
// once for its test and the 0x151ea0 argument 703 (same code); the activity tests on `buttons` with no copy 721
// (2714 B). Still BLOCKED-BY 0xe68c0's file flags, 0x151b80 and 0xccd20.
// M3 lane 11 r161 (H2M_FAST with 0x151b80 (5), 0x151aa0 (43), 0x151940, 0x14f2e0 and 0x14e970; control 703): the
// target candidate formed at each of its four calls (retail re-forms the lea at each) 710 (2744 B); the idle decay read
// from the settings at each use 717 (2749 B); the tick scale read at each use 702 (2741 B, under the bar); no `actions`
// reference 703; the three target-latch references dropped for the player fields 703 (both the same code). Still
// BLOCKED-BY 0xe68c0's file flags, 0x151b80 and 0xccd20.
// M3 lane 15 r142 (H2M_FAST with 0x151b80, 0x151aa0, 0x151940, 0x14f2e0 and 0x14e970; control 703; 722 rows against
// retail's 714, every row after the 0x80 site shifted, aligned exact/register-masked 452/170): the 0x80 test as
// `(signed char)input[0x1c] < 0` 703; the 0x60 block's weapon looked up after its two flags 703 (both the same code);
// the last two weapon lookups in the other order 709 (2747 B); `idle = 0; rest = 0;` as two statements 703; the attack
// target preset NONE and set from the input on the 0xbae20 test 699 (2740 B; lane 16's form, a gain of four). Still
// BLOCKED-BY 0xe68c0's file flags, 0x151b80 and 0xccd20.
// M3 lane 6 r242 (H2M_FAST with 0x151b80 (5), 0x151aa0 (43), 0x151940, 0x14f2e0 and 0x14e970; control 703, aligned 451, 170
// with registers and stack offsets masked, 34 calls against retail's 33; body unchanged). Looking for a natural statement shape
// that gives the 0x80 site the one extra estimate level the repeated-test lead needs: the two `actions & 2` requests as two
// top-level `if ((actions & 2) && f())` statements 703; the `actions & 4` request nested 703; the 0x80 site nested (`if (actions
// & 0x80) { if (f() || g()) ... }`) 703; all three 703; the 0x80 site as `bool dropped = f(); if (!dropped) dropped = g(); if
// (dropped) ...` 703 (all the same code, 34 calls: the first 0x151b80 call and 0xccd20 still expand). Still BLOCKED-BY
// 0xe68c0's file flags, 0x151b80 and 0xccd20.
// M3 lane 11 r167 (fast screens with 0x151b80, 0x151aa0, 0x151940, 0x14f2e0 and 0x14e970; control 703 at 2742 B, 34 calls;
// difflib-aligned exact/register-masked counts 708/268 at the control). The equal length is a coincidence: a frame past
// 0x7f turns the stack offsets into 4-byte displacements (the 0x16 request in its own block re-measured 806 at 2844 B,
// the same 34 calls, frame 0x6c), so retail's 2740 B are its 0x74 frame without the two expansions. 0xccd20 is still
// expanded in round 218's 775 form (33 calls there only because its body's own call replaces it). Diagnostic, restored
// at once: the last site as `function_e68c0(0x16, unit_index)` with that function's file built without /Ob1 806 at
// 2844 B: it then expands at the last site only (its own request home) and stays a call at the three seat and ready
// sites, as in retail, while 0x151b80 and 0xccd20 still expand (so their expansion is not an inline budget that retail's
// own expansions use up). Trials: the 0x60 block entered on `(buttons & 0x20) || (buttons & 0x40)` 711 at 2748 B
// (retail's `mov edi, edx; and edi, 0x20; jne; test dl, 0x40` exactly; aligned 695/255); that with `dword melee =
// buttons & 0x20` for the entry and the else arm 711 (719/253); player_current_weapon's result preset to NONE and set
// under `slot != NONE` 708 at 2726 B (the same code as the header getter form); the attack target preset NONE with the
// lunge count as `(short)(lunge + 1)` 700 (a gain of 3); both with the two-test entry 707 at 2746 B (masked 247). Leads
// (they need the repeated 0x80 test, kept only with a match): each request in its own block and the decay read at each
// use 710 at 2702 B, frame 0x74, 33 calls (masked 242); with the two-test entry and the target and lunge forms as well
// 691 at 2742 B, frame 0x6c (masked 214). A plain `inline` wrapper for the 0x151aa0/0x151b80 pair taking the flag 703
// (the same code). Still BLOCKED-BY 0xe68c0's file flags, 0x151b80 and 0xccd20.
// M3 lane 7 r234 (fast screen with 0x151b80 (5), 0x151aa0 (43), 0x151940, 0x14f2e0 and 0x14e970; control 703). Kept
// (703, no rise): the seat block read through object_tag_definitions.h's typed unit definition
// (`definition->unit.seats.address`, the same code) and the movement test's length through unknown_11cc90.h's
// magnitude2d on the input's throttle pair in place of the hand-written square root (two loads reordered, same
// count). Forms: the idle clamp's `first + second` named once as `long limit` inside an else block 700 (2740 B, a
// gain of three, under the bar), declared after `second` 715 (2733 B); the else-block limit with lane 16's target
// preset 701, with the `(short)(lunge + 1)` count 701 (2736 B), with both 702 (2734 B). Still BLOCKED-BY 0xe68c0's
// file flags, 0x151b80 and 0xccd20.
// M3 lane 3 r317 (H2M_FAST with 0x151b80, 0x151aa0 and 0x14d3a0; control 703). The frame packing (a diagnostic print of
// the back end's slot assignment): our packer puts the two idle-block bools, the angle and the four rounding inputs
// into the dead homes of player_index and input, where retail gives no object an argument home (its seven 4-byte cells,
// the two position vectors and both requests make exactly 0x74). Forms: the 0x80 pair through a static forceinline
// wrapper taking the flag 703 (the same code, like r167's plain inline one); one read of a parameter through its own
// address (input, player_index, unit_index, all three) 703 each (the same code: the address folds before the homes are
// packed). Diagnostic, restored: the lunge cooldown's fld/fistp written in the body 703 (the same code, so the inline
// asm does not stop the home packing).
// Still BLOCKED-BY 0xb8540 (a stub under the expanded 0xccd20), 0x151b80 and 0xe68c0's file flags.
// M3 lane 8 r246 (fast screen with 0x151b80, 0x151aa0, 0x151940 and 0x14e970, unchanged each run; control 703): the
// latch's expiry product written rate first 703; the two angle tests in the other order 703 (both the same code); the
// activity decay as `if (ticks < 0) ticks = 0; idle = (short)ticks;` 701 (2740 B, retail's length; a gain of two, under
// the bar); both activity masks tested on the buttons with no `activity` copy 721 (2714 B); the two later weapon
// lookups in block locals of their own 703 (the same code). Body unchanged; still BLOCKED-BY 0x151b80, 0xccd20 and
// 0xe68c0's file flags.
// A typed melee request, a typed grenade request or both, cleared with memset, scored 806 each (0x6c
// frame). The melee aggregate initialized with its type scored 800, with all fields 802. The grenade
// aggregate with its type scored 800 and both aggregates 797 (2838 bytes). Typed melee with the argument-free
// throw helper scored 725 (0x4c frame, 2698 bytes). The separate request homes still leave 8 bytes missing.
// M3 lane 12 r209 (H2M_FAST with 0x151b80 (5) and 0x151aa0 (43), unchanged each run; control 703, difflib-aligned
// 449, register-masked 186). Forms read from retail's later blocks: the last `else` reset as `idle = 0; rest = 0;`
// (retail stores +0x17c first) 703; the armed-weapon bool started false and set from 0x101340's result under `weapon
// != NONE` (retail's `mov byte [esp+0x12], 0`, then the result byte stored) 703; that with `moving` started false and
// set under the three tests 703; the two slot tests on `*(signed char *)(current + 0x212) != NONE` (retail compares
// each byte with an immediate, ours shares 0xff in DL) 701 (2743 B); the tick scale converted at each of its two uses
// with the bool, moving and reset forms 702 (2741 B); all five 700 (2742 B, masked 178); slot tests with the bool 701.
// Still BLOCKED-BY 0x151b80 (a file another lane holds this round), 0xccd20 and 0xe68c0's file flags.
// M3 lane 12 r211 (H2M_FAST with 0x151b80 (5), 0x151aa0 (43), 0x151940 and 0x14e970, unchanged each run; control 703):
// the unit fetched just ahead of the parent read 725 (2728 B); the second `actions & 2` request as an `else if` 717
// (2727 B); the lunge distance through the existing vector3d_from_points3d and length_sq3f 703 (2742 B, but the x and z
// difference loads trade places; retail computes z first as this body does); the clamp storing rest before idle in its
// upper arm 703 (same code), in both arms 704 (2735 B). Still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane 13 r181 (fast with 0x151b80 (5), 0x151aa0 (43), 0x151940 and 0x14e970, unchanged each run; control 703): the
// earlier rounds' small single gains measured together, to see whether they add up: the attack target preset NONE with
// the lunge count as `(short)(lunge + 1)` 700 (2740 B); with the activity decay as `if (ticks < 0) ticks = 0;` as well
// 702 (2732 B); with the idle clamp's `long limit = first + second` too 705 (2729 B); the decay and lunge forms alone 702;
// the decay and clamp forms 704. They do not add up (each moves the length). Still BLOCKED-BY 0xccd20, 0xe68c0's file
// flags and 0x151b80.
// M3 lane 14 r183 (fast screen with 0x151b80 (5), 0x151aa0 (43), 0x151940 and 0x14e970, unchanged each run; control 703):
// the armed-weapon bool given a plain name 703; the lunge offset as one local vector, k, j, i 703; idle and rest as the
// two shorts behind one pointer 703; the three target references declared in reverse 703; the unit pointer declared
// ahead of the player pointer 703 (the same code each). Still BLOCKED-BY 0xccd20 (its site is expanded one level
// deeper than retail's), 0xe68c0's file flags and 0x151b80 (its constant-argument call expands).
// M3 lane 6 r273 (H2M_FAST; control 703 at 2742 B, frame 0x4c against retail's 0x74): the lunge distance named and
// compared 703; the seat index read ahead of the parent index 703 (the same code each); the last request cleared by
// value-initialising it in place of the memset 824 (2859 B); the two state-2 button tests each with their own state
// test 719 (2756 B); the attack target as one conditional initialiser on the input word read twice 707 (2746 B). Still
// BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80 (the frame difference comes from their expansions).
// M3 lane 1 r199 (H2M_FAST with 0x14e970, MATCH each run; control 703): the candidate pointer written out as
// `input + 0x28` at its four calls (no local) 710 (2744 B); the player and unit pointers initialised at their
// declarations 703; the candidate pointer declared const 703 (same code each); the unit fetched ahead of the player 713
// (2743 B); the unit fetched after the candidate pointer is formed 703 (same code). Body unchanged; still BLOCKED-BY
// 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane 3 r347 (H2M_FAST with 0x14e970 and 0x151940, MATCH each run; control 703 at 2742 B, frame 0x4c): the target
// candidate bound by a reference and passed by its address 703; the action and button references formed ahead of the
// player and unit lookups 703; the first `actions & 4` test with the 0x151c10 call nested under it 703; the target
// latch's expiry test nested under `target != NONE` 703 (the same code each); the animation-progress test as `ready =
// progress >= 1.0f` 705 (2734 B). 0xb8540 is still a stub because writing it lets the link enter the object code's
// call cycle there (its own file's note), so the expanded 0xccd20 keeps calling a stub. Body unchanged; still
// BLOCKED-BY 0xccd20, 0xe68c0's file flags, 0x151b80 and 0xb8540.
// M3 lane 3 r349 (H2M_FAST; control 703 at 2742 B). Diagnostic, restored at once: the 0xb8540 draft enabled with its stub
// removed (a full-link plain check) 703: 0xccd20 is still expanded here, now calling the real 0xb8540, so the stub is not
// what lets this site expand it. Forms: the 0x80 pair as `bool dropped = function_151aa0(...); if (!dropped) dropped =
// function_151b80(...); if (dropped)` inside an `actions & 0x80` block 703; the 0x80 test as its own `if` around the pair
// 703; the 0x10 site's held object named once (`long held`) inside an `if (buttons & 0x10)` block 703 (the same code
// each); the held-object test ahead of the button test 707 (2746 B); the three `actions &= 0xfffd` as `actions &= ~2`
// 703; the weapon block's first test on the byte, `input[0x1c] & 4`, 703 (the same code each). Body unchanged; still
// BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane 1 r205 (fast with 0x151b80 (5), 0x151aa0 (43), 0x151940 and 0x14e970, unchanged each run; control 703 at 2742 B,
// aligned 707 rows). The frame, read from the packer's slot list: locals are packed size first, then by reference
// count, each joining the newest slot it does not overlap, and the three argument homes are tried first; when that
// first attempt still leaves 0x70 bytes or more of frame, the packing is done again with no argument home used. Retail
// is that second case: its bytes at +0x12/+0x13, six cells, two vectors and two requests are exactly our objects packed
// without the homes (cell +0x20 = the lunge value and the first rounding's result, +0x24 = the lunge result, both
// rounding inputs, the angle and the decay result, +0x28 = the second rounding's result and the decay input), except
// that retail's unit pointer (10 references) sits below the player pointer (9; ours 13 and 10). Ours packs the two idle
// bools and five rounding cells into the homes of player_index and input and stops at 0x4c; with a second request it
// stops at 0x6c, four bytes under the 0x70 that would redo it. Forms: the last request in a local of its own 806 (2844 B,
// frame 0x6c, a re-measure as the base for the rest); that with the first request block-scoped 806 (the same code);
// with the decay read at each use 780 (2815 B, frame 0x74 with retail's cells exactly but for the player and unit pair:
// the first rounding's result takes EBP there and the input is reloaded from its home late, so that home is busy in
// the first attempt; retail keeps the input in EBP and the decay in XMM2 to the end, so this is not retail's cause); one
// function-scope bool for the lunge and the armed-weapon flags 703 (the same code: the two ranges are renamed apart),
// with the second request 806; a second lunge flag set with the first and read after the request call 708 (2747 B, it
// takes a register), with the second request 820 (2858 B, frame 0x6c). Diagnostics (not source, reverted): that second
// flag volatile 820, frame 0x6c (its byte joins the input's home and is dead before the lunge value is formed, so the
// homes still hold everything: retail's stack byte for the lunge flag, stored at both definitions and read after the
// request call, is not what fills the frame); both parameters read once more at the end through volatile views 823
// (2861 B, frame 0x78: no home is free, but the reads add a cell). Open: which retail object keeps a home busy in the
// first attempt (one more four-byte cell is all it takes once the second request exists). Still BLOCKED-BY 0xccd20,
// 0xe68c0's file flags and 0x151b80.
// M3 lane 13 r195 (fast screen with 0x14e970 and 0x151940 MATCH, 0x151b80 5 and 0x151aa0 43 unchanged, each run; control
// 703 at 2742 B, 34 calls against retail's 33). Call-site probes (extra tests on the way to one site, diagnostic only,
// reverted at once): one more test in front of the 0xccd20 call 714 (2719 B: 0xccd20 a call, the first 0x151b80 still
// expanded), two 712 (2724 B); one more test in front of the first 0x151b80 call 789 (2641 B: retail's 33 calls, 0x151b80
// and 0xccd20 both calls), two 783 (2646 B). So each site sits exactly one halving above the level at which it stays a
// call, and retail's code at both shows no further test (0x80: `test al, al; jns`, the 0x151aa0 call, `test al, al;
// jne`, the 0x151b80 call; 0x10: `test byte ptr [ebp], 0x10`, the +0x238 compare, the two calls). The 0x80 pair written
// four other ways is the same code with the same 34 calls (703 each): through a forced-inline helper returning `a ||
// b`, through one returning early on the first call, as a conditional expression, and as `!(!a && !b)`. 0x151b80 in its
// one-read form (17 there, retail's code but for ESI/EDI) leaves the first call expanded here: 701 at 2740 B, so that
// expansion does not follow from 0x151b80's own form. Still BLOCKED-BY 0xe68c0's file flags (retail expands it at the
// last request), 0x151b80 and 0xccd20 (what cools the 0x80 site in retail's source is not known). Body unchanged.
// Lane AO r12 (fast with 0x151c10, 0x151c90, 0x151940, 0x151aa0, 0x151b80 and 0xccd20; 0x151b80 5 and 0x151aa0 43 as
// at baseline; control 703; body unchanged): the 0x80 test written as an outer `if` around the 0x151aa0 / 0x151b80
// condition 703 (0x151b80 stays expanded: one more written level does not cool its first call site); the 0xccd20 site
// under a nested `if` 703; both 703; the weapon-presence test and the 0x20 test as nested ifs 703/703 (all the same
// code); a request local in each block 806 (2844 B, frame 0x6c), with the swap test nested too 806, with the second
// request named apart 806.
// M3 lane 1 r208 (H2M_FAST with 0x151b80 (5), 0x151aa0 (43), 0x151940 and 0x14e970, unchanged each run; control 703 at
// 2742 B). Reading: after each flag-word `or` retail leaves a dead `add eax, edi` (the player record's own address) and
// at both 0x20 sites reads the user index through that same register (`mov ax, [eax + 0x28]`); ours leaves a dead `lea
// eax, [edx + edi + 2]` (the flags union's address) and fetches the record again inside the view-clearing helper. Forms:
// one record pointer per 0x20 site for the flag and the view helper (the helper taking the record) 699 (2727 B, both
// sites then retail's exactly: `or`, `add eax, edi`, the user read; a gain of four, under the bar); the helper setting
// the flag itself on one fetched record 699 (the same code); a record pointer at all six flag sites 700 (2721 B, every
// dead op retail's); SET_FLAG at every site 703 (the same code); on the 0x20-pair form the attack target preset NONE
// 700, `(short)(lunge + 1)` 700, the clamped decay 702, target and lunge 700; on the all-sites form 701/701/703/701 (they
// do not add up). Body unchanged; still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane GA r72 (12 untried fast trials with 0x151b80 (5), 0x151aa0 (43), and 0x151940/0x14e970/0x151c10/0x151c90
// MATCH throughout; control 703 at 2742/2740 B, +0x2, fr=0x4c, 34 calls, al=825, mk=394; body unchanged). CFG tests
// on 0x80: `if (actions & 0x80)` with `if/else if` setting `bool cleared` 703 (same code), `if/else if` with
// duplicated tail 765 (2794 B), nested negated ifs with `goto` 703 (same code) — all stay 34 calls (`0x151b80` and
// `0xccd20` still expand). Frame-0x74 packing tests on two block-scoped requests (solving lane 1 r205's open cell):
// `bool moving = false; if (a && b && c) moving = true;` (retail's `mov byte [esp+0x13], 0` before `atan2`) with two
// requests recovers retail's exact `fr=0x74` and prologue (`+0xf`) without spilling `decay`, cutting aligned diffs
// 825 -> 675 (`760` at 2802 B, 34 calls; +62 B from expanded `0x151b80`/`0xccd20`); two requests with `vector3f diff`
// 806 (`fr=0x6c`), `vector2f throttle` 820 (`fr=0x6c`), `short first/second` 808 (`fr=0x6c`). On main (`fr=0x4c`):
// `vector2f throttle` 717; `!function_0c7070` `ready` 713; melee `allowed` preset false with positive arms 700 (2741 B,
// -3 under bar); seat `mode == 4` `if/else if` 710 (2732 B); combining all six small clean retail gains (0x20 record
// helper + target NONE + `(short)(lunge + 1)` + `unit` signed char slots + `idle` cmovg clamp) 698 (2721 B, al=761,
// -5 under keep bar). Body unchanged; still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane GC r9 (11 compiled untried fast trials + plain confirmation with 0x151b80 (5), 0x151aa0 (43) and 8 matched
// peers MATCH throughout; control 703 at 2742/2740 B, +0x2, fr=0x4c, 34 calls, al=449, mk=169). Kept (plain confirmed
// 703 -> 693, -10, 2721/2740 B, 713/714 insns, al=416, mk=176): combining GA r72's 0x20 record helper (`player_clear_weapon_view(s_player *)`),
// `target` preset `NONE`, `(short)(lunge + 1)`, signed-char `!= NONE` weapon slots, `idle = (short)(ticks < 0 ? 0 : ticks)`,
// `if (first_activity) idle = (short)(idle > first ? first : idle)`, and melee `allowed = false` positive arms with
// `if (dist > 0.81f) lunge = true`. Other untried trials on that base: without `if (dist) lunge` / `ticks` cast 695 (`al=429`),
// with `ticks` cast only 695 (`al=417`), with `if (dist) lunge` only 698 (`al=427`), all six player record pointers 696
// (`al=420`), split `player_current_weapon` lookup 695, double weapon lookup 701, branchless `|` activity bools 703
// (`al=403, mk=161`), direct candidate pointer 698 (`mk=154`), direct target fields (no references) 695, two function-scope
// requests + `bool moving = false; if (...) moving = true;` 711 (`2780 B, +0xf, fr=0x74, al=339`). Still BLOCKED-BY 0xccd20,
// 0xe68c0's file flags and 0x151b80.
// M3 lane GD r11 (29 compiled fast trials across 3 batches with 0x151b80 (5), 0x151aa0 (43) and 5 matched peers MATCH
// throughout; control 693 at 2721/2740 B, +0x2, fr=0x4c, 34/33 calls, !! 674, al=455, mk=304; body unchanged): retail's
// three flag tests as `(bool)((... >> k) & 1)` (seat >> 11, weapon def +0x12c >> 12 and >> 3, matching retail's `shr;
// test r8, 1` verbatim) 686 (exact 2740/2740 B, !! 686, al=509, mk=301: length term only, -7 under gate); adding
// `bool moving = false; if (...) moving = true;` (matching retail's `jbe; ... mov [esp+0x13], 1`) 685 (2740 B, fr=0x50,
// !! 685, al=520, mk=295: NOT kept; length term only, `!!` lines 674 -> 685, and `moving` if-form alone regresses 695
// or ties 693 when declared at top of settings block); `{ idle = 0; rest = 0; }` on top 685/686; `moving` at top with
// three shr 686 (`+ local_85417d` if 686, `+ double field_2_3` 687); branchless `|` activity bools using `shr` + `input[0] & 1`
// alone 702 (`mk=271`, matching all 38 retail activity insns verbatim) and with `three_shr` + `local_85417d` if + double
// `field_2_3` + `rest = 0` first 718 (2734/2740 B, `mk=248`, -56 masked insns, held as a patch); double `field_2_3` alone
// 694 (`mk=301`), `local_85417d` if alone 693 (`al=451, mk=302`), `(buttons & 0x20) || (buttons & 0x40)` 694 (`mk=294`,
// with three shr 695), double `player_current_weapon` 694 (`al=452`), `lunge ? 2 : 1` with three shr 687, `rest = 0` first
// with three shr 691, 4-/5-/6-part clean retail bundles 710/725/743/758 (`mk=249`), `+ 2 requests + movif` 817 (`fr=0x74`,
// `+0x18`). Still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane 12 r234 (H2M_FAST with 0x14e970, 0x151c10, 0x151c90 and 0x151940 MATCH, 0x151b80 5 and 0x151aa0 43
// unchanged; control 693 at 2721 B, 34 calls). The call sets differ only by the expanded first 0x151b80 and 0xccd20
// (each expansion keeps its own inner calls, hence 34 against 33). Forms: the 0x80 pair as `bool dropped =
// function_151aa0(...); if (dropped || function_151b80(player_index, dropped))` inside an `actions & 0x80` block
// 835 (2605 B: the first 0x151b80 becomes a call, as for a non-constant flag); that with the two requests block-scoped
// and `bool moving = false; if (...) moving = true;` 780 (2654 B, retail's 0x74 frame and 33 calls' worth but for
// 0xccd20); with a guard in front of 0xccd20 as a diagnostic only (implied test, reverted) 803 (2634 B, 33 calls,
// 676 rows against retail's 714: retail still has the activity bits as one shift/or chain, the separate 0x20/0x40
// tests, the current weapon read twice at the 0x12c test and a second target-reset tail); the requests and moving
// flag alone 709 (2780 B); with the weapon read twice at the 0x12c test 750 (2808 B), with the dropped flag too 749
// (2685 B). Body unchanged; still BLOCKED-BY 0xccd20 (one halving short of a call here) and 0x151b80.
// M3 lane GA r79 (14 compiled untried fast trials with 0x151b80 (5), 0x151aa0 (43), and 0x151940/0x14e970/0x151c10/
// 0x151c90/0x14d3a0 MATCH throughout; control 693 at 2721/2740 B, fr=0x4c, +0x2, !! 674, al=680, mk=384, 34/33 calls;
// body unchanged): typing parameter `byte *input` as `s_player_action *input` dropping `actions`/`buttons`/`candidate`
// locals 696 (2723 B, mk=380; keeping `candidate` 693 same code; + three shr 689 at 2740 B, al=668, mk=376);
// `player_current_weapon` preset `NONE` + `if (slot != NONE)` on the 693 base 699 (2712 B, !! 671, mk=382; + three shr
// 689 at 2729 B, mk=378; + 6 player_get records 696 at 2718 B, mk=368); typed `s_player_view_14f820` in
// `player_clear_weapon_view` 693 same code (+ three shr 686 at 2740 B); typing `byte *player` as `s_player *player`
// without idle/rest/target references 700 (2710 B, !! 670, al=678, mk=377; + three shr 695 at 2727 B, al=666, mk=373);
// tail target reset with early returns 693 same code (+ three shr 686 at 2740 B); `static inline` seat animation
// progress helper 734 (2678 B, 35/33 calls, stays out of line); combined typed `s_player_action` + `player_current_weapon`
// `if` + typed view + three shr + 6 records 701 (2720 B, mk=364). Still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane 5 r298 (H2M_FAST with 0x151b80 (5), 0x151aa0 (43), 0x151940 and 0x14e970, unchanged each run; control 693 at
// 2721 B). On the three flag tests as shift-and-test (re-measured 686 at 2740 B, under the bar): the two activity bools
// as bitwise ors of single-bit shifts (retail's shift/or chains) 711 (2750 B); as bitwise ors of the two mask tests
// 714 (2715 B); the 0x60 block entered on `dword melee = buttons & 0x20; if (melee || (buttons & 0x40))` with the else
// arm on `melee` 695 (2747 B); both 726 (2760 B); the tick count converted at each of its two uses 687 (2740 B). Body
// unchanged; still BLOCKED-BY 0xccd20 (one halving short of a call), 0xe68c0's file flags and 0x151b80.
// M3 lane GA r81 (15 compiled untried fast trials across 2 batches checking 0x151b80 (5), 0x151aa0 (43) and
// 0x151940/0x151c10/0x151c90/0x14e970 all MATCH; control 693 at 2721/2740 B, fr=0x4c, +0x2, al=416, mk=174, 34/33
// calls; body unchanged): on the three retail `shr` flag tests (`686`, 2740 B): direct `(s_target_candidate *)(input +
// 0x28)` at all 4 call sites 689 (2740 B, al=342, mk=147; + no target refs 689; + early return on target age 689; +
// `rest = 0` first 694 at al=341, mk=145; + `local_85417d` if 694 at mk=144; + typed `idle`/`rest` view 698 at mk=144;
// + double `player_current_weapon` at `0x12c` 720 at al=328, mk=149); 6 `s_player *record` flag sites 692 (2727 B,
// al=339; + direct candidate 697 at mk=142; + `local_85417d` if + `rest = 0` + 2-use `field_2_3` 703 at al=327, mk=134;
// + full retail bundle on `fr=0x4c` 737 at 2776 B, mk=130, and on clean `fr=0x74` 786 at 2830 B, +0x18, mk=129);
// typed `users[4]` view struct in `player_clear_weapon_view` + `three_shr` 686 (2740 B, under bar). Diagnostic leads
// with `dropped || function_151b80(player_index, dropped)` keeping `0x151b80` out of line (`fr=0x74`, 33 calls, NOT
// kept: reuses `dropped` as `primary` arg): core retail (`three_shr` + direct candidate + double weapon + activity
// shift/or) 670 (2727 B, +0x5a, al=252, mk=100); full retail bundle (+ 6 records + melee `0x20||0x40` + `lunge ? 2 : 1`
// + `local_85417d` if + `rest = 0` + 2-use `field_2_3`) 686 (2722 B, +0x81, al=263, mk=83, 713/714 insns). Still
// BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// w5g r1328 (fast with 0x151b80 5, 0x151aa0 43, and 0x14d3a0, 0x14e970, 0x151940, 0x151c10 and 0x151c90 MATCH
// throughout; control 693 at 2721 B): adopted GD r11's three flag tests as `(bool)((x >> k) & 1)`, retail's `shr; test
// r8, 1` at 0x14faa0 (seat >> 11), 0x14fe49 (+0x12c >> 12) and 0x14ff16 (+0x12c >> 3), 686 at retail's 2740 B; the same
// tests without the `(bool)` 693, as on main. Tried on it: the idle/rest clears in retail's store order (`rest = 0`
// then `idle = x` in both arms of the `remaining` test, one shared idle store, retail 0x150079-0x15009f) 691 at 2731 B;
// one arm alone, or `else { idle = 0; rest = 0; }`, 686 (same code). The score mass is the frame (0x4c, retail 0x74),
// `ebx` kept as retail's unit offset, and the expanded first 0x151b80 / 0xccd20 (719 rows against retail's 714), which
// shift every later pairing.
// M3 lane 3 r362 (fast screen with 0x151b80 (5), 0x151aa0 (43) and 0xccd20; control 686). What heats the first 0x151b80
// site is its literal `false` argument: the same call with the argument passed through a bool local (match-only: a
// local that only holds a constant) stays a call, and 0xccd20 with it, giving retail's 33 calls in retail's order:
// 816 (2621 B, frame 0x4c); the 0x151aa0 argument through the local as well 816 (same code). On that diagnostic: a
// request local in each request block 705 (2732 B, frame 0x6c against 0x74); plus the candidate written out at each
// call (retail forms `lea ecx, [ebp+0x28]` at every call) 672 (2730 B). Without the diagnostic: the request locals 784
// (2840 B), with the written-out candidate 791 (2842 B). Lead: find the retail spelling that passes the 0x151b80 flag
// as a non-literal. Body unchanged.
// M3 lane GC r19 (18 compiled untried fast trials across 2 batches with 0x151b80 (5), 0x151aa0 (43) and 8 matched
// peers 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690 and 0xcbd50 all MATCH; control 686 at
// 2740/2740 B, +0x2, fr=0x4c, 34/33 calls, 719/714 insns, al=413, mk=176; body unchanged): on the 686 base, loading
// victim inside `if (*(real *)(unit + 0x1e4) >= 1.0f)` (or short-circuiting `*(long *)(unit + 0x1c8)` inside `&&`)
// reaches 683 (2740 B, -3 under keep bar) and fixes lane 1 r205's unit/player slot swap (unit below player, matching
// retail's +0x14/+0x18/+0x1c order; confirmed on the diagnostic fr=0x74 / 33-call `dropped || function_151b80` lead at
// 762, 2671 B, al=337, mk=134 with all three entry slots exact). Other untried trials on 686: existing `function_10f690`
// for animation progress 686 (identical bytes), `else { long limit = first + second; ... }` 686 (2736 B, mk=174; with
// victim-inside-if 686), `if (ticks < 0) ticks = 0; idle = (short)ticks;` 688 (mk=174; with else-limit 689), melee
// lunge distance through existing `vector3d_from_points3d` + `length_sq3f` 686 (2740 B), `player_current_weapon`
// through existing `function_cbd50` 689 (2729 B, exact 714/714 insns, al=401, mk=160; with victim-inside-if 692, with
// `unit_get_current_weapon` for hand 0 692, with `function_10f690` + else-limit 691 at 714/714), direct `player` idle
// and rest offsets (dropping short references to avoid the post-rest reload) 695 (2727 B, mk=171), `short clamped`
// local across `rest = 0` 690 (2734 B, mk=172), inverted outer target latch with early return 686 (same code), seat
// ready folded into `if` with `function_10f690` 686 (same code), combined 5-part clean bundle 692 (2729 B). Still
// BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane GA r87 (13 compiled untried fast trials across 2 batches checking 0x151b80 (5), 0x151aa0 (43) and 7 matched
// peers 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20 and 0x1520f0 all MATCH; control 686 at 2740/2740 B,
// fr=0x4c, +0x2, c=34/33, 719/714 insns; body unchanged): existing matched `function_1520f0(player_index)` for both view
// clears stays out of line at 767 (`2638 B, c=36, mk=230`; with `victim`-in-`if` 767, `mk=229`); on `victim`-in-`if`
// (`683`, -3 under keep bar): existing `s_unit_seat_definition::flags.bit11` (`include/units.h`) 692 (`2732 B, al=355,
// mk=175`; + separate `0x20`/`0x40` melee + `rest = 0` first 690 at `al=327, mk=166`), `s_player *player` 683 (same code),
// `s_player_action *action` local 688 (`2741 B, al=353, mk=150`), direct `(s_target_candidate *)(input + 0x28)` 688
// (`mk=150`), `actions & 0x80` nested `if` / sequential `bool cleared` and `buttons & 0x10` nested `if` 683 each (all
// still expand `0x151b80` and `0xccd20`, `c=34`), reusing `unit` at `+0x212`/`+0x213` 690 (`2731 B`), `s_player *record`
// on both `actions & 2` sites 684 (`2734 B, mk=147`), two block-scoped requests + `bool moving` `if`-form 737 (`2798 B,
// fr=0x74, +0xf, c=34`). Still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane 5 r302 (H2M_FAST with 0x151b80 (5) and 0x151aa0 (43); control 686). Retail hands the first 0x151b80 call a
// literal false too (`xor cl, cl`) and still calls it, so the literal is not the whole cause. Diagnostics on 0x151b80's
// body (restored): no hand local, `!primary` at both uses, 806 here (2823 B: the false site still expands, larger),
// 0x151b80 42; the plain player read at its lookup 687 here, 0x151b80 17. Forms here: the 0x10 block nested with the
// target index named for its test and its call 686 (same code); that with the victim read inside the charge test 683
// (-3, under the bar); the current object fetched at each seat-slot test 686 (same code). Body unchanged.
// M3 lane 6 r300 (reduced-image screen with 0x151b80 (5); control 686). The drop pair through an always-inline helper
// taking the flag as a parameter (called with false) 686 (same code: the constant still reaches the site). New cause,
// the callee's inline cost: with 0x151b80's held handle-overlay form (its note; 0x151b80 then MATCH) the first 0x151b80
// site stays a call here: 816 (2621 B), the same as the constant-local diagnostic. In both, 0xccd20 still expands (the
// b8540 call and the NONE store follow 0x151ea0), so 33 calls is a coincidence of counts, not retail's set. On the
// held form: request locals per block 705 (2732 B, frame 0x6c); + the candidate written at each call 672 (2730 B);
// + the victim read inside the charge test, the two-step weapon lookup, the activity or-chain and the `moving` flag set
// by an `if` 651 (2728 B, frame 0x74, first difference +0x5a); + the six record blocks 659 (2718 B, first difference
// +0x81, opening identical to retail's). Left: ours keeps the candidate in ESI where retail holds 0xfffd there (`and
// word [ebp+0x1c], si`), and 0xccd20 expands: the 0x10 site as nested tests 659, through the unit getter 643 (2729 B),
// as two tests 619 (2743 B), all still expanded. Without the held form that bundle 801 (2838 B), records + victim 689.
// Held as a patch (the user's decision on the overlay device). Still BLOCKED-BY 0xccd20's inline decision and 0x151b80.
// M3 lane GB r88 (20 compiled fast trials across 2 batches with 0x151b80 (5) and 10 matched peers 0x151aa0 (now MATCH),
// 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690, 0xcbd50 and 0x1520f0 all MATCH unless noted;
// control 686 at 2740/2740 B, fr=0x4c, +0x2, calls=34/33; body unchanged): dropping `__forceinline` to `static inline`
// on all 3 local helpers 836 (`2602 B, calls=41/33`, breaks `0x14d3a0`, still expands `0x151b80` and `0xccd20`), on
// `player_current_weapon` only 715 (`2705 B, calls=36/33`). On `victim` inside `if (*(real *)(unit + 0x1e4) >= 1.0f)`
// (re-measured 683 at `2740 B`, `-3` under bar, now with matched `0x151aa0`): double `g_510c54->field_2_3` read 684
// (`2740 B`), `lunge ? 2 : 1` 688 (`2742 B`), `s_player *record` at all 6 flag sites 689 (`2728 B`), `bool local_85417d
// = false; if (weapon != NONE)` 683 (`2740 B`), top-of-block `bool moving = false; if (...) moving = true;` 683 (`2740 B,
// fr=0x50`), `rest = 0` first in both `remaining` arms 691 (`2732 B`), `dword melee = buttons & 0x20` two-test entry
// 695 (`2747 B`), `player_current_weapon` preset `NONE` + double lookup at `0x12c` 701 (`2754 B`), inverted target
// latch + `(z*z + y*y) + x*x` 683. Combining `victim`-in-`if` + `local_85417d` if + top-of-block `moving` 683 (`2740 B,
// fr=0x50`; + `else { idle = 0; rest = 0; }` 683 fixing `0x17c`/`0x17e` store order, + `accepted = false` 683, + `((byte
// *)g_4ed284 + 0x14) + user*0x94` 683, + early-return latch 683, + double `field_2_3` 684, + `else` zero stores and
// `actions &= ~2` 684, + two block-scoped `s_unit_request` locals 736 at `2798 B, +0xf, fr=0x74, calls=34/33`). Body
// unchanged; still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane GD r32 (15 compiled untried fast trials with 0x151b80 (5) and all 10 matched peers 0x151aa0, 0x151940,
// 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690, 0xcbd50, 0x1520f0 MATCH unless noted; control 686 at
// 2740/2740 B, fr=0x4c, +0x2, calls=34/33, al=509, mk=305; body unchanged): typed `s_weapon_view_14f820` in
// `player_clear_weapon_view` 686, 2-caller `weapon_def_has_flag` helper 686, direct `actions`/`buttons` (no refs)
// 686, nested `actions & 4` weapons 686, direct target-latch fields with separate `+= 1` 686, `x,y,z` lunge with
// `0.9f * 0.9f` 686 (identical code each); nested `parent_index != NONE` / `seat_index != NONE` 686 (`al=508, mk=304`);
// uniform `actions &= ~...` word masks 687 (`al=510, mk=307`); `player_set_action_flag` helper at the 4 `0x10` sites
// 692 (`2727 B, al=507, mk=299`); plain `inline` `player_clear_weapon_view` 766 (`2668 B, calls=35/33`); plain
// `inline` `player_round_ticks` 719 (`2710 B, calls=38/33`, breaks `0x14d3a0`); on `victim`-in-`if` (`683`, -3 under
// bar): + `can_lock` bool 683, + nested parent/seat 683 (`al=519, mk=308`), + typed view and `weapon_def_has_flag`
// 683, + `(real)(first + second)` with `rest = 0` first 683. Still BLOCKED-BY 0xccd20, 0xe68c0's file flags and 0x151b80.
// M3 lane 5 r305 (fast screen with 0x14d3a0, 0x151940 and 0x14e970 MATCH, 0x151b80 5, each run; control 686, 34 calls
// against retail's 33). Whether the caller's call site sets the inliner's estimate for this function's own sites: the
// call in 0x14d3a0 under one or two more tests that fold away (diagnostic, restored at once) 686 / 686 (the same code
// here, 34 calls), so the estimate is local to this function. Retail expands 0x1520f0 at both 0x20 sites where this
// build keeps it a call, and calls 0x151b80 and 0xccd20 where this build expands them, so all three decisions point at
// the callees' own inline costs, not at this body's nesting. Retail's lunge flag is cleared and set in BL with a
// store to its stack byte at both definitions, the request argument is built as `xor eax, eax; test bl, bl; setne
// al; inc eax`, and the byte is read from its home after the request call. Forms: the flag typed as a byte with the
// argument `(lunge != 0) + 1` 687 (2741 B: retail's setne, one byte long); the bool flag with `(lunge != false) + 1`
// 687 (the same code); the byte-typed flag with the kept `lunge + 1` 686 (the same code as the body). Body unchanged;
// still BLOCKED-BY 0x151b80, 0xccd20 and 0xe68c0's file flags.
// M3 lane 16 r249 (fast screens with 0x151b80 (5), 0x151aa0, 0xccd20, 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0,
// 0x10f690, 0xcbd50 and 0x1520f0; control 686 at 2740/2740 B, aligned 627, masked 304; body unchanged). The two view
// clears through the existing 0x1520f0 in place of the local helper, to see what it takes to expand it as retail
// does: called as it stands 795 (2644 B, both sites stay calls; aligned 564, masked 324); with its player pointer
// not volatile (a diagnostic, 0x1520f0 itself then differs) 795, the same code here; with `inline` on its
// definition 795, the same code: neither its spelling nor the keyword expands it at these two sites. Then whether
// expansions ahead cool the first 0x151b80 site (diagnostics): one more 0xccd20 statement ahead of the 0x80 test
// 740 (2782 B), two 793 (2826 B); each is expanded and the 0x151b80 call after 0x151aa0 is still expanded, so
// there is no shared budget and r362's reading stands (the site's own rating and its literal argument).
// Still BLOCKED-BY 0x151b80, 0xccd20 and 0xe68c0's file flags.
// M3 lane 4 r319 (fast screen with 0x151b80, 0x151aa0, 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0 and 0x1520f0;
// control 686): the vehicle test split into an outer button test and an inner named-index test around the
// 0xccd20 call 686 (same code); the two top pointers initialised at their declarations 686 (same code); the seat
// test reading the held unit pointer instead of a fresh lookup 691 (2730 B); the animation lookup through the held
// unit pointer 697 (2719 B: retail looks the unit up again at both); the 0x80 test's `||` as a bool local set by
// two calls 686 (same code: the second 0x151b80 site is still expanded). Same blockers.
// M3 lane 13 r213 (fast screen with 0x151b80 (5), 0x151aa0, 0x14d3a0, 0x1520f0 and 0xccd20, MATCH each run; control 686):
// the target latch's first weapon held in the existing `weapon` local 686; the latch's input target named once for its
// test and its store 686; the latch's two weapons as a two-element array 686; the two hand-0 weapon locals as one
// function-scope `weapon` 686 (the same code each); the seated-else clear as `rest = idle = 0;` 686 (retail's store
// order, 0x17c then 0x17e, with no count change). Still BLOCKED-BY 0x151b80 and 0xccd20 (both expanded here). Body unchanged.
// M3 lane GD r45 (11 compiled untried fast trials with 0x151b80 (5) and all 10 matched peers 0x151aa0, 0x151940,
// 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690, 0xcbd50 and 0x1520f0 MATCH each run, 0 caveats on
// 0x14f820; control 686 at 2740/2740 B, +0x2; body unchanged): `s_player_view_entry::clear_flags()` method, split
// `actions & 0x80` `if (!cleared) cleared = function_151b80(...)` (still expands `0x151b80`), and early-return `!can_lock`
// target latch all tie 686 (2740 B); `player_current_weapon` `long result = NONE; if (slot != NONE)` 689 (2729 B);
// retail bitwise `|` + `shr` bit-test chains for `first_activity`/`second_activity` 721 (2759 B); on `victim`-in-`if`
// (`683`, -3 under bar): + `clear_flags()` 683 (2740 B), + `player_current_weapon` if-result 692 (2730 B), + bitwise `|`
// activity 723 (2760 B; + early-return latch 723); full clean retail local combo (`clear_flags` + `weapon` if-result +
// `victim`-in-`if` + `local_85417d`/`moving` `if`-forms + `rest = 0` first + bitwise `|` activity + `else { idle = 0;
// rest = 0; }`) 698 (2740 B; + 6 `s_player *record` blocks and `(lunge != false) + 1` 698 at 2731 B). Still BLOCKED-BY
// 0x151b80, 0xccd20 and 0xe68c0's file flags. Body unchanged.
// M3 lane GC r45 (14 untried compiled fast trials with 0x151b80 (5) and all 10 matched peers 0x151aa0, 0x151940,
// 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690, 0xcbd50 and 0x1520f0 MATCH each run, 0 caveats on
// 0x14f820; control 686 at 2740/2740 B, +0x2, fr=0x4c, al=608, mk=305; body unchanged): `(short)*(signed char *)(unit
// + 0x240)`, `second + first`, and nested seat board check tie 686 (2740 B, same code); `victim` inside charge `if` +
// `(short)` cast 683 (2740 B, -3 under bar; + `target_obj` ternary + `second + first` 684; + `rest = 0` first 691 at
// 2732 B; + `melee_20 || (buttons & 0x40)` 695 at 2747 B, mk=290); 2-use `target_obj` ternary (`cmovne edi, esi`) 687
// (2740 B); melee `goto do_melee` dropping `allowed` 689 (2735 B); `player_latch_flag` returning `s_player *` at all 6
// flag sites (matches retail's `or byte [eax+edi+2]; add eax, edi`) 692 (2727 B, mk=296; + `victim` + `(short)` 689 at
// 2728 B); two lunge bools 697 (2750 B); double `player_current_weapon` at `0x12c` 713 (2765 B); single-`& 1` bitwise
// `|` activity chains with `*(byte *)input` and `(short)` cast 714 (2742 B, al=506 [-102], mk=263 [-42]: reproduces
// retail's entire 25-insn activity bit block and prologue `push ebx` verbatim, shifted by the expanded 0x151b80).
// Still BLOCKED-BY 0x151b80, 0xccd20, 0x1520f0 and 0xe68c0's file flags. Body unchanged.
// M3 lane GC r47 (12 untried compiled fast trials with 0x151b80 (5) and all 10 matched peers 0x151aa0, 0x151940,
// 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690, 0xcbd50 and 0x1520f0 MATCH each run, 0 caveats on
// 0x14f820; control 686 at 2740/2740 B, +0x2, fr=0x4c, al=608, mk=305; body unchanged): on `victim`-in-`if`: `short
// cap = (short)first; if (idle > cap) idle = cap;` 686 (2736 B); `unit` declared ahead of `player` 690 (2740 B,
// mk=269); `s_player::field_17c`/`field_17e` directly (dropping `short &` refs, matching retail's register `movsx
// eax, ax` without `[esi+0x17c]` reload) 695 (2728 B; + `x,y,z` lunge 695; + `(buttons & 0x20) || (buttons & 0x40)`
// without `melee_20` local 688 at 2740 B, al=587, mk=283, matching retail's `and edi, 0x20; jne; test dl, 0x40` entry;
// + `function_cbd50` and direct candidate 703 at 2721 B, 714/714 insns, mk=223); single-`& 1` bitwise `|` activity
// chains + `victim`-in-`if` 716 (2743 B, al=506, mk=267; + `function_cbd50` 713 at 2740 B, al=470, mk=241; + direct
// candidate 722, + 6 `player_latch_flag` sites 702 at 2742 B, mk=253; + 2 block-scoped requests and `moving` `if`-form
// 775 at 2810 B, fr=0x74, +0x18, al=466; + full clean retail bundle 750 at 2794 B, fr=0x74, +0x18, al=443, mk=237,
// matching retail's prologue to +0x18, `mov esi, 0xfffd` and 25-insn activity block verbatim). Still BLOCKED-BY
// 0x151b80, 0xccd20, 0x1520f0 and 0xe68c0's file flags. Body unchanged.
// M3 lane 6 r304: 0x151b80 matches (its slot test written as 0x151aa0's) and now stays a call at both sites, as in
// retail; with this body unchanged the function measures 816 at 2621 B (686 at 2740 B before: the expanded copy of
// 0x151b80 at the first site filled the length). Still BLOCKED-BY 0xccd20, 0x1520f0 and 0xe68c0's file flags.
// M3 lane GD r53 (52 untried compiled fast trials across 4 batches + plain-check confirmation over 55 VAs, all 53
// matched peers/flippers MATCH, 0 caveats on 0x14f820; control 816 at 2621/2740 B, +0x2, fr=0x4c, al=563, mk=216):
// held 3-part shape `816 -> 620` (-196, 2732/2740 B, fr=0x6c, `mov esi, 0xfffd` exact, al=510, mk=190):
// two block-scoped `s_unit_request` locals (alone 705, 2732 B, fr=0x6c, al=557, mk=212), direct `(s_target_candidate
// *)(input + 0x28)` (alone 772, 2631 B, al=539, mk=206), and flattened top-level `if ((actions & 2) && ...)` (alone
// 816, al=557, mk=212; pairs: req+cand 672, req+flat 705, cand+flat 730 with `mov esi, 0xfffd`, al=510, mk=190).
// Also tried on 816/620 (not kept): `(buttons & 0x20) || (buttons & 0x40)` 797 (on 620: 654), double 0x12c weapon
// lookup 742 (on 620: 631), bitwise `|` activity chains 805 (al=427, mk=163; on 620: 696/693), existing `function_cbd50`
// 828 (al=541, mk=194; on 620: 715), `player_current_weapon` preset NONE 828, direct `g_510c54->field_2_3` 817, direct
// `field_17c`/`field_17e` 827, `victim` inside `>= 1.0f` 816, short-circuited `seat_index` 816 (on 620: 620, al=508);
// clean multi-part combos with `flat_if2` 632..664 (core8+cbd50 632 at 2742 B, al=300, mk=99; + melee+bit+cbd on 620
// 634 at 2740 B); full fr=0x74 leads with `moving`/`local_85417d` `if`-forms 641..645 (`+0x5a`, al=180, mk=72; + 6
// `player_set_flag` sites 627 at 2688 B, `+0xbd` exact 36+80 insn opening, al=147, mk=67, match-only).
// HELD by machine 3: the two block-scoped request locals (moved declarations), the candidate cast written at
// each call in place of its local and the nested action-2 tests flattened into two top-level ifs are kept only
// inside a byte match; the 620 form is held as a patch and the body and score line are as before.
// M3 lane GB r115 (39 compiled untried fast trials across 3 batches checking 11 matched peers 0x151b80, 0x151aa0,
// 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690, 0xcbd50 and 0x1520f0 all MATCH, plus plain
// confirmation over 56 VAs with all 54 matched peers, callees and flippers MATCH, 0 caveats; control 816 at 2621/2740 B,
// +0x2, fr=0x4c, 687/714 insns, 33/33 calls, al=606, mk=254). Kept (plain-confirmed 816 -> 691, -125, 2670/2740 B,
// 702/714 insns, 33/33 calls, al=586, mk=218, zero held forms): `(buttons & 0x20) || (buttons & 0x40)` (alone 797),
// `victim` inside `>= 1.0f`, `(short)(lunge ? 2 : 1)` (retail's `xor; test; setne; inc`), double `player_current_weapon`
// at `0x12c` (alone 742, retail's two lookups), existing `game_seconds_to_ticks_round`, existing `function_10f690`, and
// `else { idle = 0; rest = 0; }`. Ablations on 816: `game_seconds_to_ticks_round` alone 817 (`mk=247`), `function_10f690`
// alone 816, `(lunge != false) + 1` alone 811 (`mk=249`), `rest = 0` first 823, bitwise `|` activity chains 803/805
// (`al=546, mk=198`), `function_e68c0(0x16, unit_index)` 858 (stays a call); without double `0x12c` lookup: melee `||` +
// bitwise `|` 786/787 (+ setne 784, + all clean 798); with double `0x12c`: melee `||` + double `0x12c` 735 (+ setne 730,
// + `function_10f690` 730, + `else` zero 730, + `game_seconds_to_ticks_round` 731, + `victim` 728, + `victim` + ternary
// 693, + `game_seconds_to_ticks_round` 691), double `0x12c` + bitwise `|` 777 (+ melee `||` 758/760, + setne 753, +
// `victim` 757, + `player_current_weapon` preset NONE 753 at `al=490, mk=166`, + `function_cbd50` 775, + all clean 759 at
// `mk=164`); on `730`: preset NONE 776, `unit_get_current_weapon` 773, `function_cbd50` 788. Still BLOCKED-BY 0xccd20,
// 0x1520f0 and 0xe68c0's file flags.
// HELD by machine 3: the 691 form adds four match-only forms to the three real ones (the melee test split into two
// bit tests, the victim read moved inside the 1.0 test, the lunge count written as a conditional and the idle reset
// split in two); those are kept only inside a byte match, so the body keeps the three real forms at 743 and the 691
// form is held as a patch.
// M3 lane GB r117 (14 compiled untried fast trials + 1 inline-depth diagnostic on the 743 base with 0x151b80,
// 0x151aa0, 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20, 0x10f690, 0xcbd50 and 0x1520f0 all MATCH and
// 0 caveats on 0x14f820; control 743 at 2655/2740 B, +0x2, fr=0x4c, 695/714 insns, 33/33 calls, al=484, mk=133; body
// unchanged): on 743, bitwise `|` activity chains 756 (`2670 B, al=464, mk=107`), existing
// `unit_action_pool_hand_weapon_get` 815 (`2626 B, mk=127`, identical to existing `function_cbd50` at all 8 sites 815),
// existing `unit_get_current_weapon` + preset-NONE hand 1 806 (`2635 B`), `bool local_85417d`/`moving` `if`-forms 802
// (`2634 B, fr=0x50`), `ready = function_10f690(unit_index, NULL) >= 1.0f` 739 (`2647 B`, -4 under keep bar and shorter
// than retail: not kept), short-circuit `*(short *)(unit + 0x1fc)` 743 (`mk=132`), existing `vector3d_from_points3d` +
// `length_sq3f` 743 (same code), typed `s_player` direct fields dropping the 5 reference locals 754 (`2644 B`),
// `s_player *record` at all 6 flag sites 748 (`2645 B, mk=128`); clean bundles combining bitwise `|`, `if`-forms,
// short-circuit seat, `s_player` fields and `vector3d_from_points3d`/`length_sq3f` 765 (`2659 B, fr=0x50, al=444,
// mk=101`; + `unit_action_pool_hand_weapon_get` 802 at `mk=92`; + `unit_get_current_weapon` 793 at `mk=91`; +
// `function_cbd50` + 6 `record` sites 809 at `al=432, mk=87`). Diag `#pragma inline_depth(1)` ties 743 (still expands
// `0xccd20`). Still BLOCKED-BY `0xccd20` and `0xe68c0`'s file flags. Body unchanged at 743.
// M3 lane 13 r217 (fast screen with 0x151b80, 0x151aa0, 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20,
// 0x10f690, 0xcbd50 and 0x1520f0, MATCH each run; control 743 at 2655 B): KEPT the shared request split into one
// function-scope request per type, 743 -> 669 (2754 B, frame 0x6c: retail keeps the 0x1b and 0x16 requests in two homes;
// the register-masked aligned rows stay 202, the gain is the stack offsets; plain check confirmed). Also tried on 743:
// the throttle pair named once as a vector pointer for the angle and the length 743 (same code); the weapon flag as
// `false` then set under `weapon != NONE` 743; the moving flag set by an if 802 (2634 B); the seat definition folded into
// the seat expression 743. On 669: + the weapon flag if 669; + both flag ifs 731 (2700 B); + the throttle pointer 669.
// Left: both requests sit 8 bytes below retail's (retail has two more small byte homes for the lunge/weapon and moving
// flags), the candidate address kept in ESI (retail forms it at each call and keeps the 0xfffd mask in ESI), and 0xccd20
// expanded here.
// M3 lane 2 r214 (fast screen with 0x151b80, 0x151aa0, 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20,
// 0x10f690, 0xcbd50 and 0x1520f0, MATCH each run; control 669 at 2754 B, aligned exact/offset-masked/register-masked
// 364/300/147): the two activity flags joined with bitwise `|` (retail computes both without branches, the two call
// results included) 705 (2730 B, aligned 336/264/132: the unit index then takes EDI for the two calls and the first
// tick count stays in its memory cell, as in retail); each mask bit tested on its own, `((activity & 0x10) != 0) | ...`
// (retail's shift-and-or chains: bits 28 and 0 for the first flag, 26/17/16/5/4/0 for the second) 730 (2773 B,
// 344/273/123); the view entry formed as `&g_4ed284->entries[user]` 669 (same code). LEAD (match-only: a flag started
// false and set by an if): `bool moving = false;` at the top of the idle block, set by the three-test if as retail
// stores it, makes the first packing pass reach 0x70, so the frame is packed again without the argument homes and comes
// out at retail's 0x74: 681 (2712 B, aligned 323/294/143); with the weapon flag in the same form 681 (322/293/141); on
// the bitwise flags 744 (2685 B, aligned 265/260/128). Body unchanged; still BLOCKED-BY 0xccd20.
// M3 lane 2 r215 (fast screen with 0x151b80, 0x151aa0, 0x151940, 0x151c10, 0x151c90, 0x14e970, 0x14d3a0, 0xccd20,
// 0x10f690, 0xcbd50 and 0x1520f0, MATCH each run; control 669 at 2754 B). KEPT 669 -> 658 (2748 B, fast and plain
// checks agree, the eleven peers MATCH): in the first melee arm `allowed` is assigned from its two tests (the cooldown
// byte not above zero and the two hand bytes equal) where it was started false and set by an if; that gives retail's branch pair
// after the hand compare (`je` to the request block, `jmp` out, where the if-form had `jne` out, `jmp` in) and the
// player record is then read from its home at each of the three cooldown tests, as in retail. The same direct form in
// the other arms loses it: nested (`if (cooldown <= 0) allowed = a == b;`) 677 (2757 B); with the second arm as
// `else allowed = function_101300(weapon);` 672 (2751 B); with the third arm's inner test assigned 669 (2753 B); with
// the lunge flag assigned from its distance test 676 (2756 B); `ready` assigned from its two calls 658 (same code).
// Weapon getter: retail's nine expansions all start the result at NONE and load it under the slot test (`or r, -1;
// cmp; je; movsx; mov`), a single-exit result in place of the conditional: 656 (2742 B, two under the bar, not kept;
// fast check agrees). Retail also reads the pool's data pointer and the unit again at every expansion while the
// pool global itself stays in one register; on the 656 form a pool pointer local inside the getter 656 and the lookup
// through a small getter taking the pool as a parameter 656 (same code both: the pool value is substituted, so the
// reads still share); the last weapon pair through per-lookup pool pointer locals in the caller, the form two other
// files use, 668 (2758 B: the two lookups appear but the offsets behind them shift). Activity flags: the button word
// read through a bit view (bits 28 and 0, then 26/17/16/5/4/0, joined with `|`, bit 0 read through the input as retail
// does) 714 (2757 B). Left: retail's frame 0x74 (two byte homes for the lunge/weapon and moving flags), its
// re-lookups at each weapon read, 0xfffd in ESI with the candidate address formed at each call, and 0xccd20 expanded
// here: still BLOCKED-BY 0xccd20.
// M3 lane 13 r220 (fast screen with 0x14d3a0, 0x14e970 and 0xccd20, MATCH each run; control 658 at 2748 B, 582 rows
// differ once aligned). Held lead, not kept (a new helper whose only caller is this function is match-only): the six
// player flag sets through one always-inline helper that sets the bits and returns the record, the two 0x20 sets
// passing it on to the view clear, 644 (2740/2740 B, aligned 558; fast, plain and the file's other functions agree).
// Retail forms the player pointer after each `or` (`add eax, edi`), where the bare `player_get(...)->flags_word |=`
// form leaves a dead field address (`lea eax, [.. + edi + 2]`). Also tried: the weapon getter as plain `inline`
// (diagnostic) 718 (2720 B: two hand-0 sites become calls, 0xccd20 still expands, so the expansion does not follow
// from this function's inline budget); the getter as a single-exit result 656 (re-measured); that with the two
// activity bools joined by `|` 718 (2723 B); the two-slot test through the existing 0xcd660 659 (it stays a call: its
// file is /Ob1); the 0x10 sets through the file's SET_FLAG macro 658 (same code); each 0x10 set through a
// block-scoped record pointer 644 (the helper's code; a one-use local). On the 644 lead: + the single-exit getter 658
// (2732 B); + the `|` activity join 717 (2718 B); the weapon flag started false and set by an if 644 (same code); that
// with the moving flag set the same way 739 (2690 B, retail's frame 0x74); the idle reset chained the other way round
// 644. Body unchanged at 658; still BLOCKED-BY 0xccd20 (expanded here, a call in retail).
// M3 lane 6 r311 (fast screens with 0x14d3a0, 0x14e970 and 0xccd20, all MATCH; control 658 at 2748 B). Retail still
// calls 0xccd20 once where this build expands it. Forms, each 658 with the same code: `allowed` declared ahead of
// `lunge`; the target fields cleared target, age, node; the two weapons read after the target references; the idle
// counters' test written the other way round (the clearing arm first); the ready test as one `&&` condition. Body
// unchanged; still BLOCKED-BY 0xccd20.
// M3 lane 8 r304 (H2M_FAST with 0x14d3a0, 0x14e970 and 0xccd20 MATCH each run; control 658 at 2748 B). Retail's frame
// keeps its byte flags in a slot of their own below the unit pointer: the lunge flag and then the weapon flag at +0x2,
// `moving` at +0x3 (stored 0, then 1 under its test), where ours puts the flags in the dead argument homes; retail's
// player record also sits above the unit pointer. Forms: the candidate written `input + 0x28` at each of the four calls
// on today's body 667 (2750 B); the 0x10 block nested with the held object named once 658 (same code); `moving` started
// false and set by its three-test if, re-measured on today's body, 732 (2700 B), with the weapon flag the same way 728
// (2705 B); both 0x20 sets reading the record through `player_get` at each use 692 (2760 B). Body unchanged; still
// BLOCKED-BY 0xccd20 and 0xe68c0's file flags.
// M3 lane 8 r305 (H2M_FAST with 0x14d3a0, 0x14e970, 0x151b80 and 0x151aa0, MATCH each run; control 658 at
// 2748/2740 B). Kept: the idle and rest counters (+0x17c, +0x17e) read and written as fields at each use in place of
// two short references, 649 at 2740 B (plain check 649): the remaining-time test then stores rest first in both arms
// and shares the idle store, as retail does. Also: only one of the two references dropped 658 each; the three target
// latch references dropped 658 (same code), with the counters as well 649; the actions or buttons reference dropped
// 658 (same code); the seat index read ahead of the parent 658 (same code). On the kept form: the actions or buttons
// reference dropped 649 (same code); the seat index first 649 (same code); the victim read inside the progress test
// 663 (2744 B); the first-activity cap as one `if` with the comparison 653 (2736 B).
// M3 lane 6 r314 (H2M_FAST with 0x14e970, 0x151940, 0x14d3a0, 0x151b80, 0x151aa0, 0xccd20 and 0xcbd50, all MATCH each
// run; control 649 at 2740 B). Kept: the progress test written as one condition (`!function_0c7070(...) || !(1.0f >
// function_10f690(...))`) in place of the `ready` flag set inside it, 649 (same count). Lead: the weapon helper through
// the existing 0xcbd50 with the slot read from its own unit lookup (retail's reload at each weapon read) 676 at 2719 B:
// 0xccd20 then stays a call as in retail (retail's 33 calls and callee set), register- and offset-masked aligned rows
// 581 against the control's 568; on it the activity flags joined with `|` 742 (2699 B), the candidate formed at each
// call 681 (2721 B), the lunge count as a conditional 681 (2721 B). So this build's expansion of 0xccd20 follows from
// the file-local weapon helper (with the real getter expanded at the nine reads it stays a call); left with it are the
// stack byte flags and the 0x74 frame (21 bytes short).
// M3 lane 2 r225 (H2M_FAST with 0x14e970, 0xccd20, 0x151b80, 0x151aa0 and 0xcbd50, all MATCH each run; control 649).
// Reading: retail's idle block stores the weapon flag as 0 and then 0x101340's AL, and `moving` as 0 and then 1, each
// in a frame cell of its own (+0x12, +0x13); ours puts them in the dead player-index and input homes. Forms: the
// weapon helper through the existing 0xcbd50 676 (2719 B, re-measured); on it the weapon flag started false and
// assigned 0x101340's result under `weapon != NONE` 680 (2715 B), and with `moving` also started false and set by its
// three-test `if` 773 (2663 B); that weapon flag form alone on main's body 649 (same code); a block-scoped player
// record pointer at each of the four 0x10 flag sets 656 (2727 B). Body unchanged.
// M3 F545 (fast, control 649 at 2740 B including 3 pad bytes). Left at +2, frame 0x6c for 0x74.
// Two unit_weapon_view_get reads with unit_weapon_in_slot as in 0x152660, or slot via object_get_unchecked,
// 660 each. Primary via unit_get_current_weapon 648 (2747 B, one point). Existing hand helper passing its
// unit or a fresh one to unit_weapon_in_slot 662/660. Typed slot pair test 649, with the two reads 660.
// Named slots to 0xcbd50 directly or through player_current_weapon 676 each (2719 B, 33 calls but still
// 0xb8540 in the expanded 0xccd20). Movement refined after magnitude or first two tests, or exhaustive after
// magnitude 649 each. Angle window first 657. Start false and assign the window or last bound 686 each
// (0x74, idle bytes reversed). Request mode through dispatch 652. On the 660 pair, both early idle flags
// 663, TEST_FLAG activity bits 759, both 692, then separate action guards and direct candidates 670, then
// split button tests and victim under progress 566. NOT kept: 648 gains one. The 566 needs order and conditional flags and is
// 19 B long at 2759 B (0x74 frame, +0x5a, flags address in place of the record add). Held as a patch.
// M3 lane 2 r227 (reduced-image screen with 0x14e970, 0xccd20, 0x151b80, 0x151aa0 and 0xcbd50, MATCH each run; control
// 649 at 2740 B, 696 instructions against retail's 714). The call sequence is now retail's (33 calls, 0xccd20 out of
// line). Retail pushes all four saved registers on entry and keeps the unit's pool offset (index times 12) in EBX from
// the entry block (stored, then reloaded at the later unit lookups), 0xfffd in ESI and the candidate formed at each
// call; ours keeps the candidate in ESI, the offset in EAX and pushes EBX late for 0xfffd. Forms on main: the unit
// looked up ahead of the player 658 (2735 B); the action, button and candidate references declared ahead of the two
// lookups 649; the player and unit initialised at their declarations 649; the three 0xfffd masks written `&= ~2` 649
// (the three the same code); the candidate written `input + 0x28` at each of the four calls, re-measured on today's
// body, 656. Body unchanged.
// M3 lane GB r123 (14 untried clean fast trials + 2 restored conditional-flag diagnostics across 2 batches with all 11
// matched peers 0x14e970, 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690 and
// 0x1520f0 MATCH every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, al=532, mk=255): retail
// uses two distinct melee booleans (lunge in BL for the request argument, cooldown flag at [esp+0x12] for player+0x3f).
// On today's 649 body: two melee bools 677 (2758 B, al=523, mk=250); + `lunge ? 2 : 1` 682 (2761 B, mk=244); + split
// `(buttons & 0x20) || (buttons & 0x40)` + `victim` in `>= 1.0f` 695 (2778 B, al=435, mk=228); split + victim + `lunge
// ? 2 : 1` (single bool) 651 (2753 B, al=439, mk=231); word `actions` masks (`~4/~0x80/~6`) 650 (2740 B); branch-free
// bitwise `|` activity chains 723 (2767 B, al=489, mk=233); two bools + split + victim + `lunge ? 2 : 1` + bitwise `|`
// 740 (2808 B, al=392, mk=201), + direct candidate & separate action guards 701 (2808 B, al=338, mk=187), +
// `unit_weapon_view_get`/`unit_weapon_in_slot` 821 / 699 (2854 B, al=184, mk=110: matches retail's prologue, EBX offset
// and melee block verbatim, frame still 0x6c because dead arg homes hold the two live idle temps), + `function_cbd50`
// 745 (2790 B); two bools + split + victim + `lunge ? 2 : 1` + `function_cbd50` + direct candidate & separate guards
// 641 (2761 B, al=292, mk=202; NOT kept: 21 B over retail and parts regress alone); same without second melee bool 636
// (2736 B, al=296, mk=205; without direct candidate 676; NOT kept: parts regress alone and length moves off 2740 B).
// Restored diagnostics (NOT kept: conditional idle flags `moving = false` at idle top + `if (weapon != NONE)`): on the
// 699 typed-weapon form 614 at +0x5a (2787 B, fr=0x74, al=165, mk=95: three simultaneously live idle temps force 0x74
// out of dead arg homes), with `function_cbd50` 621 at +0x5a (2723 B, fr=0x74, al=263, mk=154). Body unchanged; still
// BLOCKED-BY 0xccd20 (contributor) and 0xe68c0's file flags.
// M3 lane 16 r268 (H2M_FAST with 0x14e970, 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20 and
// 0xcbd50, all MATCH each run; control 649 at 2740 B, aligned 584, register-masked 210). Forms: the first melee arm's
// slot compare ahead of the cooldown test 649 (masked 216); the distance terms declared x, y, z 649 (aligned 586); the
// seat's accept flag set true in the mode-4 arm in place of its initialiser 649 (same code); the seat test with the
// seat index first 649 (masked 214); the second melee arm's `allowed` assigned from its two tests, as the first arm's
// is, 658 (2742 B, aligned 499, masked 198: a positional loss). Body unchanged; still BLOCKED-BY 0xccd20 and 0xe68c0's
// file flags.
// M3 lane GC r64 (15 clean + 3 conditional-idle-flag diagnostic compiled untried fast trials across 2 batches with all
// 12 matched peers 0x14e970, 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690,
// 0x1520f0 and 0x101240 MATCH every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls,
// al=490, mk=207; body unchanged): calling existing matched `function_101240(weapon)` in place of the hand-written
// `0x12c >> 3` test ties 649 (identical code, expands inline); a view-entry flag-clearing member method, typed
// `s_player_action *` keeping `candidate`, `!(progress < 1.0f)`, `function_101240` + the clearing member method, and
// melee `unit_position`/`victim_position` swap with `x, y, z` all tie 649 (identical code); typed `s_player_action *`
// direct target 656 (same with `function_101240` + the clearing member method, `al=488, mk=204`); `function_101240` +
// the clearing member method + `s_player *record` flag sets 656 (`2727 B, al=460, mk=199`); `progress >= 1.0f` 665
// (`2729 B`); `function_101240` + `function_cbd50` 676 (`2719 B, al=378, mk=173`); `TEST_FLAG` bitwise `|` activity
// chains in descending bit order (28,0 and 26,17,16,5,4,0) alone or with `function_101240` 714 (`2756 B, al=466,
// mk=179`: reproduces retail's exact six-shift `or` chain); combined clean structural (`function_101240` + clearing
// member method + `function_cbd50` + two melee bools + split buttons + bitwise `|`) with `s_player_action *` 710
// (`2765 B, al=264, mk=137`) or with `TEST_FLAG` + `x*x+y*y+z*z` + `record` flag sets + direct candidate 707 (`2765 B,
// fr=0x6c, al=297, mk=97`). Restored diagnostics (conditional idle flags): adding two early conditional idle-activity
// booleans reaches `fr=0x74` and matches the opening verbatim to `+0x81` (36 consecutive insns, including `add eax,
// edi` and the flag-clear `lea` before `test`), cutting masked diffs to `mk=84` (`702` at `2698 B` with
// `function_cbd50`) and `mk=82` (`697` at `2711 B` with `unit_weapon_view_get`/`unit_weapon_in_slot`; `710` at `+0x5a,
// mk=124` with `s_player_action *`), held as a patch. Still BLOCKED-BY contributor `0xccd20` expanding here (calling
// `0xb8540` instead of `0xccd20`) and `0xe68c0`'s flags.
// M3 lane GC r66 (14 untried compiled fast trials + 1 pragma diagnostic across 2 batches with all 12 matched peers
// 0x14e970, 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0 and
// 0x101240 MATCH every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls, al=647,
// mk=207; body unchanged): on today's 649 body, typing `s_player *player`, dropping all five references with `s_player
// *player`, `((byte *)g_4ed284 + 0x14) + user*0x94` in `player_clear_weapon_view`, `g_510c54->rate * ++target_age`,
// early-return target latch, `vector3d_from_points3d` + `length_sq3f` melee distance, flattened `actions & 2` ifs,
// `rest = 0` before `idle` in both clamp arms with `else { idle = 0; rest = 0; }` (`mk=205`), and `#pragma
// inline_depth(1)` (diagnostic) all tie 649 (all still expand `0xccd20` into `0xb8540`); `ready`/`progress` local for
// `function_10f690` 654 (`2740 B, mk=206`); `limit = first + second` in `else` + `if (ticks < 0) ticks = 0;` 659
// (`2731 B, mk=203`). With `player_current_weapon` calling existing `function_cbd50`: + view-address order + `s_player
// *` + rate-first 676 (`2719 B, mk=173`), + `rest = 0` first + flattened `actions & 2` 718 (`2723 B, mk=183`). Held
// match-only leads (NOT kept: moved block-scoped request declarations, direct candidate, flattened `actions & 2`; held
// as a patch): 623 (`2741 B, fr=0x6c, al=622, mk=188`) on HEAD and 637 (`2723 B, fr=0x6c, al=544, mk=163`) with
// `function_cbd50`, both still expanding `0xccd20`. Body unchanged at 649; still BLOCKED-BY contributor `0xccd20`
// expanding here and `0xe68c0`'s file flags.
// M3 lane GB r132 (14 untried compiled fast trials with all 12 matched peers 0x14e970, 0x14d3a0, 0x151940, 0x151aa0,
// 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0 and 0x101240 MATCH every run, 0 caveats on
// 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls; body unchanged): existing `distance_sq3f`
// (`0x24550`, either argument order; expands inline with `x,y,z` order), existing `real_to_long` replacing
// `player_round_ticks`, nesting the `actions & 4`/`0x20`/`0x80` and `buttons & 0x10` guards, using entry `unit` in
// place of the fresh `current` lookup at the dual-slot test, and a `can_lock` bool in the target latch all tie 649
// (`2740 B, fr=0x6c`); ternary melee `target` 654 (`2740 B`); `else` `limit = first + second` with `rest = 0` first
// 655 (`2735 B`); `lunge = z*z+y*y+x*x > 0.81f` 664 (`2745 B`); dropping `activity` copy 682 (`2719 B`); splitting
// mode-4 seat exit without `accepted` 695 (`2733 B`); `actions & 2` as `else if` 714 (`2722 B`); reading `decay`
// directly from `settings` at both uses reaches retail's `fr=0x74` at 739 (`2693 B, +0x3, al=574`; + `distance_sq3f`
// 737). Body unchanged at 649; still BLOCKED-BY contributor `0xccd20` expanding here and `0xe68c0`'s file flags.
// M3 lane GD r74 (13 untried compiled fast trials with all 12 matched peers 0x14e970, 0x14d3a0, 0x151940, 0x151aa0,
// 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0 and 0x101240 MATCH every run, 0 caveats on
// 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 696/714 insns, al=647, mk=207; body unchanged): reordering
// existing `function_151940` to `(player_index, primary, candidate)` or `(primary, player_index, candidate)` (keeping
// `0x151940` MATCH; `push` still precedes `mov ecx, esi`), melee `x*x + y*y + z*z` (fixes `xmm2/xmm1/xmm0` to retail's
// `z/y/x` subtraction order), `victim_position - unit_position` `x*x + y*y + z*z`, `dot3f(&delta, &delta)` melee test,
// target latch split into `target_age++; if (...)` (with or without early `return;`), typed `s_player_action *input`
// parameter dropping `actions`/`buttons` references, `second + first` idle clamp, reversed chained idle-else clear
// (`+0x17e = +0x17c = 0`), and `can_exit` bool in the seat-exit guard all tie 649 (`2740 B, fr=0x6c`); byte-indexed
// player flag `|= 0x10`/`0x20` 690 (`2751 B`); two-lookup single-exit file-local slot-weapon helper 676 (`2719 B,
// al=612, mk=173`, still expands `0xccd20` into `0xb8540`). Body unchanged at 649; still BLOCKED-BY contributor
// `0xccd20` expanding here and `0xe68c0`'s file flags.
// M3 lane 2 r230 (H2M_FAST with 0x14e970, 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50,
// 0x10f690, 0x1520f0 and 0x101240 MATCH each run; control 649 at 2740/2740 B, +0x2, al=584, mk=210): the lunge count
// as `lunge ? 2 : 1` 645 (2740 B, al=583: retail's `xor; test; setne; inc`, a gain of four, under the bar); the 0x60
// block entered on `(buttons & 0x20) || (buttons & 0x40)` 665 (2743 B, al=574, mk=197); both 667; the idle clamp's
// `first + second` named once as `long limit` in an `else` block 655 (2735 B); the armed-weapon flag as `weapon !=
// NONE ? function_101340(weapon) : false` 656 (2734 B: the result byte stored directly, but in an if/else layout); the
// lunge ternary with the decayed tick count clamped by `if (ticks < 0) ticks = 0;` 648 (2736 B, al=609). Body
// unchanged; still BLOCKED-BY contributor `0xccd20` expanding here and `0xe68c0`'s file flags.
// M3 lane GC r74 (15 untried compiled fast trials with all 12 matched peers 0x14e970, 0x14d3a0, 0x151940, 0x151aa0,
// 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0 and 0x101240 MATCH every run, 0 caveats on
// 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, al=490, mk=209, 33/33 calls; body unchanged): existing
// `word_flags_set` on the six player flag sets, setting the `0x1b` request target before lunge, combined seat-exit
// `if`, single-`if` melee second arm, single-`if` `function_101240` dual-wield guard, `0.0f > remaining` with
// `!(remaining < ...)` clamp (`al=491, mk=210`), `rest = 0` ahead of the idle clamp (`al=488, mk=213`), reversed upper
// idle-angle compare, post-increment idle counters, `!moving` first (`al=491, mk=210`), a bitfield struct for the
// weapon `+0x12c` flags, and inlining `player_ticks_to_seconds` all tie 649 (`2740 B, fr=0x6c`); `word_flags_set` on
// the three action-bit clears 650 (`2740 B`); pre-initialized melee `target` cleared on failure 654 (`2740 B, al=452,
// mk=218`); typed unit/seat/settings structs dropping raw offsets 663 (`2741 B, al=487, mk=208`). Still BLOCKED-BY
// contributor `0xccd20` expanding here and `0xe68c0`'s file flags. Body unchanged at 649.
// M3 lane GA r138 (14 untried compiled single-file fast trials with all 12 matched peers 0x14e970, 0x14d3a0, 0x151940,
// 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0 and 0x101240 MATCH every run, 0 caveats
// on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls, 696/715 insns, al=585, mk=214; body unchanged):
// `!(function_10f690(unit_index, NULL) < 1.0f)`, signed-char melee cooldown store with `!(1.0f > *(real *)(unit +
// 0x1e4))`, `short hand` on `player_current_weapon`, `ticks >= 0 ? ticks : 0`, `!(unit[0xaa] == 0 &&
// function_e4050(unit_index))`, a target-latch homing bool chain, a typed view-slot struct in
// `player_clear_weapon_view`, and `byte` melee `lunge`/`allowed` flags all tie 649 (`2740 B, fr=0x6c`); `if
// (second_activity) ... else if (first_activity)` 650 (`2740 B`); nested `first_activity` cap `if` 653 (`2736 B,
// mk=207`); outer `long limit = first + second` 655 (`2735 B`); `exit_ok` + `real progress` local 661 (`2751 B`);
// `TEST_FLAG` on seat bit 11 and weapon `+0x12c` bits 12 and 3 669 (`2724 B`); calling `function_e68c0(unit_index,
// 0x16)` directly 799 (`2594 B, fr=0x4c`, stays out of line). Still BLOCKED-BY contributor `0xccd20` expanding here
// and `0xe68c0`'s file flags. Body unchanged at 649.
// M3 lane GA r140 (14 untried compiled single-file fast trials with all 12 matched peers 0x14e970, 0x14d3a0, 0x151940,
// 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0 and 0x101240 MATCH except as noted, 0
// caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls, 696/714 insns, al=490, mk=207; body
// unchanged): passing `short user_index` to `player_clear_weapon_view` under a caller `!= NONE` check, `SET_FLAG` at
// all 6 player flag sites, a two-use `grenade_index` local in the `0xccd20` block, swapped melee position declarations,
// nested `if (lunge)` after `function_e6900`, `accepted = false` init, `0 > ticks` with `first < idle`, reordered
// `first_activity`/`second_activity` `||` operands (`al=496, mk=213`), `bool moving` declared at idle-block top with
// direct assignment, `TEST_FLAG` in `state == 2` and target latch, and a two-site file-local inline weapon-flag helper
// all tie 649 (`2740 B, fr=0x6c`, `0xccd20` still expanded); melee arm-3 direct `allowed` assignment 658 (`2742 B,
// al=388, mk=195`); idle `max_angle` local 658 (`2731 B`); dropping `__forceinline` on `player_clear_weapon_view` and
// `player_round_ticks` outlines them at 776 (`2663 B, 35/33 calls`, breaks `0x14d3a0`). Still BLOCKED-BY contributor
// `0xccd20` expanding here and `0xe68c0`'s file flags. Body unchanged at 649.
// M3 lane GA r142 (16 untried compiled single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0, 0x151940,
// 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH every run,
// 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls, 696/714 insns; body unchanged):
// conditional `bool local_85417d = false; if (weapon != NONE) ...`, dropping the `seat_index` local, scoping only
// `request_16` or only `request_1b`, `!(first + second > remaining)`, storing `rest = 0` ahead of `idle` in the
// activity block, and dropping the three target references all tie 649 (`2740 B, fr=0x6c`); unifying all action clears
// to 16-bit `actions &=` 650 (`2740 B`); calling existing `function_cd660(unit_index)` 650 (`2740 B, 34/33 calls`,
// stays out of line); `if (idle > first) idle = first;` 653 (`2736 B`); unifying all clears to 8-bit `input[0x1c] &=`
// 658 (`2731 B`); dropping the `victim` local 663 (`2744 B, mk=185`); two melee bools (`lunge`/`apply_cooldown`) 677
// (`2758 B`); bitwise `|` `first_activity` 702 (`2736 B`); conditional `bool moving = false; if (...) moving = true;`
// alone or paired with conditional `local_85417d` recovers retail's `fr=0x74` at 743 (`2689 B, +0x3, mk=186/184`,
// `0xccd20` still expanded). Still BLOCKED-BY contributor `0xccd20` expanding here and `0xe68c0`'s file flags. Body
// unchanged at 649.
// M3 lane GC r83 (14 compiled untried single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0, 0x151940,
// 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH every run,
// 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls; body unchanged): `s_player::flags`
// bitfield bits 4/5 at all 6 flag sites, nested `if (buttons & 0x4000000)` in the seat block, 2-use `melee_target` at
// `input + 0x30`, `0.9f * 0.9f < z*z + y*y + x*x`, 2-use `vector2f const *throttle` in the idle check, and existing
// `s_player::field_17c`/`field_17e` fields all tie 649 (`2740 B, fr=0x6c`); byte `0xff` dual-wield check with split
// `(buttons & 0x10000) || (buttons & 0x4000000)` 650 (`2740 B`); existing `s_unit_seat_definition::flags.bit11`
// (`units.h`) 660 (`2733 B`); nested `victim` inside `>= 1.0f` alone 663 (`2744 B`); `function_10f690(...) >= 1.0f`
// 665 (`2729 B`); reusing `ticks` for first/second activity clamps 671 (`2719 B`); passing `player_index` into
// `player_clear_weapon_view` 691 (`2751 B`); split `||` individual bit checks in `first_activity`/`second_activity`
// 707 (`2731 B`); reusing entry `player` instead of re-calling `player_get` at the 6 flag sites 871 (`2575 B, fr=0x70`).
// Still BLOCKED-BY contributor `0xccd20` expanding here (into `0xb8540`) and `0xe68c0`'s file flags. Body unchanged
// at 649.
// M3 lane 6 r322 (H2M_FAST with 0x14e970, 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20,
// 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660, all MATCH each run; control 649 at 2740/2740 B, +0x2). Forms: the
// seat-exit result as `bool accepted;` set true in the mode-4 arm 649; the target latch's age step in its own `if`
// under `target != NONE` 649; the no-parent idle clear as two statements in 0x17c, 0x17e order 649; the 0x10000000
// button set after the 0xa8dd0 call 643 (2741 B, NOT kept: retail stores the buttons word before that call, so the
// order is against retail and the gain is under the bar); the grenade-throw test as nested ifs 649; the seat-exit
// tests as one `if` 649; the melee `allowed` flag declared ahead of `lunge` 649; the target references declared
// ahead of the two weapon lookups 649; the dual-weapon test nested under `actions & 4` 649 (each tie the same code).
// Body unchanged; still BLOCKED-BY contributor `0xccd20` expanding here and `0xe68c0`'s file flags.
// M3 lane 2 r232 (fast screen with 0x14e970, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90 and 0xccd20, MATCH
// each run; control 649 at 2740 B): the armed-weapon flag renamed to `weapon_flagged` 649 (same code: the byte homes
// do not move); the held-item test nested under `buttons & 0x10` with the +0x238 index named for its test and the
// 0x151ea0 call 649 (same code); the attack target as one conditional on the 0xbae20 test 654; the 0x80 action
// cleared through `actions &= ~0x80` 649 (same code); the moving test written threshold-first 649 (same code). Body
// unchanged; still BLOCKED-BY contributor `0xccd20` expanding here and `0xe68c0`'s file flags.
// M3 lane GC r92 (20 untried compiled single-file fast trials across 3 batches with all 13 matched peers 0x14e970,
// 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and
// 0xcd660 MATCH every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c, 33/33 calls, al=647,
// mk=207; body unchanged): typed weapon-view globals in `player_clear_weapon_view`, De Morgan `!(function_0c7070 &&
// 1.0f > function_10f690)`, dropping both `parent_index` and `seat_index`, storing `request_1b.type = 0x1b` after its
// arguments, nested melee cooldown `if`, and early `return;` on target-latch timeout all tie 649 (`2740 B, fr=0x6c`);
// typed packed input struct with action union 656 (`2740 B, mk=204`, narrowing `actions &= 0xfffd` to byte; + bitwise
// `|` activity flags 656 at `2740 B, al=514, mk=139`, + single-exit `player_current_weapon` 667 at `2733 B, mk=168`, +
// all three and dropped `parent_index`/`seat_index` 664 at `2740 B, al=452, mk=119`); single-exit `player_current_weapon`
// alone or with dropped `parent_index`/`seat_index` 662 (`2731 B, mk=171/169`); two melee bools with `goto` dropping
// `allowed` 678 (`2757 B, mk=203`); bitwise `|` single-bit `first_activity`/`second_activity` (direct shifts without
// `activity`, clean `(bool)((activity >> n) & 1)`, or a button bitfield view) 704 each (`2747 B, al=523, mk=154`,
// matching the retail shift-and-or activity sequence verbatim; + single-exit `player_current_weapon` 706 at `2746 B,
// al=461, mk=135`; + conditional `moving` alone or with conditional `local_85417d` 730 at `2702 B, fr=0x74, al=496/492,
// mk=150/148`; + single-exit `player_current_weapon` 739 at `2697 B, fr=0x74, al=415, mk=122`). Still BLOCKED-BY
// contributor `0xccd20` expanding here (into `0xb8540`) and `0xe68c0`'s file flags. Body unchanged at 649.
// M3 lane GD r95 (14 untried compiled clean single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0,
// 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH
// every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body unchanged): `lunge ? 2 : 1` paired
// with existing `function_101240(weapon)` scores 645 (`2740 B`, -4 under keep bar); `weapon != NONE && (buttons &
// 0x40)` 648 (`2740 B`, -1 under bar); `>= 0` signed-char dual-slot check 650 (`2740 B`); short-circuiting the second
// target-latch weapon lookup 653 (`2736 B`); single `short clamped` local in the activity block 667 (`2723 B`); caching
// `g_4e6948` in a local across its four uses 674 (`2752 B`); `long slot` in `player_current_weapon` 717 (`2683 B`);
// checking `second_activity` first via `if`/`else if` 719 (`2718 B`); `5.0f <` target age, `(real)(first + second) <=
// remaining` with `short max_idle`, constant-first angle multiplies, zero-first melee cooldown compares,
// `0.809999942779541f <` lunge check, and typed `s_unit_seat_definition *seat` keeping `shr/test` all tie 649
// (`2740 B, fr=0x6c`). Still BLOCKED-BY contributor `0xccd20` expanding here (into `0xb8540`) and `0xe68c0`'s file
// flags. Body unchanged at 649.
// M3 lane GB r160 (12 compiled untried clean single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0,
// 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH
// every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body unchanged): dropping `user` in
// `player_clear_weapon_view`, splitting the seat capability check from the mode/button guard, negated `> 0` melee
// cooldown tests, `signed char` dual-wield slot locals, `atan2f` for the idle angle, and a unified `clear_target` flag
// in the target latch all tie 649 (`2740 B, fr=0x6c`, identical code); dropping `weapon` to call
// `player_current_weapon` twice in the dual-wield `else` arm scores 655 (`2769 B`); brace zero-init on `request_1b` and
// `request_16` scores 661 (`2729 B`); inlining the melee target ternary directly into `request_1b.arguments + 4` scores
// 661 (`2745 B`); computing final `ticks` before a single `+0x17c` store in the activity block scores 671 (`2719 B`);
// uncast `double angle = atan2(...)` scores 675 (`2725 B`); `long user` in `player_clear_weapon_view` scores 690
// (`2729 B`). Still BLOCKED-BY contributor `0xccd20` expanding here (into `0xb8540`) and `0xe68c0`'s file flags. Body
// unchanged at 649.
// F638 (fast, 649 at 2740 B). First +0x2, frame 0x6c for 0x74. ESI holds the candidate here and
// the 0xfffd mask in retail. Here 0xccd20 expands to a call to 0xb8540. Selected held index,
// single-pass held action or inline held operation 649 each. Two-hand dispatch with break 1207,
// scan before dispatch 666, short-circuit occupancy loop 924, paired fetch loop 716. Shared
// success for action 2 at 722. Request type from distance 671, three-way choice 707 (frame 0x74).
// Absolute angle 688, bitwise angle pair or all three movement tests 668 each. Pool hand getter
// at paired sites 659, current getter at single-hand sites 653, both 662. Candidate member on the
// 12-byte target 659, on the full action 656. Independent action-2 guards with direct candidates
// 623 (2741 B) even with both requests at function scope, or with the named candidate member 623
// (identical code). EBX then holds the unit offset from +0x40. NOT kept: the guards and per-call
// candidates only gain together (649 and 656 separately). Both forms held as patches.
// The direct form with the three-way request choice 673 (frame 0x74, first +0x3).
// M3 lane 13 r237 (fast screen with 0xccd20, 0x151b80 and 0x151aa0, MATCH each run; control 649 at 2740 B): the 0x10
// block as `if (buttons & 0x10)` with the held object named inside for its test and the 0x151ea0 argument 649; the
// first 0x4 block's clear written on `actions` (word `and`) 650; the 0x80 block's clear so 649; the button and action
// references declared the other way round 649; the unit pointer renamed to sort ahead of the player pointer 649 (the
// 649s the same code: names do not move the homes). Diagnostic, restored: an always-true `unit_index != NONE` test
// around the 0xccd20 call keeps it a call, 696 at 2705 B (retail's length with the call is 2740, so about 35 bytes are
// owed elsewhere). Body unchanged.
// M3 lane GA r162 (16 untried compiled single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0, 0x151940,
// 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH every run,
// 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body unchanged): `if (lunge) ... = 2; else ... = 1;`
// scores 645 (`2740 B`, -4 under keep bar); `mode != 4` seat-exit swap scores 648 (`2740 B`, -1 under bar); `long user`
// `player_clear_weapon_view` under a caller `user_index != NONE` check, signed-char `+0x212 == +0x216` compare,
// slot-first melee `allowed`, copying `+0x214` from `current`, chained zero clear in `remaining < 0.0f`, 2-use `short
// idle` in `first_activity`, and 2-use `new_target` in the target latch all tie 649 (`2740 B, fr=0x6c`); `ticks > 0`
// 654 (`2736 B`); `s_player *record` at all four `0x10` flag sites 656 (`2727 B`); unary negation outside the idle-angle
// product 658 (`2731 B`); seat bit-11 mask `& 0x800` alone 660 (`2733 B`); weapon `+0x12c` bit masks `& 0x1000`/`& 8`
// alone 662 (`2728 B`); split `state == 2` button guards 669 (`2752 B`); enclosing `if (buttons & 0x4000000)` around the
// grenade weapon-flag check 718 (`2764 B`). Still BLOCKED-BY contributor `0xccd20` expanding here (into `0xb8540`) and
// `0xe68c0`'s file flags. Body unchanged at 649.
// M3 lane 15 r233 (fast; control 649): the first 4-bit clear through the `actions` word 650; the weapon-arm and
// seat-arm clears through `actions` 649 each, the seat `accepted` assigned in each arm 649 and the lunge offset as a
// `vector3f` 649 (the same code each). Still BLOCKED-BY contributor `0xccd20` and `0xe68c0`'s file flags. Body
// unchanged at 649.
// M3 lane 16 r278 (fast screen with 0x151c10, 0x151c90, 0x151940, 0x151aa0, 0x151b80, 0xccd20 and 0x14d3a0, MATCH each
// run; control 649 at 2740 B). Reading: retail stores into no argument home; ours packs the idle flags and the rounding
// inputs into the dead player-index and input homes, and holds `first` in EDI through the activity calls where retail
// keeps it in its rounding cell (re-read for the last clamp) and gives EDI to unit_index, so retail's first packing
// needs the extra cell. Forms: the record's flags word declared without its bitfield overlay 649 (the six flag-using
// peers MATCH; the leftover after each set is still the field address); the decayed count clamped by `if (ticks < 0)
// ticks = 0;` alone 657 (2733 B); the lunge cooldown through the file's player_round_ticks 649 and the two idle limits
// through it 649 (the same code each); the no-parent reset as two statements 649 (a repeat of r322's form); the record
// getter written as a byte offset times 0x21c 649 (its 16 other users MATCH). Body unchanged; still BLOCKED-BY
// contributor `0xccd20` expanding here and `0xe68c0`'s file flags.
// M3 lane 15 r239 (fast screens with 0x151c10, 0x151c90, 0x151940, 0x151aa0, 0x151b80 and 0xccd20, MATCH each run;
// control 649). The target latch at the end: retail joins the player pointer into ESI after the idle block's reset and
// writes the latch through it (its NONE in ECX/EAX), where ours re-reads the player from its cell at each write. Forms:
// the age step as its own statement under `else if (target != NONE)`, then the 5-second test, 649; the latch written
// through the player fields at each use (no references) 649; the outer reset's stores in the order age, node, target
// 683 (2775 B); the latch references declared ahead of the two weapon lookups 649; the latch test with the input's flag
// bit first 649. Still BLOCKED-BY contributor `0xccd20` expanding here. Body unchanged at 649.
// M3 lane 15 r247 (fast screens; control 649). Forms: the 0x20 and 0x80 arms' record fetched again for the view
// clear 681 (2749 B); the 0x4 weapon arm as a nested if 649 (same code); the attack target as one ternary
// initialiser 654; the idle step as one increment of the chosen field 649 (same code); the melee flags declared
// ahead of the weapon lookup 649 (same code). Still BLOCKED-BY contributor 0xccd20. Body unchanged at 649.
// M3 lane GA r179 (13 compiled untried clean single-file fast trials across 2 batches with all 13 matched peers
// 0x14e970, 0x14d3a0, 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0,
// 0x101240 and 0xcd660 MATCH every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body
// unchanged): `(short)(lunge ? 2 : 1)` with `request_1b.type = 0x1b` after its arguments and existing
// `function_101240(weapon)` + `rest = 0` before `idle` + `< first` cap + `(short)(lunge ? 2 : 1)` both score 645
// (`2740 B`, -4 under keep bar); `rest = 0` before `idle` in both `remaining` clamp arms (keeping chained `else`),
// dropping `current` to call `object_get_unchecked(unit_index)` directly in the dual-slot test, explicit `(real)`
// casts on `remaining` and `first + second`, nesting `*(signed char *)(player + 0x40) <= 0` inside `else if (buttons
// & 0x20)`, expanding `player_clear_weapon_view` directly at both `0x20`/`0x80` sites, and `< first` ternary on the
// `first_activity` cap all tie 649 (`2740 B, fr=0x6c`); `ticks > 0 ? ticks : 0` with `< first` cap 654 (`2736 B`);
// double `player_current_weapon(unit_index, 0)` with `function_101240` in the dual-wield `else` arm 655 (`2769 B`);
// `(buttons & 0x40) || (buttons & 0x20)` 679 (`2758 B`); reusing `current` for the idle parent and airborne checks
// 689 (`2701 B, fr=0x78`); `|=` chains on `first_activity` and `second_activity` 714 (`2756 B`). Still BLOCKED-BY
// contributor 0xccd20 expanding here (into 0xb8540) and 0xe68c0's file flags. Body unchanged at 649.
// M3 lane GA r184 (11 untried compiled clean single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0,
// 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH
// every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body unchanged): existing
// `function_101240(weapon)` alone in the dual-wield `else` arm, `(actions & 2) || (actions & 4)` in the seat block,
// combined single `if` under `else if (buttons & 0x20)`, existing `bit_vector_set` on button bits 28 and 26, and
// `rest = 0` before `idle` with `second + first` in idle clamping all tie 649 (`2740 B, fr=0x6c`, identical code); two
// melee bools (`lunge` and `cooldown`) keeping `allowed` 677 (`2758 B`), and combined with `if/else` mode +
// `function_101240` + `rest = 0`/`second + first` 682 (`2761 B`); byte RMW at `+2` on the four `0x10` latch sites 690
// (`2741 B`) or on all six latch sites 690 (`2751 B`); existing `byte_flags_set` on all six latch sites 690 (`2751 B`);
// existing `bit_vector_test` on single-bit button tests 704 (`2749 B`). Still BLOCKED-BY contributor 0xccd20 expanding
// here (into 0xb8540) and 0xe68c0's file flags. Body unchanged at 649.
// M3 lane GA r190 (11 untried compiled clean single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0,
// 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH
// every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body unchanged): early-return `if` in
// `player_current_weapon`, `.data` on all three `g_4e3b44` lookups, commuted `decay *` in the idle block, explicit
// `(real)` casts on short idle/rest counters, `+= 1` on idle/rest increments, merging `player`/`unit` declarations with
// their initializers, `(input[0x4c] & 1) == 0` with implicit `unit[0xaa]` test, `s_player const *` with bracketed view
// indexing in `player_clear_weapon_view`, and widened `(short)` dual-wield slot compares with `0.0f > remaining` /
// `first + second <= remaining` all tie 649 (`2740 B, fr=0x6c`, identical code); `memset` on `.arguments` only for
// `request_1b` and `request_16` 661 (`2729 B`); `signed char slot` in `player_current_weapon` 684 (`2710 B`). Still
// BLOCKED-BY contributor 0xccd20 expanding here (into 0xb8540) and 0xe68c0's file flags. Body unchanged at 649.
// M3 lane GA r194 (11 untried compiled single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0, 0x151940,
// 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH every run,
// 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body unchanged): explicit hex byte masks
// (`0xfb`/`0xf9`) with `(word)~2` on action clears, a `vector3f delta` local in the melee lunge check, `dword` copy
// or `memcpy` at both `+0x1e` dual-wield sites, `const` read-only pointers with `0xffffu` masks, a typed `long const
// *` weapon array in `player_current_weapon`, a named `dist_sq = x*x + y*y + z*z` local, and explicit `x = x + 1`
// idle/target-age increments all tie 649 (`2740 B, fr=0x6c`); a `short ticks` local in the activity decay clamp 650
// (`2740 B, fr=0x6c`); shift-and-cast bool button tests in the `state == 2` block 660 (`2742 B, fr=0x6c`); a value
// copy `vector2f throttle` on this 649 base 660 (`2751 B, fr=0x6c`). Still BLOCKED-BY contributor 0xccd20 expanding
// here (into 0xb8540) and 0xe68c0's file flags. Body unchanged at 649.
// M3 lane 13 r258 (fast screens; control 649 at 2740 B, first +0x2). Re-measured: the two action-2 guards as
// separate ifs 649 (same code), the candidate formed at each call 656, both together 623 (2741 B); NOT kept, since
// it writes a named local used four times out at each use. New forms, all 649 with the same code: the throttle
// magnitude compared the other way round; the lunge cooldown stored as a signed char; the idle block's two arms
// swapped under the negated test; the dual-weapon arms swapped under the negated test; the airborne test as a
// negated `&&` with its two increments swapped. Body unchanged at 649; still BLOCKED-BY 0xccd20 expanding here and
// 0xe68c0's file flags.
// M3 lane GA r197 (10 untried compiled clean single-file fast trials with all 13 matched peers 0x14e970, 0x14d3a0,
// 0x151940, 0x151aa0, 0x151b80, 0x151c10, 0x151c90, 0xccd20, 0xcbd50, 0x10f690, 0x1520f0, 0x101240 and 0xcd660 MATCH
// every run, 0 caveats on 0x14f820; control 649 at 2740/2740 B, +0x2, fr=0x6c; body unchanged): swapping `request_16`
// ahead of `request_1b`, a boolean local in the target latch, accumulated `z`/`y`/`x` squared lunge distance,
// storing `request_1b`'s target and lunge ahead of its type, reusing `unit` directly at the dual-wield `+0x212`/
// `+0x213` check, and a `1.0f`-initialized progress local for `function_10f690` all tie 649 (`2740 B, fr=0x6c`);
// uniform word `actions &=` clears 650 (`2740 B`); a summed-limit `long` local (`first + second`) inside `else` 655
// (`2735 B`); an angle-limit local in the idle movement check 658 (`2731 B`); and assigning `allowed` directly in all
// three melee arms 659 (`2741 B`). Still BLOCKED-BY contributor `0xccd20` expanding here (into `0xb8540`) and
// `0xe68c0`'s file flags. Body unchanged at 649.
// @retail 0x14f820
void __stdcall function_14f820(long player_index, long unit_index, byte *input)
{
    s_unit_request request_1b;
    s_unit_request request_16;
    byte *player;
    byte *unit;
    player = (byte *)player_get(player_index);
    unit = object_get_unchecked(unit_index);
    word &actions = *(word *)(input + 0x1c);
    dword &buttons = *(dword *)input;
    s_target_candidate *candidate = (s_target_candidate *)(input + 0x28);
    if ((actions & 4) && function_151c10(player_index, candidate))
    {
        player_get(player_index)->flags_word |= 0x10;
        input[0x1c] &= ~4;
    }
    if (actions & 2)
    {
        if (function_151c90(player_index, candidate))
        {
            player_get(player_index)->flags_word |= 0x10;
            actions &= 0xfffd;
        }
        if ((actions & 2) && function_151940(player_index, candidate, true))
        {
            player_get(player_index)->flags_word |= 0x10;
            actions &= 0xfffd;
        }
    }
    if ((actions & 0x20) && function_151940(player_index, candidate, false))
    {
        s_player *record = player_get(player_index);
        record->flags_word |= 0x20;
        player_clear_weapon_view(record);
        actions &= 0xfffd;
    }
    if ((actions & 0x80) && (function_151aa0(player_index, false) || function_151b80(player_index, false)))
    {
        s_player *record = player_get(player_index);
        record->flags_word |= 0x20;
        player_clear_weapon_view(record);
        input[0x1c] &= 0x7f;
    }
    if ((actions & 4) && (player_current_weapon(unit_index, 0) != NONE || player_current_weapon(unit_index, 1) != NONE))
    {
        buttons |= 0x10000000;
        function_a8dd0(unit_index);
        input[0x1c] &= ~4;
    }
    long parent_index = *(long *)(unit + 0x14);
    short seat_index = *(short *)(unit + 0x1fc);
    if (parent_index != NONE && seat_index != NONE)
    {
        byte *parent = object_get_unchecked(parent_index);
        s_unit_definition *definition = (s_unit_definition *)g_4e3b44[*(long *)parent & 0xffff].bytes;
        byte *seat = (byte *)definition->unit.seats.address + seat_index*0xb0;
        if ((bool)((*(dword *)seat >> 11) & 1) && !function_0c7070(unit_index) &&
            (g_4e6948->mode == 4 || !function_e68c0(unit_index, 0x1f)) && (buttons & 0x4000000))
            function_e68c0(unit_index, 0x16);
        if (actions & 6)
        {
            if (!function_0c7070(unit_index) || !(1.0f > function_10f690(unit_index, NULL)))
            {
                bool accepted = true;
                if (g_4e6948->mode == 4) function_a9390(unit_index);
                else accepted = function_e68c0(unit_index, 0x1d);
                if (accepted)
                {
                    player_get(player_index)->flags_word |= 0x10;
                    input[0x1c] &= ~6;
                }
            }
        }
    }
    if (g_4e6948->state == 2)
    {
        if (buttons & 0x80) function_1628f0(player_index, 5);
        if (buttons & 0x100) function_1628f0(player_index, 4);
    }
    if ((buttons & 0x10) && *(long *)(unit + 0x238) != NONE)
    {
        function_151ea0(player_index, *(long *)(unit + 0x238));
        function_ccd20(unit_index);
    }
    if (buttons & 0x60)
    {
        long weapon = player_current_weapon(unit_index, 0);
        bool lunge = false;
        bool allowed = false;
        if ((buttons & 0x40) && weapon != NONE)
        {
            if (function_1012c0(weapon))
            {
                long victim = *(long *)(unit + 0x1c8);
                if (*(real *)(unit + 0x1e4) >= 1.0f && function_bae20(victim, 3))
                {
                    point3f victim_position, unit_position;
                    function_b9dd0(victim, &victim_position);
                    function_b9dd0(unit_index, &unit_position);
                    real z = unit_position.z-victim_position.z;
                    real y = unit_position.y-victim_position.y;
                    real x = unit_position.x-victim_position.x;
                    if (z*z + y*y + x*x > 0.809999942779541f) lunge = true;
                }
                allowed = *(signed char *)(player + 0x3f) <= 0 && unit[0x212] == unit[0x216];
            }
            else if (function_101300(weapon)) allowed = true;
        }
        else if ((buttons & 0x20) && *(signed char *)(player + 0x40) <= 0)
        {
            if (!function_1012c0(weapon) || *(signed char *)(player + 0x3f) <= 0) allowed = true;
        }
        if (allowed)
        {
            long target = NONE;
            if (function_bae20(*(long *)(input + 0x30), 3)) target = *(long *)(input + 0x30);
            memset(&request_1b, 0, sizeof(request_1b));
            request_1b.type = 0x1b;
            *(short *)request_1b.arguments = (short)(lunge + 1);
            *(long *)(request_1b.arguments + 4) = target;
            if (function_e6900(unit_index, &request_1b) && lunge)
                player[0x3f] = (byte)game_seconds_to_ticks_round(1.1f);
        }
    }
    if (player_current_weapon(unit_index, 0) != NONE)
    {
        byte *definition = g_4e3b44[*(long *)object_get_unchecked(player_current_weapon(unit_index, 0)) & 0xffff].bytes;
        if ((bool)((*(dword *)(definition + 0x12c) >> 12) & 1)) buttons &= ~0x4000000;
    }
    if (buttons & 0x4000000)
    {
        memset(&request_16, 0, sizeof(request_16));
        request_16.type = 0x16;
        function_e6900(unit_index, &request_16);
    }
    byte *current = object_get_unchecked(unit_index);
    if (*(signed char *)(current + 0x212) != NONE && *(signed char *)(current + 0x213) != NONE)
        *(long *)(input + 0x1e) = *(long *)(unit + 0x214);
    else
    {
        long weapon = player_current_weapon(unit_index, 0);
        if (weapon != NONE)
        {
            byte *definition = g_4e3b44[*(long *)object_get_unchecked(weapon) & 0xffff].bytes;
            if ((bool)((*(dword *)(definition + 0x12c) >> 3) & 1))
            {
                *(long *)(input + 0x1e) = *(long *)(unit + 0x214);
                if (buttons & 0x4010000) function_151b80(player_index, true);
            }
        }
    }
    if (*(long *)(unit + 0x14) == NONE && g_4e6948->state != 2)
    {
        byte *settings = *(byte **)((byte *)g_4e034c + 0xf4);
        long first = game_seconds_to_ticks_round(*(real *)(settings + 0x20));
        long second = game_seconds_to_ticks_round(*(real *)(settings + 0x24));
        real decay = *(real *)(settings + 0x28);
        long weapon = player_current_weapon(unit_index, 0);
        bool local_85417d = weapon != NONE && function_101340(weapon);
        real angle = (real)atan2(*(real *)(input + 0x10), *(real *)(input + 0xc));
        bool moving = magnitude2d((vector2f const *)(input + 0xc)) > *(real *)(settings + 0x30) &&
            angle > *(real *)(settings + 0x34)*-0.01745329238474369f &&
            angle < *(real *)(settings + 0x34)*0.01745329238474369f;
        real remaining = *(short *)(player + 0x17c) - *(short *)(player + 0x17e)*decay;
        if (remaining < 0.0f) { *(short *)(player + 0x17c) = 0; *(short *)(player + 0x17e) = 0; }
        else if (remaining >= first+second) { *(short *)(player + 0x17c) = (short)(first+second); *(short *)(player + 0x17e) = 0; }
        dword activity = buttons;
        bool first_activity = unit_animation_control_channel_playing(unit_index) || *(short *)(input + 0x24) != *(signed char *)(unit + 0x240) || (activity & 0x10000001);
        bool second_activity = function_cc3c0(unit_index) || (activity & 0x4030031) || local_85417d;
        if (first_activity || second_activity)
        {
            long ticks = *(short *)(player + 0x17c) - player_round_ticks(*(short *)(player + 0x17e)*decay);
            *(short *)(player + 0x17c) = (short)(ticks < 0 ? 0 : ticks);
            *(short *)(player + 0x17e) = 0;
            if (first_activity) *(short *)(player + 0x17c) = (short)(*(short *)(player + 0x17c) > first ? first : *(short *)(player + 0x17c));
            if (second_activity) *(short *)(player + 0x17c) = 0;
        }
        if (unit[0xaa] != 0 || !function_e4050(unit_index))
        {
            if (moving) ++*(short *)(player + 0x17c);
            else ++*(short *)(player + 0x17e);
        }
    }
    else *(short *)(player + 0x17c) = *(short *)(player + 0x17e) = 0;
    long first_weapon = player_current_weapon(unit_index, 0);
    long second_weapon = player_current_weapon(unit_index, 1);
    long &target = *(long *)(player + 0x184);
    short &target_node = *(short *)(player + 0x188);
    long &target_age = *(long *)(player + 0x18c);
    if ((first_weapon != NONE && function_101160(first_weapon)) || (second_weapon != NONE && function_101160(second_weapon)))
    {
        if (*(long *)(input + 0x34) != NONE && !(input[0x4c] & 1))
        {
            target = *(long *)(input + 0x34);
            target_node = *(short *)(input + 0x38);
            target_age = 0;
        }
        else if (target != NONE && (real)++target_age * g_510c54->rate > 5.0f)
        {
            target = NONE; target_node = NONE; target_age = 0;
        }
    }
    else { target = NONE; target_node = NONE; target_age = 0; }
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
                function_14f820(index, *(long *)(player + 0x2c), (byte *)&current);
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

