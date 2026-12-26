/* The rules read the round clock as a signed short and the scores as rows after a four-byte header. */

#ifndef GAME_ENGINE_SHARED_RULES_H
#define GAME_ENGINE_SHARED_RULES_H

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"

// Scores are addressed by short column. Only the columns shared with teams travel in updates.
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
	k_netgame_placement_count = 100,
	k_objective_item_limit = 8,
	k_scoreboard_number_capacity = 8,
	k_engine_text_capacity = 256,
	k_player_respawn_hold_bit = 14,
	k_player_respawn_hold_flag = 1 << k_player_respawn_hold_bit,
	k_player_connected_flag = 1,
	k_marker_activity_damaged = 3,
	k_betrayer_changed = 0x40,
	_scores_changed_bit = 5,
	k_scores_changed = 1 << _scores_changed_bit,
	k_aim_fade_ticks = 256,
	_match_event_group = 0,
	k_appearance_colors = 4
};

#define k_scoreboard_open_rate 4.0f

/* A map has up to nine team designators, which mark the bases. present_teams has a bit for each designator of
   the map and assigned_teams for each that was given to a team; team_designators has these teams, or NONE.
   The other masks have a bit for each team, and selectable_teams are the teams that got a designator. round_time is
   in seconds. slots has the simulation entity of each player, and timers how far the view of each local user
   has faded to black, 0 to 1. */
struct s_game_engine_globals
{
	enum
	{
		k_team_designator_count = 9
	};

	dword flags;
	word present_teams;
	word teams_in_play;
	word assigned_teams;
	word selectable_teams;
	word playing_teams;
	word participating_teams;
	union
	{
		short team_designators[k_team_designator_count];
		s_name18 name;
	};
	byte unknown22[2];
	long globals_entity_index;
	long statborg_entity_index;
	long slots[k_variant_player_limit];
	short round_state;
	word current_round_index;
	long round_start_time;
	s_score_display previous_standings;
	short round_time;
	byte unknowne2[2];
	real timers[4];
	byte timer_flags;
	byte geometry_wait_ticks[4];
	byte unknownf9[3];
	s_stats stats;
	byte unknown120[0x304 - 0x120];
	s_statborg statborg;
	s_game_engine_player_state players[k_variant_player_limit];
	long update_time;
	long connection_statistics[4];
	byte unknown6ec[0x7dc - 0x6ec];
	s_netgame_entry_state netgame_entries[k_netgame_placement_count];
	s_teleporter teleporters[16];
	long teleporter_count;
	byte unknownc00[4];
	long requested_round_state;
	bool has_finished;
	byte unknownc09[0xc14 - 0xc09];
	long engine_index;
	long object_count;
	s_game_engine_object_entry objects[k_objective_item_limit];
};
CHECK_SIZE(s_game_engine_globals, 0xc9c);
CHECK_OFFSET(s_game_engine_globals, round_start_time, 0x70);
CHECK_OFFSET(s_game_engine_globals, previous_standings, 0x74);
CHECK_OFFSET(s_game_engine_globals, geometry_wait_ticks, 0xf5);
CHECK_OFFSET(s_game_engine_globals, statborg, 0x304);
CHECK_OFFSET(s_game_engine_globals, players, 0x558);
CHECK_OFFSET(s_game_engine_globals, objects, 0xc1c);

static inline s_game_engine_globals *game_engine_multiplayer_state()
{
	return (s_game_engine_globals *)g_multiplayer_match_state;
}

/* the rules of the current game type, or null outside a multiplayer match */
static inline c_game_engine_interface *game_engine_get()
{
	return g_game_engine_table[game_engine_multiplayer_state()->engine_index];
}

static inline bool game_engine_is_team_variant()
{
	bool result = false;

	if (game_engine_get())
	{
		result = TEST_FIELD_BIT(g_current_game->variant_flags.bit0);
	}
	return result;
}

/* the statistics of the match, or null outside a multiplayer match */
static inline s_statborg *game_engine_statborg_inline()
{
	s_statborg *result = 0;

	if (game_engine_get())
	{
		result = &game_engine_multiplayer_state()->statborg;
	}
	return result;
}

s_statborg *game_engine_get_statborg();

struct s_player_score_display;

/* Moves an objective item to a point, first making the unit that holds it drop it. */
void __fastcall game_engine_return_objective(point3f const *point, long object_index);

/* Picks the teams in play if that is not done yet, gives them designators and updates which have players. */
void __fastcall game_engine_refresh_teams(void);

/* Gives each team in play a free team designator of the map, starting from the team the engine names. */
void __fastcall game_engine_assign_team_designators(void);

/* Returns a bit for each team that a player may change to, or 0 without teams. */
word __fastcall game_engine_get_selectable_teams(void);

/* Returns the score of a player alone, or 0 without a game engine. */
long __fastcall game_engine_get_individual_score(long player_index);

/* Returns the score of an active team, or -1 for any other team or without teams. */
long __fastcall statborg_get_team_score(long team);

