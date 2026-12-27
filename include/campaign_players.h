/* Split-screen campaign on the PC. With three or four players, two stand in for the group in level scripts. */

#ifndef CAMPAIGN_PLAYERS_H
#define CAMPAIGN_PLAYERS_H

#if GAME_BUILD

#define MAXIMUM_CAMPAIGN_PLAYERS 4
#define k_default_campaign_players 2

/* Returns the player limit. HALO2_PORT_CAMPAIGN_PLAYERS can raise it from two to three or four. */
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

/* Returns the first teammate's unit, or NONE without extra players or an available teammate. */
long __fastcall campaign_find_unit_to_start_beside(long player_index);

/* Tries each teammate in turn and returns true if the player is placed beside one.
   On failure reserves the unit for respawn and returns false. */
bool __fastcall campaign_start_beside_teammate(long player_index);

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

/* Reserves the units outside the script pair when rider_index is either script player's unit.
   The respawn countdown then brings nobody back until a teammate is on foot, not even players who had no unit before.
   An initial spawn can still go ahead. */
void __fastcall campaign_players_wait_for_rider(long rider_index);

/* True when no player has an unattached unit, even if nobody has a unit. */
bool __fastcall campaign_all_players_ride();

#endif

#endif
