// @flags /O2 /arch:SSE /Gr
/* In Juggernaut, a player takes the role by killing a juggernaut and scores by killing players without it.
   The host tries to choose a juggernaut at random when nobody holds the role.
   If the juggernaut dies and is the selected killer, the host draws immediately and excludes the victim.
   The host sends the player mask to distributed clients.
   The player mask has one bit for each player_slot, the low 16 bits of the full player_index. The high 16 bits are the
   salt, which tells one user of a slot from the next.
   Start at c_juggernaut_engine::on_player_kill for scoring and c_juggernaut_engine::update for replacements. */

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "game_engine_globals_update.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "game_results_queries.h"
#include "game_results_record_and_updates.h"
#include "hud_marker.h"
#include <string.h>
#include "juggernaut.h"
#include "simulation_entity_create.h"
#include "game_engine_shared_rules.h"
#include "game_engine_respawn_rules.h"
#include "game_loop.h"
#include "player_queries.h"

#define k_juggernaut_speed_slow_multiplier 0.75f
#define k_juggernaut_speed_normal_multiplier 1.0f
#define k_juggernaut_speed_fast_multiplier 1.5f

enum
{
	/* The type of the notice for the player who is the juggernaut (game_engine_choose_status_message). */
	_status_message_juggernaut = 0xf,
	/* Seconds as the juggernaut, a statistic with a number beside those of e_game_statistic (game_results_queries.h). */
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

/* The first mask has one bit for each player who is a juggernaut. The second marks their teams.
   A new juggernaut is appointed only when nobody holds the role, so each mask has at most one bit set. */
struct s_juggernaut_globals
{
	word players;
	word teams;
};

s_juggernaut_globals *g_juggernaut_globals;

class c_juggernaut_engine : public c_game_engine
{
public:
	virtual long get_type()
	{
		return _match_engine_juggernaut;
	}
	virtual bool set_up_for_map();
	virtual void on_player_joined(long player_index);
	virtual void on_player_ready(long player_index);
	virtual void on_player_left(long player_index);
	virtual bool accepts_selector(long selector);
	virtual void draw_player_hud(long local_index);
	virtual void update_player(long player_index);
	virtual void update();
	virtual real get_player_speed_multiplier(long player_index);
	virtual bool teams_are_hostile(short team_a, short team_b);
	virtual void on_player_kill(long killer, long victim, bool, long);
	virtual bool player_has_bonus(long player_index, long bonus);
	virtual long get_player_status_message(long player_index, byte *allow_shared_message);
	virtual long get_simulation_entity_type()
	{
		return _simulation_entity_juggernaut_globals;
	}
	virtual void initialize_mode_state(long, s_match_state_update *mode_update);
	virtual void build_mode_update(dword *flags, long, long update_address);
	virtual bool apply_mode_update(dword flags, long, long update_address);
};

/* At startup, c_engine_table_initializer registers this engine at _match_engine_juggernaut in g_game_engine_table. */
c_juggernaut_engine g_juggernaut_engine;
c_game_engine *g_juggernaut_game_engine = &g_juggernaut_engine;

// Marks the player mask for the next simulation update to the clients.
static inline void juggernaut_globals_changed()
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] &&
		g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, k_juggernaut_players_flag);
}

void juggernaut_choose_random(long excluded_player_index);

// Rebuilds the mask of the teams that have a juggernaut. It lets teams_are_hostile test whether two teams
// are enemies without scanning the players again. The cast to char takes the low byte of the full index, which
// holds the slot.
// @retail 0x192b20
void juggernaut_update_teams()
{
	s_player_iterator iterator;

	iterator.data = g_player_records;
	g_juggernaut_globals->teams = 0;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		if (g_juggernaut_globals->players & (1 << (char)iterator.datum_index))
			g_juggernaut_globals->teams |= 1 << iterator.player->team;
	}
}

// Returns whether the player in this slot is a juggernaut.
// @retail 0x192950
bool juggernaut_is(short player_slot)
{
	return (bool)(g_juggernaut_globals->players & (1 << player_slot));
}

