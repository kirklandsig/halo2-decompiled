// @flags /O2 /Ob1 /arch:SSE /Gr
// Assigns the players of a matchmaking game to teams that are close in size and in the levels of their players.
// A party is a group that joined together. The largest parties are placed first, each on the smallest team.
// Then parties trade places between two teams as long as a swap helps. A swap wins by evening out player counts,
// then by reducing the combined cost of differences in total weight and at each rank.
// A player's weight is their level in the playlist. Their rank is their place on the team, greatest weight first.
// The playlist can classify parties of certain sizes as party teams, which trade places only with each other.
// Matchmaking first tries whole parties. A playlist without party limits then lets it place each player alone.
// Start at balance_teams, near the end. balance_teams_can_add tests whether more players fit.

#include "base_definitions.h"
#include <string.h>
#include <new>
#include "team_balancing.h"

#define k_maximum_players 16
#define k_maximum_parties 16
#define k_maximum_teams 4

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

// A party stays together. Matchmaking supplies each player's playlist level as the weight.
struct s_balance_party
{
	bool is_party_team;  // Its size puts it in the group of parties that can swap only with each other.
	long id;
	long count;
	long total_weight;
	s_balance_player players[k_maximum_players];

	s_balance_party();
	void reset()
	{
		count = 0;
		total_weight = 0;
		is_party_team = false;
		id = NONE;
	}
	bool slot_in_use(long slot) const
	{
		bool result = false;
		if (slot < count)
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

// One team: its parties, and a roster of all its players. The roster is an s_balance_party too, so its players
// are sorted from the greatest weight to the least and players at the same rank of two teams can be compared.
struct s_balance_team
{
	long party_count;
	long party_team_count;  // Maintained when a party moves, never used to score a team.
	s_balance_party parties[k_maximum_parties];
	s_balance_party roster;

	s_balance_team();
	void reset()
	{
		party_count = 0;
		party_team_count = 0;
		roster.reset();
		roster.id = 0;
	}
	void add_party(s_balance_party const *party);
	void remove_party(s_balance_party const *party);
	void remove_largest_party(s_balance_party *party);
};

s_balance_team *__stdcall balance_team_construct(s_balance_team *team);

// The long gives the byte storage its alignment. The solution constructs each team in place.
union s_balance_team_array
{
	long alignment;
	byte storage[sizeof(s_balance_team) * k_maximum_teams];
	s_balance_team &operator[](long team_index)
	{
		return ((s_balance_team *)storage)[team_index];
	}
	s_balance_team const &operator[](long team_index) const
	{
		return ((s_balance_team const *)storage)[team_index];
	}
};

// One assignment of parties to teams, with the measures that compare it with another assignment.
// A lower cost means the teams are closer in weight.
struct s_balance_solution
{
	long team_count;
	s_balance_team_array teams;

	s_balance_solution()
	{
		for (long i = 0; i < k_maximum_teams; ++i)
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

// The initial assignment before any swaps. success tells whether every team fits within maximum_team_size.
struct s_balance_problem
{
	bool success;
	s_balance_solution solution;
	long maximum_team_size;

	s_balance_problem();
};

// Improves the assignment in current by swapping parties. One pass compares each allowed swap between two teams
// against the best assignment found in this pass. Once improved is set, best holds that assignment.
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

// Marks the player slot as empty.
// @retail 0x91530
inline s_balance_player::s_balance_player()
{
	weight = NONE;
	index = NONE;
}

// Starts an empty party without an ID.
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
	total_weight += player->weight;
}

// Removes a player from the ranked list and subtracts their weight. The player must be present.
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
	total_weight -= player->weight;
}

__forceinline s_balance_team::s_balance_team()
{
	reset();
}

// Construct one team in the array or in the temporary pool.
// @retail 0x91620
s_balance_team *__stdcall balance_team_construct(s_balance_team *team)
{
	__assume(team != 0);
	// Placement new reads the team pointer through team_slot to match the original's code.
	s_balance_team *const *team_slot = &team;
	return new (*team_slot) s_balance_team;
}

// Adds the party and merges its players into the ranked team roster.
// @retail 0x91690
void s_balance_team::add_party(s_balance_party const *party)
{
	parties[party_count] = *party;
	party_count++;
	for (long i = 0; party->slot_in_use(i); i++)
		roster.add_player(&party->players[i]);
	if (party->is_party_team)
		party_team_count++;
}

// Removes a party by ID and takes its players off the roster. The party must be present.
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
		roster.remove_player(&party->players[j]);
	if (party->is_party_team)
		party_team_count--;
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
			(parties[i].count == largest->count && parties[i].total_weight > largest->total_weight))
		{
			largest = &parties[i];
		}
	}
	*party = *largest;
	remove_party(party);
}

// Starts a new assignment with the requested number of empty teams.
// @retail 0x917c0
void s_balance_solution::reset(long count)
{
	team_count = count;
	for (long i = 0; i < count; i++)
		teams[i].reset();
}

