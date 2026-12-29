/* Split-screen campaign on the PC. With three or four players, two stand in for the group in level scripts.
   These two form the script pair. The AI tracks all four slots.
   Extra players can start beside teammates or wait for a ride to end. After a script requests vehicle entry,
   the respawn countdown can hold them back until at least one player has an unattached unit. */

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

/* Returns true if the player still awaits the first spawn, has a unit kept for it
   and has a teammate to start beside. */
bool __fastcall campaign_first_unit_was_kept(long player_index);

/* Supplies the level's first starting place and returns true if the unit must move from there
   to a teammate on its initial spawn. Requires a missing location, a starting place in the level
   and a teammate to start beside. On later spawns it can supply the location and return false. */
bool __fastcall campaign_share_starting_place(long player_index, short *location_index);

/* Clears the wait for a ride to end. If starts_beside_teammate is true, tries to move the unit beside a teammate.
   Returns true if no move is needed or the unit reaches a teammate.
   Returns false if a move is needed and every attempt to place the unit beside a teammate fails.
   Even a clear spot can fail if it would trigger a switch to another section of the level. */
bool __fastcall campaign_finish_spawn(long player_index, bool starts_beside_teammate);

/* The conditions shared by all players in one pass through the respawn list. */
struct s_campaign_respawn
{
	bool all_ride;
	bool is_retry;
};

/* Returns whether no player has an unattached unit and whether this pass retries placement
   without the usual checks. The first condition also holds when nobody has a unit.
   Call once before respawning anyone, since a spawn can change who is riding. */
s_campaign_respawn __fastcall campaign_respawn_begin();

/* Returns true if the countdown must skip this player on this pass.
   First skip an initial spawn beside a teammate. On a placement retry, also skip a fallen player
   who must wait for the next countdown. Neither case changes the countdown or *failed.
   Otherwise, if the player waits for a ride and everyone still rides, restart the countdown,
   set *failed and skip the player. All other cases leave *failed unchanged. */
bool __fastcall campaign_respawn_must_wait(s_campaign_respawn const *respawn, long player_index, bool *failed);

/* Keeps the unit of a player for a respawn and returns true if the campaign has extra players: two of them can need their
   units back at the same time. The unit follows its player through a change of slots and a checkpoint.
   target_index is the object supplied with the reservation, or NONE. The countdown can place the player
   beside a different teammate. If target_index is NONE after the first spawn, the function also requests
   another placement (campaign_retry_placement). */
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

/* Tries to place the follower beside the other unit, or at the cutscene flag if that unit has lost its player.
   The flag gives a position and facing direction. Requires both units and a flag index other than NONE. */
void __fastcall campaign_player_follows_to_flag(long follower_unit, long placed_unit, short flag_index);

/* Hides or shows the unit's extra partner, if any. */
void __fastcall campaign_players_hide_with_unit(long unit_index, bool hidden);

/* Returns true if the campaign has extra players and a player holds this unit for respawn. */
bool __fastcall campaign_unit_is_kept(long unit_index);

/* Returns true if a campaign has extra players and this player has neither a current unit nor a kept
   unit after the first spawn. */
bool __fastcall campaign_player_has_fallen(long player_index);

/* Requests deletion of the reserved unit in campaigns configured for extra players. */
void __fastcall campaign_release_kept_unit(long player_index);

/* Requests respawn without the usual delay or danger checks. Still waits for a cutscene to end. */
void __fastcall campaign_retry_placement();

/* Makes players outside the script pair wait for a ride to end and reserves any units they have.
   This happens when either script player's unit heads the list and at least one request to enter
   a vehicle succeeds. Entry animations may still be running. Players who already lacked a unit wait too.
   Once a teammate has an unattached unit, the countdown tries to place the waiting players beside
   the last grounded teammate it finds, who may be riding in a vehicle.
   Initial spawns can still go ahead. */
void __fastcall campaign_players_wait_for_riders(long accepted_entry_count, long list_index);

/* True when no player has an unattached unit, even if nobody has a unit. */
bool __fastcall campaign_all_players_ride();

#else

#include "network_player_limits.h"

#define MAXIMUM_CAMPAIGN_PLAYERS 2
#define CAMPAIGN_PLAYER_LIMIT k_console_campaign_player_limit

#endif

#endif