// Makes the player a juggernaut or takes the role away. The host announces a new juggernaut before setting
// the bit. Both changes update the team mask and mark the player mask for the next simulation update.
// @retail 0x192970
void juggernaut_set(long player_index, bool juggernaut)
{
	long player_slot = player_index & k_record_pool_index_mask;

	if (juggernaut)
	{
		s_event event;

		event.type = _game_event_group_juggernaut;
		event.subtype = _juggernaut_event_new_juggernaut;
		event.recipient_player_index = NONE;
		event.cause_player_index = player_index;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.display_count = 0;
		event.territory_index = NONE;
		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			simulation_event_send_game_engine(&event);
			game_engine_event_dispatch(&event);
		}
		g_juggernaut_globals->players |= 1 << player_slot;
	}
	else
	{
		g_juggernaut_globals->players &= ~(1 << player_slot);
	}

	juggernaut_globals_changed();
	juggernaut_update_teams();
}

// Choose and appoint a juggernaut, excluding current juggernauts and the specified player.
// Players whose machines are still getting ready (k_player_connected_flag is clear) can be chosen without a unit,
// even if queued to respawn or out of lives.
// @retail 0x192a30
void juggernaut_choose_random(long excluded_player_index)
{
	s_player_iterator iterator;
	long candidates[k_variant_player_limit];
	long count = 0;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long player_index = iterator.datum_index;

		if (!(g_juggernaut_globals->players & (1 << (player_index & k_record_pool_index_mask))) &&
			excluded_player_index != player_index)
		{
			s_player_datum *player = iterator.player;
			bool queued_or_out_of_lives = player_respawn_is_queued(player_index) ||
				player_is_out_of_lives(player_index);

			if ((!queued_or_out_of_lives && player->unit_index != NONE) ||
				(!(player->flags_word & k_player_connected_flag) && !(player->flags_word & k_player_has_left_flag)))
				candidates[count++] = player_index;
		}
	}

	if (count > 0)
		juggernaut_set(candidates[(long)_random(&g_random_seeds->deterministic_seed, __FILE__, __LINE__) % count], true);
}

// Clears the juggernaut player and team masks for the new map and returns true.
// Each game mode uses the same storage for its own round state.
// @retail 0x1921d0
bool c_juggernaut_engine::set_up_for_map()
{
	g_juggernaut_globals = (s_juggernaut_globals *)&g_multiplayer_match_state->game_type_state;
	memset(g_juggernaut_globals, 0, sizeof(s_juggernaut_globals));
	return true;
}

// Clears the role of a player who joins, since a juggernaut can have used this slot before.
// @retail 0x1921f0
void c_juggernaut_engine::on_player_joined(long player_index)
{
	short player_slot = (short)player_index;

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		g_juggernaut_globals->players &= ~(1 << player_slot);
		juggernaut_globals_changed();
		juggernaut_update_teams();
	}
}

/* Clears the role of a player who leaves, as joining does. The two methods, virtual slots 7 and 5, share their
   code in the original. */
void c_juggernaut_engine::on_player_left(long player_index)
{
	short player_slot = (short)player_index;

	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		g_juggernaut_globals->players &= ~(1 << player_slot);
		juggernaut_globals_changed();
		juggernaut_update_teams();
	}
}

/* Returns true only for selector 1, just as c_kill_scoring_engine::accepts_selector does for Slayer.
   Capture the Flag and Assault accept 0. Nothing calls this method, virtual slot 34, so what a selector
   stands for is unknown. */
bool c_juggernaut_engine::accepts_selector(long selector)
{
	bool result = false;

	switch (selector)
	{
	case 1:
		result = true;
		break;
	}
	return result;
}

// Announces the game with the opening Juggernaut event, only to the player whose machine has just become ready.
// @retail 0x192240
void c_juggernaut_engine::on_player_ready(long player_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_event event;

		event.type = _game_event_group_juggernaut;
		event.subtype = _juggernaut_event_started;
		event.recipient_player_index = NONE;
		event.cause_player_index = NONE;
		event.cause_team = NONE;
		event.effect_player_index = NONE;
		event.effect_team = NONE;
		event.display_count = 0;
		event.territory_index = NONE;
		// The opening message overrides the default recipient of all players.
		event.recipient_player_index = player_index;
		simulation_event_send_game_engine(&event);
		game_engine_event_dispatch(&event);
	}
}

// Counts the time that a player holds the role. Once per second of an active round, a juggernaut with a unit
// earns one second of control time.
// @retail 0x192420
void c_juggernaut_engine::update_player(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] &&
		g_multiplayer_match_state->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			g_multiplayer_match_state->requested_round_state == _match_round_active) &&
		g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0)
	{
		long player_slot = player_index & k_record_pool_index_mask;

		if (g_juggernaut_globals->players & (1 << player_slot) &&
			PLAYER_DATUM_AT(player_index)->unit_index != NONE)
		{
			game_results_add_statistic(player_slot, NONE, _statistic_juggernaut_control_time, 1);
		}
	}
}

