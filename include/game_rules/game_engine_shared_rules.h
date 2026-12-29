/* Declares the rules shared by multiplayer games, from assigning bases and starting a round to counting scores and
   wins. The match also tracks respawns, objective items, map equipment and what each local player sees. Start with
   s_game_engine_globals for the match record. game_engine_multiplayer_state returns that record. game_engine_get
   returns the rules of one game type, such as Slayer. This is its game engine (c_game_engine_interface), "the engine"
   below. game_engine_start_game starts the first round. A distributed client is a machine that takes the results of
   these rules from the host. A variant is the set of options for the match. A unit is a biped or vehicle.
   A simulation entity holds the state shared across machines for a player, an object or part of the match. */

#ifndef GAME_ENGINE_SHARED_RULES_H
#define GAME_ENGINE_SHARED_RULES_H

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "player_team_colors.h"

/* The columns of the score table: the place of each field in the row of a player, counted in shorts. The row of a
   team has the first nine of them. Only the columns shared with teams travel in updates. */
enum
{
	k_round_score_field = offsetof(s_statborg_player, round_score) / sizeof(short),
	k_total_score_field = offsetof(s_statborg_player, total_score) / sizeof(short),
	k_kills_field = offsetof(s_statborg_player, kills) / sizeof(short),
	k_deaths_field = offsetof(s_statborg_player, deaths) / sizeof(short),
	k_suicides_field = offsetof(s_statborg_player, suicides) / sizeof(short),
	k_betrayals_field = offsetof(s_statborg_player, betrayals) / sizeof(short),
	k_assists_field = offsetof(s_statborg_player, assists) / sizeof(short),
	k_rounds_won_field = offsetof(s_statborg_player, rounds_won) / sizeof(short),
	k_betrayal_assists_field = offsetof(s_statborg_player, betrayal_assists) / sizeof(short),
	k_kill_streak_field = offsetof(s_statborg_player, kills_this_life) / sizeof(short),
	k_kill_chain_field = offsetof(s_statborg_player, rapid_kill_chain) / sizeof(short),
	k_last_kill_time_field = offsetof(s_statborg_player, last_kill_time) / sizeof(short),
	k_replicated_score_columns = sizeof(s_statborg_team) / sizeof(short),
	k_player_score_columns = sizeof(s_statborg_player) / sizeof(short),
	k_statistic_limit = 30000
};

enum e_match_round_state
{
	_match_round_active = 1,
	_match_round_ended,
	_match_round_waiting
};

enum
{
	k_objective_item_limit = 8,
	k_engine_text_capacity = 256,

	/* s_player_datum::flags_word, beside k_player_has_left_flag (player_datum.h). */
	k_player_respawn_hold_bit = 14,
	k_player_respawn_hold_flag = 1 << k_player_respawn_hold_bit,
	k_player_connected_flag = 1,
	k_player_vehicle_ban_flag = 0x800,

	/* s_game_engine_globals::flags: the round standings need to be worked out again. */
	_scores_changed_bit = 5,
	k_scores_changed = 1 << _scores_changed_bit,

	k_full_name_opacity = 256,

	k_last_round_index = 31,  /* a match has at most 32 rounds */
	k_appearance_colors = k_appearance_color_count
};

/* The lowest long, below every score. A search for the best score of a player or team starts with it. */
#define k_lowest_score 0x80000000

#define k_scoreboard_open_rate 4.0f

/* Holds player and team names for announcements, the scoreboard and the postgame report.
   Pass NONE to game_engine_event_team_name for the name used when there is no team. */
struct s_event_name_buffer
{
	word text[k_engine_text_capacity];
	void game_engine_event_player_name(long player_index);
	void game_engine_event_team_name(long team);
};

struct s_player_score_display;

/* A player's two markers on the HUD: one shows where the player died, the other a brief activity such as damage above
   the player's head. The death marker lasts until its countdown expires or the game clears it.
   marker_activity is the current activity (e_marker_activity in player_hud_markers.h), activity_ticks_remaining the
   ticks left on it and queued_activity the one that waits behind it.
   The queued activity normally starts when the current one expires. A third distinct activity can bring
   the queued one forward unless the current one shows damage.
   This is s_game_engine_player_state (globals.h) with signed ticks for the death marker and a signed activity. */
