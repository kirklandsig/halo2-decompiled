// @flags /O2 /arch:SSE /Gr
/* The players of the game and the globals they share: their setup for each map, their link to machines, local
   users and controllers, their units and respawning, their settings, and what happens to them in each tick,
   from checking and applying their input to timers, boundaries and pickups. */

#include "base_definitions.h"
#include "globals.h"
#include "game_state_memory.h"
#include "data_array.h"
#include "data_iterator.h"
#include "engine_peer.h"
#include "simulation_view_records.h"
#include <string.h>

/* The globals the players share (0x130 bytes). globals.h declares them as s_index_table. */
struct s_players_globals
{
	long player_count;
	byte unknown04[4];
	short user_count;
	short bound_gamepad_count;
	long players_by_user[4];
	long controller_player_indices[4];
	/* the machines in the game: a bit for each one that is present, and their addresses */
	dword machine_valid_mask;
	s_machine_address machine_addresses[16];
	bool local_machine_valid;
	s_machine_address local_machine_address;
	byte unknown97;
	long local_machine_index;
	/* why the cooperative respawn waits: 0 nothing, 2 a cutscene, 3 the delay, 4 a unit that attacks or
	   dies, 5 an enemy threat, 6 a teammate in the air, 8 a revert of the game */
	short respawn_block_reason;
	bool is_respawn_pending;
	bool bypass_respawn_checks;
	long respawn_delay_ticks;
	short bsp_switch_trigger_index;
	byte unknowna6[0xac - 0xa6];
	long reserved_unit_index;
	byte unknownb0[0x130 - 0xb0];
};

/* Set while the current map restarts. The players are then kept as they are. */
bool g_main_map_restart_in_progress;

void ai_players_reset(void);

static inline void player_index_array_reset(long *indices)
{
	memset(indices, NONE, 4 * sizeof(long));
}

static inline void players_globals_reset(s_players_globals *globals)
{
	globals->user_count = 0;
	globals->bound_gamepad_count = 0;
	player_index_array_reset(globals->players_by_user);
	player_index_array_reset(globals->controller_player_indices);
}

// Allocates the player pool and globals and clears the local user and controller mappings.
// @retail 0x14b4b0
void players_allocate_state(void)
{
	g_player_records = data_new_inlined("players", 0x10, 0x21c, 0, g_game_state_allocator);
	s_players_globals *globals = (s_players_globals *)game_state_reserve_block("players globals", "players_global", sizeof(s_players_globals));
	g_local_player_assignments = (s_index_table *)globals;
	players_globals_reset(globals);
}

// Clears the pointers to the player pool and player globals.
// @retail 0x14b560
void players_clear_storage_references(void)
{
	if (g_player_records)
	{
		g_player_records = 0;
	}
	if (g_local_player_assignments)
	{
		g_local_player_assignments = 0;
	}
}

// Resets the player records, local mappings and AI player links for a new map. A map restart keeps them.
// @retail 0x14b580
void players_reset_on_map_load(void)
{
	if (!g_main_map_restart_in_progress)
	{
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
		s_record_pool *players = g_player_records;

		memset(globals, 0, sizeof(s_players_globals));
		players_globals_reset(globals);
		globals->bsp_switch_trigger_index = NONE;
		globals->reserved_unit_index = NONE;
		globals->respawn_block_reason = 0;
		players->valid = true;
		record_pool_release_all(players);
		void (*reset_players)(void) = ai_players_reset;
		reset_players();
		((s_players_globals *)g_local_player_assignments)->local_machine_index = NONE;
	}
}

// Invalidates the player pool and clears the mappings and AI player links. A map restart keeps them.
// @retail 0x14b600
void players_deactivate_on_map_unload(void)
{
	if (!g_main_map_restart_in_progress)
	{
		g_player_records->valid = false;
		void (*reset_players)(void) = ai_players_reset;
		reset_players();

		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

		globals->player_count = 0;
		players_globals_reset(globals);
	}
}

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : ((value) > (upper) ? (upper) : (value)))

/* The settings a player brings into the game (0x90 bytes). */
struct s_player_settings_block
{
	byte unknown00[0x44];
	char representation_index;
	byte unknown45[0x7c - 0x45];
	char team_index;
	char handicap;
	char active_hopper_level;
	char highest_hopper_level;
	byte unknown80;
	char playlist_access_level;
	byte unknown82[2];
	long rated_playlist_index;
	short adjusted_skill_level;
	short hopper_skill_level;
	long rating_points;
};

/* Each scenario starting location occupies 0x34 bytes. The starting_profiles pointer below refers
   to the same locations as starting_locations in s_scenario_spawn_view. */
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

/* A player model of the globals tag (0xbc bytes): the tag of its unit and the variant the unit is made
   with. */
struct s_player_representation
{
	byte unknown00[0xb4];
	long spawn_tag_index;
	long third_person;
};

struct s_globals_representations_view
{
	byte unknown000[0x138];
	long representation_count;
	s_player_representation *representations;
};

/* The appearance of a player, at +0x84 of its record. */
struct s_player_appearance
{
	byte unknown00[4];
	char representation_index;
	byte primary_change;
	byte secondary_change;
	byte flags;
};

/* A player record (0x21c bytes). */
struct s_player
{
	short salt;
	union
	{
		struct
		{
			word connected : 1;
			word has_left : 1;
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
	short sprint_ticks;
	short sprint_rest_ticks;
	byte unknown180[0x184 - 0x180];
	long latched_object_index;
	short latched_node_index;
	byte unknown18a[2];
	long latched_ticks;
	byte unknown190[0x218 - 0x190];
	short spawn_count;
	byte unknown21a[2];
};

/* An element of g_object_headers (12 bytes). */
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
	return (s_player *)g_player_records->data + (player_index & 0xffff);
}

PRIVATE bool player_appearance_get_function_value(long name, s_player_appearance const *appearance, real *value);

/* The same test as game_engine_is_team_game, as an inline function. */
static inline bool game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game_options->variant_flags.bit0;

	return result;
}

// Clamps the player's settings. Campaign starts with team 1 and uses the first starting location that
// specifies a model, or model 0 if none does. In team games, a team outside the match becomes NONE.
// @retail 0x14bc80
void player_configuration_verify(s_player_settings_block *configuration)
{
	s_scenario_starting_profiles_view *scenario = (s_scenario_starting_profiles_view *)g_scenario;
	s_globals_representations_view *globals = (s_globals_representations_view *)g_globals_tag;

	if (g_current_game_options->state == 1)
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
		/* Written this way to match the original's code, which stores the team first. */
		*(char volatile *)&configuration->team_index = 1;
		*(char volatile *)&configuration->representation_index = (char)representation_index;
	}

	if (configuration->representation_index != NONE)
	{
		configuration->representation_index = PIN(configuration->representation_index, 0, globals->representation_count - 1);
	}
	if (configuration->active_hopper_level != NONE)
	{
		configuration->active_hopper_level = PIN(configuration->active_hopper_level, 0, 0x7f);
	}
	if (configuration->highest_hopper_level != NONE)
	{
		configuration->highest_hopper_level = PIN(configuration->highest_hopper_level, 0, 0x7f);
	}

	if (configuration->rated_playlist_index != NONE && configuration->rated_playlist_index >= 0 && configuration->rated_playlist_index < 16)
	{
		configuration->rating_points = PIN(configuration->rating_points, 0, 0x3fffffff);
		configuration->adjusted_skill_level = PIN(configuration->adjusted_skill_level, 0, 0x7f);
		configuration->hopper_skill_level = PIN(configuration->hopper_skill_level, 0, 0x7f);
	}
	else
	{
		configuration->rated_playlist_index = NONE;
		configuration->rating_points = NONE;
		configuration->hopper_skill_level = NONE;
		configuration->adjusted_skill_level = NONE;
	}

	configuration->handicap = PIN(configuration->handicap, 0, 3);
	if (PIN(configuration->playlist_access_level, 0, 7) != configuration->playlist_access_level)
	{
		configuration->playlist_access_level = 0;
	}

	if (game_has_teams() && configuration->team_index != NONE && !(g_multiplayer_match_state->wa & (1 << configuration->team_index)))
	{
		configuration->team_index = NONE;
	}
}

// Gets a value of a player's appearance for a tag function, by the string id of the function's name. Without
// a player the value is 0 and the result false.
// @retail 0x14cca0
bool player_get_function_value(long player_index, long name, real *value)
{
	real result = 0.0f;
	bool found = false;

	if (player_index != NONE)
	{
		s_player *player = &((s_player *)g_player_records->data)[player_index & 0xffff];

		found = player_appearance_get_function_value(name, &player->appearance, &result);
	}

	*value = result;
	return found;
}

// Returns the emblem's foreground index divided by 64 or background index divided by 32 for those names.
// Flag bit 0 gives 0 when set and 1 when clear. Bits 1 and 2 give 1 when set and -1 when clear.
// One name always gives 1. Unknown names give 0 and still return true.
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
	real ticks = g_game_time_globals->ticks_per_second * seconds;
	long result;

	__asm
	{
		fld ticks
		fistp result
	}
	return result;
}

// Starts the three seconds after which missing players may respawn, unless a respawn is pending already.
// @retail 0x14cd80
void players_start_countdown(void)
{
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

	if (!globals->is_respawn_pending)
	{
		globals->is_respawn_pending = true;
		globals->bypass_respawn_checks = false;
		globals->respawn_delay_ticks = game_seconds_to_ticks_round(3.0f);
	}
}

/* What a player's input aims at (8 bytes). Type 0 is no target; the valid types are 0 to 8. */
struct s_player_action_target_reference
{
	long type;
	long index;
};

struct s_player_action_target
{
	s_player_action_target_reference reference;
	long melee_target_index;
};