// Keeps the list of juggernauts current and tries to fill the role if nobody holds it.
// Each tick the host clears the bits of players who left. Once a player's machine is ready,
// the host also clears that player's bit if the player is queued to respawn or out of lives.
// If the mask is empty, the host tries to choose a replacement at random.
// @retail 0x192530
void c_juggernaut_engine::update()
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_player_iterator iterator;
		word players = 0;
		long count = 0;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long player_index = iterator.datum_index;
			long player_slot = player_index & k_record_pool_index_mask;

			if (g_juggernaut_globals->players & (1 << player_slot))
			{
				word flags = iterator.player->flags_word;

				bool remove = flags & k_player_has_left_flag ||
					((flags & k_player_connected_flag) &&
					(player_respawn_is_queued(player_index) || player_is_out_of_lives(player_index)));
				if (remove)
				{
					juggernaut_set(player_index, false);
				}
				else
				{
					players |= 1 << player_slot;
					count++;
				}
			}
		}

		// The iterator skips departed players. Rebuilding the mask also clears their bits and any vacant slots.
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

// Returns the player's speed multiplier. The variant's Juggernaut speed setting applies to players holding
// the role. The others keep their normal speed.
// @retail 0x1924c0
real c_juggernaut_engine::get_player_speed_multiplier(long player_index)
{
	short player_slot = (short)player_index;

	real result = k_juggernaut_speed_normal_multiplier;

	if (g_juggernaut_globals->players & (1 << player_slot))
	{
		switch (g_current_game->juggernaut_speed)
		{
		case _juggernaut_speed_slow:
			result = k_juggernaut_speed_slow_multiplier;
			break;
		case _juggernaut_speed_normal:
			result = k_juggernaut_speed_normal_multiplier;
			break;
		case _juggernaut_speed_fast:
			result = k_juggernaut_speed_fast_multiplier;
			break;
		}
	}

	return result;
}

// Returns whether two teams are enemies. Two different teams are if either has a juggernaut, even if both do.
// With no juggernaut in play, every pair of different teams counts as enemies.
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