PRIVATE __forceinline long balance_solution_largest_total(s_balance_solution const *solution)
{
	long largest = solution->teams[0].roster.total_weight;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long team_weight = solution->teams[i].roster.total_weight;
		if (largest <= team_weight)
			largest = team_weight;
	}
	return largest;
}

PRIVATE __forceinline long balance_solution_smallest_total(s_balance_solution const *solution)
{
	long smallest = solution->teams[0].roster.total_weight;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long team_weight = solution->teams[i].roster.total_weight;
		if (smallest > team_weight)
			smallest = team_weight;
	}
	return smallest;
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
	long largest = solution->teams[0].roster.count;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long team_size = solution->teams[i].roster.count;
		if (largest <= team_size)
			largest = team_size;
	}
	return largest;
}

PRIVATE __forceinline long balance_solution_smallest_count(s_balance_solution const *solution)
{
	long smallest = solution->teams[0].roster.count;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long team_size = solution->teams[i].roster.count;
		if (smallest > team_size)
			smallest = team_size;
	}
	return smallest;
}

// Returns the difference in players between the largest and the smallest team.
// @retail 0x91860
long s_balance_solution::count_spread() const
{
	/* The largest and smallest team sizes share one array to match the original's code. */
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
	long largest_team_size = teams[0].roster.count;
	long i;
	for (i = 1; i < team_count; i++)
	{
		if (largest_team_size <= teams[i].roster.count)
			largest_team_size = teams[i].roster.count;
	}
	long sum = 0;
	for (long rank = 0; rank < largest_team_size; rank++)
	{
		long maximum = rank < teams[0].roster.count ? teams[0].roster.players[rank].weight : 0;
		long minimum = maximum;
		for (i = 1; i < team_count; i++)
		{
			long weight = rank < teams[i].roster.count ? teams[i].roster.players[rank].weight : 0;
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
		if (teams[i].roster.count < teams[smallest].roster.count ||
			(teams[i].roster.count == teams[smallest].roster.count &&
			teams[i].roster.total_weight < teams[smallest].roster.total_weight))
		{
			smallest = i;
		}
	}
	return smallest;
}

// Marks the problem unsolved until an assignment fits.
// @retail 0x91a00
s_balance_problem::s_balance_problem()
{
	success = false;
}

// Starts the search with no improvement recorded.
// @retail 0x91b30
s_balance_optimizer::s_balance_optimizer()
{
	improved = false;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Assigns the parties and returns true if every team fits within maximum_team_size.
// Takes the largest remaining party each time and gives it to the team that is currently smallest.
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
		_ReadWriteBarrier(); /* The barrier keeps the update after the search to match the original's code. */
		problem->solution.teams[target].add_party(&party);
	}
	long largest = solution->teams[0].roster.count;
	for (long i = 1; i < solution->team_count; i++)
	{
		if (largest <= solution->teams[i].roster.count)
			largest = solution->teams[i].roster.count;
	}
	bool success = largest <= maximum_team_size;
	problem->success = success;
	return success;
}
#pragma function(_ReadWriteBarrier)

