// @flags /O2 /Ob1 /arch:SSE /Gr
/* The assignment of players to teams in matchmaking. Players, each with a weight, are grouped into parties.
   The largest parties go first, each to the team with the fewest players. Optional swaps reduce the
   difference in team sizes or, if that stays the same, improve the balance of weights. */

#include "base_definitions.h"
#include <string.h>
#include <new>
#include "team_balancing.h"

#define MAXIMUM_PLAYERS 16
#define MAXIMUM_PARTIES 16
#define MAXIMUM_TEAMS 4

#define k_total_spread_weight 7
#define k_rank_spread_weight 3

struct s_balance_player
{
	long weight;
	long index;

	s_balance_player();
	bool has_index(long player_index) const
	{
		bool result = false;
		if (index == player_index)
			result = true;
		return result;
	}
};

/* A group of players that stay together, in order of falling weight. total is the sum of the weights. A party
   is flagged when flag_parties is enabled and its size is between flag_minimum and flag_maximum inclusive. */
struct s_balance_party
{
	bool flagged;
	long id;
	long count;
	long total;
	s_balance_player players[MAXIMUM_PLAYERS];

	s_balance_party();
	void reset()
	{
		count = 0;
		total = 0;
		flagged = false;
		id = NONE;
	}
	bool slot_in_use(long i) const
	{
		bool result = false;
		if (i < count)
			result = true;
		return result;
	}
	bool same_id(s_balance_party const *other) const
	{
		bool result = false;
		if (id == other->id)
			result = true;
		return result;
	}
	void add_player(s_balance_player const *player);
	void remove_player(s_balance_player const *player);
};

/* A team: its parties, and all their players once more as a single party. Nothing reads flagged_count. */
struct s_balance_team
{
	long party_count;
	long flagged_count;
	s_balance_party parties[MAXIMUM_PARTIES];
	s_balance_party players;

	s_balance_team();
	void reset()
	{
		party_count = 0;
		flagged_count = 0;
		players.reset();
		players.id = 0;
	}
	void add_party(s_balance_party const *party);
	void remove_party(s_balance_party const *party);
	void remove_largest_party(s_balance_party *party);
};

s_balance_team *__stdcall balance_team_construct(s_balance_team *team);

// The storage of the teams, which are constructed one by one. It is a union to match the original's code.
union s_balance_team_array
{
	long alignment;
	byte data[sizeof(s_balance_team) * MAXIMUM_TEAMS];
	s_balance_team &operator[](long i)
	{
		return ((s_balance_team *)data)[i];
	}
	s_balance_team const &operator[](long i) const
	{
		return ((s_balance_team const *)data)[i];
	}
};

/* One way to divide the players. cost rates how uneven the weights of the teams are. */
struct s_balance_solution
{
	long team_count;
	s_balance_team_array teams;

	s_balance_solution()
	{
		for (long i = 0; i < MAXIMUM_TEAMS; ++i)
			balance_team_construct(&teams[i]);
		team_count = 0;
	}
	void reset(long count);
	long total_spread() const;
	long count_spread() const;
	long rank_spread() const;
	long smallest_team() const;
	long cost() const
	{
		return k_total_spread_weight * total_spread() + k_rank_spread_weight * rank_spread();
	}
};

struct s_balance_problem
{
	bool success;
	s_balance_solution solution;
	long maximum_team_size;

	s_balance_problem();
};

/* The search for better solutions: the one it starts from, and the best one found by a single swap. */
struct s_balance_optimizer
{
	s_balance_solution current;
	bool improved;
	s_balance_solution best;

	s_balance_optimizer();
	void try_swap(long team_a, long team_b);
	bool improve();
	bool optimize(s_balance_solution const *solution);
};

// @retail 0x91530
inline s_balance_player::s_balance_player()
{
	weight = NONE;
	index = NONE;
}

// @retail 0x91540
inline s_balance_party::s_balance_party()
{
	reset();
}

// Inserts a player behind those with the same or a greater weight.
// @retail 0x91580
void s_balance_party::add_player(s_balance_player const *player)
{
	long i = count;
	while (i > 0)
	{
		if (players[i - 1].weight >= player->weight)
			break;
		players[i] = players[i - 1];
		i--;
	}
	players[i] = *player;
	count++;
	total += player->weight;
}

// @retail 0x915d0
void s_balance_party::remove_player(s_balance_player const *player)
{
	long index = player->index;
	long i = 0;
	while (!players[i].has_index(index))
		i++;
	count--;
	for (; i < count; i++)
		players[i] = players[i + 1];
	total -= player->weight;
}

