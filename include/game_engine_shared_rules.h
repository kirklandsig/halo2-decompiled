/* Declares the rules shared by multiplayer games, from assigning bases and starting a round to counting scores and
   wins. The match also tracks respawns, objective items, map equipment and what each local player sees. Start with
   s_game_engine_globals for the match record. game_engine_multiplayer_state returns that record. game_engine_get
   returns the rules of one game type, such as Slayer. This is its game engine (c_game_engine_interface), "the engine"
   below. game_engine_start_game starts the first round. A distributed client is a machine that takes the results of
   these rules from the host. */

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
	k_player_respawn_hold_bit = 14,
	k_player_respawn_hold_flag = 1 << k_player_respawn_hold_bit,
	k_player_connected_flag = 1,
	k_marker_activity_damaged = 3,
	_scores_changed_bit = 5,
	k_scores_changed = 1 << _scores_changed_bit,
	k_full_name_opacity = 256,
	_match_event_group = 0,
	k_appearance_colors = k_appearance_color_count
};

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

/* A player's markers show where the player died and a brief activity such as damage above the player's head.
   The death marker lasts until its countdown expires or the game clears it.
   The queued activity normally starts when the current one expires. A third distinct activity can bring
   the queued one forward unless the current one shows damage.
   The death marker countdown uses signed ticks here. s_game_engine_player_state stores them as words. */
struct s_game_engine_player_info
{
	byte has_death_marker;
	byte unknown01[3];
	point3f death_position;
	short death_marker_duration_ticks;
	short death_marker_remaining_ticks;
	char waypoint_action;
	byte state_ticks;
	char next_state;
	byte unknown17;
};

CHECK_SIZE(s_game_engine_player_info, 0x18);
CHECK_OFFSET(s_game_engine_player_info, waypoint_action, 0x14);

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

	dword flags;  /* starting player count thresholds and score changes */
	word present_bases;  /* one bit per usable base on this map */
	word teams_in_play;  /* teams chosen for this match */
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
	long slots[k_variant_player_limit];  /* simulation entity per player, or NONE */
	short round_state;  /* e_match_round_state */
	word current_round_index;  /* zero-based */
	long round_start_time;  /* game tick */
	s_score_display previous_standings;
	short round_time;  /* seconds remaining, or elapsed in an untimed round */
	byte unknowne2[2];
	real local_fades[k_local_player_limit];  /* fade to black, 0 clear to 1 black */
	byte fade_flags;  /* one bit per local view waiting for geometry */
	byte geometry_wait_draws[k_local_player_limit];  /* draws of each view while waiting for geometry */
	byte unknownf9;
	short inactive_ticks;  /* consecutive ticks outside active play */
	s_game_type_state_prefix game_type_state;
	byte game_type_state_tail[0x304 - 0x120];  /* the rest of game_type_state */
	s_statborg statborg;
	s_game_engine_player_state players[k_variant_player_limit];
	long update_time;  /* tick of the last connection update */
	/* The scoreboard reads the second half of each player's connection samples. */
	s_player_connection_statistics connection_statistics[k_variant_player_limit];
	s_netgame_entry_state netgame_entries[k_netgame_placement_count];
	s_teleporter teleporters[NUMBEROF(g_multiplayer_match_state->teleporters)];
	long teleporter_count;
	long round_transition_ticks;  /* time left to show results or wait for the next round */
	long requested_round_state;
	bool has_finished;
	byte unknownc09[3];
	long item_lifetime_mode;  /* Faster body and debris cleanup above eight players. */
	word match_size_flags;    /* bit 0 marks the same large matches */
	byte unknownc12[2];
	long engine_index;
	long object_count;
	s_game_engine_object_entry objects[k_objective_item_limit];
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
CHECK_OFFSET(s_game_engine_globals, item_lifetime_mode, 0xc0c);
CHECK_OFFSET(s_game_engine_globals, match_size_flags, 0xc10);
CHECK_OFFSET(s_game_engine_globals, objects, 0xc1c);

/* Returns the state of the match in the view above. */
static inline s_game_engine_globals *game_engine_multiplayer_state()
{
	return (s_game_engine_globals *)g_multiplayer_match_state;
}

/* Returns the rules of the current game type or null outside multiplayer. */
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

