// @flags /O2 /arch:SSE /Gr
/* In Juggernaut, a player takes the role by killing a juggernaut and scores points by
   killing players without the role. The host chooses a replacement at random
   when the role falls vacant. Distributed clients receive the player mask from the host. */

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "real_math_types.h"
#include "map_marker_lists.h"
#include <string.h>
#include "juggernaut.h"
#include "simulation_entity_create.h"
#include "game_engine_shared_rules.h"
#include "game_engine_respawn_rules.h"
#include "game_loop.h"
#include "player_datum.h"

#define k_shared_settings_mask 0x1f
#define k_juggernaut_players_changed 0x20

/* Statistics record juggernauts killed, kills as a juggernaut and seconds holding the role. */
enum
{
	_juggernaut_event_group = 8,
	_status_message_juggernaut = 0xf,
	_statistic_juggernaut_kills = 0x26,
	_statistic_kills_as_juggernaut = 0x27,
	_statistic_juggernaut_control_time = 0x28
};

enum e_juggernaut_event
{
	_juggernaut_event_started = 0,
	_juggernaut_event_new_juggernaut = 1,
	_juggernaut_event_killed = 2
};

enum e_juggernaut_speed
{
	_juggernaut_speed_slow = 0,
	_juggernaut_speed_normal = 1,
	_juggernaut_speed_fast = 2
};

enum e_player_bonus
{
	_player_bonus_camouflage = 1,
	_player_bonus_extra_damage = 2,
	_player_bonus_damage_resistance = 3
};

/* The first mask has one bit for each player who is a juggernaut. The second marks their teams. */
struct s_juggernaut_globals
{
	word players;
	word teams;
};

s_juggernaut_globals *g_juggernaut_globals;

/* Each player record spans 0x21c bytes. Flag bit 0 means the player's machine is ready
   and bit 1 means the player has left. */
struct s_juggernaut_player
{
	byte unknown00[2];
	word flags;
	byte unknown04[0x2c - 0x04];
	long unit_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x1ac - 0xc1];
	short s1ac;
	byte unknown1ae[0x21c - 0x1ae];
};

/* player_iterator_next skips players who have left. The low 16 bits of index select the player slot. */
struct s_player_iterator
{
	s_juggernaut_player *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

/* The player mask follows the shared game state. Clients rebuild the team mask locally. */
struct s_juggernaut_update
{
	byte common[sizeof(s_stats)];
	word players;
};

bool player_iterator_next(long *iterator);
void game_results_add_statistic(long player_index, long team_index, long statistic_index, long delta);

/* The original virtual table at 0x453d38 follows the slot order of c_game_engine. */
class c_juggernaut_engine : public c_game_engine
{
public:
	virtual long get_type() { return _match_engine_juggernaut; }
	virtual bool initialize_for_map();
	virtual void on_player_joined(long player_index);
	virtual void on_player_ready(long player_index);
	virtual void on_player_left(long player_index);
	virtual bool v4(long a);
	virtual void draw_player_hud(long local_index);
	virtual void update_player(long player_index);
	virtual void update();
	virtual real get_player_speed_multiplier(long player_index);
	virtual bool teams_are_hostile(short team_a, short team_b);
	virtual void on_player_kill(long killer, long victim, bool, long);
	virtual bool player_has_bonus(long player_index, long type);
	virtual long get_player_status_message(long player_index, byte *allow_override);
	virtual long get_simulation_entity_type() { return _simulation_entity_juggernaut_globals; }
	virtual void initialize_mode_state(long, s_stats *update);
	virtual void build_mode_update(dword *flags, long, long update);
	virtual bool apply_mode_update(dword flags, long, long update);
};

/* At startup, c_engine_table_initializer registers this engine at _match_engine_juggernaut in g_game_engine_table. */
c_juggernaut_engine g_juggernaut_engine;
c_game_engine *g_juggernaut_game_engine = &g_juggernaut_engine;

static inline s_juggernaut_player *juggernaut_player_get(long player_index)
{
	return (s_juggernaut_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_juggernaut_player));
}

static inline void juggernaut_globals_changed()
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, k_juggernaut_players_changed);
}

void juggernaut_choose_random(long excluded_player_index);