// Tries each exchange of parties between the two teams and keeps the best improvement found so far.
// A party team can trade places only with another party team. The gap in player counts cannot grow.
// Compares all teams by the difference in size between the largest and smallest, then by weight cost.
// @retail 0x91bd0
void s_balance_optimizer::try_swap(long team_a, long team_b)
{
	s_balance_team const *first_team = &current.teams[team_a];
	s_balance_team const *second_team = &current.teams[team_b];
	long difference = first_team->roster.count - second_team->roster.count;
	if (difference < 0)
		difference = -difference;
	for (long i = 0; i < first_team->party_count; i++)
	{
		for (long j = 0; j < second_team->party_count; j++)
		{
			s_balance_party const *party_a = &first_team->parties[i];
			s_balance_party const *party_b = &second_team->parties[j];
			if (party_a->is_party_team != party_b->is_party_team)
				continue;

			// Reject swaps that widen the gap between this pair of teams.
			long size_delta = party_a->count - party_b->count;
			long new_count_a = first_team->roster.count - size_delta;
			long new_count_b = second_team->roster.count + size_delta;
			long new_difference = new_count_a - new_count_b;
			if (new_difference < 0)
				new_difference = -new_difference;
			if (new_difference > difference)
				continue;

			// Score the swap across all teams without disturbing the current assignment.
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

// Returns true if it improves the assignment by making the best single swap between any two teams.
// Leaves the assignment alone and returns false if no swap helps.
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

// Copies the assignment into current and repeats the best available single swap there until none helps.
// The result stays in current. Returns true if at least one swap improves the assignment.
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

// Inserts a player after all players of equal or greater weight. The next helper adds a whole party
// to a team and inserts its players into the team's ranked roster.
// balance_teams inlines these copies of s_balance_party::add_player and s_balance_team::add_party
// to match the original's code.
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
	party->total_weight += player->weight;
}

static __forceinline void balance_team_add_party(s_balance_team *team, s_balance_party const *party)
{
	team->parties[team->party_count] = *party;
	team->party_count++;
	for (long i = 0; party->slot_in_use(i); i++)
		balance_party_insert_player(&team->roster, &party->players[i]);
	if (party->is_party_team)
		team->party_team_count++;
}

// Assigns the players to teams and writes the team of player i to team_indices[i].
// The initial assignment gives out the largest parties first, each to the smallest team.
// If the initial assignment fits and optimize is set, it tries swapping parties to improve the balance.
// Returns true if the initial assignment fits within maximum_team_size.
// With use_parties, players in the same party stay together. Otherwise each player forms a party.
// Returns false without writing team_indices if the initial assignment exceeds maximum_team_size.
// @retail 0x91fc0
bool balance_teams(long team_count, long maximum_team_size, bool has_party_teams, long party_team_minimum, long party_team_maximum,
	bool use_parties, long player_count, long const *party_indices, long const *weights, bool optimize, long *team_indices)
{
	// Each party lists its players in descending order of weight.
	s_balance_party parties[k_maximum_parties];
	long i;
	for (i = 0; i < player_count; i++)
	{
		long party_index = use_parties ? party_indices[i] : i;
		s_balance_player player;
		player.index = i;
		player.weight = weights[i];
		parties[party_index].add_player(&player);
	}

	// The pool is a team that holds every party before the assignment. It is built in aligned storage.
	// A party team can swap only with another party team.
	long pool_storage[sizeof(s_balance_team) / sizeof(long)];
	s_balance_team &pool = *(s_balance_team *)pool_storage;
	balance_team_construct(&pool);
	for (i = 0; i < k_maximum_parties; i++)
	{
		if (parties[i].count > 0)
		{
			s_balance_party *party = &parties[i];
			party->id = i;
			if (has_party_teams && party->count >= party_team_minimum && party->count <= party_team_maximum)
				party->is_party_team = true;
			balance_team_add_party(&pool, party);
		}
	}

	// An overfull team rules out the initial assignment before any swaps.
	s_balance_problem problem;
	bool result = false;
	if (balance_teams_greedy(&problem, team_count, &pool, maximum_team_size))
	{
		// The initial assignment stands unless a swap improves it.
		long optimizer_storage[sizeof(s_balance_optimizer) / sizeof(long)];
		s_balance_optimizer &optimizer = *(s_balance_optimizer *)optimizer_storage;
		new (optimizer_storage) s_balance_optimizer;
		s_balance_solution const *solution = &optimizer.current;
		if (!optimize || !optimizer.optimize(&problem.solution))
			solution = &problem.solution;

		// Team numbers follow the caller's original player order.
		for (long team = 0; team < solution->team_count; team++)
		{
			s_balance_party const *members = &solution->teams[team].roster;
			for (long j = 0; members->slot_in_use(j); j++)
				team_indices[members->players[j].index] = team;
		}
		result = true;
	}
	return result;
}

/* Returns true if the initial assignment keeps every team within maximum_team_size.
   Uses zero weights and makes no swaps. Only on success does imbalance receive the difference
   in player counts between the largest and smallest teams. */
// @retail 0x91e30
bool balance_teams_by_count(long team_count, long maximum_team_size, bool has_party_teams, long party_team_minimum,
	long party_team_maximum, bool use_parties, long player_count, long const *party_indices, long *imbalance)
{
	long weights[k_maximum_players];
	long team_indices[k_maximum_players];
	memset(weights, 0, sizeof(weights));
	bool result = balance_teams(team_count, maximum_team_size, has_party_teams, party_team_minimum, party_team_maximum,
		use_parties, player_count, party_indices, weights, false, team_indices);
	if (result)
	{
		// The scratch array has a slot per possible player, though only team_count slots are used.
		long team_sizes[k_maximum_players];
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

/* Returns true if the extra players fit within the team size limit and the adjusted imbalance
   does not exceed maximum_imbalance. Each remaining open slot offsets one player of imbalance.
   Adds the extra players as one new party, or individually if use_parties is false.
   Always supply party_indices. A new party needs the next index. */
// @retail 0x91f00
bool balance_teams_can_add(long extra_count, long team_count, long maximum_team_size, bool has_party_teams,
	long party_team_minimum, long party_team_maximum, bool use_parties, long maximum_imbalance, long player_count,
	long const *party_indices)
{
	long total_players = player_count + extra_count;
	long open_slots = team_count * maximum_team_size - total_players;
	long new_party_index = 0;
	long combined_party_indices[k_maximum_players];
	long i;
	for (i = 0; i < player_count; i++)
	{
		if (new_party_index <= party_indices[i] + 1)
			new_party_index = party_indices[i] + 1;
		combined_party_indices[i] = party_indices[i];
	}
	long party_index_limit = new_party_index + 1;
	for (i = player_count; i < total_players; i++)
		combined_party_indices[i] = party_index_limit - 1;
	long imbalance = NONE;
	bool result = balance_teams_by_count(team_count, maximum_team_size, has_party_teams, party_team_minimum,
		party_team_maximum, use_parties, total_players, combined_party_indices, &imbalance);
	if (result)
		result = (imbalance - open_slots < 0 ? 0 : imbalance - open_slots) <= maximum_imbalance;
	return result;
}