__forceinline s_balance_team::s_balance_team()
{
	reset();
}

// Builds an empty team in the given memory: no parties, no players.
// @retail 0x91620
s_balance_team *__stdcall balance_team_construct(s_balance_team *team)
{
	__assume(team != 0);
	s_balance_team *const *team_slot = &team;
	return new (*team_slot) s_balance_team;
}

// @retail 0x91690
void s_balance_team::add_party(s_balance_party const *party)
{
	parties[party_count] = *party;
	party_count++;
	for (long i = 0; party->slot_in_use(i); i++)
		players.add_player(&party->players[i]);
	if (party->flagged)
		flagged_count++;
}

// @retail 0x916e0
void s_balance_team::remove_party(s_balance_party const *party)
{
	long i = 0;
	while (!parties[i].same_id(party))
		i++;
	party_count--;
	for (; i < party_count; i++)
		parties[i] = parties[i + 1];
	for (long j = 0; party->slot_in_use(j); j++)
		players.remove_player(&party->players[j]);
	if (party->flagged)
		flagged_count--;
}

// Takes the party with the most players out of the team and returns it in party. Among parties of the same
// size it takes the one with the greatest total weight.
// @retail 0x91760
void s_balance_team::remove_largest_party(s_balance_party *party)
{
	s_balance_party *largest = &parties[0];
	for (long i = 1; i < party_count; i++)
	{
		if (parties[i].count > largest->count ||
			(parties[i].count == largest->count && parties[i].total > largest->total))
		{
			largest = &parties[i];
		}
	}
	*party = *largest;
	remove_party(party);
}

// @retail 0x917c0
void s_balance_solution::reset(long count)
{
	team_count = count;
	for (long i = 0; i < count; i++)
		teams[i].reset();
}

PRIVATE __forceinline long balance_solution_largest_total(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.total;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.total;
		if (result <= value)
			result = value;
	}
	return result;
}

PRIVATE __forceinline long balance_solution_smallest_total(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.total;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.total;
		if (result > value)
			result = value;
	}
	return result;
}

// Returns the difference between the greatest and the smallest total weight of a team.
// @retail 0x91800
long s_balance_solution::total_spread() const
{
	long maximum = balance_solution_largest_total(this);
	long minimum = balance_solution_smallest_total(this);
	return maximum - minimum;
}

PRIVATE __forceinline long balance_solution_largest_count(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.count;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.count;
		if (result <= value)
			result = value;
	}
	return result;
}

PRIVATE __forceinline long balance_solution_smallest_count(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.count;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.count;
		if (result > value)
			result = value;
	}
	return result;
}

// Returns the difference in players between the largest and the smallest team.
// @retail 0x91860
long s_balance_solution::count_spread() const
{
	/* Written this way to match the original's code. */
	long extremes[2];
	long &maximum = extremes[1];
	long &minimum = extremes[0];
	maximum = balance_solution_largest_count(this);
	minimum = balance_solution_smallest_count(this);
	return maximum - minimum;
}

// Compares the best players of all teams, then the second best and so on, and adds up the differences between
// the greatest and the smallest weight. A missing player counts as weight 0.
// @retail 0x918c0
long s_balance_solution::rank_spread() const
{
	long largest = teams[0].players.count;
	long i;
	for (i = 1; i < team_count; i++)
	{
		if (largest <= teams[i].players.count)
			largest = teams[i].players.count;
	}
	long sum = 0;
	for (long rank = 0; rank < largest; rank++)
	{
		long maximum = rank < teams[0].players.count ? teams[0].players.players[rank].weight : 0;
		long minimum = maximum;
		for (i = 1; i < team_count; i++)
		{
			long weight = rank < teams[i].players.count ? teams[i].players.players[rank].weight : 0;
			if (maximum <= weight)
				maximum = weight;
			if (minimum > weight)
				minimum = weight;
		}
		sum += maximum - minimum;
	}
	return sum;
}

// Returns the team with the fewest players, or among those the one with the smallest total weight.
// @retail 0x919a0
long s_balance_solution::smallest_team() const
{
	long smallest = 0;
	for (long i = 1; i < team_count; i++)
	{
		if (teams[i].players.count < teams[smallest].players.count ||
			(teams[i].players.count == teams[smallest].players.count && teams[i].players.total < teams[smallest].players.total))
		{
			smallest = i;
		}
	}
	return smallest;
}

// @retail 0x91a00
s_balance_problem::s_balance_problem()
{
	success = false;
}