// Scores a kill and passes on the role. Killing a juggernaut transfers it. A juggernaut earns one point for
// killing a non-juggernaut. The variant can deduct a point when neither player is a juggernaut.
// A juggernaut's suicide triggers an immediate draw that excludes the victim.
// killer and victim are full player indices. killer can be NONE.
// @retail 0x1922a0
void c_juggernaut_engine::on_player_kill(long killer, long victim, bool, long)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		if (killer != victim && victim != NONE && g_juggernaut_globals->players & (1 << (char)victim))
		{
			s_event event;

			event.type = _game_event_group_juggernaut;
			event.subtype = _juggernaut_event_killed;
			event.recipient_player_index = NONE;
			event.cause_player_index = NONE;
			event.cause_team = NONE;
			event.effect_player_index = NONE;
			event.effect_team = NONE;
			event.display_count = 0;
			event.territory_index = NONE;
			event.cause_player_index = killer;
			event.effect_player_index = victim;
			game_engine_event_send(&event);
			juggernaut_set(victim, false);
			// With no killer, the next update() tries to draw a replacement if the mask is empty.
			if (killer != NONE)
			{
				juggernaut_set(killer, true);
				game_results_add_statistic(killer & k_record_pool_index_mask, NONE, _game_statistic_juggernauts_killed, 1);
			}
		}
		else if (killer != NONE && g_juggernaut_globals->players & (1 << (killer & k_record_pool_index_mask)) &&
			killer != victim && victim != NONE)
		{
			game_engine_add_player_score(1, killer);
			game_results_add_statistic(killer & k_record_pool_index_mask, NONE, _game_statistic_kills_as_juggernaut, 1);
		}
		else if (g_current_game->juggernaut_rules.bystander_kill_penalty && killer != NONE && victim != NONE && killer != victim &&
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

// Returns whether the player has a bonus: camouflage, extra damage or damage resistance.
// Juggernauts use their own flags in the variant. Players without the role use the shared rules.
// @retail 0x1926c0
bool c_juggernaut_engine::player_has_bonus(long player_index, long bonus)
{
	bool result = false;

	if (juggernaut_is((short)player_index))
	{
		if (bonus == _player_bonus_camouflage)
			result = g_current_game->juggernaut_rules.camouflage;
		else if (bonus == _player_bonus_extra_damage)
			result = g_current_game->juggernaut_rules.extra_damage;
		else if (bonus == _player_bonus_damage_resistance)
			result = g_current_game->juggernaut_rules.damage_resistance;
	}
	else
	{
		result = ((c_game_engine *)this)->c_game_engine::player_has_bonus(player_index, bonus);
	}

	return result;
}

// Returns the status message of a juggernaut, or NONE for a player without the role. Lets
// game_engine_choose_status_message replace it with a message about the player or the round.
// @retail 0x192750
long c_juggernaut_engine::get_player_status_message(long player_index, byte *allow_shared_message)
{
	short player_slot = (short)player_index;

	long result = NONE;

	*allow_shared_message = true;
	if (g_juggernaut_globals->players & (1 << player_slot))
		result = _status_message_juggernaut;

	return result;
}

// Sets the shared defaults and clears the player mask for comparison with the first simulation update.
// The caller must supply space for a full s_juggernaut_globals_update.
// The parameter points to the shared state at the start of that record.
// @retail 0x192870
void c_juggernaut_engine::initialize_mode_state(long, s_match_state_update *mode_update)
{
	// The virtual method takes the shared state at the start of the full Juggernaut update.
	s_juggernaut_globals_update *update = (s_juggernaut_globals_update *)mode_update;

	memset(update, 0, sizeof(s_juggernaut_globals_update));
	((c_game_engine_interface *)this)->initialize_shared_state(mode_update);
}

// Writes the requested fields to a simulation update if they have changed. In flags, bits 0 through 4 select the groups
// of the shared state and bit 5 selects the player mask. Only bits for fields that actually changed remain set
// on return.
// @retail 0x1928b0
void c_juggernaut_engine::build_mode_update(dword *flags, long, long update_address)
{
	s_juggernaut_globals_update *update = (s_juggernaut_globals_update *)update_address;
	dword changed = 0;
	dword mask = *flags & k_match_update_mask;

	if (mask)
		((c_game_engine_interface *)this)->build_shared_update(mask, &changed, (s_match_state_update *)update_address);

	if (*flags & k_juggernaut_players_flag)
	{
		word players = g_juggernaut_globals->players;

		if (update->juggernaut_bitvector != players)
		{
			update->juggernaut_bitvector = players;
			changed |= k_juggernaut_players_flag;
		}
	}

	*flags = changed;
}

// Applies the host's changes and returns true if the shared update is accepted or none is sent.
// The client updates the juggernaut player mask independently of that result.
// It rebuilds the team mask if the players change.
// @retail 0x192900
bool c_juggernaut_engine::apply_mode_update(dword flags, long, long update_address)
{
	s_juggernaut_globals_update *update = (s_juggernaut_globals_update *)update_address;
	bool result = true;
	dword mask = flags & k_match_update_mask;

	if (mask)
		result = ((c_game_engine_interface *)this)->apply_shared_update(mask, (s_match_state_update *)update_address) != false;

	if (flags & k_juggernaut_players_flag)
	{
		word players = update->juggernaut_bitvector;

		if (g_juggernaut_globals->players != players)
		{
			g_juggernaut_globals->players = players;
			juggernaut_update_teams();
		}
	}

	return result;
}

// Returns whether two teams are enemies by the rules of the running game mode.
static inline bool game_engine_teams_are_hostile(short team_a, short team_b)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	return engine && engine->teams_are_hostile(team_a, team_b);
}

// Draws the HUD markers over the player's allies. Only players who hunt the juggernaut see them.
// @retail 0x192780
void c_juggernaut_engine::draw_player_hud(long local_index)
{
	if (local_index != NONE)
	{
		long player_index = g_local_player_assignments->players_by_user[local_index];

		if (player_index != NONE && !(g_juggernaut_globals->players & (1 << (player_index & k_record_pool_index_mask))))
		{
			s_player_datum *player = PLAYER_DATUM_AT(player_index);

			if (player->unit_index != NONE)
			{
				s_player_iterator iterator;

				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					long other_player_index = iterator.datum_index;

					if (other_player_index != player_index)
					{
						if (!game_engine_teams_are_hostile(iterator.player->team, player->team))
						{
							s_hud_marker hud_marker;

							if (player_marker_build(other_player_index, &hud_marker))
								hud_marker_draw(&hud_marker);
						}
					}
				}
			}
		}
	}
}