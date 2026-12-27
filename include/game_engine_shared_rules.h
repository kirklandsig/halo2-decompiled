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
	k_kill_streak_field = offsetof(s_statborg_player, kill_streak) / sizeof(short),
	k_kill_chain_field = offsetof(s_statborg_player, kill_chain) / sizeof(short),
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

/* Player and team names for announcements, the scoreboard and the postgame report. */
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
	long item_lifetime_mode;  /* faster cleanup with more than eight players */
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

/* Gives the teams in play the bases (team designators) of the map until none is free, starting from the team the engine
   names. Reapplies the players' settings afterwards, which can kill a player who changes teams. */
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

/* Adds delta to the player's statistic and, if by_team is set, to the team's too. */
void __fastcall game_results_add_player_counter(long player_index, bool by_team, long counter, long delta);

/* Counts the shot and returns its identifier, or NONE outside multiplayer or without a player.
   Reuses a free slot, one older than a minute or the oldest of the eight shots. */
short __fastcall player_shot_log_add(long player_index, byte damage_type);

/* Tells whether no player of a team has a unit or a life left, in a team game with limited lives. */
bool __fastcall game_engine_team_is_eliminated(long team);

/* Bars the player from entering vehicles for two seconds. Does nothing on distributed clients. */
void __fastcall player_block_vehicle_entry(long player_index);

/* Notes again which player owns the unit that holds an objective item. */
void __fastcall game_engine_update_objective_holder(long object_index);

/* Records the unit and the player that took an objective item and tells the engine. */
void __fastcall game_engine_on_objective_picked_up(long object_index, long unit_index);

/* Records that nobody holds an objective item any more and tells the engine who dropped it. */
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

/* Takes an item off the list of objective items, after noting that its holder lost it. */
void __fastcall game_engine_unregister_objective(long object_index);

/* Takes every objective item off the list and requests its deletion. */
void __fastcall game_engine_delete_all_objectives(void);

/* Marks each player's connection statistics for transmission every three seconds, except on distributed clients. */
void __fastcall game_engine_refresh_connection_statistics(void);

/* Rebuilds the placement list from live objects. The last object found wins a disputed placement. */
void __fastcall game_engine_rebind_map_items(s_netgame_entry_state *entries);

/* Returns the index of the first matching placement rule or NONE. Flag and bomb share placements.
   Without an engine only an explicit inactive entry matches. */
long __fastcall game_engine_type_list_find(long type, long count, short const *types);

/* Applies delta to the player's round score and returns true if the round accepts the change.
   The score stays within plus or minus k_statistic_limit. Returns false without an active round or player.
   A team adds the points or takes its lowest or highest player score. Only increases count in the latter
   two modes, so the team score can stay unchanged. Reaching the score to win can end the round. */
bool __fastcall game_engine_add_player_score(long delta, long player_index);

/* Starts the unit's camouflage fade for active camouflage. Ignores other effects. */
void __fastcall player_powerup_effect_begin(long player_index, short effect);

/* Sets both camouflage flags on the unit when renewing active camouflage. Ignores other effects. */
void __fastcall player_extend_timed_effect(long player_index, short effect);

/* Lowers the active camouflage of a player to one half at most, as for the carrier of an objective. */
void __fastcall player_weaken_camouflage(long player_index);

/* Starts the countdown to the end of the game. Does nothing if the countdown is already running
   or this machine is a distributed client. */
void __fastcall game_engine_finish_game(void);

/* Writes the score as a time in games that count seconds and as a number in other games. */
void __fastcall game_engine_score_to_text(long score, word *text);

/* Credits the winning player or team with a win. Pass NONE for a draw.
   Except on distributed clients, it requests the end of the round and starts the end-of-game countdown
   at the round or win limit, after round 32 or when finish_game is set. */
void __fastcall game_engine_win_round(long player_or_team, bool finish_game);

/* Writes minutes and seconds for the clock character (0xe423), or an error message for any other code.
   maximum_count is the buffer capacity in wide characters. */
void __fastcall game_engine_get_clock_text(long code, word *buffer, long maximum_count);

/* Adds round scores to player and team totals and resets kill streaks and chains.
   Clears the round scores unless the finish countdown has started. */
void __fastcall game_engine_bank_round_scores(void);

/* Keeps a player under active camouflage for as long as the rules of the engine grant it. */
void __fastcall game_engine_update_player_camouflage(long player_index);

/* Counts a second of team time alive if any remaining teammate has a unit.
   Checks once a second during active play. Does nothing on distributed clients. */
void __fastcall game_engine_count_team_time_alive(long team);

/* Updates the teams after a player left, tells the engine and announces it. */
void __fastcall game_engine_on_player_left(long player_index);

/* Announces and counts a boarding when a player takes a seat meant for it, which bit 11 of the seat's
   flags marks. */
void __fastcall game_engine_on_vehicle_boarded(long unit_index, long vehicle_index);