/* Gets the seconds on the round clock and whether they are time left or time played. */
void __fastcall game_engine_get_clock_for_summary(long *clock_type, long *seconds);

/* Returns the most shield a player may have by the game options, the juggernaut rules and the handicap. */
real __fastcall game_engine_get_maximum_shield(long player_index, long type);

/* Finds the team designator of the map that a team was given, or -1. */
short __fastcall game_engine_find_team_designator(long team);

/* Tells whether a player is active on a team and has a unit or may still respawn. */
bool __fastcall game_engine_player_is_in_play(long player_index);

/* Hides the HUD only when the local scoreboard is fully open. */
bool __fastcall game_engine_hud_is_visible(long player_index);

/* Returns the opacity of the HUD, which fades out as the scoreboard of the local player opens. */
real __fastcall game_engine_get_hud_opacity(long local_index);

/* Tells whether the view of a local player without a unit is all black, so that it need not be drawn. */
bool __fastcall game_engine_view_is_blacked_out(void);

/* Tells whether the weapon's driver and gunner seat restrictions still apply to the carrier. */
bool __fastcall game_engine_bars_carrier_from_vehicles(void);

/* Tells whether the game options let the carrier of an objective item take a vehicle seat with it. */
bool __fastcall game_engine_carrier_can_use_vehicles(void);

/* Tells whether the player is a juggernaut whose weapons use no rounds and never overheat. */
bool __fastcall game_engine_player_has_infinite_ammunition(long player_index);

bool __fastcall game_engine_is_active(void);

/* Asks for the state the round should change to, except on a client: 1 runs the round, 2 ends it and 3
   waits for the next one. */
void __fastcall game_engine_request_round_state(long request);

/* Tells whether the game options give a player the motion sensor, with an option of its own for
   juggernauts. */
bool __fastcall game_engine_player_has_motion_sensor(long player_index);

void __fastcall game_engine_release_map_item(long object_index, long index);
void __fastcall game_results_add_player_counter(long player_index, bool by_team, long counter, long delta);

/* Counts a shot of a player and logs it under a new identifier, so that a hit can be credited later. The
   log holds eight shots; a new one takes a free entry, one older than a minute, or else the oldest. */
short __fastcall player_shot_log_add(long player_index, byte damage_type);

/* Tells whether no player of a team has a unit or a life left, in a team game with limited lives. */
bool __fastcall game_engine_team_is_eliminated(long team);

/* Keeps a player who was thrown out of a vehicle from entering one for two seconds. */
void __fastcall player_block_vehicle_entry(long player_index);

/* Notes again which player owns the unit that holds an objective item. */
void __fastcall game_engine_update_objective_holder(long object_index);

/* Records the unit and the player that took an objective item and tells the engine. */
void __fastcall game_engine_on_objective_picked_up(long object_index, long unit_index);

/* Records that nobody holds an objective item any more and tells the engine who dropped it. */
void __fastcall game_engine_on_objective_dropped(long object_index, long unit_index);

/* Tells whether a player has shields by the game options, which can give them to juggernauts alone. */
bool __fastcall game_engine_player_has_shields(long player_index);

/* Lets the game engine draw its own things in the world for the local player of the view. */
void __fastcall game_engine_render_world_for_player(void);

/* Lets the game engine draw its own marks on the HUD of a player. */
void __fastcall game_engine_render_hud_for_player(long player_index);

/* Tells the engine a player is at an objective item, or restarts the cleanup time of a plain weapon. */
void __fastcall game_engine_on_player_at_weapon(long object_index, long player_index);

/* Adds an item to the list of up to eight objective items, with the team or place it belongs to. */
void __fastcall game_engine_register_objective(long object_index, short objective_slot);

/* Takes an item off the list of objective items, after noting that its holder lost it. */
void __fastcall game_engine_unregister_objective(long object_index);

/* Copies the objective list before removing entries, since each removal can move the last item into the
   gap. */
void __fastcall game_engine_delete_all_objectives(void);

/* Every three seconds, the host marks each player's connection statistics for transmission. */
void __fastcall game_engine_refresh_connection_statistics(void);

void __fastcall game_engine_rebind_map_items(s_netgame_entry_state *entries);

/* Finds the first entry of a list of game types that covers a game type, or -1. */
long __fastcall game_engine_type_list_find(long type, long count, short const *types);

/* Adds points to a player and the team, and ends the round when the score to win is reached. A score stays
   between -30000 and 30000. Returns false when no round is running or there is no player. */
bool __fastcall game_engine_add_player_score(long delta, long player_index);

void __fastcall player_powerup_effect_begin(long player_index, short effect);

/* Renews a timed effect of a player that is running, setting both camouflage flags of the unit. */
void __fastcall player_extend_timed_effect(long player_index, short effect);

/* Lowers the active camouflage of a player to one half at most, as for the carrier of an objective. */
void __fastcall player_weaken_camouflage(long player_index);