/* Returns the statistics of the match or null outside multiplayer. */
static inline s_statborg *game_engine_statborg_inline()
{
	s_statborg *result = 0;

	if (game_engine_get())
	{
		result = &game_engine_multiplayer_state()->statborg;
	}
	return result;
}

/* Returns the player and team scores or null outside multiplayer. */
s_statborg *game_engine_get_statborg();

/* Moves an objective item to a point, first making the unit that holds it drop it. */
void __fastcall game_engine_return_objective(point3f const *point, long object_index);

/* Chooses teams if needed, assigns bases and updates team membership.
   Runs only in team games. Distributed clients leave this to the host. */
void __fastcall game_engine_refresh_teams(void);

/* Assigns free bases (team designators) to teams in play, starting with the engine's
   choice or team zero for NONE. Reapplying player settings can kill players who change teams. */
void __fastcall game_engine_assign_team_designators(void);

/* Returns a bit for each team that a player may change to, or 0 without teams. */
word __fastcall game_engine_get_selectable_teams(void);

/* Returns the player's own score for the current round, or 0 without a game engine. */
long __fastcall game_engine_get_individual_score(long player_index);

/* Returns the current round score of a team that has taken part, even if all its players left.
   Returns NONE for any other team or without teams. */
long __fastcall statborg_get_team_score(long team);

/* Writes the nonnegative clock in seconds and its type, 1 for elapsed time or 2 for time remaining. */
void __fastcall game_engine_get_clock_for_summary(long *clock_type, long *seconds);

/* Returns a player's maximum shield as a multiple of the usual one, by the shield option and then the handicap.
   A juggernaut needs its own option for triple shields. limit_type 2 asks for the shield. All others give 1. */
real __fastcall game_engine_get_maximum_shield(long player_index, long limit_type);

/* Finds the team designator of the map that a team was given, or -1. */
short __fastcall game_engine_find_team_designator(long team);

/* Returns true if a connected player who has not left has a team number and either has a unit or can respawn.
   In an individual game the player's slot serves as the team number.
   A player without a unit needs a life left and no respawn hold. The countdown can still be running. */
bool __fastcall game_engine_player_is_in_play(long player_index);

/* Tells whether a local player's HUD is visible. It is hidden only while that player's scoreboard is fully open. */
bool __fastcall game_engine_hud_is_visible(long player_index);

/* Returns 1 with the scoreboard closed, fading to 0 as the local scoreboard opens. */
real __fastcall game_engine_get_hud_opacity(long local_index);

/* Returns true when the multiplayer view is fully black and has no player unit, so drawing can be skipped.
   A view with no local user counts as fully black. */
bool __fastcall game_engine_view_is_blacked_out(void);

/* Tells whether the weapon's driver and gunner seat restrictions still apply to the carrier. */
bool __fastcall game_engine_bars_carrier_from_vehicles(void);

/* Tells whether the game options let the carrier of an objective item take a vehicle seat with it. */
bool __fastcall game_engine_carrier_can_use_vehicles(void);

/* Tells whether the player is a juggernaut with unlimited reserve ammunition and no battery drain.
   Firing still uses loaded rounds and can overheat a weapon. */
bool __fastcall game_engine_player_has_infinite_ammunition(long player_index);

/* Tells whether a multiplayer game engine is selected, including between rounds. */
bool __fastcall game_engine_is_active(void);

/* Requests an e_match_round_state transition. Distributed clients leave this to the host. */
void __fastcall game_engine_request_round_state(long request);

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
   Uses the first slot free or over a minute old, otherwise the oldest of eight.
   Counts the shot in results when recording is enabled and unlocked. */
short __fastcall player_shot_log_add(long player_index, byte damage_type);

/* Returns true only in limited-life team games when no remaining teammate has a unit or life left. */
bool __fastcall game_engine_team_is_eliminated(long team);

/* Bars the player from entering vehicles for two seconds. Does nothing on distributed clients. */
void __fastcall player_block_vehicle_entry(long player_index);

/* Records which player controls the unit carrying a registered objective. */
void __fastcall game_engine_update_objective_holder(long object_index);

/* Records the unit and player picking up a registered objective and tells the engine. */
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

/* Tells the engine a player is at an objective item, or restarts the cleanup time of a plain weapon. */
void __fastcall game_engine_on_player_at_weapon(long object_index, long player_index);