/* The targeting weights of a player's input (0xc bytes at +0x4c). Both scores are from 0 to 1. */
struct s_player_action_unknown4c
{
	word flags;
	byte unknown02[2];
	real primary_score;
	real secondary_score;
};

/* The buttons of a player's input as bits. */
struct s_player_action_buttons
{
	dword crouch_requested : 1;
	dword unknown1 : 3;
	dword equipment_requested : 1;
	dword melee_requested : 1;
	dword unknown6 : 10;
	dword primary_fire_held : 1;
	dword secondary_fire_held : 1;
	dword unknown18 : 8;
	dword grenade_requested : 1;
	dword unknown27 : 1;
	dword reload_requested : 1;
	dword unknown29 : 3;
};

/* The weapons a unit is to hold: an identifier of the choice and the slots of its two weapons. */
struct s_unit_weapon_set
{
	short identifier;
	char primary_index;
	char secondary_index;
};

/* The input of a player for one tick (0x5c bytes). In flags, bits 0, 2 and 3 tell that the action input is
   down, pressed or released in this tick, and bit 1 asks to use the target. Bits 4, 6 and 7 are the same
   three for the second weapon. Bit 5 requests a weapon pickup and bit 8 is the confirm button. */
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
	real main_weapon_pressure;
	real offhand_weapon_pressure;
	union
	{
		struct
		{
			byte unknown1c;
			byte confirm_flags;
		};
		word flags;
	};
	union
	{
		struct
		{
			short weapon_set_identifier;
			char weapon_index;
			char grenade_index;
		};
		s_unit_weapon_set desired_weapons;
	};
	short next_grenade_index;
	short desired_zoom_level;
	byte unknown26[2];
	s_player_action_target target;
	long target_object_index;
	long target_marker_index;
	long aimed_player_index;
	byte unknown40[0x4c - 0x40];
	s_player_action_unknown4c targeting_weights;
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
	value->primary_score = 0.0f;
	value->secondary_score = 0.0f;
}