/* Starts the countdown to the end of the game unless it runs already or this is a client. */
void __fastcall game_engine_finish_game(void);

/* Writes a score as text: as a time in the games that count seconds, else as a number. */
void __fastcall game_engine_score_to_text(long score, word *text);

/* Credits a round win. Reaching the round or win limit, finishing round 32 or
   passing true for finish_game starts the end-of-game countdown on the host. Otherwise only the round ends. */
void __fastcall game_engine_win_round(long player_or_team, bool finish_game);

/* Writes the time on the round clock as the text for its special character. */
void __fastcall game_engine_get_clock_text(long code, word *buffer, long maximum_count);

/* Adds the scores of the round to the totals of the players and teams. */
void __fastcall game_engine_bank_round_scores(void);

/* Keeps a player under active camouflage for as long as the rules of the engine grant it. */
void __fastcall game_engine_update_player_camouflage(long player_index);

/* Adds a second to the time alive of a team, once a second, while one of its players has a unit. */
void __fastcall game_engine_count_team_time_alive(long team);

/* Updates the teams after a player left, tells the engine and announces it. */
void __fastcall game_engine_on_player_left(long player_index);

/* Announces and counts a boarding when a player takes a seat meant for it, which bit 11 of the seat's
   flags marks. */
void __fastcall game_engine_on_vehicle_boarded(long unit_index, long vehicle_index);

/* Counts down the respawn of a player, sounds the last seconds and tells if the player may spawn now.
   After the first ticks of a round each player can spawn only in every 32nd tick, chosen by the player
   index. */
bool __fastcall game_engine_update_player_respawn(long player_index);

/* Ends a round when only one of several sides survives or none remain. If too few sides still have
   players, the game ends too. */
void __fastcall game_engine_check_round_survivors(void);

/* Updates the teams after a known player came back, tells the engine and announces it. */
void __fastcall game_engine_on_player_rejoined(long player_index);

/* Moves the speed factor of each player to the one the engine sets: down at once, up by 0.15 a second. */
void __fastcall game_engine_update_player_speeds(void);

/* Sets the damaged state shown for a player and tells the engine who did the damage. */
void __fastcall game_engine_player_take_hit(long attacker_index, long player_index, bool nonhostile);

/* Marks the players whom the rules on living players and even teams keep from respawning. */
void __fastcall game_engine_update_respawn_holds(void);

/* Sets up a new player: updates the teams, clears the statistics, announces the player and sets the lives. */
void __fastcall game_engine_on_player_joined(dword player_index);

/* Writes the status message of a player, or the text for the end of a round or the game. suppress_score
   leaves out the messages about who leads, 5 to 7 and 25 to 27. Returns false when there is nothing to
   show. */
bool __fastcall game_engine_get_status_text(long player_index, word *buffer, long size, long suppress_score);

/* Chooses the status message of each local player and looks up its texts when it changed. */
void __fastcall game_engine_update_status_messages(void);

/* Sets lives and respawn time, announces the kill and awards medals. The low six damage bits give the
   type. The high two bits mark a headshot (1), stealth kill or stuck grenade (2), or collision (3). */
void __fastcall game_engine_player_death(long attacker_index, long victim_index, bool betrayal, byte damage);

/* Fills in the score display of a local player: own and best rival score, clock, charge and territories.
   The scores are rounds won if the score to win is 1. Returns false without a score table, a player or
   a team. */
bool __fastcall game_engine_build_score_display(long local_index, s_player_score_display *display);

/* Updates player timers each tick. */
void __stdcall game_engine_update_player_timers(long player_index);

long __fastcall game_engine_rank_team(long team);

/* Tells whether all active teams share the first place. */
bool __fastcall game_engine_teams_are_all_tied();

/* Tells whether all players share the first place. The answer is false for a player who is alone in the
   game. */
bool __fastcall game_engine_players_are_all_tied();

/* Gives a new unit its starting weapons and sets its two kinds of grenades by the options and the weapon
   set. The starting limit is two of each kind, or one if the game started with at least nine players. */
void __fastcall game_engine_give_starting_equipment(long unit_index);

/* Updates the round clock, announces the time left and ends the round when the time is up. */
void __fastcall game_engine_update_round_clock();

/* Checks each object once every 30 ticks. */
void __fastcall game_engine_remove_abandoned_objects(void);

/* Notes the start time of a round that starts, or clears the map before the next round. */
void __fastcall game_engine_on_round_state_changed(long mode);

/* Prepares a round: clock, map, respawns, items and scores, then tells the engine. */
void __fastcall game_engine_prepare_round(void);

/* Draws player names, the black fade and the scoreboard. Missing geometry delays the fade from black until
   the view has been drawn more times than there are ticks in three seconds. */
void __fastcall game_engine_render_overlay(void);

/* Checks each placement once a second and replaces items according to the variant respawn rates. */
void __stdcall game_engine_update_map_items(s_netgame_entry_state *entries);

void __fastcall game_engine_start_game(void);

#endif
