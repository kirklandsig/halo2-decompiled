/* Split-screen campaign on the PC. With three or four players, two stand in for the group in level scripts. */

#ifndef CAMPAIGN_PLAYERS_H
#define CAMPAIGN_PLAYERS_H

#if GAME_BUILD

#define MAXIMUM_CAMPAIGN_PLAYERS 4
#define k_default_campaign_players 2

/* The most players that a campaign on one screen takes now: two, or three or four if the player asks for them with
   HALO2_PORT_CAMPAIGN_PLAYERS. */
#define CAMPAIGN_PLAYER_LIMIT port_campaign_players()
#ifdef PORT_CAMPAIGN_PLAYERS
extern "C" long __cdecl port_campaign_players(void) PORT_C_LABEL("port_campaign_players");
#else
inline long port_campaign_players(void)
{
	return k_default_campaign_players;
}
#endif

/* True in campaign when both the limit and the current player count exceed two. */
bool __fastcall campaign_has_extra_players();

/* Returns the number of player slots the AI searches, two normally and four with extra players. */
long __fastcall campaign_ai_player_count();

/* Puts the AI's records of a third and a fourth player at the end of the saved memory (campaign_ai_players.h). */
void __fastcall campaign_reserve_extra_ai_players();

/* Returns the first teammate's unit, or NONE without extra players or an available teammate. */
long __fastcall campaign_find_unit_to_start_beside(long player_index);

/* Tries each teammate in turn and returns true if the player is placed beside one.
   On failure reserves the unit for respawn and returns false. */
bool __fastcall campaign_start_beside_teammate(long player_index);

/* The spawn of a unit in its three steps. The first tells whether a player who comes in for the first time was kept back
   and has a teammate to start beside. The second gives a player without a starting place of the level the first one, and
   tells whether the unit goes from there to a teammate. The third ends the wait for a ride and takes the unit there. It
   returns false if there is no room beside any teammate. */
bool __fastcall campaign_first_unit_was_kept(long player_index);
bool __fastcall campaign_share_starting_place(long player_index, short *location_index);
bool __fastcall campaign_finish_spawn(long player_index, bool starts_beside_teammate);

/* What a respawn of several players goes by. It is asked for once, before a respawn can change who is riding. */
struct s_campaign_respawn
{
	bool all_ride;
	bool is_retry;
};
s_campaign_respawn __fastcall campaign_respawn_begin();

/* Returns true if this player does not come back in this respawn: one who starts beside a teammate, one who fell and has
   to wait for the next countdown, and one who waits for a ride while everybody rides. The last starts the countdown anew
   and sets failed. */
bool __fastcall campaign_respawn_must_wait(s_campaign_respawn const *respawn, long player_index, bool *failed);

/* Keeps the unit of a player for a respawn and returns true if the campaign has extra players: two of them can need their
   units back at the same time. The unit follows its player through a change of slots and a checkpoint. */
bool __fastcall campaign_keep_unit(long player_index, long unit_index, long target_index);

/* Prepends the available units and returns true for a campaign with extra players, even if no units
   are available. Slot 0 takes the first available unit from players one and three.
   Slot 1 does the same for players two and four. If one pair has no units, the other pair
   can fill both slots when it has both units.
   Script slot 1 comes before slot 0, followed by the remaining units.
   Without extra players, returns false and leaves the list alone. */
bool __fastcall campaign_list_player_units(long list_index);

/* Returns player three's unit for player one or player four's for player two, or NONE if unpaired. */
long __fastcall campaign_script_partner(long unit_index);

/* Tries to place the follower beside the other unit, or at the flag if that unit has lost its player.
   Requires both units and a flag index other than NONE. */
void __fastcall campaign_player_follows_to_flag(long follower_unit, long placed_unit, short flag_index);

/* Hides or shows the unit's extra partner, if any. */
void __fastcall campaign_players_hide_with_unit(long unit_index, bool hidden);

/* True if a player in the larger campaign is holding this unit for respawn. */
bool __fastcall campaign_unit_is_kept(long unit_index);

/* Returns true if a campaign has extra players and this player has neither a current unit nor a kept
   unit after the first spawn. */
bool __fastcall campaign_player_has_fallen(long player_index);

/* Requests deletion of the reserved unit in campaigns configured for extra players. */
void __fastcall campaign_release_kept_unit(long player_index);

/* Requests respawn without the usual delay or danger checks. Still waits for a cutscene to end. */
void __fastcall campaign_retry_placement();

/* A script has put rider_count units of a list into a vehicle. Reserves the units outside the script pair when the list
   is headed by either script player's unit. The respawn countdown then brings nobody back until a teammate is on foot,
   not even players who had no unit before. An initial spawn can still go ahead. */
void __fastcall campaign_players_wait_for_riders(long rider_count, long list_index);

/* True when no player has an unattached unit, even if nobody has a unit. */
bool __fastcall campaign_all_players_ride();

#else

#include "network_player_limits.h"

#define MAXIMUM_CAMPAIGN_PLAYERS 2
#define CAMPAIGN_PLAYER_LIMIT k_console_campaign_player_limit

#endif

#endif