// The team mask lets teams_are_hostile test whether two teams are enemies without scanning the players again.
// @retail 0x192b20
void juggernaut_update_teams()
{
	s_player_iterator iterator;

	iterator.data = g_player_records;
	g_juggernaut_globals->teams = 0;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		if (g_juggernaut_globals->players & (1 << (char)iterator.index))
			g_juggernaut_globals->teams |= 1 << iterator.player->team;
	}
}

// @retail 0x192950
bool juggernaut_is(short player_index)
{
	return (bool)(g_juggernaut_globals->players & (1 << player_index));
}

// The host announces a new juggernaut before setting the bit. Both gaining and losing the role
// update the team mask and mark the player mask for the next simulation update.
// @retail 0x192970
void juggernaut_set(long player_index, bool juggernaut)
{
	long absolute_index = player_index & 0xffff;

	if (juggernaut)
	{
		s_event event;

		event.type = _juggernaut_event_group;
		event.subtype = _juggernaut_event_new_juggernaut;
		event.a = NONE;
		event.cause_player_index = player_index;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.f = 0;
		event.g = NONE;
		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
		g_juggernaut_globals->players |= 1 << absolute_index;
	}
	else
	{
		g_juggernaut_globals->players &= ~(1 << absolute_index);
	}

	juggernaut_globals_changed();
	juggernaut_update_teams();
}

// The draw excludes current juggernauts and the specified player. A ready player needs
// a unit and must be neither queued to respawn nor out of lives. A player whose machine
// is still getting ready can be chosen even without a unit.
// @retail 0x192a30
void juggernaut_choose_random(long excluded_player_index)
{
	s_player_iterator iterator;
	long candidates[k_variant_player_limit];
	long count = 0;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long player_index = iterator.index;

		if (!(g_juggernaut_globals->players & (1 << (player_index & 0xffff))) && excluded_player_index != player_index)
		{
			s_juggernaut_player *player = iterator.player;
			bool waiting = player_respawn_is_queued(player_index) || player_is_out_of_lives(player_index);

			if (!waiting && player->unit_index != NONE || !(player->flags & k_player_connected_flag) && !(player->flags & k_player_has_left_flag))
				candidates[count++] = player_index;
		}
	}

	if (count > 0)
		juggernaut_set(candidates[(long)_random(&g_random_seeds->deterministic_seed, __FILE__, __LINE__) % count], true);
}

// Both masks start empty in the space reserved for the game mode at offset 0xfc of s_multiplayer_match_state.
// @retail 0x1921d0
bool c_juggernaut_engine::initialize_for_map()
{
	g_juggernaut_globals = (s_juggernaut_globals *)&g_multiplayer_match_state->stats;
	memset(g_juggernaut_globals, 0, sizeof(s_juggernaut_globals));
	return true;
}

// A player who joins starts without the role, even if a juggernaut used this slot before.
// @retail 0x1921f0
void c_juggernaut_engine::on_player_joined(long player_index_)
{
	short player_index = (short)player_index_;

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		g_juggernaut_globals->players &= ~(1 << player_index);
		juggernaut_globals_changed();
		juggernaut_update_teams();
	}
}

/* Leaving the game clears the same bit as joining. Slots 7 and 5 share this code in the original. */
void c_juggernaut_engine::on_player_left(long player_index_)
{
	short player_index = (short)player_index_;

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		g_juggernaut_globals->players &= ~(1 << player_index);
		juggernaut_globals_changed();
		juggernaut_update_teams();
	}
}

/* Slot 34 accepts only 1, just as c_kill_scoring_engine::v4 does. */
bool c_juggernaut_engine::v4(long a)
{
	bool result = false;

	switch (a)
	{
	case 1:
		result = true;
		break;
	}
	return result;
}

// The opening Juggernaut event goes only to the player whose machine has just become ready.
// @retail 0x192240
void c_juggernaut_engine::on_player_ready(long player_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_event event;

		event.type = _juggernaut_event_group;
		event.subtype = _juggernaut_event_started;
		event.a = NONE;
		event.cause_player_index = NONE;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.f = 0;
		event.g = NONE;
		event.a = player_index;
		simulation_event_send_game_engine(&event);
		game_engine_event_dispatch(&event);
	}
}