// Clears an action: no input, no target and no change of weapons, grenades or zoom.
// @retail 0x14d040
void player_action_initialize(s_player_action *action)
{
	memset(action, 0, sizeof(s_player_action));
	action->weapon_set_identifier = NONE;
	action->weapon_index = NONE;
	action->grenade_index = NONE;
	action->next_grenade_index = NONE;
	action->desired_zoom_level = NONE;
	player_action_unknown4c_clear(&action->targeting_weights);
	action->target_object_index = NONE;
	action->target_marker_index = NONE;
	action->aimed_player_index = NONE;
	s_player_action_target *target = &action->target;
	player_action_target_clear(target);
	target->reference.index = NONE;
	target->melee_target_index = NONE;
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

// Checks input ranges, slot numbers and target references. Both weapon pressures must be finite, but only
// the main pressure must be between 0 and 1. A nonzero targeting score or weight flag bit 0 needs a target.
// @retail 0x14d0a0
bool player_action_input_has_valid_values(s_player_action const *action)
{
	if (!action)
	{
		return false;
	}

	if (!real_value_is_finite(action->facing_pitch) || !real_value_is_finite(action->facing_yaw) ||
		!real_value_is_finite(action->main_weapon_pressure) || !real_value_is_finite(action->offhand_weapon_pressure))
	{
		return false;
	}

	if (!(action->main_weapon_pressure >= 0.0f && action->main_weapon_pressure <= 1.0f))
	{
		return false;
	}

	if (!real_value_is_finite(action->throttle_i) || !real_value_is_finite(action->throttle_j))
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
	if (action->next_grenade_index != NONE && (action->next_grenade_index < 0 || action->next_grenade_index >= 2))
	{
		return false;
	}
	if (action->desired_zoom_level != NONE && (action->desired_zoom_level < 0 || action->desired_zoom_level >= 4))
	{
		return false;
	}
	if (action->confirm_flags & 0xfe)
	{
		return false;
	}

	bool valid_values = action->targeting_weights.primary_score >= 0.0f && action->targeting_weights.primary_score <= 1.0f &&
		action->targeting_weights.secondary_score >= 0.0f && action->targeting_weights.secondary_score <= 1.0f;

	bool active = action->targeting_weights.primary_score != 0.0f || action->targeting_weights.secondary_score != 0.0f || (action->targeting_weights.flags & 1);

	if (active)
	{
		if (!valid_values || action->target_object_index == NONE)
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
void simulation_entity_mark_changed(long index, dword mask);

static inline void player_connection_changed(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long slot = g_multiplayer_match_state->slots[(short)player_index];

		if (slot != NONE)
		{
			simulation_entity_mark_changed(slot, 0x200);
		}
	}
}

// Network clients (mode 4) leave connection updates to the host. For players still in the game, a change
// in machine readiness marks the simulation slot for update if present. Only a new connection calls the
// engine directly.
// @retail 0x14d2a0
void players_update_connections(void)
{
	if (g_current_game_options->mode != 4)
	{
		s_record_pool_iterator iterator;
		s_player *player;

		iterator.data = g_player_records;
		iterator.index = NONE;
		while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			if (player->flags.has_left)
			{
				continue;
			}

			bool connected = simulation_machine_is_ready(&player->machine_address);

			if (TEST_FLAG(player->flags_word, 0) != connected)
			{
				SET_FLAG(player->flags_word, 0, connected);
				if (connected)
				{
					c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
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

// Returns the first local user slot with a player, or NONE.
// @retail 0x14dde0
long players_first_active_local_player(void)
{
	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (globals->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Kept out of line to match the original's code; local_player_next_inline in globals.h is the inline copy. */
__declspec(noinline) long players_next_active_local_player(long index);

// Returns the next local user slot with a player, starting at the first for NONE, or NONE after the last.
// @retail 0x14de10
long players_next_active_local_player(long index)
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
		if (((s_players_globals *)g_local_player_assignments)->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Returns the full index, with its salt, of the player at a slot of the pool.
// @retail 0x14de50
long player_index_from_absolute_index(long index)
{
	return data_datum_index(g_player_records, index);
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

struct s_unit_player_view
{
	byte unknown000[0x13c];
	long player_index;
};

// Returns the player that controls a unit, or NONE if there is none or the object is not a unit.
// @retail 0x14de90
long unit_get_player_index(long unit_index)
{
	s_unit_player_view *unit = (s_unit_player_view *)object_try_get(unit_index, 3);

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
	word body_depleted : 1;
	word shield_depleted : 1;
};

static inline byte *object_get_unchecked(long object_index)
{
	return ((s_object_header_entry *)g_object_headers->data)[object_index & 0xffff].object;
}

// Finds the first player unit with a depleted shield, which holds back a checkpoint.
// @retail 0x14deb0
bool __stdcall players_find_shield_depleted_unit(long *unit_index)
{
	s_record_pool_iterator iterator;
	s_player *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE &&
			TEST_FIELD_BIT(((s_unit_flags_view *)object_get_unchecked(player->unit_index))->shield_depleted))
		{
			*unit_index = player->unit_index;
			return true;
		}
	}
	return false;
}

/* The fields read below of a unit, its vehicle and their root object. The object kind is 0 for a biped and 1
   for a vehicle. */
struct s_unit_vehicle_view
{
	long definition_index;
	struct
	{
		dword unknown_bits : 18;
		dword is_outside_bsp : 1;
	} flags;
	byte unknown08[0x14 - 0x8];
	long parent_index;
	byte unknown18[0xaa - 0x18];
	byte object_kind;
	byte unknownab[0x348 - 0xab];
	byte biped_flags;
	byte unknown349[3];
	byte airborne_ticks;
};

struct s_vehicle_definition_view
{
	byte unknown000[0x1ec];
	struct
	{
		dword unknown_bits : 6;
		dword riders_can_fall : 1;
	} flags;
};

struct s_tag_instance_view
{
	byte unknown00[8];
	byte *data;
	byte unknown0c[4];
};

/* The object of a player's unit. Written this way to match the original's code, which reads the unit index
   twice. */
static inline s_unit_vehicle_view *player_unit_object(s_player *player)
{
	return (s_unit_vehicle_view *)object_get_unchecked(player->unit_index);
}

long object_get_controlling_parent(long object_index);
bool biped_is_airborne(long object_index);

// Finds the first player unit that holds back a checkpoint because it is in the air or outside the BSP. For a
// rider of an airborne vehicle that its riders can fall from, the index is that of the unit's parent object.
// @retail 0x14df40
bool __stdcall players_find_ungrounded_unit(long *unit_index)
{
	s_data_datum_iterator iterator;

	iterator.data = g_player_records;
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

		if (TEST_FIELD_BIT(((s_unit_vehicle_view *)object_get_unchecked(root_index))->flags.is_outside_bsp))
		{
			*unit_index = player->unit_index;
			return true;
		}

		if (unit_object->parent_index == NONE)
		{
			if (unit_object->object_kind == 0)
			{
				if (biped_is_airborne(player->unit_index) || (unit_object->biped_flags & 1))
				{
					*unit_index = player->unit_index;
					return true;
				}
			}
			else if (unit_object->object_kind == 1 && unit_object->airborne_ticks > 0)
			{
				*unit_index = player->unit_index;
				return true;
			}
		}
		else
		{
#pragma inline_depth(0)
			s_unit_vehicle_view *vehicle = (s_unit_vehicle_view *)object_try_get(object_get_controlling_parent(unit_object->parent_index), 2);
#pragma inline_depth()

			if (vehicle &&
				TEST_FIELD_BIT(((s_vehicle_definition_view *)g_tag_instances[vehicle->definition_index & 0xffff].bytes)->flags.riders_can_fall) &&
				vehicle->airborne_ticks > 0)
			{
				*unit_index = unit_object->parent_index;
				return true;
			}
		}
	}
	return false;
}

void camera_effects_request_flash(s_speed_request *request, s_speed_slot *slot, real scale);

static inline void player_speed_request(short user_index, s_speed_request *request)
{
	long index = user_index;

	if (index != NONE)
	{
		camera_effects_request_flash(request, &g_camera_effects_globals->slots[index], 1.0f);
	}
}

// Requests a two-second screen flash for a local player who picks up a shield overcharge.
// @retail 0x14ea20
void player_request_shield_overcharge_flash(long player_index)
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

// Requests a two-second screen flash for a local player who picks up camouflage.
// @retail 0x14eb10
void player_request_camouflage_flash(long player_index)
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

// Requests a two-second screen flash at half strength for a local player whose health a pickup restores.
// @retail 0x14ec00
void player_request_healing_flash(long player_index)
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
	real flashlight_brightness;
	byte unknown268[0x2b0 - 0x268];
	real camouflage_strength;
};

static inline s_unit_speed_view *player_unit_get(long unit_index)
{
	return (s_unit_speed_view *)((s_object_header_entry *)g_object_headers->data)[unit_index & 0xffff].object;
}

// Returns whether any player unit has reached full camouflage.
// @retail 0x14ece0
bool players_any_is_fully_camouflaged(void)
{
	s_record_pool_iterator iterator;
	s_player *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE && player_unit_get(player->unit_index)->camouflage_strength == 1.0f)
		{
			return true;
		}
	}
	return false;
}

// Returns whether the flashlight on any player unit has reached full brightness.
// @retail 0x14ed80
bool players_any_flashlight_is_on(void)
{
	s_record_pool_iterator iterator;
	s_player *player;

	iterator.data = g_player_records;
	iterator.index = NONE;
	while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (player->unit_index != NONE && player_unit_get(player->unit_index)->flashlight_brightness == 1.0f)
		{
			return true;
		}
	}
	return false;
}


/* Clamps the model index, then substitutes models 2 and 3 for 0 and 1 in multiplayer. Returns the unit tag
   through field_b4 and the variant through third_person, or NONE for both if the final index is invalid.
   Either output may be omitted. */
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
		if (index > ((s_globals_representations_view *)g_globals_tag)->representation_count - 1)
		{
			index = ((s_globals_representations_view *)g_globals_tag)->representation_count - 1;
		}
	}

	if (g_current_game_options->state == 2)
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

	if (index >= 0 && index < ((s_globals_representations_view *)g_globals_tag)->representation_count)
	{
		s_player_representation *representation = &((s_globals_representations_view *)g_globals_tag)->representations[index];

		first = representation->spawn_tag_index;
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
void first_person_user_set_unit(long unit_index, long user_index, long representation_index);

/* Gives a player a local user slot, or takes it away for NONE, and points the controls and the first-person
   view of the slot at the player's unit. A player that has another slot gives that up first. */
// @retail 0x14f190
void __stdcall player_set_local_user(long player_index, long user_index)
{
	s_player *player = &((s_player *)g_player_records->data)[player_index & 0xffff];

	if (player->user_index != user_index)
	{
		if (user_index == NONE)
		{
			player_control_set_unit(player->user_index, NONE);
			first_person_user_set_unit(NONE, player->user_index, NONE);
			((s_players_globals *)g_local_player_assignments)->players_by_user[player->user_index] = NONE;
			((s_players_globals *)g_local_player_assignments)->user_count--;
			player->user_index = NONE;
		}
		else
		{
			player_set_local_user(player_index, NONE);
			player->user_index = (short)user_index;
			((s_players_globals *)g_local_player_assignments)->players_by_user[user_index] = player_index;
			((s_players_globals *)g_local_player_assignments)->user_count++;
			player_control_set_unit(player->user_index, player->unit_index);

			long representation_index = player->appearance.representation_index;

			if (g_current_game_options->state == 2)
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
			first_person_user_set_unit(player->unit_index, player->user_index, representation_index);
		}
	}
}

// Gives a player a local controller, or takes it away for NONE, and keeps the controller map and count right.
// @retail 0x14f270
void __stdcall player_update_controller_binding(long player_index, long controller_index)
{
	s_player *player = &((s_player *)g_player_records->data)[player_index & 0xffff];

	if (player->controller_index != controller_index)
	{
		if (controller_index == NONE)
		{
			((s_players_globals *)g_local_player_assignments)->controller_player_indices[player->controller_index] = NONE;
			((s_players_globals *)g_local_player_assignments)->bound_gamepad_count--;
			player->controller_index = NONE;
		}
		else
		{
			player_update_controller_binding(player_index, NONE);
			player->controller_index = controller_index;
			((s_players_globals *)g_local_player_assignments)->controller_player_indices[controller_index] = player_index;
			((s_players_globals *)g_local_player_assignments)->bound_gamepad_count++;
		}
	}
}

struct s_location;
struct s_effect_owner;
struct s_tail_traits;
struct s_marker_position_angle;
void marker_record_get_position_and_angle(s_marker_position_angle const *, point3f *, real *);
void object_set_position_and_axes(long, point3f const *, vector3f const *, vector3f const *, s_location const *, bool);
void object_hide_or_show(long, bool);
void object_make_active(long);
bool object_root_is_in_clusters(long);
void __stdcall object_relink_attached_lights(long, long, long, long, bool);
void object_refresh_cluster_record(long);
void __stdcall object_request_deletion(long);
void object_placement_set_defaults(void *, long, long, s_effect_owner const *);
long __stdcall object_new_from_placement(void *);
void __stdcall simulation_object_create_entities(long);
void simulation_object_mark_changed(long, dword);
void game_engine_give_starting_equipment(long);
s_tail_traits *player_get_saved_loadout(long);
bool unit_apply_loadout(byte const *, long);
void unit_apply_starting_profile(long, short, bool, bool);
void motion_sensor_reset(long);
void camera_effects_clear_flash(long);
void players_update_dead_flags(void);
void player_set_unit(long player_index, long unit_index);
long player_choose_spawn_location(long player_index, long tag_index, bool deterministic, bool preserve_counter);
bool game_engine_get_player_colors(s_player_appearance const *appearance, short team_index, color3f *colors);
void __stdcall camera_observer_reset(void *player);

/* The fields of a player record that player_spawn_unit uses. */
struct s_player_spawn_view
{
	short salt;
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word is_initial_spawn : 1;
	word flag4 : 1;
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 1;
	word has_requested_boot : 1;
	word can_request_boot : 1;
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
	short sprint_ticks;
	short sprint_rest_ticks;
	byte unknown180[0x194 - 0x180];
	long spawn_protection_ticks;
	long effect_timers;
};

/* The creation data of a new object (0xc4 bytes), first filled in by object_placement_set_defaults. */
struct s_player_unit_placement
{
	byte unknown00[0xc];
	long third_person_variant;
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
	dword emblem_settings;
	byte unknownac[0xc4 - 0xac];
};

/* The starting profiles and starting locations of the scenario. */
struct s_scenario_spawn_view
{
	byte unknown000[0x12];
	byte scenario_flags;
	byte unknown013[0xf8 - 0x13];
	long starting_profile_count;
	void *starting_profiles;
	long starting_location_count;
	s_scenario_starting_profile_view *starting_locations;
};

static inline s_players_globals *players_get_globals()
{
	return (s_players_globals *)g_local_player_assignments;
}

/* Restores a living unit kept for the campaign player or uses a reserved or new unit at a spawn point.
   Multiplayer supplies starting equipment. Elsewhere a new unit can use a saved loadout or starting profile.
   Clients (mode 4) succeed without creating a unit. Success sets the spawn protection timer to one second. */
// @retail 0x14f2e0
bool __stdcall player_spawn_unit(long player_index)
{
	s_player_spawn_view *player = (s_player_spawn_view *)player_get(player_index);
	bool result = false;
	long unit_index;

	if (g_current_game_options->state == 1)
	{
		unit_index = player->kept_unit_index;
		player->kept_unit_index = NONE;
		if (unit_index != NONE)
		{
			if (TEST_FIELD_BIT(((s_unit_flags_view *)object_get_unchecked(unit_index))->body_depleted))
			{
				object_request_deletion(unit_index);
			}
			else
			{
				object_make_active(unit_index);
				byte *unit = object_get_unchecked(unit_index);
				if (unit[4] & 1)
				{
					*(dword *)(unit + 4) &= ~1;
					if (object_root_is_in_clusters(unit_index))
					{
						object_relink_attached_lights(unit_index, 0, 1, 0, false);
					}
					object_refresh_cluster_record(unit_index);
				}
				player_set_unit(player_index, unit_index);
				result = true;
			}
		}
	}

	if (!result)
	{
		if (g_current_game_options->mode == 4)
		{
			result = true;
		}
		else
		{
			long tag_index = NONE;
			long third_person = NONE;

			player_get_representation(player_index, &tag_index, &third_person);
			short location_index = (short)player_choose_spawn_location(player_index, tag_index, true, false);
			if (location_index != NONE && tag_index != NONE)
			{
				s_players_globals *globals = players_get_globals();
				bool reused = false;

				if (globals->reserved_unit_index != NONE && object_try_get(globals->reserved_unit_index, 3))
				{
					s_scenario_spawn_view *scenario = (s_scenario_spawn_view *)g_scenario;
					s_marker_position_angle const *location = (s_marker_position_angle const *)&scenario->starting_locations[location_index];
					point3f position;
					real facing;
					vector3f forward;

					marker_record_get_position_and_angle(location, &position, &facing);
					forward.i = (real)cos(facing);
					forward.j = (real)sin(facing);
					forward.k = 0.0f;
					object_set_position_and_axes(players_get_globals()->reserved_unit_index, &position, &forward, g_real_math_up3d, NULL, false);
					globals = players_get_globals();
					object_hide_or_show(globals->reserved_unit_index, false);
					object_make_active(globals->reserved_unit_index);
					unit_index = players_get_globals()->reserved_unit_index;
					players_get_globals()->reserved_unit_index = NONE;
					reused = true;
				}
				else
				{
					s_scenario_spawn_view *scenario = (s_scenario_spawn_view *)g_scenario;
					s_marker_position_angle const *location = (s_marker_position_angle const *)&scenario->starting_locations[location_index];
					s_player_unit_placement creation;
					real facing;
					color3f colors[4];

					object_placement_set_defaults(&creation, tag_index, NONE, NULL);
					creation.third_person_variant = third_person;
					marker_record_get_position_and_angle(location, &creation.position, &facing);
					creation.forward.i = (real)cos(facing);
					creation.forward.j = (real)sin(facing);
					creation.forward.k = 0.0f;
					creation.up = *g_real_math_up3d;
					creation.player_index = player_index;
					creation.team_index = player->team_index;
					creation.emblem_settings = *(dword *)((byte *)player + 0x89);
					if (game_engine_get_player_colors(&player->appearance, player->team_index, colors))
					{
						creation.change_color_mask |= 0xf;
						memcpy(creation.colors, colors, sizeof(colors));
					}
					unit_index = object_new_from_placement(&creation);
				}

				if (unit_index != NONE)
				{
					player_set_unit(player_index, unit_index);
					simulation_object_create_entities(unit_index);
					simulation_object_mark_changed(unit_index, 0x400);
					if (g_current_game_options->state == 2)
					{
						game_engine_give_starting_equipment(unit_index);
					}
					else if (!reused)
					{
						s_scenario_spawn_view *scenario = (s_scenario_spawn_view *)g_scenario;
						bool initial = !TEST_FIELD_BIT(player->is_initial_spawn);
						long profile_index = initial ? 1 : 0;
						bool loaded = false;

						if (profile_index > scenario->starting_profile_count - 1)
						{
							profile_index = scenario->starting_profile_count - 1;
						}
						if (!initial && (scenario->scenario_flags & 0x20))
						{
							s_tail_traits *loadout = player_get_saved_loadout(player_index);
							if (loadout)
							{
								loaded = unit_apply_loadout((byte const *)loadout, unit_index);
							}
						}
						if (!loaded && profile_index >= 0 && profile_index < scenario->starting_profile_count)
						{
							unit_apply_starting_profile(unit_index, (short)profile_index, true, initial);
						}
					}
					result = true;
				}
			}
		}
	}

	if (result)
	{
		memset(&player->effect_timers, 0, sizeof(player->effect_timers));
		player->has_requested_boot = false;
		player->can_request_boot = false;
		player->sprint_ticks = 0;
		player->sprint_rest_ticks = 0;
		if (player->user_index != NONE)
		{
			motion_sensor_reset(player->user_index);
		}
		player->spawn_protection_ticks = g_game_time_globals->ticks_per_second;
		if (player->user_index != NONE)
		{
			camera_effects_clear_flash(player->user_index);
		}
		if (player->user_index != NONE)
		{
			camera_observer_reset(&g_camera_observer_cameras[player->user_index]);
		}
		players_update_dead_flags();
		player->is_initial_spawn = false;
	}

	return result;
}

/* Sets which machine is the local one, NULL for none. When that changes, all players lose their local users
   and controllers, and the players of the local machine take theirs. */
// @retail 0x14c880
void players_set_local_machine(s_machine_address const *machine_address)
{
	bool valid = machine_address != NULL;
	long machine_index = NONE;

	if (machine_address != NULL)
	{
		s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

		/* The loop repeats the bound check to match the original's code. */
		{ long i = 0; if (i < 16) { do {
			if (TEST_FLAG(globals->machine_valid_mask, i) &&
				memcmp(machine_address, &globals->machine_addresses[i], sizeof(s_machine_address)) == 0)
			{
				machine_index = i;
			}
		
i++; } while (i < 16); } }
	}

	s_players_globals *globals = (s_players_globals *)g_local_player_assignments;

	if (valid != globals->local_machine_valid ||
		valid && memcmp(machine_address, &globals->local_machine_address, sizeof(s_machine_address)) != 0 ||
		machine_index != globals->local_machine_index)
	{
		s_record_pool_iterator iterator;
		s_player *player;

		iterator.data = g_player_records;
		iterator.index = NONE;
		while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
		{
			player_set_local_user(iterator.datum_index, NONE);
			player_update_controller_binding(iterator.datum_index, NONE);
		}

		globals = (s_players_globals *)g_local_player_assignments;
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
			iterator.data = g_player_records;
			iterator.index = NONE;
			while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
			{
				if (player->machine_index == ((s_players_globals *)g_local_player_assignments)->local_machine_index)
				{
					player_set_local_user(iterator.datum_index, player->machine_user_index);
					player_update_controller_binding(iterator.datum_index, player->machine_controller_index);
				}
			}
		}
	}
}

/* Reduces held input to new input: a button of the mask 0x16100074 counts only in the tick it goes down, and
   both action inputs get their pressed and released bits. After an action has used up one of them (bits 4
   and 5 of the player's flags), that input does nothing until it is let go. */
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

void new_hud_clear_drawn_status(long index);
void __stdcall unit_set_active(long unit_index, bool active);
void game_engine_on_local_player_spawned(long index);
real game_engine_get_maximum_shield(long player_index, long type);
void players_update_dead_flags(void);

struct s_unit_player_assignment
{
	byte unknown00[0xd4];
	long replicated_unit_index;
	byte unknownd8[0xf0 - 0xd8];
	real shield_vitality;
	byte unknownf4[0x13c - 0xf4];
	long player_index;
	long previous_player_index;
};

/* Moves a player to another unit, or to none: unlinks the old unit, links the new one and tells the player's
   controls and first-person view. In a match the new unit starts with the maximum shield. Each unit is
   looked up twice to match the original's code. */
// @retail 0x14cad0
void player_set_unit(long player_index, long unit_index)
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
				first_person_user_set_unit(NONE, player->user_index, NONE);
			}
			unit->player_index = NONE;
			unit->previous_player_index = player_index;
			s_unit_player_assignment *object = (s_unit_player_assignment *)object_get_unchecked(player->unit_index);
			if (object->replicated_unit_index != NONE)
			{
				simulation_entity_mark_changed(object->replicated_unit_index, 0x400);
			}
			unit_set_active(player->unit_index, false);
			player->unit_index = NONE;
		}
		if (player->user_index != NONE)
		{
			new_hud_clear_drawn_status(player->user_index);
		}
		player->latched_buttons = 0;
		player->latched_flags = 0;
		player->sprint_ticks = 0;
		player->sprint_rest_ticks = 0;
		if (unit_index != NONE)
		{
			unit = (s_unit_player_assignment *)object_get_unchecked(unit_index);
			unit->player_index = player_index;
			unit->previous_player_index = NONE;
			s_unit_player_assignment *object = (s_unit_player_assignment *)object_get_unchecked(unit_index);
			if (object->replicated_unit_index != NONE)
			{
				simulation_entity_mark_changed(object->replicated_unit_index, 0x400);
			}
			unit_set_active(unit_index, true);
			player->unit_index = unit_index;
			player->previous_unit_index = NONE;
			if (player->user_index != NONE)
			{
				player_control_set_unit(player->user_index, unit_index);
				long representation = player->appearance.representation_index;
				if (g_current_game_options->state == 2)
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
				first_person_user_set_unit(unit_index, player->user_index, representation);
				game_engine_on_local_player_spawned(player->user_index);
			}
			if (g_game_engine_table[g_multiplayer_match_state->engine_index])
			{
				unit->shield_vitality = game_engine_get_maximum_shield(player_index, 2);
			}
		}
		players_update_dead_flags();
	}
}

