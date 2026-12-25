/* The assignment of players to teams in matchmaking. */

#ifndef TEAM_BALANCING_H
#define TEAM_BALANCING_H

/* With use_parties, players sharing a party index stay together. */
bool __fastcall balance_teams(
	long team_count, long maximum_team_size, bool flag_parties, long flag_minimum, long flag_maximum,
	bool use_parties, long player_count, long const *party_indices, long const *weights, bool optimize,
	long *team_indices);

/* Tests the initial assignment with zero weights and no swaps. Only on success does imbalance receive the
   difference in player counts between the largest and smallest teams. */
bool __fastcall balance_teams_by_count(
	long team_count, long maximum_team_size, bool flag_parties, long flag_minimum, long flag_maximum,
	bool use_parties, long player_count, long const *party_indices, long *imbalance);

/* Tests whether the extra players fit as one new party, or individually if use_parties is false. Each
   remaining open slot offsets one player of imbalance before the maximum_imbalance test. */
bool __fastcall balance_teams_can_add(
	long extra_count, long team_count, long maximum_team_size, bool flag_parties, long flag_minimum,
	long flag_maximum, bool use_parties, long maximum_imbalance, long player_count,
	long const *party_indices);

#endif