// Once per second of an active round, a juggernaut with a unit earns one second of control time.
// @retail 0x192420
void c_juggernaut_engine::update_player(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client || g_multiplayer_match_state->requested_round_state == _match_round_active) &&
		g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0)
	{
		long absolute_index = player_index & 0xffff;

		if (g_juggernaut_globals->players & (1 << absolute_index) &&
			juggernaut_player_get(player_index)->unit_index != NONE)
		{
			game_results_add_statistic(absolute_index, NONE, _statistic_juggernaut_control_time, 1);
		}
	}
}

// Each tick, the host clears the bits of players who left and of ready players queued to
// respawn or out of lives. If the mask is empty, the host tries to fill the role again.
// @retail 0x192530
void c_juggernaut_engine::update()
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_player_iterator iterator;
		word players = 0;
		long count = 0;

		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long player_index = iterator.index;
			long absolute_index = player_index & 0xffff;

			if (g_juggernaut_globals->players & (1 << absolute_index))
			{
				word flags = iterator.player->flags;

				bool remove = flags & k_player_has_left_flag || flags & k_player_connected_flag && (player_respawn_is_queued(player_index) || player_is_out_of_lives(player_index));
				if (remove)
				{
					juggernaut_set(player_index, false);
				}
				else
				{
					players |= 1 << absolute_index;
					count++;
				}
			}
		}

		word difference = g_juggernaut_globals->players ^ players;
		if (difference)
		{
			g_juggernaut_globals->players = players;
			juggernaut_globals_changed();
		}

		if (count == 0)
			juggernaut_choose_random(NONE);
	}
}

// Applies the variant's Juggernaut speed setting to players holding the role.
// @retail 0x1924c0
real c_juggernaut_engine::get_player_speed_multiplier(long player_index_)
{
	short player_index = (short)player_index_;

	real result = 1.0f;

	if (g_juggernaut_globals->players & (1 << player_index))
	{
		switch (g_current_game->mode_setting)
		{
		case _juggernaut_speed_slow:
			result = 0.75f;
			break;
		case _juggernaut_speed_normal:
			result = 1.0f;
			break;
		case _juggernaut_speed_fast:
			result = 1.5f;
			break;
		}
	}

	return result;
}

// While a juggernaut is in play, teams without one are allies. With no juggernaut
// on any team, every pair of different teams counts as enemies.
// @retail 0x192670
bool c_juggernaut_engine::teams_are_hostile(short team_a, short team_b)
{
	if (team_a == team_b)
		return false;

	word teams = g_juggernaut_globals->teams;
	if (!teams)
		return true;

	bool result = (bool)(teams & (1 << team_a));
	result |= (bool)(teams & (1 << team_b));
	return result;
}

// Killing a juggernaut transfers the role. A juggernaut earns one point for killing a non-juggernaut.
// Variant bit 3 costs the killer one point if neither player is a juggernaut.
// A juggernaut's suicide triggers an immediate draw that excludes the victim.
// @retail 0x1922a0
void c_juggernaut_engine::on_player_kill(long killer, long victim, bool, long)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		if (killer != victim && victim != NONE && g_juggernaut_globals->players & (1 << (char)victim))
		{
			s_event event;

			event.type = _juggernaut_event_group;
			event.subtype = _juggernaut_event_killed;
			event.a = NONE;
			event.cause_player_index = NONE;
			event.cause_team = NONE;
			event.effect_player_index = NONE;
			event.effect_team = NONE;
			event.f = 0;
			event.g = NONE;
			event.cause_player_index = killer;
			event.effect_player_index = victim;
			game_engine_event_send(&event);
			juggernaut_set(victim, false);
			// With no killer, update handles the vacancy on the regular update.
			if (killer != NONE)
			{
				juggernaut_set(killer, true);
				game_results_add_statistic(killer & 0xffff, NONE, _statistic_juggernaut_kills, 1);
			}
		}
		else if (killer != NONE && g_juggernaut_globals->players & (1 << (killer & 0xffff)) &&
			killer != victim && victim != NONE)
		{
			game_engine_add_player_score(1, killer);
			game_results_add_statistic(killer & 0xffff, NONE, _statistic_kills_as_juggernaut, 1);
		}
		else if (g_current_game->flags22c_bits.bit3 && killer != NONE && victim != NONE && killer != victim &&
			!juggernaut_is(killer) && !juggernaut_is(victim))
		{
			game_engine_add_player_score(-1, killer);
		}
		else if (victim != NONE && g_juggernaut_globals->players & (1 << (char)victim))
		{
			juggernaut_set(victim, false);
			juggernaut_choose_random(victim);
		}
	}
}

