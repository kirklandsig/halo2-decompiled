/* The game rules announce events such as a captured flag or a new leader to one player
   or to everyone. Each local recipient's part in the event determines which response the
   game looks for. A response can include text, sound or both. */

#ifndef GAME_ENGINE_EVENTS_H
#define GAME_ENGINE_EVENTS_H

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "game_loop.h"
#include "player_datum.h"
#include "game_engine_event_responses.h"

/* Each group selects a block of responses in the multiplayer globals. Never use groups 5 and 7.
   game_engine_event_find_response reads through a null pointer for either group.
   k_game_event_group_count includes both gaps. */
enum e_game_event_group
{
	_game_event_group_general = 0,
	_game_event_group_kill_bonus = 1,
	_game_event_group_slayer = 2,
	_game_event_group_ctf = 3,
	_game_event_group_oddball = 4,
	_game_event_group_king_of_the_hill = 6,
	_game_event_group_juggernaut = 8,
	_game_event_group_territories = 9,
	_game_event_group_assault = 10,
	k_game_event_group_count
};

/* Events of the general group. e_score_warning_event in player_queries.cpp also defines
   subtypes 7 through 10, 47 and 48 for announcements of the points left to win. */
enum e_match_event
{
	_match_event_kill = 0,
	_match_event_suicide = 1,
	_match_event_betrayal = 2,
	_match_event_left = 11, /* A player left the game. */
	_match_event_joined = 12,
	_match_event_no_attacker = 13, /* A player died with no player identified as the killer. */
	_match_event_thirty_minutes = 14, /* These five tell the time left in the round. */
	_match_event_fifteen_minutes = 15,
	_match_event_five_minutes = 16,
	_match_event_one_minute = 17,
	_match_event_time_up = 18,
	_match_event_game_over = 19,
	_match_event_respawn_countdown = 20, /* The sounds of this event and the next can repeat at once. */
	_match_event_respawning = 21,
	_match_event_teleported = 22,
	_match_event_changed_team = 23,
	_match_event_rejoined = 24,
	_match_event_player_took_lead = 25,
	_match_event_team_took_lead = 26,
	_match_event_player_lost_lead = 27,
	_match_event_team_lost_lead = 28,
	_match_event_player_tied_lead = 29,
	_match_event_team_tied_lead = 30,
	_match_event_round_end = 31,
	_match_event_thirty_seconds = 32, /* left in the round */
	_match_event_ten_seconds = 33,
	_match_event_fatal_fall = 34,
	_match_event_collision = 35, /* 35, 36 and 41 to 43 are kills of a special kind. */
	_match_event_melee = 36,
	_match_event_round_clock_adjusted = 37, /* The game type changed the time left, as overtime does. */
	_match_event_player_booted = 38,
	_match_event_flag_carrier_killed = 39,
	_match_event_bomb_carrier_killed = 40,
	_match_event_stuck = 41, /* A grenade stuck to the victim. */
	_match_event_sniper_kill = 42,
	_match_event_stealth = 43, /* a melee kill from behind */
	_match_event_boarding = 44,
	_match_event_allows_no_team = 45, /* Nothing sends it and its meaning is unknown. As for a change of team, its text can
	                                     name the team that stands for no team. */
	_match_event_teleporter_blocked = 46 /* A player stood in the way of a teleporter for too long. */
};

/* One event of a match. The cause is the player or team that acted. The effect is the player or team that
   the event affects. The game rules give this record to the announcer (game_engine_event_dispatch) and the
   simulation (simulation_event_send_game_engine). A missing player or team
   on either side is NONE. A team can act without a particular player. */
struct s_event
{
	long type;  /* e_game_event_group */
	long subtype;  /* The general group uses e_match_event and e_score_warning_event in player_queries.cpp.
	                  See ctf_assault.h for flags and bombs. */
	long recipient_player_index;  /* NONE announces it to everyone */
	long cause_player_index;
	long cause_team;
	long effect_player_index;
	long effect_team;
	long display_count;  /* added to the HUD message count, which selects the plural above one */
	short territory_index;  /* territory 0 to 7 or NONE in Territories. Other groups decode this as zero. */
};
CHECK_OFFSET(s_event, territory_index, 0x20);
CHECK_SIZE(s_event, 0x24);

/* Records the affected player and that player's current team. */
void game_engine_event_set_effect_player(s_event *event, long player_index);

/* Sends the event from the host with the player indices reduced to slot numbers. */
void simulation_event_send_game_engine(s_event *event);

/* Presents the event on this machine to its recipient, or to every player if the recipient is NONE.
   For each intended recipient, tries the two players' responses, then their teams', then the
   general response. Only local players see it. Once the finish countdown starts, only game over
   gets through. */
void game_engine_event_dispatch(s_event *event);

/* Returns the player record at the slot in player_index. The caller must supply a valid player.
   The lookup does not check the identifier. */
static inline s_player_datum *event_player_get(long player_index)
{
	return (s_player_datum *)(g_player_records->data +
		(player_index & k_player_slot_mask) * sizeof(s_player_datum));
}

/* Initializes a broadcast event with no participants, no territory and a count of zero.
   This function and the next two are inline copies of game_engine_event_initialize,
   game_engine_event_set_effect_player and game_engine_event_send for the places where
   the original's code has no call. */
inline void game_engine_event_initialize_inline(s_event *event, long type, long subtype)
{
	event->type = type;
	event->subtype = subtype;
	event->recipient_player_index = NONE;
	event->cause_player_index = NONE;
	event->cause_team = NONE;
	event->effect_player_index = NONE;
	event->effect_team = NONE;
	event->display_count = 0;
	event->territory_index = NONE;
}

inline void game_engine_event_set_effect_player_inline(s_event *event, long player_index)
{
	event->effect_player_index = player_index;
	event->effect_team = event_player_get(player_index)->team;
}

/* Announces the event locally and forwards it from the host.
   A distributed client gets its announcements from the host and does nothing here. */
inline void game_engine_event_send_inline(s_event *event)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		simulation_event_send_game_engine(event);
		game_engine_event_dispatch(event);
	}
}

#endif