struct s_player_marker_state
{
	byte has_death_marker;
	byte unknown01[3];
	point3f death_position;
	short death_marker_duration_ticks;
	short death_marker_remaining_ticks;
	char marker_activity;
	byte activity_ticks_remaining;
	char queued_activity;
	byte unknown17;
};

CHECK_SIZE(s_player_marker_state, 0x18);
CHECK_OFFSET(s_player_marker_state, marker_activity, 0x14);

/* The shared rules use this view of g_multiplayer_match_state. Each map designator identifies a base.
   The game type keeps its own state starting at game_type_state. The score table, statborg, follows it.
   Its player and team rows start after a four-byte header. This view reads a signed round clock.
   The network view in globals.h reads an unsigned clock. */
struct s_game_engine_globals
{
	enum
	{
		k_team_designator_count = NUMBEROF(((s_team_designator_map *)0)->team_indices)
	};

	dword flags;  /* k_scores_changed and starting player count thresholds (game_engine_shared_rules.cpp) */
	word present_bases;  /* one bit per usable base on this map */
	word chosen_teams;  /* teams chosen for this match */
	word assigned_bases;  /* one bit per base assigned to a team */
	word selectable_teams;  /* teams that received a base */
	word playing_teams;  /* teams with players still in the match */
	word participating_teams;  /* includes teams whose last player left */
	union
	{
		short team_designators[k_team_designator_count];  /* team at each base or NONE */
		s_team_designator_map base_teams;
	};
	byte unknown22[2];
	long globals_entity_index;
	long statborg_entity_index;
	long player_entity_indices[k_variant_player_limit];  /* simulation entity per player, or NONE */
	short round_state;  /* e_match_round_state */
	word current_round_index;  /* zero-based */
	long round_start_time;  /* game tick */
	s_standings previous_standings;
	short round_time;  /* seconds remaining, or elapsed in an untimed round */
	byte unknowne2[2];
	real local_fades[k_local_player_limit];  /* fade to black, 0 clear to 1 black */
	byte geometry_wait_flags;  /* one bit per local view waiting for geometry or the draw limit */
	byte geometry_wait_draws[k_local_player_limit];  /* draws of each view while waiting for geometry */
	byte unknownf9;
	short inactive_ticks;  /* consecutive ticks outside active play */
	s_game_type_state_prefix game_type_state;
	byte game_type_state_tail[0x304 - 0x120];  /* the rest of game_type_state */
	s_statborg statborg;
	s_game_engine_player_state players[k_variant_player_limit];
	long last_connection_update_tick;  /* last check of all player slots */
	/* The scoreboard reads the second half of each player's connection samples. */
	s_player_connection_statistics connection_statistics[k_variant_player_limit];
	s_netgame_entry_state netgame_entries[k_netgame_placement_count];  /* one per item or vehicle placement of the map */
	s_teleporter teleporters[NUMBEROF(g_multiplayer_match_state->teleporters)];
	long teleporter_count;
	long round_transition_ticks;  /* time left to show results or wait for the next round */
	long requested_round_state;  /* e_match_round_state */
	bool has_finished;
	byte unknownc09[3];
	long cleanup_population;  /* Faster body and debris cleanup above eight players. */
	word match_size_flags;  /* bit 0 marks the same large matches */
	byte unknownc12[2];
	long engine_index;
	long objective_count;
	s_game_engine_object_entry objectives[k_objective_item_limit];
};
CHECK_SIZE(s_game_engine_globals, 0xc9c);
CHECK_OFFSET(s_game_engine_globals, round_start_time, 0x70);
CHECK_OFFSET(s_game_engine_globals, previous_standings, 0x74);
CHECK_OFFSET(s_game_engine_globals, geometry_wait_draws, 0xf5);
CHECK_OFFSET(s_game_engine_globals, inactive_ticks, 0xfa);
CHECK_OFFSET(s_game_engine_globals, statborg, 0x304);
CHECK_OFFSET(s_game_engine_globals, players, 0x558);
CHECK_OFFSET(s_game_engine_globals, connection_statistics, 0x6dc);
CHECK_OFFSET(s_game_engine_globals, netgame_entries, 0x7dc);
CHECK_OFFSET(s_game_engine_globals, round_transition_ticks, 0xc00);
CHECK_OFFSET(s_game_engine_globals, cleanup_population, 0xc0c);
CHECK_OFFSET(s_game_engine_globals, match_size_flags, 0xc10);
CHECK_OFFSET(s_game_engine_globals, objectives, 0xc1c);