// Juggernauts use their own variant flags for camouflage, extra damage and damage resistance.
// Players without the role use the shared rules.
// @retail 0x1926c0
bool c_juggernaut_engine::player_has_bonus(long player_index, long type)
{
	bool result = false;

	if (juggernaut_is((short)player_index))
	{
		if (type == _player_bonus_camouflage)
			result = g_current_game->flags22c_bits.grants_combat_trait;
		else if (type == _player_bonus_extra_damage)
			result = g_current_game->flags22c_bits.bit4;
		else if (type == _player_bonus_damage_resistance)
			result = g_current_game->flags22c_bits.juggernaut_resists_damage;
	}
	else
	{
		result = ((c_game_engine *)this)->c_game_engine::player_has_bonus(player_index, type);
	}

	return result;
}

// Returns the juggernaut status message while letting game_engine_choose_status_message
// replace it with a message about the player or the round.
// @retail 0x192750
long c_juggernaut_engine::get_player_status_message(long player_index_, byte *allow_override)
{
	short player_index = (short)player_index_;

	long result = NONE;

	*allow_override = true;
	if (g_juggernaut_globals->players & (1 << player_index))
		result = _status_message_juggernaut;

	return result;
}

// A new simulation update starts with the shared defaults and an empty player mask.
// @retail 0x192870
void c_juggernaut_engine::initialize_mode_state(long, s_stats *update_)
{
	s_juggernaut_update *update = (s_juggernaut_update *)update_;

	memset(update, 0, sizeof(s_juggernaut_update));
	((c_game_engine_interface *)this)->initialize_shared_settings(update_);
}

// Bits 0 through 4 select shared settings and bit 5 selects the player mask.
// Only bits for fields that actually changed remain set on return.
// @retail 0x1928b0
void c_juggernaut_engine::build_mode_update(dword *flags, long, long update_)
{
	s_juggernaut_update *update = (s_juggernaut_update *)update_;
	dword changed = 0;
	dword mask = *flags & k_shared_settings_mask;

	if (mask)
		((c_game_engine_interface *)this)->build_shared_settings(mask, (long *)&changed, update_);

	if (*flags & k_juggernaut_players_changed)
	{
		word players = g_juggernaut_globals->players;

		if (update->players != players)
		{
			update->players = players;
			changed |= k_juggernaut_players_changed;
		}
	}

	*flags = changed;
}

// The client applies the host's player mask even if the shared update fails.
// @retail 0x192900
bool c_juggernaut_engine::apply_mode_update(dword flags, long, long update_)
{
	s_juggernaut_update *update = (s_juggernaut_update *)update_;
	bool result = true;
	dword mask = flags & k_shared_settings_mask;

	if (mask)
		result = ((c_game_engine_interface *)this)->apply_shared_settings(mask, update_) != false;

	if (flags & k_juggernaut_players_changed)
	{
		word players = update->players;

		if (g_juggernaut_globals->players != players)
		{
			g_juggernaut_globals->players = players;
			juggernaut_update_teams();
		}
	}

	return result;
}

static inline bool game_engine_teams_p27(short team_a, short team_b)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	return engine && engine->teams_are_hostile(team_a, team_b);
}

// Only players hunting the juggernaut see these HUD markers for allies.
// @retail 0x192780
void c_juggernaut_engine::draw_player_hud(long local_index)
{
	if (local_index != NONE)
	{
		long player_index = g_local_player_assignments->entries[local_index];

		if (player_index != NONE && !(g_juggernaut_globals->players & (1 << (player_index & 0xffff))))
		{
			s_juggernaut_player *player = juggernaut_player_get(player_index);

			if (player->unit_index != NONE)
			{
				s_player_iterator iterator;

				iterator.data = g_player_records;
				iterator.absolute_index = NONE;
				iterator.index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					long other = iterator.index;

					if (other != player_index)
					{
						if (!game_engine_teams_p27(iterator.player->team, player->team))
						{
							s_marker_list list;

							if (player_marker_build(other, &list))
								hud_marker_draw_list(&list);
						}
					}
				}
			}
		}
	}
}