/* Registers an objective item if the list has room and reports a pickup if a unit already holds it.
   The slot identifies a team or neutral objective, an Oddball ball or a territory. */
void __fastcall game_engine_register_objective(long object_index, short objective_slot);

/* Removes an objective, reporting any drop first. An active engine requires a registered item. */
void __fastcall game_engine_unregister_objective(long object_index);

/* Takes every objective item off the list and requests its deletion. */
void __fastcall game_engine_delete_all_objectives(void);

/* Every three seconds, asks the host to check each player's connection statistics for updates.
   Distributed clients skip this check. */
void __fastcall game_engine_refresh_connection_statistics(void);

/* Rebuilds the placement list from live items and vehicles. The last object found wins a dispute.
   Distributed clients keep entries that no object claims. */
void __fastcall game_engine_rebind_map_items(s_netgame_entry_state *entries);

/* Returns the index of the first matching placement rule or NONE. Flag and bomb share placements.
   Without an engine only an explicit inactive entry matches. */
long __fastcall game_engine_type_list_find(long type, long count, short const *types);

/* Adds (short)delta to the player's round score within plus or minus k_statistic_limit.
   Returns false without an active round or if player_index is NONE, and true even if the score cannot change.
   The team adds delta or raises its score to its lowest or highest player score. A win can end the round. */
bool __fastcall game_engine_add_player_score(long delta, long player_index);

/* Starts the active camouflage fade. The player needs a unit. Ignores other effects. */
void __fastcall player_powerup_effect_begin(long player_index, short effect);

/* Restores both camouflage flags and the fade rate on the player's unit. Ignores other effects. */
void __fastcall player_extend_timed_effect(long player_index, short effect);

/* Lowers the active camouflage of a player to one half at most, as for the carrier of an objective. */
void __fastcall player_weaken_camouflage(long player_index);

/* Starts the countdown to the end of the game. Does nothing if the countdown is already running
   or this machine is a distributed client. */
void __fastcall game_engine_finish_game(void);

/* Writes the score as a time in games that count seconds and as a number in other games. */
void __fastcall game_engine_score_to_text(long score, word *text);

/* Credits the winning player or team and its remaining members. Pass NONE for a draw.
   Except on distributed clients, requests the end of the round and starts the end-of-game
   countdown at the round or win limit, at the end of round 32 or when finish_game is set. */
void __fastcall game_engine_win_round(long player_or_team, bool finish_game);

/* Writes minutes and seconds for the clock character (0xe423), or an error message for any other code.
   maximum_count is the buffer capacity in wide characters. */
void __fastcall game_engine_get_clock_text(long code, word *buffer, long maximum_count);

/* Adds round scores to player and team totals and resets kill streaks and chains.
   Clears the round scores unless the finish countdown has started. */
void __fastcall game_engine_bank_round_scores(void);

/* Keeps at least half a second of active camouflage on the player's unit while the bonus lasts. */
void __fastcall game_engine_update_player_camouflage(long player_index);

/* Counts a second of team time alive if any remaining teammate has a unit.
   Checks once a second during active play. Does nothing on distributed clients. */
void __fastcall game_engine_count_team_time_alive(long team);

/* Tells the engine that a player leaves and announces the departure locally.
   In team games, updates team membership first except on distributed clients. */
void __fastcall game_engine_on_player_left(long player_index);

/* Announces a boarding and submits a medal when a player takes a seat marked by flag bit 11.
   Runs only in multiplayer, except on distributed clients. */
void __fastcall game_engine_on_vehicle_boarded(long unit_index, long vehicle_index);

/* Advances the respawn countdown during active play, announces the last seconds and returns true
   if the player may spawn now. After the first four ticks, each player gets one tick in 32 to spawn.
   The caller checks for a unit. Without a multiplayer engine this returns true. */
bool __fastcall game_engine_update_player_respawn(long player_index);

/* Ends the round if no team or individual survives or only one of several survives.
   The same test ends the game if too few sides have players who have not left, even counting those
   out of lives. Otherwise a sole surviving defender draws in one-sided Capture the Flag or Assault. */
void __fastcall game_engine_check_round_survivors(void);

/* Tells the engine that a known player returns. Except on distributed clients, it also updates
   membership in team games and sends the return announcement. */