/* Returns the state of the match in the view above. */
static inline s_game_engine_globals *game_engine_multiplayer_state()
{
	return (s_game_engine_globals *)g_multiplayer_match_state;
}

/* Returns the selected game engine or null if none is active, including when map setup disables it. */
static inline c_game_engine_interface *game_engine_get()
{
	return g_game_engine_table[game_engine_multiplayer_state()->engine_index];
}

/* Tells whether a multiplayer game is played with teams. */
static inline bool game_engine_is_team_variant()
{
	bool result = false;

	if (game_engine_get())
	{
		result = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
	}
	return result;
}

/* Returns the statistics of the match or null without a selected engine. */
static inline s_statborg *game_engine_statborg_inline()
{
	s_statborg *result = 0;

	if (game_engine_get())
	{
		result = &game_engine_multiplayer_state()->statborg;
	}
	return result;
}

/* Returns the player and team scores or null without a selected engine. */
s_statborg *game_engine_get_statborg();

/* Moves an objective item to a point if an engine is active. Requests a drop from any carrier
   first and moves the item even if the drop fails. */
void __fastcall game_engine_return_objective(point3f const *point, long object_index);

/* Chooses teams if needed, assigns bases and updates team membership.
   Runs only in team games. Distributed clients leave this to the host. */
void __fastcall game_engine_refresh_teams(void);

/* Gives each chosen team a free base (team designator) while there are any, starting with the engine's choice
   or team zero for NONE. Teams left without bases are not selectable. Reapplying player settings can
   kill players who change teams. */
void __fastcall game_engine_assign_team_designators(void);

/* Returns a bit for each team that a player may change to, or 0 without teams. */
word __fastcall game_engine_get_selectable_teams(void);

/* Returns the player's own score for the current round, or 0 without a game engine. */
long __fastcall game_engine_get_individual_score(long player_index);

/* Returns the current round score of a team that has taken part, even if all its players left.
   Returns NONE for any other team or without teams. */
long __fastcall statborg_get_team_score(long team);

/* Writes the nonnegative clock in seconds and its type (e_session_clock_kind). The type is
   _session_clock_time_left with a round time limit and _session_clock_time_played without one. */
void __fastcall game_engine_get_clock_for_summary(long *clock_type, long *seconds);

/* Returns a player's maximum shield as a multiple of the usual one, by the shield option and then the handicap.
   A juggernaut needs its own option for triple shields. Pass k_player_shield_limit_selector (damage.h)
   as limit_type. All other values give 1. */
real __fastcall game_engine_get_maximum_shield(long player_index, long limit_type);

/* Returns the base (team designator) that a team was given, or NONE. */
short __fastcall game_engine_find_team_designator(long team);

/* Returns true if a connected player who has not left has a team and either has a unit or can return.
   Without a unit the player needs no respawn hold and either unlimited lives or a life left. The
   countdown and spawn tick are checked separately. In individual games a team number is the player's
   slot unless it is NONE. */
bool __fastcall game_engine_player_is_in_play(long player_index);

/* Tells whether a local player's heads-up display (HUD) is visible. It is hidden only with an active
   engine and a fully open scoreboard. */
bool __fastcall game_engine_hud_is_visible(long player_index);

/* Returns full HUD opacity without an engine. Otherwise opacity falls from 1 to 0
   as the local scoreboard opens. */
real __fastcall game_engine_get_hud_opacity(long local_index);

/* Returns true when the multiplayer view is fully black and has no player unit, so drawing can be skipped.
   A view with no local user counts as fully black. */
bool __fastcall game_engine_view_is_blacked_out(void);

/* Tells whether the weapon's driver and gunner seat restrictions still apply to the carrier. */
bool __fastcall game_engine_bars_carrier_from_vehicles(void);

/* Returns true if the game rules waive the weapon's seat restrictions for an objective carrier. */
bool __fastcall game_engine_carrier_can_use_vehicles(void);

/* Tells whether the player is a juggernaut with unlimited reserve ammunition and no battery drain.
   Firing still uses loaded rounds and can overheat a weapon. */
bool __fastcall game_engine_player_has_infinite_ammunition(long player_index);

/* Tells whether a multiplayer game engine is selected, including between rounds. */
bool __fastcall game_engine_is_active(void);

/* Asks for the state (e_match_round_state) that the round should change to. Distributed clients leave this to
   the host. */
void __fastcall game_engine_request_round_state(long round_state);