void game_results_rearrange_players(void);
void objects_notify_player_removed(long player_index);

// Detaches the unit, user and controller, releases the player record and notifies the game engine.
// @retail 0x14c540
void player_release_slot(long player_index)
{
	if (g_current_game_options->state == 1)
	{
		for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			if (g_ai_player_records[i].player_index == player_index)
			{
				g_ai_player_records[i].player_index = NONE;
			}
		}
	}
	player_set_unit(player_index, NONE);
	player_set_local_user(player_index, NONE);
	player_update_controller_binding(player_index, NONE);
	record_pool_release(g_player_records, player_index);
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		long slot = g_multiplayer_match_state->slots[(short)player_index];
		if (slot != NONE)
		{
			simulation_entity_mark_changed(slot, 0x7ff);
		}
		game_results_rearrange_players();
	}
	objects_notify_player_removed(player_index);
}


bool object_change_color_store(long object_index, long index, point3f const *point);
void __stdcall object_choose_tint_colors(long object_index, dword color_mask, color3f const *colors);
bool game_engine_get_player_colors(s_player_appearance const *appearance, short team_index, color3f *colors);

// Gives an object the emblem and colors of a player, and also the player's team if it is a biped or vehicle.
// @retail 0x14bfc0
void player_apply_object_appearance(long player_index, long object_index)
{
    s_player *player = player_get(player_index);
    byte *object = object_get_unchecked(object_index);
    if ((1 << object[0xaa]) & 3)
        *(short *)(object + 0x138) = (short)*(char *)((byte *)player + 0xc0);
    *(long *)(object + 0x24) = *(long *)((byte *)player + 0x89);
    color3f colors[4];
    if (game_engine_get_player_colors(&player->appearance, (short)*(char *)((byte *)player + 0xc0), colors))
    {
        object_change_color_store(object_index, 0, (point3f *)&colors[0]);
        object_change_color_store(object_index, 1, (point3f *)&colors[1]);
        object_change_color_store(object_index, 2, (point3f *)&colors[2]);
        object_change_color_store(object_index, 3, (point3f *)&colors[3]);
    }
    else
        object_choose_tint_colors(object_index, 0, NULL);
}