void __fastcall game_engine_on_player_rejoined(long player_index);

/* Moves the speed factor of each player with a unit toward the value the engine sets.
   It falls at once and rises by 0.15 a second. */
void __fastcall game_engine_update_player_speeds(void);

/* Reports a hit to the engine. Ignores an invalid victim and treats an invalid attacker as NONE.
   Except on distributed clients, requests a damage marker that may wait behind another activity. */
void __fastcall game_engine_player_take_hit(long attacker_index, long player_index, bool nonhostile);

/* Updates respawn holds for remaining players to enforce the living player limit and team balance.
   Distributed clients skip this check. */
void __fastcall game_engine_update_respawn_holds(void);

/* Sets up a new player and tells the engine who joins. Except on distributed clients,
   updates team membership, clears the player's score row and sets starting lives.
   Announces the join only after the first second of the game. */
void __fastcall game_engine_on_player_joined(dword player_index);

/* Formats the local player's status text and returns true if it selects a message to format.
   A missing translation can leave the text empty even when the function returns true.
   The text can be a notice during play, a waiting message or the end-of-round or game message.
   size counts wide characters. During play suppress_score hides standings.
   Returns false if no message is selected, if the notice lacks a definition or text handle,
   or if suppress_score hides it. */
bool __fastcall game_engine_get_status_text(long player_index, word *buffer, long size, long suppress_score);

/* Chooses each local player's status message and finds its definition when the message changes.
   game_engine_get_status_text selects the wording and retrieves the text. */
void __fastcall game_engine_update_status_messages(void);

/* Sets the victim's respawn time and reports the death to the engine.
   During active multiplayer play, machines other than distributed clients deduct a life if lives are limited.
   The damage and the engine determine which death event to send, if any. Distributed clients skip sending it.
   Only a credited kill of another player can earn the attacker medals here.
   The low six damage bits give the type. The high two bits mark a headshot (1), a stealth kill
   or stuck grenade (2), or a collision (3). */
void __fastcall game_engine_player_death(long attacker_index, long victim_index, bool kill_uncredited, byte damage);

/* Fills in the local player's score bar and returns true if the HUD can draw it.
   Requires a score table, a player and a team number. Shows rounds won if the score to win is 1.
   Includes the best rival, clock and objective progress when applicable. */
bool __fastcall game_engine_build_score_display(long local_index, s_player_score_display *display);

/* Advances spawn protection, seat and life timers. Opens the local scoreboard on input,
   near respawn or after a shared delay outside active play. Each controller advances the delay
   by one tick toward one second. A betrayal prompt takes priority. */
void __stdcall game_engine_update_player_timers(long player_index);

/* Counts teams ahead in the current round, or in the whole game once the finish countdown starts. */
long __fastcall game_engine_rank_team(long team);

/* Returns true if no participating team ranks below first, including teams whose players have left. */
bool __fastcall game_engine_teams_are_all_tied();

/* Returns true if all remaining players share first place, or if none remain.
   Returns false if exactly one player remains. */
bool __fastcall game_engine_players_are_all_tied();

/* Gives a new unit its starting weapons and sets its two kinds of grenades by the options and the weapon
   set. The starting limit is two of each kind, or one if the game started with at least nine players. */
void __fastcall game_engine_give_starting_equipment(long unit_index);

/* Updates the round clock except on distributed clients. Untimed rounds count up to 32767 seconds.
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

/* Draws player names, the black fade and the scoreboard. After a spawn, the fade from black waits
   for geometry. The wait ends when the geometry is ready or the number of draws of this view
   exceeds the number of ticks in three seconds. */
void __fastcall game_engine_render_overlay(void);

/* Checks map placements once a second and respawns items and vehicles at the variant's rates.
   Abandoned vehicles can respawn sooner. Occupants and nearby players delay vehicle destruction.
   Distributed clients leave this to the host. */
void __stdcall game_engine_update_map_items(s_netgame_entry_state *entries);

/* Starts the round with local views black and registers match, score and player entities as needed. */
void __fastcall game_engine_start_game(void);

/* Allocate the match state, set up the rules for a new map and close them when the map ends.
   game_subsystem_callbacks.cpp registers these three functions in that order. */
void game_engine_state_allocate(void);
void game_engine_set_up_for_map(void);
void game_engine_close_for_map(void);

#endif