/* Advances the respawn countdown and returns true if the player may spawn on this tick.
   Announces the last seconds during active play. After the first four ticks of the round, a ready player
   can spawn only on the matching slot in a 32-tick cycle. Returns true without a multiplayer engine. */
bool __fastcall game_engine_update_player_respawn(long player_index);

/* Ends a round when only one of several sides survives or none remain. A side is a team or,
   in an individual game, a player. The same test ends the whole game if too few sides still
   have players who have not left, counting even players who are out of lives. */
void __fastcall game_engine_check_round_survivors(void);

/* Updates the teams after a known player came back, tells the engine and announces it. */
void __fastcall game_engine_on_player_rejoined(long player_index);

/* Moves the speed factor of each player with a unit toward the value the engine sets.
   It falls at once and rises by 0.15 a second. */
void __fastcall game_engine_update_player_speeds(void);

/* Reports a hit to the game engine and requests a damage marker for the player.
   Except on distributed clients, the marker can wait behind another activity.
   An invalid attacker index becomes NONE. */
void __fastcall game_engine_player_take_hit(long attacker_index, long player_index, bool nonhostile);

/* Sets or clears each player's respawn hold. A player waits if the living player limit leaves
   no place or if spawning would violate the team balance rule. Distributed clients skip this check. */
void __fastcall game_engine_update_respawn_holds(void);

/* Sets up a new player and tells the game engine who joined.
   Except on distributed clients, it updates team membership, clears the player's statistics and sets starting lives.
   The join announcement plays only after the first second of the game. */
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

/* Sets lives and respawn time, announces the kill and awards medals. The low six damage bits give the
   type. The high two bits mark a headshot (1), stealth kill or stuck grenade (2), or collision (3). */
void __fastcall game_engine_player_death(long attacker_index, long victim_index, bool kill_uncredited, byte damage);

/* Fills in the local player's score bar and returns true if the HUD can draw it.
   Includes the player's score, best rival score, clock, charge and territories.
   The scores are rounds won if the score to win is 1. Returns false without a score table, a player or
   a team. */
bool __fastcall game_engine_build_score_display(long local_index, s_player_score_display *display);

/* Advances spawn protection, seat and life timers. For a local controller, opens the scoreboard on input,
   after the round or near respawn unless a betrayal prompt takes priority. */
void __stdcall game_engine_update_player_timers(long player_index);

/* Counts teams ahead in the current round, or in the whole game once the finish countdown starts. */
long __fastcall game_engine_rank_team(long team);

/* Tells whether all teams that have taken part share the first place, also those whose players have left. */
bool __fastcall game_engine_teams_are_all_tied();

/* Tells whether all players who have not left share first place. Returns false if only one player remains. */
bool __fastcall game_engine_players_are_all_tied();

/* Gives a new unit its starting weapons and sets its two kinds of grenades by the options and the weapon
   set. The starting limit is two of each kind, or one if the game started with at least nine players. */
void __fastcall game_engine_give_starting_equipment(long unit_index);

/* Updates the round clock, except on distributed clients. Counts elapsed seconds in untimed rounds. In timed rounds,
   announces the time left at the warning times and ends play on the last tick, even if the display reached zero
   earlier. */
void __fastcall game_engine_update_round_clock();

/* Requests removal of abandoned items, bodies and debris, except on distributed clients. Checks each unit, item and
   crate every 30 ticks. An approaching player protects ordinary items except empty weapons. Objective weapons skip the
   ordinary timer and stay if a player approaches or the game type refuses removal. */
void __fastcall game_engine_remove_abandoned_objects(void);

/* Records the starting tick and resets player life timers on entry to play, or clears the map
   on entry to the waiting state. round_state is an e_match_round_state.
   King of the Hill also calls the engine's prepare_round on entry to play. */
void __fastcall game_engine_on_round_state_changed(long round_state);

/* Sets up the clock, map, respawns, items and scores for the round, then tells the engine. */
void __fastcall game_engine_prepare_round(void);

/* Draws player names, the black fade and the scoreboard. After a spawn, the fade from black waits
   for geometry. The wait ends when the geometry is ready or the number of draws of this view
   exceeds the number of ticks in three seconds. */
void __fastcall game_engine_render_overlay(void);

/* Checks each placement once a second and replaces items and vehicles according to the variant
   respawn rates. Distributed clients leave this to the host. */
void __stdcall game_engine_update_map_items(s_netgame_entry_state *entries);

/* Starts the round with local views black and registers match, score and player entities as needed. */
void __fastcall game_engine_start_game(void);

/* Allocate the match state, set up the rules for a new map and close them when the map ends.
   game_subsystem_callbacks.cpp registers these three functions in that order. */
void game_engine_state_allocate(void);
void game_engine_set_up_for_map(void);
void game_engine_close_for_map(void);

#endif