// @retail 0x91b30
s_balance_optimizer::s_balance_optimizer()
{
	improved = false;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Deals the parties of the pool to the teams, the largest first, each to the team that is smallest at that
// time. Returns false if a team ends up with more than maximum_team_size players.
// @retail 0x91a30
bool balance_teams_greedy(s_balance_problem *problem, long team_count, s_balance_team const *pool, long maximum_team_size)
{
	problem->maximum_team_size = maximum_team_size;
	problem->success = false;
	s_balance_solution *solution = &problem->solution;
	solution->reset(team_count);
	s_balance_team remaining = *pool;
	while (remaining.party_count > 0)
	{
		s_balance_party party;
		remaining.remove_largest_party(&party);
		long target = solution->smallest_team();
		_ReadWriteBarrier(); /* This matches the original's code. */
		problem->solution.teams[target].add_party(&party);
	}
	long largest = solution->teams[0].players.count;
	for (long i = 1; i < solution->team_count; i++)
	{
		if (largest <= solution->teams[i].players.count)
			largest = solution->teams[i].players.count;
	}
	bool success = largest <= maximum_team_size;
	problem->success = success;
	return success;
}
#pragma function(_ReadWriteBarrier)

// Tries to swap each party of one team with each party of the other and keeps the best result. A flagged
// party is only swapped with a flagged one, and no swap may make the sizes of the two teams differ more than
// before. The more even team sizes win, and with equal sizes the lower cost.
// @retail 0x91bd0
void s_balance_optimizer::try_swap(long team_a, long team_b)
{
	s_balance_team const *a = &current.teams[team_a];
	s_balance_team const *b = &current.teams[team_b];
	long difference = a->players.count - b->players.count;
	if (difference < 0)
		difference = -difference;
	for (long i = 0; i < a->party_count; i++)
	{
		for (long j = 0; j < b->party_count; j++)
		{
			s_balance_party const *party_a = &a->parties[i];
			s_balance_party const *party_b = &b->parties[j];
			if (party_a->flagged != party_b->flagged)
				continue;
			long delta = party_a->count - party_b->count;
			long new_count_a = a->players.count - delta;
			long new_count_b = b->players.count + delta;
			long new_difference = new_count_a - new_count_b;
			if (new_difference < 0)
				new_difference = -new_difference;
			if (new_difference > difference)
				continue;
			s_balance_solution candidate = current;
			candidate.teams[team_a].remove_party(party_a);
			candidate.teams[team_b].remove_party(party_b);
			candidate.teams[team_a].add_party(party_b);
			candidate.teams[team_b].add_party(party_a);
			s_balance_solution const *reference = improved ? &best : &current;
			if (candidate.count_spread() < reference->count_spread() ||
				(candidate.count_spread() == reference->count_spread() && candidate.cost() < reference->cost()))
			{
				improved = true;
				best = candidate;
			}
		}
	}
}

// Makes the best single swap between any two teams. Returns false if no swap is an improvement.
// @retail 0x91dd0
bool s_balance_optimizer::improve()
{
	improved = false;
	for (long i = 0; i < current.team_count - 1; i++)
	{
		for (long j = i + 1; j < current.team_count; j++)
			try_swap(i, j);
	}
	if (improved)
		current = best;
	return improved;
}

// Repeats the best available single swap until none helps. Returns true if any swap improved the solution.
// @retail 0x91b90
bool s_balance_optimizer::optimize(s_balance_solution const *solution)
{
	bool result = false;
	current = *solution;
	if (improve())
	{
		result = true;
		while (improve())
			;
	}
	return result;
}

// This and the next function do the same as s_balance_party::add_player and s_balance_team::add_party. They
// match the original, which has the code in place in balance_teams.
static __forceinline void balance_party_insert_player(s_balance_party *party, s_balance_player const *player)
{
	long slot = party->count;
	while (slot > 0)
	{
		if (party->players[slot - 1].weight >= player->weight)
			break;
		party->players[slot] = party->players[slot - 1];
		--slot;
	}
	party->players[slot] = *player;
	party->count++;
	party->total += player->weight;
}

static __forceinline void balance_team_add_party(s_balance_team *team, s_balance_party const *party)
{
	team->parties[team->party_count] = *party;
	team->party_count++;
	for (long i = 0; party->slot_in_use(i); i++)
		balance_party_insert_player(&team->players, &party->players[i]);
	if (party->flagged)
		team->flagged_count++;
}

// With use_parties, players sharing a party index stay together. Otherwise each player forms a party.
// Returns false without writing team_indices if the initial assignment exceeds maximum_team_size.
// On success, writes each player's team after any optional swaps.
// @retail 0x91fc0
bool balance_teams(long team_count, long maximum_team_size, bool flag_parties, long flag_minimum, long flag_maximum,
	bool use_parties, long player_count, long const *party_indices, long const *weights, bool optimize, long *team_indices)
{
	s_balance_party parties[MAXIMUM_PARTIES];
	long i;
	for (i = 0; i < player_count; i++)
	{
		long party_index = use_parties ? party_indices[i] : i;
		s_balance_player player;
		player.index = i;
		player.weight = weights[i];
		parties[party_index].add_player(&player);
	}

	long pool_storage[sizeof(s_balance_team) / sizeof(long)];
	s_balance_team &pool = *(s_balance_team *)pool_storage;
	balance_team_construct(&pool);
	for (i = 0; i < MAXIMUM_PARTIES; i++)
	{
		if (parties[i].count > 0)
		{
			s_balance_party *party = &parties[i];
			party->id = i;
			if (flag_parties && party->count >= flag_minimum && party->count <= flag_maximum)
				party->flagged = true;
			balance_team_add_party(&pool, party);
		}
	}

	s_balance_problem problem;
	bool result = false;
	if (balance_teams_greedy(&problem, team_count, &pool, maximum_team_size))
	{
		long optimizer_storage[sizeof(s_balance_optimizer) / sizeof(long)];
		s_balance_optimizer &optimizer = *(s_balance_optimizer *)optimizer_storage;
		new (optimizer_storage) s_balance_optimizer;
		s_balance_solution const *solution = &optimizer.current;
		if (!optimize || !optimizer.optimize(&problem.solution))
			solution = &problem.solution;
		for (long team = 0; team < solution->team_count; team++)
		{
			s_balance_party const *members = &solution->teams[team].players;
			for (long j = 0; members->slot_in_use(j); j++)
				team_indices[members->players[j].index] = team;
		}
		result = true;
	}
	return result;
}

/* Tests the initial assignment with zero weights and no swaps. Only on success does imbalance
   receive the difference in player counts between the largest and smallest teams. */
// @retail 0x91e30
bool balance_teams_by_count(long team_count, long maximum_team_size, bool flag_parties, long flag_minimum,
	long flag_maximum, bool use_parties, long player_count, long const *party_indices, long *imbalance)
{
	long weights[MAXIMUM_PLAYERS];
	long team_indices[MAXIMUM_PLAYERS];
	memset(weights, 0, sizeof(weights));
	bool result = balance_teams(team_count, maximum_team_size, flag_parties, flag_minimum, flag_maximum,
		use_parties, player_count, party_indices, weights, false, team_indices);
	if (result)
	{
		long team_sizes[MAXIMUM_PLAYERS];
		memset(team_sizes, 0, sizeof(team_sizes));
		for (long i = 0; i < player_count; i++)
			team_sizes[team_indices[i]]++;
		long smallest = team_sizes[0];
		long largest = team_sizes[0];
		for (long team = 1; team < team_count; team++)
		{
			smallest = smallest > team_sizes[team] ? team_sizes[team] : smallest;
			largest = largest <= team_sizes[team] ? team_sizes[team] : largest;
		}
		*imbalance = largest - smallest;
	}
	return result;
}

/* Tests whether the extra players fit as one new party, or individually if use_parties is false.
   Each remaining open slot offsets one player of imbalance before the maximum_imbalance test. */
// @retail 0x91f00
bool balance_teams_can_add(long extra_count, long team_count, long maximum_team_size, bool flag_parties,
	long flag_minimum, long flag_maximum, bool use_parties, long maximum_imbalance, long player_count,
	long const *party_indices)
{
	long total = player_count + extra_count;
	long open_slots = team_count * maximum_team_size - total;
	long next_party = 0;
	long parties[MAXIMUM_PLAYERS];
	long i;
	for (i = 0; i < player_count; i++)
	{
		if (next_party <= party_indices[i] + 1)
			next_party = party_indices[i] + 1;
		parties[i] = party_indices[i];
	}
	long party_count = next_party + 1;
	for (i = player_count; i < total; i++)
		parties[i] = party_count - 1;
	long imbalance = NONE;
	bool result = balance_teams_by_count(team_count, maximum_team_size, flag_parties, flag_minimum,
		flag_maximum, use_parties, total, parties, &imbalance);
	if (result)
		result = (imbalance - open_slots < 0 ? 0 : imbalance - open_slots) <= maximum_imbalance;
	return result;
}