/* Returns true if the player has a motion sensor or no multiplayer engine is selected.
   Juggernauts have their own motion sensor option. */
bool __fastcall game_engine_player_has_motion_sensor(long player_index);

/* Unlinks the object from its placement. Distributed clients clear only the object's link.
   All other machines also clear the placement's object index. */
void __fastcall game_engine_release_map_item(long object_index, long map_item_index);

/* Adds delta within the statistic's limits for the player and, if by_team, the player's team.
   Does nothing when results recording is disabled or locked. */
void __fastcall game_results_add_player_counter(long player_index, bool by_team, long counter, long delta);

/* Logs the shot and returns its ID, or NONE without a multiplayer engine or player.
   Uses the first slot free or over a minute old, otherwise the oldest of eight. The ID can wrap to NONE.
   Counts the shot in results when recording is enabled and unlocked. */
short __fastcall player_shot_log_add(long player_index, byte damage_type);

/* Returns true only in limited-life team games when no remaining teammate has a unit or life left. */
bool __fastcall game_engine_team_is_eliminated(long team);

/* Bars the player from entering vehicles for two seconds. Does nothing on distributed clients. */
void __fastcall player_block_vehicle_entry(long player_index);

/* Records the player controlling a registered objective's carrier, or NONE for an uncontrolled unit.
   Requires an active engine and a recorded carrier. */
void __fastcall game_engine_update_objective_holder(long object_index);

/* Records the unit picking up a registered objective and tells the active engine. The controlling
   player can be NONE. Without an engine nothing changes. */
void __fastcall game_engine_on_objective_picked_up(long object_index, long unit_index);

/* Clears a registered objective's carrier and tells the active engine which unit dropped it. */
void __fastcall game_engine_on_objective_dropped(long object_index, long unit_index);

/* Returns true if the options give the player shields, no engine is selected or player_index is NONE.
   The options can give shields to juggernauts alone. */
bool __fastcall game_engine_player_has_shields(long player_index);

/* Draws objective markers for the player in the current view, if any. */
void __fastcall game_engine_render_world_for_player(void);

/* Draws the game type's HUD markers for a local user. NONE skips the draw. */
void __fastcall game_engine_render_hud_for_player(long user_index);

/* Reports contact with an objective weapon or restarts a plain weapon's cleanup timer. Both actions
   require an active engine. */
void __fastcall game_engine_on_player_at_weapon(long object_index, long player_index);

/* Registers an objective item if an engine is active and the list has room.
   Successful registration reports a pickup if a unit already holds the item.
   The slot identifies a team or neutral objective, an Oddball ball or a territory. */
void __fastcall game_engine_register_objective(long object_index, short objective_slot);

/* Removes an objective, reporting any drop first. An active engine requires a registered item. */
void __fastcall game_engine_unregister_objective(long object_index);

/* Takes every objective item off the list and requests its deletion. */
void __fastcall game_engine_delete_all_objectives(void);

/* Checks all slots for connection updates every three seconds except on distributed clients. Only the
   distributed host marks existing entities it owns for comparison. */
void __fastcall game_engine_refresh_connection_statistics(void);

/* Rebuilds the placement list from live items and vehicles. The last object found wins a dispute.
   Distributed clients keep entries that no object claims. */
void __fastcall game_engine_rebind_map_items(s_netgame_entry_state *entries);

/* Returns the index of the first entry in types that allows the game type or NONE. Flag and bomb share placements.
   type is what the engine's get_type returns, which is _match_engine_inactive for King of the Hill.
   Without an engine only an explicit inactive entry matches. */
long __fastcall game_engine_type_list_find(long type, long count, short const *types);

/* Adds (short)delta to the player's round score within plus or minus k_statistic_limit.
   Returns false for NONE or an inactive round. Except on distributed clients the requested state
   must also be active. Assumes a valid player record and returns true even at the score limit.
   The team adds delta or raises its score to its lowest or highest player score.
   Reaching the score to win can end the round. */
bool __fastcall game_engine_add_player_score(long delta, long player_index);

/* Starts the active camouflage fade. The player needs a unit. Ignores other effects. */
void __fastcall player_powerup_effect_begin(long player_index, short effect);

/* Restores both camouflage flags and the fade rate on the player's unit. Ignores other effects. */
void __fastcall player_extend_timed_effect(long player_index, short effect);

/* Caps active camouflage on the unit at half strength.
   The callers exempt carriers with the camouflage bonus. */
