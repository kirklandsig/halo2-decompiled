/* The assignment of players to teams in matchmaking. */

#ifndef TEAM_BALANCING_H
#define TEAM_BALANCING_H

/* Assigns players to teams and returns true if the initial assignment fits within maximum_team_size.
   Accepts up to 16 players and one to four teams. With use_parties, equal party indices (0 to 15)
   keep players together. Otherwise each player forms a party. With has_party_teams, parties in the
   inclusive size range party_team_minimum to party_team_maximum can swap only with others in that range.
   The initial assignment gives out the largest parties first, each to the team that is smallest at
   that moment. No swap has been made yet. Matchmaking uses each player's playlist
   level as the weight. optimize tries swaps to balance player counts first, then team totals and
   the weights of players at the same position on each team. It ranks players from greatest to
   least weight. Writes team indices in player order on success.
   If the initial assignment exceeds maximum_team_size, returns false and leaves team_indices alone. */
bool __fastcall balance_teams(
	long team_count, long maximum_team_size, bool has_party_teams, long party_team_minimum, long party_team_maximum,
	bool use_parties, long player_count, long const *party_indices, long const *weights, bool optimize,
	long *team_indices);

/* Returns true if the initial assignment keeps every team within maximum_team_size.
   Uses zero weights and makes no swaps. Only on success does imbalance receive the difference
   in player counts between the largest and smallest teams. */
bool __fastcall balance_teams_by_count(
	long team_count, long maximum_team_size, bool has_party_teams, long party_team_minimum, long party_team_maximum,
	bool use_parties, long player_count, long const *party_indices, long *imbalance);

/* Returns true if the extra players fit within the team size limit and the adjusted imbalance
   does not exceed maximum_imbalance. Each remaining open slot offsets one player of imbalance.
   Adds the extra players as one new party, or individually if use_parties is false.
   The combined count must fit in 16 slots. Always supply the existing party indices. With parties
   enabled, leave room for an index one greater than the largest existing one. */
bool __fastcall balance_teams_can_add(
	long extra_count, long team_count, long maximum_team_size, bool has_party_teams, long party_team_minimum,
	long party_team_maximum, bool use_parties, long maximum_imbalance, long player_count,
	long const *party_indices);

#endif