void game_engine_on_player_index_changed(long previous_index, long player_index);
void ai_player_add(long player_index);
struct s_object_values;
void game_engine_swap_player_statistics(long first, s_object_values *table, long second);
void player_leave_game(long player_index);

static inline s_player *player_get_absolute(long index)
{
    s_player *result = NULL;
    s_record_pool *data = g_player_records;
    if (index != NONE && index >= 0 && index < data->high_water_index)
    {
        s_player *player = (s_player *)(data->data + data->size * index);
        if (player->salt != 0)
            result = player;
    }
    return result;
}

// Swaps two slots, either of which may be empty. Match statistics follow the slot swap.
// The game engine and AI receive each moved player's new index.
// @retail 0x14c320
void players_swap_slots(long first, long second)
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
        first_old = data_datum_index(g_player_records, *first_reference);
        first_copy = *first_player;
        record_pool_release(g_player_records, first_old);
    }
    if (second_player)
    {
        second_old = data_datum_index(g_player_records, *second_reference);
        second_copy = *second_player;
        record_pool_release(g_player_records, second_old);
    }
    if (first_old != NONE)
    {
        first_new = record_pool_allocate_at_index(g_player_records, *second_reference);
        s_player *player = player_get(first_new);
        *player = first_copy;
        player->salt = (short)(first_new >> 16);
    }
    if (second_old != NONE)
    {
        second_new = record_pool_allocate_at_index(g_player_records, *first_reference);
        s_player *player = player_get(second_new);
        *player = second_copy;
        player->salt = (short)(second_new >> 16);
    }
    if (g_game_engine_table[g_multiplayer_match_state->engine_index])
        game_engine_swap_player_statistics(*first_reference, (s_object_values *)((byte *)g_multiplayer_match_state + 0x304), *second_reference);
    if (first_old != NONE)
    {
        game_engine_on_player_index_changed(first_old, first_new);
        if (g_current_game_options->state == 1)
        {
            for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
                if (g_ai_player_records[i].player_index == first_old)
                    g_ai_player_records[i].player_index = NONE;
        }
        ai_player_add(first_new);
    }
    if (second_old != NONE)
    {
        game_engine_on_player_index_changed(second_old, second_new);
        if (g_current_game_options->state == 1)
        {
            for (long i = 0; i < MAXIMUM_AI_PLAYERS; i++)
                if (g_ai_player_records[i].player_index == second_old)
                    g_ai_player_records[i].player_index = NONE;
        }
        ai_player_add(second_new);
    }
}