void __fastcall player_weaken_camouflage(long player_index);

/* Starts the countdown to the end of the game. Does nothing on distributed clients or if the countdown
   has already started, even once it reaches zero. */
void __fastcall game_engine_finish_game(void);

/* Writes the score as a time in games that count seconds and as a number in other games. */
void __fastcall game_engine_score_to_text(long score, word *text);

/* Ends a round: credits the winning player or team and its remaining members. Pass NONE for a draw.
   Except on distributed clients, requests the end of the round and starts the end-of-game
   countdown at the round or win limit, at the end of round 32 or when finish_game is set. */
void __fastcall game_engine_win_round(long player_or_team, bool finish_game);

/* Writes minutes and seconds for the clock character (_text_token_round_time_left in
   user_interface_text_parser.h), or an error message for any other code.
   Negative times display as zero. maximum_count is the buffer capacity in wide characters. */
void __fastcall game_engine_get_clock_text(long code, word *buffer, long maximum_count);

/* Adds round scores to player and team totals and resets kill streaks and chains.
   Clears the round scores unless the finish countdown has started.
   Without an engine only the score change flag is set. */
void __fastcall game_engine_bank_round_scores(void);

/* Keeps at least half a second of active camouflage on the player's unit while the bonus lasts. */
void __fastcall game_engine_update_player_camouflage(long player_index);

/* Counts a second of team time alive if any remaining teammate has a unit.
   Samples at whole game seconds during active play. Distributed clients skip the check.
   Disabled or locked results ignore the increment. */
void __fastcall game_engine_count_team_time_alive(long team);

/* Tells the engine that a player leaves and announces the departure locally.
   In team games, updates team membership first except on distributed clients. */
void __fastcall game_engine_on_player_left(long player_index);

/* Announces a boarding and submits a medal when a player takes a boarding seat (is_boarding_seat in the
   seat's flags).
   Runs only in multiplayer, except on distributed clients. */
void __fastcall game_engine_on_vehicle_boarded(long unit_index, long vehicle_index);

/* Advances the respawn countdown during active play and returns true if the player may spawn now or no
   engine is active. The last countdown event can come earlier. After the first four round ticks, the
   player's slot selects one tick in 32 to spawn. The caller checks for a unit. */
bool __fastcall game_engine_update_player_respawn(long player_index);

/* Requests the end of an active round if no side survives or only one of several survives. Too few
   sides with players remaining, even those out of lives, also ends the game. Otherwise a sole
   surviving defender draws in one-sided Capture the Flag or Assault. The gameplay update skips this
   check on distributed clients. */
void __fastcall game_engine_check_round_survivors(void);

/* Tells the engine that a known player returns. Except on distributed clients, it also updates
   membership in team games and sends the return announcement. */
void __fastcall game_engine_on_player_rejoined(long player_index);

/* Moves the speed factor of each player with a unit toward the value the engine sets, or 1 without an engine.
   It falls at once and rises by 0.15 a second, even for players who have left. */
void __fastcall game_engine_update_player_speeds(void);

/* Reports a hit to the engine. Ignores an invalid victim and treats an invalid attacker as NONE.
   Except on distributed clients, requests a damage marker that may wait behind another activity. */
void __fastcall game_engine_player_take_hit(long attacker_index, long victim_index, bool nonhostile);

/* Updates respawn holds for remaining players to enforce the living player limit and team balance.
   Distributed clients skip this check. */
void __fastcall game_engine_update_respawn_holds(void);

/* Sets up a new player and tells the engine who joined. Does nothing without an active engine.
   Except on distributed clients, updates team membership in team games, clears the player's score
   row and sets starting lives. Dispatches a local join event only after the first second of the game. */
void __fastcall game_engine_on_player_joined(dword player_index);

/* Formats the local player's status text and returns true if it selects a message to format.
   A missing translation can leave the text empty even when the function returns true.
   The text can be a notice during play, a waiting message or the end-of-round or game message.
   size counts wide characters. Substitutions use the current view. During play a nonzero low
   byte of suppress_score hides standings. A rejected notice clears the buffer during active play.
   Without an engine the buffer stays unchanged. Outside active play the finish countdown selects
   the game-over message. Otherwise an unknown round state leaves the buffer unchanged.
   Returns false if no message is selected, if the notice lacks a definition or text handle,
   or if suppress_score hides it. */
bool __fastcall game_engine_get_status_text(long player_index, word *buffer, long size, long suppress_score);

/* Chooses each local player's status message and finds its definition when the message changes.
   game_engine_get_status_text selects the wording and retrieves the text. */
void __fastcall game_engine_update_status_messages(void);

/* Sets the victim's respawn countdown and reports the death to the active engine.
   Without an engine nothing changes. Permission to spawn is checked separately.
   During active multiplayer play, machines other than distributed clients deduct a life if lives are limited.
   The damage and the engine determine which death event to send, if any. Distributed clients skip sending it.
   Only a credited kill of another player can earn the attacker medals here.
   The low six damage bits give the type. The high two bits mark a headshot (1), a stealth kill
   or stuck grenade (2), or a collision (3). */
void __fastcall game_engine_player_death(long attacker_index, long victim_index, bool kill_uncredited, byte damage);

/* Fills in the local player's score bar and returns true if the HUD can draw it.
   Requires a score table, a player and a team number. Shows rounds won if the score to win is 1.
   Includes the best rival, timed round clock and territory bars when applicable.
   The local bar for bomb charge or territory progress requires a unit. */
bool __fastcall game_engine_build_score_display(long local_index, s_player_score_display *display);

/* Advances spawn protection, seat and life timers. For a local player with a controller, opens the
   scoreboard on input, near respawn or after one second's worth of controller updates outside active play.
   After three seconds of game time, connected players without units qualify at one displayed
   second or less unless held back or out of lives. A betrayal prompt takes priority. */
void __stdcall game_engine_update_player_timers(long player_index);

/* Counts teams ahead in the current round, or in the whole game once the finish countdown starts. */
long __fastcall game_engine_rank_team(long team);

/* Returns true if no participating team ranks below first, including teams whose players have left. */
bool __fastcall game_engine_teams_are_all_tied();

/* Returns true if all remaining players share first place, or if none remain.
   Returns false if exactly one player remains. Rank counts opponents with a team, including those
   who left but still have a player record. */
bool __fastcall game_engine_players_are_all_tied();

/* Sets starting grenades by the options and weapon set. A matching scenario rule also gives the unit
   its weapons. The starting limit is two grenades of each kind, or one if the game started with at
   least nine players. */
void __fastcall game_engine_give_starting_equipment(long unit_index);

/* Updates the round clock when both current and requested states are active, except on distributed
   clients. Untimed rounds count up to 32767 seconds.
   Timed rounds announce warnings and end on the last tick, including overtime,
   even if the display reaches zero earlier. */
void __fastcall game_engine_update_round_clock();

/* Requests removal of abandoned items, bodies and debris, except on distributed clients. Checks each unit, item and
   crate every 30 ticks. An approaching player protects ordinary items except empty weapons. Objective weapons skip the
   ordinary timer and stay if a player approaches or the game type refuses removal. */
void __fastcall game_engine_remove_abandoned_objects(void);

/* Records the starting tick and resets life timers on entry to play. King of the Hill also
   calls prepare_round. On entry to waiting, cleans up the map according to the reset option.
   round_state is an e_match_round_state. */
void __fastcall game_engine_on_round_state_changed(long round_state);

/* Sets up the clock, standings and life timers, cleans up between rounds and tells the engine.
   Except on distributed clients, resets respawn timers and banks scores each round.
   Map items restart only on the first round or a full reset, except on distributed clients. */
void __fastcall game_engine_prepare_round(void);

/* Draws player names, the black fade and the scoreboard. Clears the geometry wait flag on a draw with
   no recorded misses or after more draws with misses than ticks in three seconds. The gameplay update
   controls the fade. */
void __fastcall game_engine_render_overlay(void);

/* Checks map placements once a second and respawns items and vehicles.
   The variant adjusts the respawn delays for weapons and vehicles.
   Abandoned vehicles can respawn sooner. Occupants and nearby players delay vehicle destruction.
   Distributed clients leave this to the host. */
void __stdcall game_engine_update_map_items(s_netgame_entry_state *entries);

/* Starts the round with local views black. Only the distributed host creates entities for scores,
   player slots and the game type, which can opt out. */
void __fastcall game_engine_start_game(void);

/* Allocate the match state, set up the rules for a new map and close them when the map ends.
   game_subsystem_callbacks.cpp registers these three functions in that order. */
void game_engine_state_allocate(void);
void game_engine_set_up_for_map(void);
void game_engine_close_for_map(void);

#endif