// Replaces the list of up to 16 machines. Players follow their machine's address to its new index, and the
// players of machines that are gone leave the game.
// @retail 0x14c630
void players_set_machines(dword valid_mask, s_machine_address const *addresses)
{
    dword const *valid_reference = &valid_mask;
    s_machine_address const *const *addresses_reference = &addresses;
    s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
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
    iterator.data = g_player_records;
    iterator.index = NONE;
    while ((player = (s_player *)data_iterator_next_inlined(&iterator)) != NULL)
    {
        if (player->machine_index != NONE && remapping[player->machine_index] == NONE)
            player_leave_game(iterator.datum_index);
    }
    globals = (s_players_globals *)g_local_player_assignments;
    globals->machine_valid_mask = *valid_reference;
    memcpy(globals->machine_addresses, *addresses_reference, sizeof(globals->machine_addresses));
    iterator.data = g_player_records;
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
void game_engine_kill_player_changing_team(long player_index, short old_team);
void game_engine_on_player_team_changed(long player_index, short old_team);
void game_engine_on_player_handicap_changed(short old_value, short new_value, long player_index);

void __stdcall player_set_configuration(long player_index, dword const *configuration);

// Keeps the original settings and checks the new team before replacing the active settings.
// The name comparison has no effect on the result and stays to match the original's code.
static __forceinline void player_configuration_apply(long player_index, dword const *configuration)
{
    s_player *player = player_get(player_index);
    s_player_settings_block *current = (s_player_settings_block *)((byte *)player + 0x44);
    s_player_settings_block previous = *current;
    *(s_player_settings_block *)((byte *)player + 0xd4) = *(s_player_settings_block const *)configuration;
    s_player_settings_block verified = *(s_player_settings_block const *)configuration;
    player_configuration_verify(&verified);
    game_engine_kill_player_changing_team(player_index, verified.team_index);
    *current = verified;
    wcsncmp((wchar_t const *)&previous, (wchar_t const *)current, 0x20);
    if (previous.team_index != *(char *)((byte *)player + 0xc0))
        game_engine_on_player_team_changed(player_index, *(char *)((byte *)player + 0xc0));
    if (previous.handicap != *(char *)((byte *)player + 0xc1))
        game_engine_on_player_handicap_changed(previous.handicap, *(char *)((byte *)player + 0xc1), player_index);
    if (player->unit_index != NONE)
        player_apply_object_appearance(player_index, player->unit_index);
}

// Stores the settings of a player, both as given and corrected, and tells the game engine when the team or
// the handicap changes. The player's unit takes on the new appearance.
// @retail 0x14be90
void __stdcall player_set_configuration(long player_index, dword const *configuration)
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
void spawn_influences_collect(long player_index, s_spawn_influence_list *list);
real spawn_point_score(point3f const *point, long player_index, bool deterministic,
    s_spawn_influence_list *list, dword *seed);
bool spawn_point_has_room(long tag_index, point3f const *position);

// Chooses the highest scoring location with room and a score above -1000, or NONE. Only deterministic
// scoring uses the spawn counter as part of the seed. Success advances the counter unless preserve_counter
// is set.
// @retail 0x14ef00
long player_choose_spawn_location(long player_index, long tag_index, bool deterministic, bool preserve_counter)
{
    s_player *player = player_get(player_index);
    s_scenario_starting_profiles_view *scenario = (s_scenario_starting_profiles_view *)g_scenario;
    s_game_options_view *options = g_current_game_options;
    short result = NONE;
    real best = -1000.0f;
    dword seed = ((1 << (player_index & 0xffff)) ^ options->id_b ^ options->id_a) + player->spawn_count;
    s_spawn_influence_list influences;
    spawn_influences_collect(player_index, &influences);
    for (short index = 0; index < scenario->starting_profile_count; ++index)
    {
        s_scenario_starting_profile_view *profile = &scenario->starting_profiles[index];
        real score = spawn_point_score((point3f const *)profile, player_index, deterministic, &influences, &seed);
        if (score > best && spawn_point_has_room(tag_index, (point3f const *)profile))
        {
            result = index;
            best = score;
        }
    }
    if (!preserve_counter && result != NONE)
        ++player->spawn_count;
    return result;
}

#include "object_queries.h"
void location_find_for_position(s_location *location, point3f const *point);
void cluster_predict_adjacent_resources(long cluster_index);
extern "C" dword __stdcall GetTickCount();
dword g_player_spawn_prediction_next_time;

// Loads the resources around a likely spawn point of a local player ahead of time, at most every 250
// milliseconds.
// @retail 0x14f0f0
void player_predict_spawn_resources(long player_index)
{
    if (*(short *)((byte *)player_get(player_index) + 0x28) != NONE)
    {
        dword now = GetTickCount();
        if (now > g_player_spawn_prediction_next_time)
        {
            long tag_index = NONE;
            player_get_representation(player_index, &tag_index, 0);
            long profile_index = player_choose_spawn_location(player_index, tag_index, false, true);
            if (profile_index != NONE)
            {
                s_scenario_starting_profiles_view *scenario = (s_scenario_starting_profiles_view *)g_scenario;
                s_location location;
                location_find_for_position(&location, (point3f const *)&scenario->starting_profiles[profile_index]);
                if (location.cluster_index != NONE)
                    cluster_predict_adjacent_resources(location.cluster_index);
            }
            g_player_spawn_prediction_next_time = now + 250;
        }
    }
}

#pragma pack(push, 2)
struct s_player_creation_record
{
    bool active;
    bool has_left;
    short controller_index;
    long gamepad_index;
    s_machine_address machine;
    dword key[3];
    byte unknown1a[2];
    dword configuration[0x24];
    byte unknownac[0xe4 - 0xac];
};
#pragma pack(pop)

// Fills in the record of a new or returning player: its identity, machine and settings, and its local user
// and controller if it plays on this machine. With reuse set, the player counts as not having spawned yet.
// @retail 0x14c090
void __stdcall player_initialize_from_record(long index, bool reuse, s_player_creation_record const *record)
{
    byte *player = (byte *)player_get(index);
    long machine_index = NONE;
    if (!record->has_left)
    {
        s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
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
    iterator.data = g_player_records;
    iterator.index = NONE;
    /* The empty loop matches the original's code. */
    while (data_iterator_next_inlined(&iterator)) {}
    *(word *)(player + 2) = 0;
    *(long *)(player + 0x10) = NONE;
    if (reuse) *(word *)(player + 2) = 8; else *(word *)(player + 2) = 0;
    memcpy(player + 4, record->key, sizeof(record->key));
    *(short *)(player + 0x1a) = (short)machine_index;
    memcpy(player + 0x14, &record->machine, sizeof(record->machine));
    *(short *)(player + 0x1c) = record->controller_index;
    *(long *)(player + 0x20) = record->gamepad_index;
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
    player_set_configuration(index, record->configuration);
    if (*(short *)(player + 0x1a) != NONE &&
        *(short *)(player + 0x1a) == ((s_players_globals *)g_local_player_assignments)->local_machine_index)
    {
        player_set_local_user(index, record->controller_index);
        long controller = record->gamepad_index;
        byte *current = (byte *)player_get(index);
        long old_controller = *(long *)(current + 0x24);
        if (old_controller != controller)
        {
            if (controller == NONE)
            {
                ((s_players_globals *)g_local_player_assignments)->controller_player_indices[old_controller] = NONE;
                --((s_players_globals *)g_local_player_assignments)->bound_gamepad_count;
                *(long *)(current + 0x24) = NONE;
            }
            else
            {
                long none_controller = NONE;
                player_update_controller_binding(index, none_controller);
                *(long *)(current + 0x24) = controller;
                ((s_players_globals *)g_local_player_assignments)->controller_player_indices[controller] = index;
                ++((s_players_globals *)g_local_player_assignments)->bound_gamepad_count;
            }
        }
    }
    if (record->has_left)
    {
        ((s_player *)player)->flags_word |= 2;
        *(long *)(player + 0x10) = g_game_time_globals->game_time;
    }
}


#include "unit_requests.h"
#include "object_tag_definitions.h"
#include <math.h>
#include "vector_magnitudes.h"
struct s_target_candidate;
bool player_interaction_flip_vehicle(long, s_target_candidate *);
bool player_interaction_use_target(long, s_target_candidate *);
bool player_interaction_pick_up_weapon(long, bool, s_target_candidate *);
bool player_put_away_hand_weapon(long, bool);
bool player_drop_hand_weapon(long, bool);
bool unit_animation_is_seat_entry(long);
void simulation_event_request_vehicle_exit(long);
void simulation_event_send_weapon_reload(long);
void player_marker_set_activity(long, char);
void player_activate_powerup(long, long);
void unit_remove_carried_item(long);
real unit_animation_get_elapsed_time(long, real *);
bool weapon_is_melee_weapon(long);
bool weapon_has_alternate_melee_input(long);
bool weapon_prevents_sprinting(long);
bool weapon_is_tracking_target(long);
bool weapon_cannot_be_put_away(long);
bool unit_animation_control_channel_playing(long);
bool unit_is_playing_hard_flinch(long);
bool biped_is_airborne(long);
s_object *object_try_get_bounded(long, dword);
point3f *object_get_world_position(long, point3f *);

#include "unit_weapon_views.h"
#include "units.h"

/* The flags of a weapon's tag that player_apply_unit_action reads. */
struct s_weapon_definition_flags_view
{
	byte unknown000[0x12c];
	dword unknown0 : 3;
	dword cannot_be_stowed : 1;
	dword unknown4 : 8;
	dword blocks_grenade_input : 1;
	dword unknown13 : 19;
};

/* A weapon that a unit holds. */
struct s_held_weapon
{
	long definition_index;
};

#define HELD_WEAPON_DEFINITION(object) \
	((s_weapon_definition_flags_view *)g_tag_instances[((s_held_weapon *)(object))->definition_index & 0xffff].bytes)

/* The fields of a unit that player_apply_unit_action reads. */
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
	real primary_score;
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

/* The sprint settings of the globals tag. The angle is in degrees. */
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

/* The entry of a local user in g_player_control_globals (0x94 bytes each, from +0x14). */
struct s_player_view_entry
{
	byte unknown00[0x28];
	short index;
	byte unknown2a[0x8e - 0x2a];
	bool is_weapon_switch_held;
	bool suppress_weapon_switch;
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
		s_player_view_entry *view = &((s_player_view_globals *)g_player_control_globals)->entries[user_index];

		if (view->is_weapon_switch_held)
			view->suppress_weapon_switch = true;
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

// Applies one tick of input to the unit of a player: interactions, reloading, leaving a vehicle, power-ups,
// melee attacks and grenades. Also counts the sprint of a player on foot outside multiplayer, and remembers
// the target of a tracking weapon for five seconds after it is lost.
// @retail 0x14f820
void __stdcall player_apply_unit_action(long player_index, long unit_index, s_player_action *action)
{
	s_player *player = player_get(player_index);
	s_acting_unit *unit = (s_acting_unit *)object_get_unchecked(unit_index);

	if ((action->flags & 4) && player_interaction_flip_vehicle(player_index, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x10;
		action->flags &= ~4;
	}
	if ((action->flags & 2) && player_interaction_use_target(player_index, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x10;
		action->flags &= ~2;
	}
	if ((action->flags & 2) && player_interaction_pick_up_weapon(player_index, true, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x10;
		action->flags &= ~2;
	}
	if ((action->flags & 0x20) && player_interaction_pick_up_weapon(player_index, false, (s_target_candidate *)&action->target))
	{
		s_player *record = player_get(player_index);
		record->flags_word |= 0x20;
		player_clear_weapon_view(record);
		/* The secondary pickup clears the primary request bit to match the original's code. */
		action->flags &= ~2;
	}
	if ((action->flags & 0x80) && (player_put_away_hand_weapon(player_index, false) || player_drop_hand_weapon(player_index, false)))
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
		simulation_event_send_weapon_reload(unit_index);
		action->flags &= ~4;
	}

	if (unit->parent_index != NONE && unit->seat_index != NONE)
	{
		s_acting_unit *parent = (s_acting_unit *)object_get_unchecked(unit->parent_index);
		s_unit_definition *definition = (s_unit_definition *)g_tag_instances[parent->definition_index & 0xffff].bytes;
		s_unit_seat_definition const *seat = &((s_unit_seat_definition const *)definition->unit.seats.address)[unit->seat_index];

		if (TEST_FIELD_BIT(seat->flags.is_boarding_seat) && !unit_animation_is_seat_entry(unit_index) &&
			(g_current_game_options->mode == 4 || !unit_request_by_type(unit_index, 0x1f)) &&
			(action->buttons & 0x4000000))
		{
			unit_request_by_type(unit_index, 0x16);
		}
		if ((action->flags & 6) && (!unit_animation_is_seat_entry(unit_index) || !(unit_animation_get_elapsed_time(unit_index, NULL) < 1.0f)))
		{
			bool accepted = true;

			if (g_current_game_options->mode == 4)
				simulation_event_request_vehicle_exit(unit_index);
			else
				accepted = unit_request_by_type(unit_index, 0x1d);
			if (accepted)
			{
				s_player *record = player_get(player_index);
				record->flags_word |= 0x10;
				action->flags &= ~6;
			}
		}
	}

	if (g_current_game_options->state == 2)
	{
		if (action->buttons & 0x80)
			player_marker_set_activity(player_index, 5);
		if (action->buttons & 0x100)
			player_marker_set_activity(player_index, 4);
	}
	if ((action->buttons & 0x10) && unit->equipment_index != NONE)
	{
		player_activate_powerup(player_index, unit->equipment_index);
		unit_remove_carried_item(unit_index);
	}

	if ((action->buttons & 0x20) || (action->buttons & 0x40))
	{
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
		bool lunge = false;
		bool reset_ticks = false;
		bool allowed = false;

		if ((action->buttons & 0x40) && weapon_index != NONE)
		{
			if (weapon_is_melee_weapon(weapon_index))
			{
				if (unit->primary_score >= 1.0f && object_try_get_bounded(unit->target_object_index, 3))
				{
					point3f position;
					point3f target_position;

					object_get_world_position(unit->target_object_index, &target_position);
					object_get_world_position(unit_index, &position);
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
			else if (weapon_has_alternate_melee_input(weapon_index))
				allowed = true;
		}
		else if (action->buttons & 0x20)
		{
			if (player->secondary_melee_ticks <= 0 && (!weapon_is_melee_weapon(weapon_index) || player->melee_ticks <= 0))
				allowed = true;
		}
		if (allowed)
		{
			s_unit_request request;
			long target_index = NONE;

			if (object_try_get_bounded(action->target.melee_target_index, 3))
				target_index = action->target.melee_target_index;
			memset(&request, 0, sizeof(request));
			request.type = 0x1b;
			request.melee_attack.mode = lunge ? 2 : 1;
			request.melee_attack.target_index = target_index;
			if (unit_request_dispatch(unit_index, &request) && reset_ticks)
				player->melee_ticks = (char)game_seconds_to_ticks_round(1.1f);
		}
	}

	if (unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index) != NONE &&
		TEST_FIELD_BIT(HELD_WEAPON_DEFINITION(object_get_unchecked(
			unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index)))->blocks_grenade_input))
	{
		action->buttons &= ~0x4000000;
	}
	if (action->buttons & 0x4000000)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x16;
		unit_request_dispatch(unit_index, &request);
	}

	s_object_header_entry *headers = (s_object_header_entry *)g_object_headers->data;
	s_acting_unit *held = (s_acting_unit *)headers[unit_index & 0xffff].object;

	if (held->current_weapon_index != NONE && held->next_weapon_index != NONE)
	{
		action->desired_weapons = unit->wanted_weapons;
	}
	else
	{
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);

		if (weapon_index != NONE && TEST_FIELD_BIT(HELD_WEAPON_DEFINITION(headers[weapon_index & 0xffff].object)->cannot_be_stowed))
		{
			action->desired_weapons = unit->wanted_weapons;
			if (action->buttons & 0x4010000)
				player_drop_hand_weapon(player_index, true);
		}
	}

	if (unit->parent_index == NONE && g_current_game_options->state != 2)
	{
		s_player_control_settings *settings = *(s_player_control_settings **)((byte *)g_globals_tag + 0xf4);
		bool moving = false;
		long ready_ticks = game_seconds_to_ticks_round(settings->ready_seconds);
		long rest_ticks = game_seconds_to_ticks_round(settings->rest_seconds);
		real decay = settings->rest_decay;
		long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
		bool weapon_occupied = false;

		if (weapon_index != NONE)
			weapon_occupied = weapon_prevents_sprinting(weapon_index);

		real angle = (real)atan2(action->throttle_j, action->throttle_i);
		real magnitude = magnitude2d((vector2f const *)&action->throttle_i);

		if (magnitude > settings->minimum_throttle &&
			angle > -settings->maximum_throttle_angle * 0.017453292f &&
			angle < settings->maximum_throttle_angle * 0.017453292f)
		{
			moving = true;
		}

		real idle = (real)player->sprint_rest_ticks * decay;

		if ((real)player->sprint_ticks - idle < 0.0f)
		{
			player->sprint_rest_ticks = 0;
			player->sprint_ticks = 0;
		}
		else if ((real)player->sprint_ticks - idle >= (real)(rest_ticks + ready_ticks))
		{
			player->sprint_rest_ticks = 0;
			player->sprint_ticks = (short)(rest_ticks + ready_ticks);
		}

		bool active = unit_animation_control_channel_playing(unit_index) |
			(action->desired_zoom_level != unit->grenade_type) |
			TEST_FIELD_BIT(action->button_bits.reload_requested) | TEST_FIELD_BIT(action->button_bits.crouch_requested);
		bool busy = unit_is_playing_hard_flinch(unit_index) |
			TEST_FIELD_BIT(action->button_bits.grenade_requested) | TEST_FIELD_BIT(action->button_bits.secondary_fire_held) | TEST_FIELD_BIT(action->button_bits.primary_fire_held) |
			TEST_FIELD_BIT(action->button_bits.melee_requested) | TEST_FIELD_BIT(action->button_bits.equipment_requested) | TEST_FIELD_BIT(action->button_bits.crouch_requested) | weapon_occupied;

		if (active || busy)
		{
			long ticks = player->sprint_ticks - player_round_ticks((real)player->sprint_rest_ticks * decay);

			player->sprint_ticks = (short)(ticks < 0 ? 0 : ticks);
			player->sprint_rest_ticks = 0;
			if (active)
				player->sprint_ticks = (short)(player->sprint_ticks > ready_ticks ? ready_ticks : player->sprint_ticks);
			if (busy)
				player->sprint_ticks = 0;
		}
		if (unit->type != 0 || !biped_is_airborne(unit_index))
		{
			if (moving)
				player->sprint_ticks++;
			else
				player->sprint_rest_ticks++;
		}
	}
	else
	{
		player->sprint_ticks = 0;
		player->sprint_rest_ticks = 0;
	}

	long primary_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
	long secondary_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->next_weapon_index);

	if ((primary_index != NONE && weapon_is_tracking_target(primary_index)) || (secondary_index != NONE && weapon_is_tracking_target(secondary_index)))
	{
		if (action->target_object_index != NONE && !(action->targeting_weights.flags & 1))
		{
			player->latched_object_index = action->target_object_index;
			player->latched_node_index = (short)action->target_marker_index;
			player->latched_ticks = 0;
		}
		else if (player->latched_object_index != NONE)
		{
			player->latched_ticks++;
			if ((real)player->latched_ticks * g_game_time_globals->rate > 5.0f)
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



#include "game_engine_shared_rules.h"
#include "game_state_module_callbacks.h"
struct s_effect_owner;
struct s_tail_traits;
struct s_marker_position_angle { point3f position; real angle; };
void marker_record_get_position_and_angle(s_marker_position_angle const *, point3f *, real *);
void object_set_position_and_axes(long, point3f const *, vector3f const *, vector3f const *, s_location const *, bool);
void object_hide_or_show(long, bool);
void object_make_active(long);
bool object_root_is_in_clusters(long);
void __stdcall object_relink_attached_lights(long, long, long, long, bool);
void object_refresh_cluster_record(long);
void __stdcall object_request_deletion(long);
void object_placement_set_defaults(void *, long, long, s_effect_owner const *);
long __stdcall object_new_from_placement(void *);
void __stdcall simulation_object_create_entities(long);
void simulation_object_mark_changed(long, dword);
void game_engine_give_starting_equipment(long);
s_tail_traits *player_get_saved_loadout(long);
bool unit_apply_loadout(byte const *, long);
void unit_apply_starting_profile(long, short, bool, bool);
void motion_sensor_reset(long);
void camera_effects_clear_flash(long);
void players_update_dead_flags(void);

bool __stdcall player_spawn_unit(long player_index);

bool __stdcall units_find_attacking_or_dying(long *);
bool ai_is_respawn_blocked(void);
bool cutscene_is_playing(void);
bool player_teleport_biped(long, long, point3f const *);
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

/* Does the same as data_datum_iterator_next. The separate address is there to match the original's code. */
static inline bool player_datum_iterator_next(s_data_datum_iterator *iterator)
{
    s_record_pool *data = iterator->data;
    long index = record_pool_get_next_used_index(data, iterator->index + 1);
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

// Cutscenes pause the cooperative respawn timer and block even a forced respawn. Once checks pass, the
// last teammate who passes the airborne checks supplies the spawn position. The request stays pending
// if none qualifies or any connected player still in the game fails to spawn or teleport.
// @retail 0x14cdd0
void players_update_respawn_countdown(void)
{
    s_players_globals *globals = (s_players_globals *)g_local_player_assignments;
    globals->respawn_block_reason = 0;
    if (globals->respawn_delay_ticks > 0 && !cutscene_is_playing()) --globals->respawn_delay_ticks;
    if (!globals->is_respawn_pending) return;
    if (cutscene_is_playing()) globals->respawn_block_reason = 2;
    else if (!globals->bypass_respawn_checks)
    {
        if (globals->respawn_delay_ticks > 0) globals->respawn_block_reason = 3;
        else if (g_current_game_options->is_reverting) globals->respawn_block_reason = 8;
        else
        {
            long value;
            if (units_find_attacking_or_dying(&value)) globals->respawn_block_reason = 4;
            else if (ai_is_respawn_blocked()) globals->respawn_block_reason = 5;
        }
    }
    if (globals->respawn_block_reason != 0) return;
    long last_unit = NONE;
    point3f last_position;
    s_data_datum_iterator iterator;
    iterator.data = g_player_records;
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
            if (object_try_get(unit, 1)) busy = biped_is_airborne(unit);
        }
        else
        {
            byte *vehicle = (byte *)object_try_get(root, 2);
            if (vehicle) busy = vehicle[0x34c] > 0;
        }
        if (!busy)
        {
            byte *unit_object = object_get_unchecked(player->unit_index);
            last_unit = player->unit_index;
            last_position = *(point3f *)(unit_object + 0x30);
        }
        else ((s_players_globals *)g_local_player_assignments)->respawn_block_reason = 6;
    }
    if (last_unit != NONE)
    {
        bool failed = false;
        iterator.data = g_player_records;
        iterator.index = NONE;
        iterator.datum_index = NONE;
        while (data_datum_iterator_next(&iterator))
        {
            s_player *player = (s_player *)iterator.datum;
            if (!(player->flags_word & 2) && (player->flags_word & 1) && player->unit_index == NONE)
            {
                long index = iterator.datum_index;
                if (!player_spawn_unit(index) || !player_teleport_biped(index, last_unit, &last_position)) failed = true;
            }
        }
        if (failed) return;
        ((s_players_globals *)g_local_player_assignments)->is_respawn_pending = false;
    }
}

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

/* The data of one act of damage (0x88 bytes). */
struct s_damage_event
{
	long definition_index;
	union
	{
		byte unknown04[4];
		dword flags;
	};
	s_damage_owner owner;
	long owner_object_index;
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
	short material_index;
	short unknown7e;
	byte unknown80[4];
	bool attack_category;
	byte unknown85[3];
};


#include "game_engine_events.h"
#include "effects.h"
void damage_event_initialize(s_damage_event *, long);
void __stdcall object_get_damage_owner(long, s_damage_owner *);
void __stdcall damage_apply_to_object(s_damage_event *, long, short, short, short, vector3f const *);
bool __stdcall object_root_is_outside_world(long);
void object_wake_with_parents(long);
void rumble_reset_motor_levels(long);
void camera_effects_warn_of_damage(long, real);
void player_update_timed_effects(long);
bool trigger_volume_contains_point(long, point3f const *);
bool trigger_volume_contains_object(long object_index, long trigger_volume_index);
void main_ask_to_change_bsp(short);
void __stdcall player_touch_nearby_items(long);
void player_hint_update(long);

struct s_player_update_iterator
{
    byte *current;
    s_record_pool_iterator cursor;
};

struct s_unit_damage_flags
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word bit3 : 1;
	word bit4 : 1;
	word is_death_pending : 1;
	word bit6 : 1;
	word bit7 : 1;
	word bit8 : 1;
};

/* Updates player timers, BSP switch requests, pickups and hints late in the tick. Outside client mode,
   more than half a second of detected time outside the world marks a unit for death. Blocking a teleporter
   builds up a warning and causes damage at three seconds unless death is already pending. */
// @retail 0x14d8b0
void players_late_update(void)
{
    byte *player;
    s_player_update_iterator iterator = { NULL, { g_player_records, NONE, NONE } };
    while ((player = iterator.current = data_iterator_next_inlined(&iterator.cursor)) != NULL)
    {
        long index = iterator.cursor.datum_index;
        if (((s_player *)player)->flags_word & 0x2000)
        {
            byte *globals = *(byte **)((byte *)g_globals_tag + 0x134);
            long effect = *(long *)(globals + 0xb4);
            long unit = *(long *)(player + 0x2c);
            /* The effect test compares the unit index with zero instead of NONE in the original code. */
            if (unit != 0 && effect != NONE) effect_start_at_object_position(effect, (s_effect_owner const *)NULL, unit, 0.0f, 0.0f, NULL, NULL);
            player[3] &= ~0x20;
        }
        long unit = *(long *)(player + 0x2c);
        if (unit != NONE && g_current_game_options->mode != 4)
        {
            long counter;
            /* Check once every 16 ticks per player, then every tick while outside. */
            if (((g_game_time_globals->game_time + (short)index) % 16 == 0 || player[0x3e]) && object_root_is_outside_world(unit))
            {
                counter = player[0x3e] + 1;
                if (counter > 254) counter = 254;
            }
            else counter = 0;
            player[0x3e] = (byte)counter;
            long limit = player_round_ticks((real)g_game_time_globals->ticks_per_second * 0.5f);
            if (player[0x3e] > limit)
            {
                unit = *(long *)(player + 0x2c);
                if (unit != NONE)
                {
                    s_unit_damage_flags *flags = (s_unit_damage_flags *)(object_get_unchecked(unit) + 0x10a);
                    flags->is_death_pending = true;
                    object_wake_with_parents(unit);
                }
            }
        }
        else player[0x3e] = 0;
        long &ticks = *(long *)(player + 0x16c);
        if ((player[2] & 4) && (unit = *(long *)(player + 0x2c)) != NONE)
        {
            s_game_time_globals *time_globals = g_game_time_globals;
            ++ticks;
            real time = time_globals->rate * (real)ticks;
            if (time_globals->rate * (real)ticks >= 3.0f)
            {
                if (!TEST_FIELD_BIT(((s_unit_damage_flags *)(object_get_unchecked(unit) + 0x10a))->is_death_pending))
                {
                    if (g_current_game_options->mode != 4)
                    {
                        s_event event;
                        game_engine_event_initialize_inline(&event, 0, 0x2e);
                        event.effect_player_index = index;
                        simulation_event_send_game_engine(&event);
                        game_engine_event_dispatch(&event);
                        {
                            s_damage_event damage;
                            damage.material_index = NONE;
                            damage_event_initialize(&damage, *(long *)(*(byte **)((byte *)g_globals_tag + 0x144) + 0x28));
                            *(byte *)&damage.attack_category = 0x29;
                            damage.flags |= 4;
                            object_get_damage_owner(*(long *)(player + 0x2c), &damage.owner);
                            damage_apply_to_object(&damage, *(long *)(player + 0x2c), NONE, NONE, NONE, NULL);
                        }
                    }
                    rumble_reset_motor_levels(index);
                }
            }
            else camera_effects_warn_of_damage(*(short *)(player + 0x28), time * 0.3333333432674408f);
            if (g_current_game_options->mode != 4) player[2] &= ~4;
        }
        /* The warning counter drops one tick at a time. Clearing rumble in place matches the original. */
        else if (ticks > 0 && --ticks == 0)
        {
            if (game_engine_get())
            {
                long slot = game_engine_multiplayer_state()->slots[(short)index];
                if (slot != NONE) simulation_entity_mark_changed(slot, 8);
            }
            long user = player_get(index)->user_index;
            if (user != NONE)
            {
                s_speed_table_entry *entry = g_rumble_state->entries + user;
                entry->base_left_motor = 0.0f;
                entry->base_right_motor = 0.0f;
            }
        }
        if (*(signed char *)(player + 0x3f) > 0) --player[0x3f];
        if (*(signed char *)(player + 0x40) > 0) --player[0x40];
        if (g_current_game_options->mode != 4)
        {
            if (*(short *)(player + 0x180) > 0 && --*(short *)(player + 0x180) == 0)
            {
                player[3] &= ~8;
                if (game_engine_get())
                {
                    long slot = game_engine_multiplayer_state()->slots[(short)index];
                    if (slot != NONE) simulation_entity_mark_changed(slot, 0x100);
                }
            }
        }
        if (*(long *)(player + 0x2c) != NONE) player_update_timed_effects(index);
        unit = *(long *)(player + 0x2c);
        if (unit != NONE)
        {
            long root = unit;
            for (long current = unit; current != NONE; current = *(long *)(object_get_unchecked(current) + 0x14)) root = current;
            if (!(bool)((*(dword *)(object_get_unchecked(root) + 4) >> 18) & 1))
            {
                byte *scenario = (byte *)g_scenario;
                for (short trigger = 0; trigger < *(long *)(scenario + 0x130); ++trigger)
                {
                    byte *volume = *(byte **)(scenario + 0x134) + trigger*0xe;
                    if (*(short *)(volume + 2) == g_scenario_loaded_structure)
                    {
                        if (trigger_volume_contains_object(*(long *)(player + 0x2c), *(short *)volume))
                        {
                            byte *globals = (byte *)g_local_player_assignments;
                            *(short *)(globals + 0xa4) = trigger;
                            *(short *)(globals + 0xa6) = 0;
                            *(long *)(globals + 0xa8) = index;
                            main_ask_to_change_bsp(*(short *)(volume + 4));
                        }
                    }
                }
            }
        }
        player_touch_nearby_items(index);
        if (*(short *)(player + 0x28) != NONE) player_hint_update(index);
    }
    byte *globals = (byte *)g_local_player_assignments;
    if (*(long *)(globals + 0xa8) != NONE && ++*(short *)(globals + 0xa6) > 12)
    {
        *(long *)(globals + 0xa8) = NONE;
        *(short *)(globals + 0xa6) = 0;
    }
}

bool game_engine_update_player_respawn(long);
void game_engine_update_respawn_holds(void);
void player_predict_spawn_resources(long);
bool game_has_two_players(void);
bool game_allows_cooperative_respawn(void);
struct s_request_source;
void player_hint_record_action(long, s_request_source *);
void player_apply_action_to_unit(long, long, byte const *);
void unit_apply_idle_control(long);
bool campaign_next_map_is_pending(void);
bool game_engine_has_betrayal_prompt(long, long *);
__declspec(noinline) bool player_can_boot_betrayer(long);
void player_betrayal_record_boot(long);
void simulation_event_request_player_boot(long, long);
void game_engine_boot_player(long);
#include "main_globals.h"

// Updates connections and spawns, rechecking multiplayer respawns in random order. Applies valid input
// to controllable units. A local player without control can respond to a prompt to boot a betrayer.
// @retail 0x14d3a0
void __stdcall players_update_spawns_and_actions(byte const *input)
{
    byte const *const *input_reference = &input;
    players_update_connections();
    long pending[16];
    long count = 0;
    s_player_update_iterator iterator;
    iterator.cursor.data = g_player_records; iterator.cursor.index = NONE; iterator.cursor.datum_index = NONE;
    byte *player;
    while ((player = iterator.current = data_iterator_next_inlined(&iterator.cursor)) != NULL)
    {
        long index = iterator.cursor.datum_index;
        word flags = *(word *)(player + 2);
        if ((flags & 2) || !(flags & 1) || *(long *)(player + 0x2c) != NONE) continue;
        if (g_current_game_options->state == 2)
        {
            if (g_current_game_options->mode != 4 && game_engine_update_player_respawn(index)) pending[count++] = index;
            else player_predict_spawn_resources(index);
        }
        else if (g_current_game_options->state == 1 && g_current_game_options->mode != 4)
        {
            if (flags & 8) player_spawn_unit(index);
            else if (game_has_two_players() && game_allows_cooperative_respawn()) players_start_countdown();
        }
    }
    while (count > 0)
    {
        long selected = 0;
        if (count > 1)
        {
            g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * 1664525 + 1013904223;
            selected = (long)(g_random_seeds->deterministic_seed >> 16) % count;
        }
        long index = pending[selected];
        if (game_engine_update_player_respawn(index))
        {
            player_spawn_unit(index);
            game_engine_update_respawn_holds();
        }
        else
        {
            player = (byte *)player_get(index);
            if (player[2] & 8)
                *(long *)(player + 0x164) = player_round_ticks((real)*(long *)((byte *)g_current_game_options + 0x1bc) * (real)g_game_time_globals->ticks_per_second);
        }
        if (selected != count-1) pending[selected] = pending[count-1];
        --count;
    }
    players_update_respawn_countdown();
    iterator.cursor.data = g_player_records; iterator.cursor.index = NONE; iterator.cursor.datum_index = NONE;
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
    iterator.cursor.data = g_player_records; iterator.cursor.index = NONE; iterator.cursor.datum_index = NONE;
    while ((player = iterator.current = data_iterator_next_inlined(&iterator.cursor)) != NULL)
    {
        long index = iterator.cursor.datum_index;
        long absolute = index & 0xffff;
        byte const *source = *input_reference;
        if (!(*(dword *)(source + 8) & (1 << absolute))) continue;
        s_player_action const *action = (s_player_action const *)(source + 0xc + absolute*0x5c);
        if (!player_action_input_has_valid_values(action) || !action) continue;
        long unit = *(long *)(player + 0x2c);
        byte *object = NULL;
        if (unit != NONE) object = object_get_unchecked(unit);
        if (unit != NONE && (*(dword *)(object + 0x134) & 1))
        {
            byte *game = (byte *)g_cutscene_globals;
            if (action->flags & 0x100)
            {
                byte reset = game[6];
                if (reset && game[0x22]) reset = !campaign_next_map_is_pending();
                if (reset)
                {
                    main_globals.switch_structure_bsp = false;
                    main_globals.save_map = false;
                    main_globals.player_revert_pending = true;
                }
            }
            byte *globals = (byte *)g_local_player_assignments;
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
                player_hint_record_action(index, (s_request_source *)&current);
                player_apply_unit_action(index, *(long *)(player + 0x2c), &current);
                player_apply_action_to_unit(index, *(long *)(player + 0x2c), (byte const *)&current);
            }
            else if (*(long *)(object + 0x12c) == NONE) unit_apply_idle_control(*(long *)(player + 0x2c));
        }
        else if (*(short *)(player + 0x28) != NONE)
        {
            long spectated;
            if (game_engine_has_betrayal_prompt(index, &spectated) && player_can_boot_betrayer(index))
            {
                word &flags = *(word *)(player + 2);
                if (action->flags & 2)
                {
                    if (!(flags & 0x200) && (flags & 0x400))
                    {
                        flags |= 0x200;
                        player_betrayal_record_boot(index);
                        if (g_current_game_options->mode == 4) simulation_event_request_player_boot(spectated, index);
                        else game_engine_boot_player(spectated);
                    }
                    player[3] &= ~4;
                }
                else flags = (flags & 0xfdff) | 0x400;
            }
        }
    }
}

